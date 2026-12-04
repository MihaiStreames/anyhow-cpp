#include <fuzzer/FuzzedDataProvider.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <ranges>
#include <source_location>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "anyhow.hpp"

// sets line_out to the line this expands on
// same line the anyhow macros inside it capture
#define FUZZ_AT_LINE(line_out, ...)                                                                \
    do {                                                                                           \
        (line_out) = __LINE__;                                                                     \
        __VA_ARGS__;                                                                               \
    } while (0)

namespace {

using anyhow::Expected;
using anyhow::Failure;
using anyhow::Frame;
using anyhow::Unexpected;

// not assert, so it still traps under NDEBUG
void require(bool cond) {
    if (!cond) {
        __builtin_trap();
    }
}

constexpr std::size_t MAX_FRAMES  = Failure::MAX_FRAMES;
constexpr std::size_t MAX_STRING  = 24;
constexpr std::size_t MAX_PUSHES  = MAX_FRAMES + 2;
constexpr std::size_t MAX_RECURSE = std::min<std::size_t>(MAX_FRAMES + 2, 96);

// non-trivial payload for std::any
struct Custom {
    std::uint64_t id = 0;
    std::string   tag;

    bool operator==(const Custom&) const = default;
};

using Payload = std::variant<std::monostate, int, std::string, std::vector<std::uint8_t>, Custom>;

struct ModelFrame {
    std::string   function;
    std::string   file;
    std::uint32_t line = 0;

    static ModelFrame of(const Frame& frame) {
        return {.function = frame.function, .file = frame.file, .line = frame.line};
    }

    static ModelFrame at(const std::source_location& loc) {
        return {.function = loc.function_name(), .file = loc.file_name(), .line = loc.line()};
    }

    [[nodiscard]] bool matches(const Frame& frame) const {
        return frame.function != nullptr && frame.file != nullptr && function == frame.function
            && file == frame.file && line == frame.line;
    }
};

struct Model {
    std::deque<ModelFrame>   frames;
    std::vector<std::string> context;
    std::string              message;
    std::string              domain;
    Payload                  payload;

    void reset(std::string msg, std::string dom, Payload load, ModelFrame frame) {
        frames.clear();
        frames.push_back(std::move(frame));
        context.clear();
        message = std::move(msg);
        domain  = std::move(dom);
        payload = std::move(load);
    }

    void push(ModelFrame frame) {
        frames.push_back(std::move(frame));

        while (frames.size() > MAX_FRAMES) {
            frames.pop_front();
        }
    }

    [[nodiscard]] std::string fmt() const {
        std::string out;

        for (const auto& layer : std::views::reverse(context)) {
            out += layer;
            out += '\n';
        }

        out += message;

        if (!domain.empty()) {
            out += " [" + domain + "]";
        }

        return out;
    }
};

// where a macro captured its frame
struct Site {
    ModelFrame frame;

