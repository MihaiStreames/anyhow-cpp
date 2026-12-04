#!/usr/bin/env bash

set -euo pipefail

FRAMES="${1:-}"
SECONDS_TO_RUN="${2:-60}"

[[ -z "$FRAMES" ]] && {
  echo "Usage: $(basename "$0") <max-frames> [seconds]"
  exit 1
}

# new inputs go to work/, crashes to artifacts/
# the committed corpus is read-only seed
mkdir -p artifacts work

"./build-fuzz/tests/fuzz/anyhow-fuzz-${FRAMES}" work tests/fuzz/corpus -max_len=512 -timeout=10 -rss_limit_mb=2048 -max_total_time="$SECONDS_TO_RUN" -artifact_prefix=artifacts/ -print_final_stats=1
