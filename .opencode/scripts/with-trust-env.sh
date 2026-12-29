#!/usr/bin/env bash
# Source the TRUST + trust-LiMe environment, then exec the given command.
#
# Usage:
#   .opencode/scripts/with-trust-env.sh <command> [args...]
#   .opencode/scripts/with-trust-env.sh bash -c 'make module_semi_optim && ...'
#
# Overrides (env vars):
#   TRUST_ROOT   (default: /home/matthieu/Development/trust-code)
#   VENV_TRUST   (default: /home/matthieu/Development/venv_trust)
# Do not use strict mode: the TRUST env scripts rely on unset variables and
# commands that may return non-zero (e.g. grep with no match).
TRUST_ROOT="${TRUST_ROOT:-/home/matthieu/Development/trust-code}"
VENV_TRUST="${VENV_TRUST:-/home/matthieu/Development/venv_trust}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
_ccache_user="${CCACHE_DIR:-}"   # caller override, captured before TRUST env runs
_cc_user="${CC:-}" _cxx_user="${CXX:-}"

# shellcheck disable=SC1091
source "$TRUST_ROOT/env_TRUST.sh"
# shellcheck disable=SC1091
source "$TRUST_ROOT/env_for_python.sh"
# shellcheck disable=SC1091
source "$VENV_TRUST/bin/activate"
# shellcheck disable=SC1091
# shellcheck disable=SC1091
source "$REPO_ROOT/env_trust_LiMe.sh"

# Host trap (2026-12-11): /usr/bin/c++ now resolves to clang 18 while g++/gcc
# are GCC 13; a TRUST build that defaults to c++ fails linking -lstdc++, and
# ccache hashes compiler content so mixing clang/GCC splits cache entries.
# Pin the known-good GCC pair unless the caller set CC/CXX explicitly.
export CC="${_cc_user:-/usr/bin/gcc}"
export CXX="${_cxx_user:-/usr/bin/g++}"

# ccache: TRUST ships g++/gcc wrappers under $TRUST_ROOT/exec/ccache (they
# exec ccache on /usr/bin/g++), but bare builds never had them on PATH.
# Prepend the dir so module compiles go through the cache; ccache hashes the
# compiler binary and the preprocessed output (headers by content), so
# correctness survives kernel upgrades. env_TRUST.sh sets CCACHE_DIR to a
# /tmp path that is wiped on reboot; override it with a persistent, per-
# kernel-checkout dir (explicit CCACHE_DIR set by the caller still wins).
if [ -d "$TRUST_ROOT/exec/ccache" ]; then
    PATH="$TRUST_ROOT/exec/ccache:$PATH"
    export CCACHE_DIR="${_ccache_user:-$HOME/.cache/ccache/$(basename "$TRUST_ROOT")}"
fi
export PATH

exec "$@"