    void enter(const std::source_location loc = std::source_location::current()) {
        frame = {.function = loc.function_name(), .file = loc.file_name(), .line = 0};
    }
};

template<typename T>
void check_payload(Failure& failure, const Model& model) {
    const Failure& view = failure;
    const bool     want = std::holds_alternative<T>(model.payload);

    T*       mut = failure.downcast<T>();
    const T* con = view.downcast<T>();

    require((mut != nullptr) == want);
    require(mut == con);
    require(view.is<T>() == want);

    if (want) {
        require(*con == std::get<T>(model.payload));
    }
}

void check(Failure& failure, const Model& model) {
    const Failure& view = failure;

    // frames are the model's last MAX_FRAMES entries, oldest first
    require(view.count <= MAX_FRAMES);
    require(view.count == model.frames.size());

    for (std::size_t i = 0; i < model.frames.size(); ++i) {
        require(model.frames[i].matches(view.frames[i]));
    }

    // root error and context
    require(view.error.message == model.message);
    require(view.error.domain == model.domain);
    require(view.context == model.context);
    require(&view.root_cause() == &view.error);

    // chain() is reversed context, then the root message
    const auto chain = view.chain();
    require(chain.size() == model.context.size() + 1);

    for (std::size_t i = 0; i < model.context.size(); ++i) {
        require(chain[i] == model.context[model.context.size() - 1 - i]);
    }

    require(chain.back() == model.message);

    // fmt() and operator<< render every layer
    const std::string expected = model.fmt();
    require(view.fmt() == expected);

    std::ostringstream stream;
    stream << view;
    require(stream.str() == expected);

    // downcast<T>() only hits for the exact payload type
    check_payload<int>(failure, model);
    check_payload<std::string>(failure, model);
    check_payload<std::vector<std::uint8_t>>(failure, model);
    check_payload<Custom>(failure, model);
    require(failure.downcast<long>() == nullptr);
    require(view.downcast<double>() == nullptr);
    require(!view.is<const char*>());
}

// macros capture their location at compile time, so they get their own functions

// one TRY per level, so one frame per level
template<typename T>
Expected<T> recurse(Failure& subject, std::size_t depth, Site& site) {
    if (depth == 0) {
        return Unexpected {std::move(subject)};
    }

    site.enter();
    FUZZ_AT_LINE(site.frame.line, ANYHOW_TRY(recurse<T>(subject, depth - 1, site)));
    __builtin_trap(); // the innermost level always fails
}

Expected<std::string> try_assign(Expected<std::string> input, Site& site) {
    std::string out;
    site.enter();
    FUZZ_AT_LINE(site.frame.line, ANYHOW_TRY_ASSIGN(out, std::move(input)));
    return out;
}

Expected<int> try_catch(Expected<void> input, int& cleanups, Site& site) {
    site.enter();
    FUZZ_AT_LINE(site.frame.line, ANYHOW_TRY_CATCH(std::move(input), ++cleanups));
    return 0;
}

Expected<int>
bail(const std::string& msg, const std::string& domain, bool with_domain, Site& site) {
    site.enter();

    if (with_domain) {
        FUZZ_AT_LINE(site.frame.line, ANYHOW_BAIL(msg, domain));
    }

    FUZZ_AT_LINE(site.frame.line, ANYHOW_BAIL(msg));
}

// cognitive complexity counts the macro expansions, not real branching
Expected<void> ensure( // NOLINT(readability-function-cognitive-complexity)
    bool               flag,
    int                form,
    const std::string& msg,
    const std::string& domain,
    Site&              site
) {
    site.enter();

    switch (form) {
        case 0:
            FUZZ_AT_LINE(site.frame.line, ANYHOW_ENSURE(flag));
            break;
        case 1:
            FUZZ_AT_LINE(site.frame.line, ANYHOW_ENSURE(flag, msg));
            break;
        default:
            FUZZ_AT_LINE(site.frame.line, ANYHOW_ENSURE(flag, msg, domain));
            break;
    }

    return {};
}

// ConsumeEnum needs kMaxValue
// the initializers can't be consistent
enum class Op : std::uint8_t { // NOLINT(readability-enum-initial-value)
    NewFail,
    NewFailWith,
    NewDirect,
    Push,
    PushContext,
    Copy,
    Move,
    RoundTrip,
    Context,
    WithContext,
    Map,
    AndThen,
    ValueOr,
    Recurse,
    TryAssign,
    TryCatch,
    Bail,
    Ensure,
    Guard,
    kMaxValue = Guard,
};

class Harness {
  public:
    explicit Harness(FuzzedDataProvider& fdp) : _fdp(&fdp) {}

    void run() {
        check(_subject, _model);

        while (_fdp->remaining_bytes() > 0) {
            step(_fdp->ConsumeEnum<Op>());
            check(_subject, _model);
        }
    }

  private:
    FuzzedDataProvider* _fdp;
    Failure             _subject;
    Model               _model;
    std::uint32_t       _counter = 0;

    std::string text() {
        return _fdp->ConsumeRandomLengthString(MAX_STRING);
    }

