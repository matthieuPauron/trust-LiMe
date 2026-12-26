@page TrustLiMe_dc_agentteam Agent team and night shift

# Agent team and night shift contract

This page is the source of truth for **who is allowed to do what** in the
agentic workflow on trust-LiMe, and for the contract of the unattended night
shift. The Orca bots and automations are the runtime; their prompts stay short
wrappers that point here.

## Roles

| Role | Definition | Mode | Model | May | Must not |
|---|---|---|---|---|---|
| planner | `.opencode/agents/planner.md` | primary | `opencode-go/kimi-k3.2-flash` | edit docs/state; reconcile backlog; emit task cards | build, commit, implement |
| worker | `.opencode/agents/worker.md` | primary | `opencode-go/qwen3.8-flash` | edit/build/test/commit on its task branch | push, merge, rebase, edit `NEXT.md` |
| critic | `.opencode/agents/critic.md` | all | `opencode-go/deepseek-v4.1-flash-fast` | read diff, run read-only checks, triage | edit anything, commit, merge |
| surveyor | `.opencode/agents/surveyor.md` | subagent | see file | read-only code/symbol investigation | edit anything |

The same three-step loop applies manually and automatically:
**planner card → worker in its own worktree → critic verdict → owner merges.**

## Who owns what

- **LiMeBOT** (business side of trust-LiMe): the owner's conversation, the
  planner/worker/critic coordination, and the project automations. Allowed to
  work in `trust-LiMe` and in `trust-code` (kernel), on task branches.
- **AI factory** (factory infrastructure and continuous improvement):
  agent/skill definitions, model pins, `/doctor`, `/model-health`, `/audit`,
  the morning health report, and the weekly factory retro. Not the project
  backlog — do not dispatch project work.
- **Hermes cron** (scripted infrastructure only): validation report 01:00
  and docs coherence 02:30. The old agent-driven backlog job stays paused.

## Night shift (Orca automation, LiMeBOT, daily 21:00 Europe/Paris)

The automation `trust-LiMe evening plan shift` runs in LiMeBOT's chat:

1. **Plan** — start a worker following `.opencode/agents/planner.md`. Collect
   tonight's task cards. The planner does not implement anything.
2. **Auto-dispatch filter** — dispatch **at most one card per night**: the
   first card that matches *all* of:
   - `type` in `notebook`, `research`, `hygiene`;
   - `resources` in `no-build`, `ram-light`.

   Cards touching `src/` (`type: code`), `resources: ram-heavy`, or marked
   blocked / known-limitation wait for the owner's approval in chat. If no
   card qualifies, post the cards and stop.
3. **Work** — create a fresh worktree on a task branch and start a worker
   following `.opencode/agents/worker.md` with the card text. Wait for its
   report. Only one worker runs at a time.
4. **Review** — start a critic following `.opencode/agents/critic.md` on the
   worker report + branch. Collect the verdict card (`MERGE-OK`, `FIX-LIST`
   or `ESCALATE`).
5. **Record and report** — update the state file and post one terse digest.

### State file

`~/.orca/bots/limebot/memory/night-shift-state.json`

```json
{
  "date": "YYYY-MM-DD",
  "status": "planned|dispatching|working|reviewing|done|blocked|failed",
  "cards": ["<card titles emitted by the planner>"],
  "dispatched": [
    {
      "title": "<card title>",
      "worktree": "<path>",
      "branch": "<branch>",
      "worker_status": "done|blocked|deviated",
      "verdict": "MERGE-OK|FIX-LIST|ESCALATE|null"
    }
  ],
  "awaiting_owner": ["<one line per item the owner must decide>"],
  "last_run_summary": "<one line>"
}
```

### Stop rules and guards

- Planner fails twice → post once and stop.
- Worker blocked or fails twice → mark the card `blocked`; no retry in this
  level; report it.
