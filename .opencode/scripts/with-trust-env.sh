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
#   CC, CXX, CCACHE_DIR, CCACHE_BASEDIR  (caller values always win; captured
#   below before any sourcing, because the TRUST env overwrites CCACHE_DIR)
# Do not use strict mode: the TRUST env scripts rely on unset variables and
# commands that may return non-zero (e.g. grep with no match).
_cc_user="${CC:-}" _cxx_user="${CXX:-}"
_ccache_dir_user="${CCACHE_DIR:-}" _ccache_basedir_user="${CCACHE_BASEDIR:-}"
TRUST_ROOT="${TRUST_ROOT:-/home/matthieu/Development/trust-code}"
VENV_TRUST="${VENV_TRUST:-/home/matthieu/Development/venv_trust}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

# shellcheck disable=SC1091
source "$TRUST_ROOT/env_TRUST.sh"
# shellcheck disable=SC1091
source "$TRUST_ROOT/env_for_python.sh"
# shellcheck disable=SC1091
source "$VENV_TRUST/bin/activate"
# shellcheck disable=SC1091
source "$REPO_ROOT/env_trust_LiMe.sh"

# Host trap (since 2026-12-11): /usr/bin/c++ resolves to clang 18 and fails to
# link -lstdc++; pin the known-good GCC pair unless the caller set CC/CXX.
export CC="${_cc_user:-/usr/bin/gcc}"
export CXX="${_cxx_user:-/usr/bin/g++}"

# ccache: env_TRUST.sh points CCACHE_DIR at a /tmp (tmpfs) path, so every
# reboot wipes the cache (2026-12-27 10:10: 1.66 GB lost with 3,494/17,834
# hits). Default to a persistent dir; a caller-set CCACHE_DIR still wins over
# both TRUST's default and ours. Seed by copy from the old trust-code cache on
# first use; never move or delete any existing cache directory, and never
# recreate the /tmp one.
if [ -z "$_ccache_dir_user" ] && [ ! -d "$HOME/.cache/ccache/factory" ] \
   && [ -d "$HOME/.cache/ccache/trust-code" ]; then
    cp -a "$HOME/.cache/ccache/trust-code" "$HOME/.cache/ccache/factory"
fi
export CCACHE_DIR="${_ccache_dir_user:-$HOME/.cache/ccache/factory}"

# CCACHE_BASEDIR scoped to this module checkout (not $HOME): measured on the
# real 16,196-char / 185 -I Pb_MHD.cpp compile line, a cross-module-root replay
# with no BASEDIR scored zero hits and paid the full 6.1 s compile; with
# BASEDIR at the module root it scored 1/1 direct hits in 0.30 s with correct
# new-tree depfiles and byte-identical objects. BASEDIR=$HOME also hits but
# relativises kernel paths and changes __FILE__ strings inside the object, so
# do not do that. Cross-kernel-tree reuse is impossible regardless: leaf
# directory names differ and 275 of 424 kernel headers differ in content, so a
# cold start per kernel version is inherent. Caveat (verified 2026-12-27):
# TRUST's env/TRUST.env exports CCACHE_NODIRECT=1, so through the full TRUST
# env a cross-worktree replay lands as a preprocessed hit (~1.1 s vs 5.6 s
# cold, same identical object and depfile); the 0.30 s direct tier needs
# NODIRECT cleared, which is an upstream guard this script deliberately
# leaves untouched. Note: TRUST's env/TRUST.env also
# forces CCACHE_NODIRECT=1 (upstream guard against stale-file reuse), so inside
# a full TRUST env a cross-worktree replay lands as a preprocessed-mode hit
# (measured here: 1.1 s vs 5.6 s cold, byte-identical object, correct depfile);
# the 0.30 s direct hit above was measured in a harness without NODIRECT.
export CCACHE_BASEDIR="${_ccache_basedir_user:-$REPO_ROOT}"

exec "$@"