    // unique increasing line so we can check ordering
    Frame synthetic() {
        return {.function = "synthetic", .file = "fuzz", .line = ++_counter};
    }

    Payload payload() {
        switch (_fdp->ConsumeIntegralInRange<int>(0, 4)) {
            case 0:
                return std::monostate {};
            case 1:
                return _fdp->ConsumeIntegral<int>();
            case 2:
                return text();
            case 3:
                return _fdp->ConsumeBytes<std::uint8_t>(
                    _fdp->ConsumeIntegralInRange<std::size_t>(0, 8)
                );
            default:
                return Custom {.id = _fdp->ConsumeIntegral<std::uint64_t>(), .tag = text()};
        }
    }

    void adopt(Failure&& failure) {
        _subject = std::move(failure);
    }

    template<typename T>
    Expected<T> release() {
        return Unexpected {std::move(_subject)};
    }

    template<typename T>
    void reclaim(Expected<T>& result) {
        const Expected<T>& view = result;
        require(!view);
        require(view.failed());
        require(&view.failure() == &result.failure());
        adopt(std::move(result.failure()));
    }

    void step(Op op) {
        switch (op) {
            case Op::NewFail:
                new_fail();
                break;
            case Op::NewFailWith:
                new_fail_with();
                break;
            case Op::NewDirect:
                new_direct();
                break;
            case Op::Push:
                push();
                break;
            case Op::PushContext:
                push_context();
                break;
            case Op::Copy:
                copy();
                break;
            case Op::Move:
                move();
                break;
            case Op::RoundTrip:
                round_trip();
                break;
            case Op::Context:
                context();
                break;
            case Op::WithContext:
                with_context();
                break;
            case Op::Map:
                map();
                break;
            case Op::AndThen:
                and_then();
                break;
            case Op::ValueOr:
                value_or();
                break;
            case Op::Recurse:
                run_recurse();
                break;
            case Op::TryAssign:
                run_try_assign();
                break;
            case Op::TryCatch:
                run_try_catch();
                break;
            case Op::Bail:
                run_bail();
                break;
            case Op::Ensure:
                run_ensure();
                break;
            case Op::Guard:
                guard();
                break;
        }
    }

    // new root errors

    void new_fail() {
        std::string msg = text();
        std::string dom = _fdp->ConsumeBool() ? text() : std::string {};

        const auto loc = std::source_location::current();
        auto       ux  = anyhow::fail(msg, dom, loc);

        _model.reset(std::move(msg), std::move(dom), std::monostate {}, ModelFrame::at(loc));
        adopt(std::move(ux.failure));
    }

    void new_fail_with() {
        std::string msg  = text();
        std::string dom  = text();
        Payload     load = payload();

        const auto loc = std::source_location::current();
        auto       ux  = std::visit(
            [&](const auto& value) { return anyhow::fail_with(value, msg, dom, loc); },
            load
        );

        // fail_with(std::monostate{}) stores a monostate, not an empty payload
        if (std::holds_alternative<std::monostate>(load)) {
            require(ux.failure.is<std::monostate>());
            ux.failure.error.payload.reset();
        }

        _model.reset(std::move(msg), std::move(dom), std::move(load), ModelFrame::at(loc));
        adopt(std::move(ux.failure));
    }

    void new_direct() {
        std::string msg   = text();
        std::string dom   = text();
        Payload     load  = payload();
        const Frame frame = synthetic();

        anyhow::ErrorInfo info {.message = msg, .domain = dom};
        std::visit(
            [&]<typename V>(const V& value) {
                if constexpr (!std::is_same_v<V, std::monostate>) {
                    info.payload = value;
                }
            },
            load
        );

        _model.reset(std::move(msg), std::move(dom), std::move(load), ModelFrame::of(frame));
        adopt(Failure {std::move(info), frame});
    }

    // mutation

