---
name: trust-LiMe git workflow
description: >
  Git hygiene for trust-LiMe: grouping changes into coherent commits, branch and
  worktree usage, reviewing diffs, and committing kernel (trust-code) vs module
  (trust-LiMe) changes separately. Use when staging, committing, creating
  branches/worktrees, or reconciling uncommitted work across the two repos.
---

# trust-LiMe git workflow

## Two repositories, two commits

`trust-LiMe` (this repo) and `trust-code` (sibling kernel checkout) are
separate git repos. Never mix their changes in one commit. Commit each repo
independently, kernel first when a module change depends on a kernel change.

## Coherent commits

Group by *intent*, not by file count. A good commit:
- touches one logical change (one feature, one fix, one refactor);
- builds and passes `syntax-check.sh` / `make module_semi_optim`;
- has a message stating the *why*, not the *what*.

Use `git status --short` + `git diff --stat` to survey, then stage with
`git add -p` (or pathspecs) to split hunks. Avoid `git add -A` when unrelated
changes are present.

## Worktrees

Use worktrees for parallel workstreams (one workstream per worktree, one commit
per session). When a task directly follows the previous one (continuation,
refinement, or sub-task), **reuse the same worktree** instead of creating a
new one: make the transition explicit, execute the second task there, and
require validation for each task before the worktree is cleared.
```bash
# via OpenCode (this tree's primary agent) — `opencode worktree create <name>`
# CLI, or the built-in worktree tools in-session (Orca-managed worktrees):
opencode worktree create <name>
opencode worktree list
opencode worktree remove <dir> [--force]
# Portable fallback (any agent, e.g. Hermes):
git worktree add ../trust-lime-<name> -b <name>
git worktree list
git worktree remove ../trust-lime-<name>
```

Move the session into the worktree with `opencode session move <dir>` when the
worktree becomes the primary working directory.

### Integrating worktree work into `main` (preferred)

Keep `main` linear and free of `nightly-YYYYMMDD-<slug>` merge commits: rebase
the worktree branch onto the current `main` tip, resolve conflicts, then
fast-forward `main` to the rebased tip:

```bash
cd <worktree>
git fetch origin main 2>/dev/null || true
git rebase main          # replay worktree commits on top of main
# resolve conflicts, git add ..., git rebase --continue
cd <main-repo>
git merge --ff-only <branch>   # fast-forward only; never create a merge commit
git worktree remove <worktree>
git branch -D <branch>
```

Never `git merge` (no-ff) worktree branches into `main`; if a fast-forward is
not possible, rebase again until it is.

