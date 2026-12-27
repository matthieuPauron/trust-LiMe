#!/usr/bin/env bash
# doctor: cheap pre-flight for trust-LiMe agent work. Read-only; prints one
# line per check, [ok]/[!!]. Exit 1 if anything failed.
set -u
cd "$(dirname "${BASH_SOURCE[0]}")/../.." || exit 1
REPO=$PWD
fail=0
say() { printf '%-28s %s\n' "$1" "$2"; case "$2" in *"!!"*) fail=1;; esac; }
probe() { curl -s -m 2 -o /dev/null "$2" && say "$1" "[ok]" || say "$1" "[!! down]"; }

probe "headroom proxy"    "http://127.0.0.1:${HEADROOM_PORT:-8787}/readyz"
probe "ollama"            "http://127.0.0.1:11434/api/tags"

if [ -f "$REPO/.index/trust.tags" ]; then
    out=$(.opencode/scripts/index-codebases.sh both --check 2>&1)
    if grep -qiE 'STALE|NO INDEX' <<<"$out"; then
        say "code indexes" "[!! stale] run .opencode/scripts/index-codebases.sh"
    else
        say "code indexes" "[ok]"
    fi
else
    say "code indexes" "[!! missing] run .opencode/scripts/index-codebases.sh"
fi

mh=$(python3 "$REPO/.opencode/scripts/model-health.py" "$REPO" 2>&1)
if grep -q '^STALE' <<<"$mh"; then
    say "model pins" "[!! stale]"
    grep -A1 '^STALE' <<<"$mh" | sed 's/^/    /'
else
    say "model pins" "[ok]"
fi

[ -f "$REPO/full_env_trust_LiMe.sh" ] && say "env scripts" "[ok]" || say "env scripts" "[!! full_env_trust_LiMe.sh missing]"

cxx=$(readlink -f /usr/bin/c++ 2>/dev/null || true)
gxx=$(readlink -f /usr/bin/g++ 2>/dev/null || true)
if [ -n "$cxx" ] && [ "$cxx" = "$gxx" ]; then
    say "compiler default" "[ok] c++ → $(basename "$cxx")"
else
    printf '%-28s %s\n' "compiler default" \
        "[warn] c++ → $(basename "${cxx:-?}") vs g++ → $(basename "${gxx:-?}"); with-trust-env pins GCC"
fi

# inventory churn: agents/commands/skills vs committed lock (catalogs churn!)
lock="$REPO/.opencode/inventory.lock"
inv() {
    { find "$REPO/.opencode/agents" "$REPO/.opencode/commands" -maxdepth 1 -name '*.md' 2>/dev/null
      find "$REPO/.opencode/skills" ~/.config/opencode/skills ~/.config/opencode/agents -maxdepth 1 -mindepth 1 2>/dev/null; } | sort
}
if [ -f "$lock" ]; then
    d=$(diff <(sort "$lock") <(inv))
    if [ -n "$d" ]; then
        say "inventory" "[!! churned vs lock]"
        sed 's/^/    /' <<<"$d"
    else
        say "inventory" "[ok]"
    fi
else
    inv > "$lock"; say "inventory" "[baseline lock created] (.opencode/inventory.lock — commit it)"
fi

exit $fail