    void push() {
        const auto times = _fdp->ConsumeIntegralInRange<std::size_t>(1, MAX_PUSHES);

        for (std::size_t i = 0; i < times; ++i) {
            const Frame frame = synthetic();
            _model.push(ModelFrame::of(frame));
            // in place, push() hands back the subject itself
            static_cast<void>(std::move(_subject).push(frame));
        }
    }

    void push_context() {
        std::string msg = text();
        _model.context.push_back(msg);
        static_cast<void>(std::move(_subject).push_context(std::move(msg)));
    }

    // value semantics

    void copy() {
        Failure copied {_subject};
        check(copied, _model);

        // mutating the copy must not touch the original
        Failure mutated = std::move(copied).push(synthetic()).push_context(text());
        check(_subject, _model);

        if (_fdp->ConsumeBool()) {
            Failure assigned;
            assigned = _subject;
            check(assigned, _model);
            adopt(std::move(assigned));
        }

        mutated = _subject;
        check(mutated, _model);
    }

    void move() {
        Failure moved {std::move(_subject)};
        check(moved, _model);

        Failure assigned;
        assigned = std::move(moved);
        check(assigned, _model);

        adopt(std::move(assigned));
    }

    // Expected<T> plumbing

    void round_trip() {
        switch (_fdp->ConsumeIntegralInRange<int>(0, 2)) {
            case 0: {
                auto result = release<int>();
                reclaim(result);
                break;
            }
            case 1: {
                auto result = release<std::string>();
                reclaim(result);
                break;
            }
            default: {
                auto result = release<void>();
                reclaim(result);
                break;
            }
        }
    }

    void context() {
        std::string msg = text();

        if (_fdp->ConsumeBool()) {
            // no-op on success
            auto ok = Expected<int> {_fdp->ConsumeIntegral<int>()}.context(msg);
            require(static_cast<bool>(ok));
            auto ok_void = Expected<void> {}.context(msg);
            require(static_cast<bool>(ok_void));
            return;
        }

        _model.context.push_back(msg);

        if (_fdp->ConsumeBool()) {
            auto result = release<int>().context(std::move(msg));
            reclaim(result);
        } else {
            auto result = release<void>().context(std::move(msg));
            reclaim(result);
        }
    }

    void with_context() {
        std::string msg   = text();
        int         calls = 0;
        auto        make  = [&] {
            ++calls;
            return msg;
        };

        if (_fdp->ConsumeBool()) {
            // lazy, never called on success
            auto ok = Expected<std::string> {text()}.with_context(make);
            require(static_cast<bool>(ok));
            auto ok_void = Expected<void> {}.with_context(make);
            require(static_cast<bool>(ok_void));
            require(calls == 0);
            return;
        }

        _model.context.push_back(msg);

        if (_fdp->ConsumeBool()) {
            auto result = release<std::string>().with_context(make);
            reclaim(result);
        } else {
            auto result = release<void>().with_context(make);
            reclaim(result);
        }

        require(calls == 1);
    }

    void map() {
        if (_fdp->ConsumeBool()) {
            const int value = _fdp->ConsumeIntegral<int>();
            auto mapped = Expected<int> {value}.map([](int num) { return std::to_string(num); });
            require(static_cast<bool>(mapped));
            require(*mapped == std::to_string(value));
            require(mapped->size() == mapped.value().size());
            return;
        }

        // failure passes through and fn never runs
        auto mapped = release<int>().map([](int) -> std::string { __builtin_trap(); });
        reclaim(mapped);
    }

    void and_then() {
        switch (_fdp->ConsumeIntegralInRange<int>(0, 4)) {
            case 0: { // failure passes through
                auto result =
                    release<int>().and_then([](int) -> Expected<std::string> { __builtin_trap(); });
                reclaim(result);
                break;
            }
            case 1: { // success, continuation fails with the subject
                auto result = Expected<int> {_fdp->ConsumeIntegral<int>()}.and_then([this](int) {
                    return release<std::string>();
                });
                reclaim(result);
                break;
            }
            case 2: { // success all the way
                const int  value = _fdp->ConsumeIntegral<int>();
                const auto result =
                    Expected<int> {value}.and_then([](int num) { return Expected<long> {num}; });
                require(static_cast<bool>(result));
                require(*result == value);
                break;
            }
            case 3: { // void: failure passes through
                auto result =
                    release<void>().and_then([]() -> Expected<void> { __builtin_trap(); });
                reclaim(result);
                break;
            }
            default: { // void: success, continuation fails with the subject
                auto result = Expected<void> {}.and_then([this] { return release<int>(); });
                reclaim(result);
                break;
            }
        }
    }