- **Nightly branches are often far behind `main`** (created from an older base,
  carrying a single new file). Rebasing replays that one commit on top of `main`;
  conflicts appear only in files changed on both sides (skills, `NEXT.md`,
  `validation_status.json`). Resolve by keeping `main`'s version (`git checkout
  --ours`) for every conflicted file **except** the branch's new file (e.g.
  `.gitattributes`), which is added cleanly. Then `git add -A`, `git rebase
  --continue`, and fast-forward `main`. Run the unit suite before committing.

## Branches

- `main`/default branch holds the green baseline.
- Feature branches for multi-step work; merge only when the validation suite
  (or at least the affected forms) is green.
- Keep experimental forms (e.g. `MagneticTurbulence/`) on a branch until
  validated.

## Before committing

1. `git diff --check` (no whitespace errors).
2. `.opencode/scripts/syntax-check.sh` on touched C++ files.
3. `make module_semi_optim` if C++ changed.
4. `git diff` review for `-Wconversion` hazards and stray debug code.

## Commit hygiene (readability)

The git history must stay readable. Follow these rules for every commit:

1. **Squash status refreshes.** `validation: refresh status` commits are noise —
   they only rewrite `validation_status.json`. Never create a standalone refresh
   commit. Fold the status update into the commit that produced the validation
   result, or accumulate several and commit once per session with
   `git commit --amend` / interactive rebase. When cleaning history, mark the
   refresh commits as `fixup` (squash into predecessor, discard message).
2. **Conventional subjects.** Use `type(scope): summary` with a lowercase type:
   `feat`, `fix`, `docs`, `test`, `build`, `chore`, `refactor`, `merge`,
   `validation`. Prefer the repo's existing types (`validation:`, `skill:`,
   `backlog:`, `nightly backlog:`) over inventing new ones. Avoid capitalized
   subjects (`Add …`, `WIP: …`) and vague ones (`update`, `refresh`).
3. **One logical change per commit.** Do not mix code wiring + status refresh +
   `NEXT.md` reorder in one commit. Split: code commit, then docs/status commit.
   Never bundle unrelated hunks with `git add -A`.
4. **`validation_status.json` is not a routine commit.** It is versioned evidence:
   commit it alongside the real change that produced it — a validation run,
   `record-validation-status.py` (non-unit), or a form result — never as a standalone
   refresh commit. Hook-only rewrites of the `unit_tests` block or the `updated`
   timestamp are noise: revert with `git checkout -- .opencode/validation_status.json`.
   See "Validation status file" below; the two copies of this rule are now one.
5. **Clean up before pushing.** Run `git rebase -i` to squash consecutive
   `validation: refresh status` commits, drop empties, and reword vague subjects.
   Never rewrite history that has already been pushed/shared without confirmation.

## Validation status file

`.opencode/validation_status.json` is versioned evidence, not a throwaway artifact, and not a
routine commit either. Settle the two extremes into one rule (owner decision, item 32,
2026-12-27):

- Commit it **together with the change that produced it** — a validation run, a
  `record-validation-status.py` non-unit refresh, or a form result. It never travels alone.
- **Never create a standalone `validation: refresh status` commit.** If a milestone produced
  only a timestamp change, fold it into the owning commit or leave it out.
- **Revert hook-only noise**: if the pre-commit hook rewrote only the `unit_tests` block or the
  `updated` timestamp with no real run behind it, `git checkout -- .opencode/validation_status.json`.
- End a session clean: no half-updated status file left modified but unstaged, and no status
  change staged without the evidence that justifies it.


## Pre-commit hook

The repository's pre-commit hook runs the GoogleTest unit suite and may refresh
`.opencode/validation_status.json`; treat a failed hook as a real failure, not
a bypass. Re-run `git commit` after fixing.

Because the hook re-runs the tests and rewrites `validation_status.json`, a
commit that only updates that file will trip the hook and touch it again. Break
the loop by committing status-only changes with `git commit --no-verify`.

## In-repo skills (git tracking)

The skills tree is single-sourced: every skill lives under
`.opencode/skills/<name>/SKILL.md`, and the `.hermes/skills/<name>` entries are
relative symlinks (`../../.opencode/skills/<name>`) into it, so OpenCode and
Hermes read the same files (consolidated on the `skills-consolidate2` branch,
2026-12-27; supersedes the earlier two-copy layout). Edit the `.opencode`
copy — never duplicate content back into `.hermes`, and no porting step is
needed anymore.

Hermes does not discover project skills (symlinked or not, also under
`.agents/skills/`) until the repo is trusted:

```bash
hermes skills trust   # run once per clone/worktree
```

Because this repo's `.gitignore` ignores the `trust*` basename, the negations
`!.opencode/skills/trust*` / `!.hermes/skills/trust*` keep the skill
directories tracked, but they only match **direct children** of the skills
dirs: nested files whose basename starts with `trust` (e.g.
`.opencode/skills/trust-lime-coding/references/trust-project-access.md`) are
still swallowed by `.gitignore:44`. Proposed fix (owner, factory layer):
replace the two negations with `!.opencode/skills/**` and `!.hermes/skills/**`.
Until then such files need `git add -f`.

In-repo skills can be content-locked (`skill_usage.set_locked`; the exact UI
path is unconfirmed) to prevent autonomous writes; unlock before editing a
locked skill.

## Heavy files (Git LFS)

TRUST versions heavy validation meshes and binaries through **Git LFS**
(`trust-code/.gitattributes` tracks `*.med`, `*.msh`, `*.gz`, `*.geom`,
`*.cgns`, `*.sauv`, `*.tgz`, `*.zip`, `*.xyz`, images, …). trust-LiMe has no
LFS config yet. A committed `.med`/`.msh` without LFS bloats the repo and
history.

- **Preferred for validation cases:** generate the mesh with the SALOME script
  (e.g. `share/.../VKSLite/geometry/salome_vks_spherical_shell.py`) and commit
  only the script — reproducible, zero repo bloat. This is what most TRUST
  cases do.
- **If the binary mesh must be versioned:** add a `.gitattributes` mirroring
  TRUST's heavy-file patterns and run `git lfs track` + `git lfs install`
  before committing. Git LFS is installed (3.4.1). Do not commit a raw `.med`
  without LFS.
- Never mix a large binary into a normal commit; check `git diff --stat` for
  size before pushing.

## Reviewing

For a numerics-focused review of the current diff, use the `/review` command
(blocker / important / nit, with `file:line`). Without OpenCode commands (e.g.
Hermes), run `git diff` and review blockers / important / nits with `file:line`
(or load `requesting-code-review`).


## Hermes usage

In Hermes there are no OpenCode slash commands. Run the scripts above via the
`terminal` tool (paths are repo-relative), read/edit files with `read_file` /
`patch` / `write_file`, use `execute_code` for bulk checks, and `delegate_task`
for parallel analysis. Heavy builds must pass `.opencode/scripts/check-heavy-build.sh`
and follow the RAM guard in `AGENTS.md`.


**Exception:** if the only change is the `unit_tests` block or the `updated`
timestamp produced by the pre-commit hook (unit-test results), do **not**
commit it — revert with `git checkout -- .opencode/validation_status.json`
(or `git restore`). Those are hook noise, not a validation-state change worth
versioning. Only commit validation_status.json when a real validation run,
`record-validation-status.py` (non-unit), or a form result changed it.
