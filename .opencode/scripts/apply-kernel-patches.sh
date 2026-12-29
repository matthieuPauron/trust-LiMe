#!/usr/bin/env bash
#
# apply-kernel-patches.sh — manage the trust-LiMe kernel patch series
# (src/patch/*.patch) against a TRUST kernel checkout.
#
# Modes:
#   --status            Show target tree, base, and per-patch state.
#   --check             Dry-run: does the series apply to the target tree?
#                       (never modifies the target)
#   --check --each      Dry-run each patch independently against the target
#                       (ignores inter-patch dependencies; for upgrade triage).
#   --apply             git am the whole series onto the target tree.
#   --verify            Are the target tree's patched files byte-identical to
#                       the reference (modified) kernel branch tip?
#
# Options:
#   --kernel <dir>      Target kernel tree (default: <module>/../trust-code).
#   --patches <dir>     Patch directory (default: <module>/src/patch).
#   --ref <dir>         Reference kernel checkout for --verify (default: the
#                       auto-discovered kernel checkout, e.g. ../trust-code).
#   --ref-spec <rev>    Reference revision (default: trust-LiMe branch).
#   --force             --apply only: skip the "HEAD is at expected base"
#                       guard. A dirty tree is NEVER accepted, even with this.
#   -h, --help          This message.
#
# Safety contract:
#   * Read-only on anything that is not the target tree: git log/rev-parse/
#     status/archive only. No push, merge, rebase, branch or commit is ever
#     run against a tree this script does not own.
#   * Refuses to act on a dirty target (tracked modifications) or on a tree
#     whose HEAD is not the series base (unless --apply --force).
#   * --check/--status/--verify never modify the target tree.
#   * The only mode that changes files is --apply (git am).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MODULE_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

# Kernel checkout discovery: explicit env var, then the literal sibling of the
# module root, then the sibling of the MAIN checkout (this may be a worktree),
# same convention as syntax-check.sh ($TRUST_CODE / $TRUST_ROOT).
find_default_kernel() {
  local cand common
  for cand in "${TRUST_LIME_KERNEL:-}" "${TRUST_CODE:-}" "${TRUST_ROOT:-}" "$MODULE_ROOT/../trust-code"; do
    [[ -n "$cand" && -d "$cand" ]] && { realpath -m "$cand"; return; }
  done
  common="$(git -C "$MODULE_ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null || true)"
  if [[ -n "$common" ]]; then
    cand="$(dirname "$(dirname "$common")")/trust-code"
    [[ -d "$cand" ]] && { realpath -m "$cand"; return; }
  fi
  return 1
}

DEFAULT_KERNEL="$(find_default_kernel || true)"
[[ -n "$DEFAULT_KERNEL" ]] || { echo "ERROR: no kernel checkout found; use --kernel <dir> or set TRUST_LIME_KERNEL" >&2; exit 2; }
KERNEL="$DEFAULT_KERNEL"
PATCH_DIR="${TRUST_LIME_PATCH_DIR:-$MODULE_ROOT/src/patch}"
REF=""
REF_SPEC="${TRUST_LIME_REF_SPEC:-trust-LiMe}"
# Commit the series is based against (tag v1.9.9 in upstream trust-code; the
# v1.9.8 base dfa324c9e2... is recoverable from git history at d2db0a5).
EXPECTED_BASE="${TRUST_LIME_KERNEL_BASE:-5bd3665e2b7ae496f8198b63707f152be5e27814}"

MODE=""
EACH=0
FORCE=0

usage() { sed -n '2,36p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

while [[ $# -gt 0 ]]; do
  case "$1" in
    --status)  MODE=status ;;
    --check)   MODE=check ;;
    --apply)   MODE=apply ;;
    --verify)  MODE=verify ;;
    --each)    EACH=1 ;;
    --kernel)  KERNEL="$2"; shift ;;
    --patches) PATCH_DIR="$2"; shift ;;
    --ref)     REF="$2"; shift ;;
    --ref-spec) REF_SPEC="$2"; shift ;;
    --force)   FORCE=1 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "ERROR: unknown argument: $1" >&2; usage; exit 2 ;;
  esac
  shift
done

[[ -n "$MODE" ]] || { echo "ERROR: choose a mode (--status|--check|--apply|--verify)" >&2; exit 2; }

KERNEL="$(realpath -m "$KERNEL")"
PATCH_DIR="$(realpath -m "$PATCH_DIR")"
REF="${REF:+$(realpath -m "$REF")}"

