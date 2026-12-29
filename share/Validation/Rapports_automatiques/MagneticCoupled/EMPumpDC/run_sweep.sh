#!/usr/bin/env bash
# Run the EMPumpDC Δp–U–I sweep against patched v1.9.9 TRUST.
# Usage: ./run_sweep.sh [/path/to/trust-lime]
set -eo pipefail
export TRUST_ROOT="${TRUST_ROOT:-/home/matthieu/Development/trust-code}"
export LIBRARY_PATH="$TRUST_ROOT/exec/python/lib:${LIBRARY_PATH:-}"
export LD_LIBRARY_PATH="$TRUST_ROOT/exec/python/lib:${LD_LIBRARY_PATH:-}"
source "$TRUST_ROOT/env_TRUST.sh" >/dev/null 2>&1 || true
source "$TRUST_ROOT/env_for_python.sh" >/dev/null 2>&1 || true

HERE="$(cd "$(dirname "$0")" && pwd)"
EXEC="${1:-}"
if [ -z "$EXEC" ]; then
  # Prefer worktree build, then main workspace.
  for cand in \
    "$HERE/../../../../../trust-lime_opt" \
    "$HERE/../../../../../trust-lime" \
    /home/matthieu/Development/trust-LiMe/trust-lime; do
    if [ -x "$cand" ]; then EXEC="$cand"; break; fi
  done
fi
if [ -z "$EXEC" ] || [ ! -x "$EXEC" ]; then
  echo "No trust-lime executable found. Pass it as argument." >&2
  exit 2
fi
echo "Using exec: $EXEC"
python3 "$HERE/run_sweep.py" --exec "$EXEC" --out "$HERE/results"