- Critic `FIX-LIST` or `ESCALATE` → **no automatic retry** in L2; report the
  verdict to the owner.
- Never merge, push, rebase or rewrite shared branches — the owner merges.
- Heavy builds (sanitizers, `make module_custom`, full-kernel targets) only
  when `.opencode/scripts/check-heavy-build.sh` passes: never 08:00–20:00
  local, never below ~6 GB free RAM, never two at once.
- Never dispatch a task listed as blocked / known-limitation in
  `docs/content/NEXT.md` §3b.

### Build policy: two lanes, two objectives

The `trust-code` kernel is rebuilt **about once every six months** (at a new
release); the `trust-LiMe` **module** build is the daily loop. The two lanes
have opposite objectives — never apply one lane's habits to the other.

**Kernel lane — slow and safe is *correct*.** Optimize for peak RAM, not
wall-clock time. Run serial and de-prioritised: `nice -n 19 make -j1` with no
`-g` (as done for the v1.9.9 rebuild in `~/Development/trust-code-1.9.9`,
`make semi_optim`). GCC GC tuning (`--param ggc-min-expand=10 --param
ggc-min-heapsize=32768`) is allowed **only** where it does not change the
generated code, and never in the module lane. Do not parallelise a kernel
build to save time.

**Module lane — as fast as the machine safely allows.** Speed comes from
parallelism and caching only; the flags, the variant (`module_semi_optim`),
`-O3`, asserts and `-Werror` stay exactly as the repo defines them. For module
builds: never `-j1`, never `nice`, never ggc params, and never
`make -j$(nproc)`. Derive jobs from `MemAvailable` at roughly **2 GB per job**:
on the 12-core / 15.9 GB workstation (512 MB swap, ~116 MB free) start at
`-j6` and raise toward `-j12` while `MemAvailable` stays above ~3 GB; lower
the job count if it approaches ~2 GB or the swap starts thrashing.

**Abort thresholds (either lane).** Stop the build and report if
`MemAvailable` falls below 4 GB or free disk on `/` falls below 10 GB — the
root filesystem sits near 87% used, `trust-code` occupies ~60 GB (`lib`
31 GB) and a v1.9.9 build tree adds ~15–20 GB. `check-heavy-build.sh` blocks
outside 20:00–08:00 and below ~6 GB free RAM; **never set
`TRUST_ALLOW_HEAVY_BUILD=1` without the owner.**

### Known build-performance findings

- **ccache: why the module build got no benefit from it.** TRUST ships ccache
  4.8.2 with `g++`/`gcc` wrapper scripts under `$TRUST_ROOT/exec/ccache`, but
  that directory was never on `PATH` for the baltik build, so module compiles
  bypassed ccache entirely. Separately, the cache directory the environment
  used lived under `/tmp`, so its practical cost was **a cold cache after
  every reboot** (the idle default cache under `~/.cache` is what shows the
  all-zero stats). The fix — putting the wrapper dir on `PATH` and keeping the
  cache durable — lives in `.opencode/scripts/with-trust-env.sh`, which is
  **owned by AI Factory**; its internals are not a repo rule and are not
  documented here. No speedup figure is claimed: the measurement is what
  item 9 (Phase B) of @ref TrustLiMe_next "the backlog" is running. Agents
  must not add their own ccache steps to builds, scripts or `project.cfg` —
  caching is handled (or not) by that one script.

### Morning digest (posted in LiMeBOT chat before 07:00)

One message: planner card count, the dispatched card (title + type), worker
status, critic verdict, the evidence reported by the worker, and one line per
item awaiting the owner. If nothing was dispatched, say so and list the cards.

### Kill switch and changes

- **Stop**: disable the Orca automation; the state file shows where it
  stopped. A worker already running can be stopped from its Orca card.
- **Change the contract**: edit this page first; then adjust the automation
  prompt only if the wrapper needs new instructions. Move one knob at a time
  (cards per night, allowed classes, retries), never several at once.