mapfile -t PATCHES < <(find "$PATCH_DIR" -maxdepth 1 -name '[0-9]*.patch' | sort)
[[ ${#PATCHES[@]} -gt 0 ]] || { echo "ERROR: no numbered patches in $PATCH_DIR" >&2; exit 1; }

# Files touched by the series, parsed from the patches themselves so the
# script cannot drift out of sync with the series.
mapfile -t FILES < <(grep -h '^diff --git a/' "${PATCHES[@]}" \
  | sed 's|^diff --git a/[^ ]* b/||' | awk '!seen[$0]++')
[[ ${#FILES[@]} -gt 0 ]] || { echo "ERROR: could not parse file list from patches" >&2; exit 1; }

say()  { printf '%s\n' "$*"; }
fail() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
CLEANUPS=()
trap '[[ ${#CLEANUPS[@]} -gt 0 ]] && rm -rf "${CLEANUPS[@]}" || true' EXIT

need_git_tree() {
  local dir="$1" what="$2" top
  [[ -d "$dir" ]] || fail "$what not found: $dir"
  top="$(git -C "$dir" rev-parse --show-toplevel 2>/dev/null)" \
    || fail "$what is not a git repository: $dir"
  [[ "$top" == "$dir" ]] || fail "$what must be the repository root (got $dir, root is $top)"
}

need_clean_tree() {
  local dir="$1"
  local dirty
  dirty="$(git -C "$dir" status --porcelain --untracked-files=no)"
  [[ -z "$dirty" ]] || { say "Target tree has uncommitted tracked changes:"; printf '  %s\n' "$dirty"; fail "refusing to run on a dirty kernel tree: $dir"; }
}

need_base() {
  local head ref
  head="$(git -C "$KERNEL" rev-parse HEAD)"
  if [[ "$head" == "$EXPECTED_BASE" ]]; then
    return
  fi
  # An exported snapshot (git archive of the base tag) has the right CONTENT but a
  # different commit id, and export-ignore files make full-tree hashes differ.
  # So compare the blobs of the files this series touches against the base.
  ref=""
  if git -C "$KERNEL" cat-file -e "$EXPECTED_BASE^{commit}" 2>/dev/null; then
    ref="$KERNEL"
  elif [[ -d "$DEFAULT_KERNEL" ]] &&
       git -C "$DEFAULT_KERNEL" cat-file -e "$EXPECTED_BASE^{commit}" 2>/dev/null; then
    ref="$DEFAULT_KERNEL"
  fi
  if [[ -n "$ref" ]]; then
    local f ok=1 a b
    for f in "${FILES[@]}"; do
      a="$(git -C "$KERNEL" rev-parse "HEAD:$f" 2>/dev/null || true)"
      b="$(git -C "$ref" rev-parse "$EXPECTED_BASE:$f" 2>/dev/null || true)"
      [[ -n "$a" && "$a" == "$b" ]] || { ok=0; break; }
    done
    if [[ $ok -eq 1 ]]; then
      say "Base check: all ${#FILES[@]} series files match the v1.9.9 base blobs (exported snapshot, commit id differs)."
      return
    fi
  fi
  say "Target HEAD   : $head"
  say "Series base   : $EXPECTED_BASE (v1.9.9)"
  if [[ "$MODE" != apply ]]; then
    say "WARNING: target is not at the series base — proceeding because '$MODE' is read-only (expected for upgrade dry-runs)."
    return
  fi
  [[ $FORCE -eq 1 ]] && { say "WARNING: --force given, continuing on unexpected base"; return; }
  fail "target tree is not at the patch series base (refusing to apply; use the right checkout, or --force if you know what you are doing)"
}

need_files_present() {
  local f missing=0
  for f in "${FILES[@]}"; do
    [[ -f "$KERNEL/$f" ]] || { say "  missing: $f"; missing=1; }
  done
  [[ $missing -eq 0 ]] || fail "target tree does not contain all files of the series"
}

# Scratch copy of just the touched files, so a dry-run of the full series is
# real (context + inter-patch dependencies) without touching the target.
make_scratch() {
  SCRATCH="$(mktemp -d "${TMPDIR:-/tmp}/kernel-patch-check.XXXXXX")"
  CLEANUPS+=("$SCRATCH")
  git -C "$SCRATCH" init -q . 2>/dev/null
  local f
  for f in "${FILES[@]}"; do
    mkdir -p "$SCRATCH/$(dirname "$f")"
    cp "$KERNEL/$f" "$SCRATCH/$f"
  done
}

# check_patch <patch> <tree> ; echo status word
check_patch() {
  local p="$1" t="$2"
  if git -C "$t" apply --reverse --check "$p" >/dev/null 2>&1; then
    echo "already-applied"
  elif git -C "$t" apply --check "$p" >/dev/null 2>&1; then
    echo "applies-cleanly"
  else
    echo "CONFLICT"
  fi
}

report_conflict() {
  # Which files/hunks fail, for triage.
  git -C "$1" apply --check "$2" 2>&1 | sed 's/^/    /' || true
}

run_check() {
  need_git_tree "$KERNEL" "target kernel tree"
  need_clean_tree "$KERNEL"
  need_base
  need_files_present
  make_scratch
  local p name state rc=0
  say "Dry-run of ${#PATCHES[@]} patches against $KERNEL ($(git -C "$KERNEL" rev-parse --short HEAD))"
  say "  touched files: ${#FILES[@]}"
  if [[ $EACH -eq 1 ]]; then
    say "  mode: each patch independently against the target tree"
    for p in "${PATCHES[@]}"; do
      name="$(basename "$p")"
      state="$(check_patch "$p" "$SCRATCH")"
      say "  [$state] $name"
      [[ "$state" == CONFLICT ]] && { report_conflict "$SCRATCH" "$p"; rc=1; }
    done
  else
    say "  mode: sequential (true series behaviour, later patches see earlier ones)"
    for p in "${PATCHES[@]}"; do
      name="$(basename "$p")"
      state="$(check_patch "$p" "$SCRATCH")"
      say "  [$state] $name"
      if [[ "$state" == CONFLICT ]]; then
        report_conflict "$SCRATCH" "$p"
        say "    (stopping: subsequent patches would cascade from this conflict)"
        return 1
      fi
      [[ "$state" == already-applied ]] && continue
      git -C "$SCRATCH" apply "$p" || fail "internal: git apply failed in scratch tree"
    done
  fi
  return $rc
}

run_status() {
  need_git_tree "$KERNEL" "target kernel tree"
  say "Target kernel : $KERNEL"
  say "  HEAD        : $(git -C "$KERNEL" rev-parse --short HEAD) ($(git -C "$KERNEL" log -1 --format='%s'))"
  local br; br="$(git -C "$KERNEL" branch --show-current || true)"
  say "  branch      : ${br:-<detached>}"
  if [[ -n "$(git -C "$KERNEL" status --porcelain --untracked-files=no)" ]]; then
    say "  worktree    : DIRTY (tracked modifications present)"
  else
    say "  worktree    : clean"
  fi
  say "Series base   : $EXPECTED_BASE (v1.9.9)"
  say "Patch dir     : $PATCH_DIR (${#PATCHES[@]} patches, ${#FILES[@]} files)"
  local p state
  make_scratch
  for p in "${PATCHES[@]}"; do
    state="$(check_patch "$p" "$SCRATCH" 2>/dev/null || echo "cannot-check")"
    say "  $(printf '[%-15s]' "$state") $(basename "$p")"
  done
  say "Hint: --check for a strict dry-run, --verify for byte comparison vs the reference branch."
}

run_verify() {
  need_git_tree "$KERNEL" "target kernel tree"
  local ref="${REF:-$DEFAULT_KERNEL}"
  need_git_tree "$ref" "reference kernel checkout"
  local refsha
  refsha="$(git -C "$ref" rev-parse --verify "$REF_SPEC" 2>/dev/null)" \
    || fail "reference spec '$REF_SPEC' not found in $ref (use --ref-spec <rev>)"
  say "Verifying ${#FILES[@]} series files in:"
  say "  target      : $KERNEL ($(git -C "$KERNEL" rev-parse --short HEAD))"
  say "  reference   : $ref @ $REF_SPEC ($(git -C "$ref" rev-parse --short "$refsha"))"
  local tmp; tmp="$(mktemp -d "${TMPDIR:-/tmp}/kernel-verify.XXXXXX")"
  CLEANUPS+=("$tmp")
  git -C "$ref" archive "$REF_SPEC" -- "${FILES[@]}" | tar -x -C "$tmp"
  local f nbad=0
  for f in "${FILES[@]}"; do
    if cmp -s "$KERNEL/$f" "$tmp/$f"; then
      say "  [same]     $f"
    else
      say "  [DIFFERS]  $f"
      nbad=$((nbad + 1))
    fi
  done
  if [[ $nbad -eq 0 ]]; then
    say "VERIFY OK: target tree reproduces the reference branch tip for all ${#FILES[@]} files."
  else
    fail "VERIFY FAILED: $nbad/${#FILES[@]} files differ from $REF_SPEC"
  fi
}

run_apply() {
  need_git_tree "$KERNEL" "target kernel tree"
  need_clean_tree "$KERNEL"
  need_base
  need_files_present
  say "Applying ${#PATCHES[@]} patches with git am to $KERNEL"
  local p
  for p in "${PATCHES[@]}"; do
    say "  am $(basename "$p")"
    if ! git -C "$KERNEL" am "$p"; then
      git -C "$KERNEL" am --abort 2>/dev/null || true
      fail "git am failed on $(basename "$p"); tree left at the last applied patch (am aborted for this patch). Run --check to see conflicts."
    fi
  done
  say "Applied. HEAD is now $(git -C "$KERNEL" rev-parse --short HEAD)"
  say "Next: run 'apply-kernel-patches.sh --verify' to confirm byte-identity with the reference branch."
}

case "$MODE" in
  check)  run_check ;;
  status) run_status ;;
  verify) run_verify ;;
  apply)  run_apply ;;
esac