    void value_or() {
        std::string fallback = text();

        if (_fdp->ConsumeBool()) {
            std::string value = text();
            require(Expected<std::string> {value}.value_or(fallback) == value);
            return;
        }

        // works on a copy so the subject survives
        Expected<std::string> failed = Unexpected {Failure {_subject}};
        require(std::move(failed).value_or(fallback) == fallback);
    }

    // macros

    void run_recurse() {
        const auto depth = _fdp->ConsumeIntegralInRange<std::size_t>(1, MAX_RECURSE);
        Site       site;

        if (_fdp->ConsumeBool()) {
            auto result = recurse<int>(_subject, depth, site);
            reclaim(result);
        } else {
            auto result = recurse<void>(_subject, depth, site);
            reclaim(result);
        }

        for (std::size_t i = 0; i < depth; ++i) {
            _model.push(site.frame);
        }
    }

    void run_try_assign() {
        Site site;

        if (_fdp->ConsumeBool()) {
            std::string value  = text();
            auto        result = try_assign(Expected<std::string> {value}, site);
            require(static_cast<bool>(result));
            require(result.value() == value);
            return;
        }

        auto result = try_assign(release<std::string>(), site);
        reclaim(result);
        _model.push(site.frame);
    }

    void run_try_catch() {
        Site site;
        int  cleanups = 0;

        if (_fdp->ConsumeBool()) {
            const auto result = try_catch(Expected<void> {}, cleanups, site);
            require(static_cast<bool>(result));
            require(cleanups == 0);
            return;
        }

        auto result = try_catch(release<void>(), cleanups, site);
        reclaim(result);
        require(cleanups == 1);
        _model.push(site.frame);
    }

    void run_bail() {
        std::string msg         = text();
        std::string dom         = text();
        const bool  with_domain = _fdp->ConsumeBool();
        Site        site;

        auto result = bail(msg, dom, with_domain, site);
        _model.reset(
            std::move(msg),
            with_domain ? std::move(dom) : std::string {},
            std::monostate {},
            site.frame
        );
        reclaim(result);
    }

    void run_ensure() {
        const bool  flag = _fdp->ConsumeBool();
        const int   form = _fdp->ConsumeIntegralInRange<int>(0, 2);
        std::string msg  = text();
        std::string dom  = text();
        Site        site;

        auto result = ensure(flag, form, msg, dom, site);

        if (flag) {
            require(static_cast<bool>(result));
            return;
        }

        switch (form) {
            case 0:
                _model.reset("Condition failed: flag", {}, std::monostate {}, site.frame);
                break;
            case 1:
                _model.reset(std::move(msg), {}, std::monostate {}, site.frame);
                break;
            default:
                _model.reset(std::move(msg), std::move(dom), std::monostate {}, site.frame);
                break;
        }

        reclaim(result);
    }

    // ScopeGuard

    void guard() {
        const bool release_it = _fdp->ConsumeBool();
        const bool move_it    = _fdp->ConsumeBool();
        int        runs       = 0;

        {
            anyhow::ScopeGuard guard {[&runs] { ++runs; }};

            if (move_it) {
                anyhow::ScopeGuard moved {std::move(guard)};

                if (release_it) {
                    moved.release();
                }
            } else if (release_it) {
                guard.release();
            }
        }

        require(runs == (release_it ? 0 : 1));
    }
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    FuzzedDataProvider fdp {data, size};
    Harness {fdp}.run();
    return 0;
}
