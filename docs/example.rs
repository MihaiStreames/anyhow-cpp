use anyhow::{anyhow, bail, ensure, Context, Result};

struct Config;

// Result type

fn load(path: &str) -> anyhow::Result<Config> {
    // ...
    Ok(Config)
}

// Error construction

fn parse_empty() -> Result<i32> {
    return Err(anyhow!("empty input"));
}

// Early return

fn check(n: i32, s: &str) -> Result<i32> {
    if n < 0 {
        bail!("negative value");
    }

    ensure!(!s.is_empty(), "empty input");

    Ok(n)
}

// Propagation

fn parse(s: &str) -> Result<i32> {
    Ok(s.trim().parse()?)
}

fn validate(n: i32) -> Result<()> {
    ensure!(n > 0, "not positive");
    Ok(())
}

fn parse_and_validate(s: &str) -> Result<i32> {
    let n = parse(s)?;
    validate(n)?;
    Ok(n)
}

// Context

fn parse_file(path: &str) -> Result<Config> {
    // ...
    Ok(Config)
}

fn load_config(path: &str) -> Result<Config> {
    let config = parse_file(path)
        .context("failed to parse config")
        .with_context(|| format!("loading config from {path}"))?;

    Ok(config)
}

// Downcasting

fn handle(err: &anyhow::Error) {
    if let Some(io_err) = err.downcast_ref::<std::io::Error>() {
        eprintln!("io error {io_err}");
    }
}

// Inspection

fn inspect(err: &anyhow::Error) {
    for cause in err.chain() {
        eprintln!("{cause}");
    }

    let root = err.root_cause();
    eprintln!("root: {root}");
}

// Backtraces

// captured on error creation
// shown with RUST_BACKTRACE=1 at runtime
fn print_frames(err: &anyhow::Error) {
    eprintln!("{}", err.backtrace());
}
