// backtraces (last section)
// the depth override must precede the include
#define ANYHOW_MAX_FRAMES 32

#include <anyhow.hpp>
#include <cerrno>
#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>

struct Config {};

// Result type

anyhow::Expected<Config> load(std::string_view path) {
    // ...
    return Config {};
}

// anyhow::Result<T> is an alias for Expected<T>
anyhow::Result<Config> load_via_alias(std::string_view path) {
    // ...
    return Config {};
}

// Error construction

anyhow::Expected<int> parse_empty() {
    return anyhow::fail("empty input", "parse");
}

// Early return

anyhow::Expected<int> check(int n, std::string_view s) {
    if (n < 0) {
        ANYHOW_BAIL("negative value");
    }

    ANYHOW_ENSURE(!s.empty(), "empty input");

    // Optional domain tag (no direct Rust equivalent)
    ANYHOW_ENSURE(!s.empty(), "empty input", "parse");

    return n;
}

// Propagation

anyhow::Expected<int> parse(std::string_view s) {
    ANYHOW_ENSURE(!s.empty(), "empty input", "parse");
    return static_cast<int>(s.size());
}

anyhow::Expected<void> validate(int n) {
    ANYHOW_ENSURE(n > 0, "not positive", "validate");
    return {};
}

anyhow::Expected<int> parse_and_validate(std::string_view s) {
    int n = 0;
    ANYHOW_TRY_ASSIGN(n, parse(s));
    ANYHOW_TRY(validate(n));
    return n;
}

// Context

anyhow::Expected<Config> parse_file(std::string_view path) {
    // ...
    return Config {};
}

anyhow::Expected<Config> load_config(std::string_view path) {
    return parse_file(path)
        .context("failed to parse config")
        .with_context([&] { return "loading config from " + std::string(path); });
}

// Downcasting

struct IoError {
    int code;
};

anyhow::Expected<std::size_t> read_input() {
    return anyhow::fail_with(IoError {errno}, "read failed", "io");
}

void handle(const anyhow::Failure& failure) {
    if (auto* io = failure.downcast<IoError>()) {
        std::cerr << "io error " << io->code << '\n';
    }
}

// Inspection

void inspect(const anyhow::Failure& failure) {
    for (auto cause : failure.chain()) {
        std::cerr << cause << '\n';
    }

    const auto& root = failure.root_cause();
    std::cerr << "root: " << root.message << '\n';
}

// Backtraces

// every ANYHOW_TRY* pushes a frame
// depth is set by ANYHOW_MAX_FRAMES (see the top of the file)
// oldest frames are evicted first
void print_frames(const anyhow::Failure& failure) {
    for (std::size_t i = 0; i < failure.count; ++i) {
        const auto& frame = failure.frames[i];
        std::cerr << frame.file << ':' << frame.line << " in " << frame.function << '\n';
    }
}
