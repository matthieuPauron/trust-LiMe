@page TrustLiMe_dc_sanitizers ASan/UBSan run-book

**Status: ASan/UBSan coverage is NOT currently recorded.** One module-instrumented
pass was run on 2026-10-20/21 and its findings are documented (see
@ref TrustLiMe_dc_kernelreuse "kernel reuse notes" §18.2/§18.3), but no full-kernel
instrumented case run has ever been recorded, and `NEXT.md` items 3 and 6 keep
sanitizer coverage open. The blocker is RAM (15 GB with a 512 MB swap that is
normally saturated by other work), so builds of this kind are owner-run manually,
at night, never by Hermes. The one command that starts changing that (after the
guard below passes):

```bash
bash .opencode/scripts/check-heavy-build.sh && ./configure && make module_custom
```

## Evidence pass — what has actually been tried before

All of the following was found read-only in git history and on disk (2026-12-26):

- **A real sanitizer session ran 2026-10-20/22** (commit `3b4ccd7`, "sanitizer-pass
  findings"; kernel reuse notes §18.2/§18.3). It produced a module-instrumented
  ASan/UBSan binary plus gdb forensics and localized two kernel-side defects
  (see "Known already-localized issues" below). So "zero coverage ever" is wrong:
  one partial pass exists with recorded outcomes — but its coverage covers the
  **module objects only**, and the full-kernel pass that §18.2's open root cause
  needs was never run to completion as a case run.
- **Artifacts still on disk** (main kernel checkout `~/Development/trust-code`):
  | Artifact | Date on disk | Meaning |
  |---|---|---|
  | `env/Cmake.custom` | 2026-10-21 | the verified sanitizer build config (quoted below) |
  | `lib/TRUST_mpi_micro_kernel_custom.a`, `TRUST_mpi_numeric_kernel_custom.a`, `TRUST_mpi_standard_kernel_custom.a` | 2026-10-21 | instrumented kernel archives compiled |
  | `lib/TRUST_mpi_custom.a` (11.7 GB) | 2026-10-22 | merged instrumented kernel archive — full-kernel compile finished |
  | `lib/src/LIBKOKKOS/linux_custom`, `LIBMEDCOUPLING/linux_custom` | → symlink to `linux_opt` | third-party recipe step |
  | `MonoDir_mpi_custom/` | 2026-10-21 | full-kernel custom build tree |
  | module checkout `~/Development/trust-LiMe/trust-lime_custom` (5.7 GB) | 2026-10-21 07:30 | the module-only-instrumented binary of the October pass |
- **But**: the `trust-lime_custom` binary predates the merged custom kernel archive
  (07:30 on Oct 21 vs 07:33 on Oct 22), and no linked or run case under a
  kernel-instrumented binary is recorded anywhere. The kernel reuse notes'
  "Sanitizer status (open)" section (written 2026-10-24/25) even says the
  environment "is not configured in this checkout" — true of the then-active
  worktree, stale for `~/Development/trust-code`, where the pieces above survive.
  Treat that section as history, this page as the live run-book.
- **`unit-tests.sh` sanitizer flags were deliberately dropped on 2026-10-29**
  (commit `17bd35d`): the unit-test link step reuses the non-sanitizer `_opt` /
  `_semi_opt` kernel archives, so `-fsanitize=...` in the flags leaves unresolved
  `__asan__` / `__ubsan__` symbols at link. Do not try to get sanitizer coverage
  through `unit-tests.sh`; the sanitizer vehicle is the `_custom` binary on real
  `.data` cases.
- `project.cfg` in the repo root carries commented `cpp_flags`/`ld_flags` ASan
  lines and AGENTS.md repeats that hint — but the October session proved the
  `ld_flags` half of it does not work (baltik gotcha, Path B below).

## Guard conditions — as commands

Run these first, every time; they exist because unattended sanitizer builds have
crashed this box:

```bash
bash .opencode/scripts/check-heavy-build.sh   # exit 0 = allowed, 1 = blocked (reason on stderr)
free -h && swapon --show                      # the script checks MemAvailable >= MIN_FREE_GB (default 6)
df -h /home/matthieu                          # instrumented artifacts are huge: kernel _custom.a 11.7 GB, module binary 5.7 GB
ps -eo args | grep -E 'make -j|cc1plus|ld(.gold|.bfd)? ' | grep -v grep   # never a second heavy build at once
```

The policy encoded in the script: daytime (08:00–20:00 local) is blocked without
explicit user confirmation (`TRUST_ALLOW_HEAVY_BUILD=1`), free RAM must be at or
above ~6 GB, and on the laptop-class host heavy builds are refused outright. The
host reality measured 2026-12-26 while this page was written: 15 GB total, ~5.8 GB
available, 511 MiB swap essentially full, and a full TRUST v1.9.9 kernel rebuild
(`nice -n 19 make -j1` in `~/Development/trust-code-1.9.9`) competing for it.
A sanitizer **link** of a 5+ GB binary on top of that is how the machine dies;
wait for the rebuild to finish and for an idle, post-20:00 window.

## Toolchain trap — pin GCC before anything else

Since 2026-12-11 `/usr/bin/c++` resolves to **clang 18** while `gcc`/`g++` are
**GCC 13** (recorded in commit `e0a0d42`, branch `ai-factory/host-toolchain-guard`).
TRUST/baltik builds that default to `c++` then fail at link with `-lstdc++`, and a
silent GCC↔clang switch invalidates every ccache entry (the compiler content hash
changes). Until that branch is merged into the day-to-day checkout, pin manually:

```bash
export CC=/usr/bin/gcc CXX=/usr/bin/g++
```

Note `trust-lime_custom` already exists at the repo root of the main checkout —
from the October run. Rebuilding over it is fine, but do not let a configure run
pick clang and then "reuse" that tree with GCC (or vice versa): clean reconfigure
instead.

## Build recipe — Path A (verified 2026-10-20)

The October session established that the sanitizer flags belong in the kernel
checkout's `env/Cmake.custom`, per-mode CMake flag block (baltik's `custom` mode
reads `CMAKE_*_FLAGS_CUSTOM` from there). The file currently on disk, dated
2026-10-21:

```cmake
SET(CMAKE_CXX_FLAGS_CUSTOM " -mavx2 -gdwarf-4 -O1 -fPIC -std=c++20 -fno-common -Wno-error -fsanitize=address,undefined -fno-omit-frame-pointer " ...)
SET(CMAKE_C_FLAGS_CUSTOM   " -mavx2 -O1 -g -fPIC -fsanitize=address,undefined -fno-omit-frame-pointer -Wno-error " ...)
SET(CMAKE_EXE_LINKER_FLAGS_CUSTOM " -fsanitize=address,undefined -lgfortran -fuse-ld=gold -Wl,--no-keep-memory " ...)
```

(`-fuse-ld=gold -Wl,--no-keep-memory` is what makes the multi-GB link survive;
`-O1 -g -Wno-error` keeps `-Werror` from aborting on instrumented upstream code.
Optional: add `-fno-sanitize-recover=all` to make UBSan stop at first fault —
better forensics, harsher runs; leave it off for a first sweep that should see
everything.)

Steps, from the module repo root with the TRUST env sourced
(`bash .opencode/scripts/with-trust-env.sh ...` or sourcing the four env files,
see the `trust-lime-env` skill). **Pin the compiler explicitly** with
`CC=/usr/bin/gcc CXX=/usr/bin/g++`: the automatic pin lives on the unmerged
branch `ai-factory/host-toolchain-guard` (`e0a0d42`), so a checkout on `main`
still resolves `/usr/bin/c++` to clang 18 and dies linking `-lstdc++` — with
sanitizer flags involved, that failure arrives at link time on a multi-GB
archive and looks like a toolchain mystery rather than a compiler selection.

1. Confirm `Cmake.custom` exists at `$TRUST_ROOT/env/Cmake.custom` (it does in
   `~/Development/trust-code`; recreate from the block above elsewhere). It must
   target the kernel checkout this module actually builds against.
2. Third-party libraries have no `_custom` builds: ensure
   `linux_custom -> linux_opt` symlinks exist in the PETSc / Kokkos / MEDCoupling
   install dirs (Kokkos and MEDCoupling are already done; PETSc only if this
   configuration uses it).
3. **Module-only pass** (what October ran; minutes): point
   `lib/TRUST_mpi_custom.a` at the *non-instrumented* archive
   (`ln -sf TRUST_mpi_opt.a TRUST_mpi_custom.a`, same for the `_gfort`/micro
   variants) so only module objects are instrumented. Caveat 1: the *real*
   instrumented `TRUST_mpi_custom.a` currently sits there instead (finished
   2026-10-22) — if it is not replaced, `module_custom` links against instrumented
   kernel code and becomes effectively the full-kernel pass (good coverage, but
   that archive predates later kernel edits — including the §18.2 denormal guard —
   so rebuild it with `make custom` in the kernel checkout if you need
   current-kernel coverage; that is the hours-scale variant). Caveat 2: whatever
   you symlink, restore the real files afterwards, or the next normal build links
   the wrong archives.
4. `./configure && make module_custom` — binary lands as `trust-lime_custom`
   (5.7 GB last time).
5. **Revert afterwards (mandatory)**: restore any archives you symlinked, and
   `git checkout -- project.cfg` if you touched it. AGENTS.md and the project.cfg
   comment both say this; a dirty `project.cfg` silently poisons every later
   normal build.

## Build recipe — Path B (the project.cfg hint, half-true)

`project.cfg` ships with:

```ini
#cpp_flags : -fsanitize=address,undefined -fno-omit-frame-pointer -O1 -g -Wno-error
#ld_flags  : -fsanitize=address,undefined
```

@warning Do not simply uncomment the `ld_flags` line. Baltik parses every
`ld_flags` token through a `find_library(<token> ...)` grammar, and the `=` in
`-fsanitize=address,undefined` breaks the generated CMake variable name (October
finding, kernel reuse notes §18.2 recipe). `cpp_flags` compiles the instrumentation
in, but the link flags must come from `CMAKE_EXE_LINKER_FLAGS_CUSTOM` anyway —
which is Path A. Keep `project.cfg` clean and use Path A.

## Running cases and what to look for

```bash
ASAN_OPTIONS=handle_sigfpe=2:detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 \
  ./trust-lime_custom <case> execOption=<n> > asan_<case>.log 2>&1
```

- `handle_sigfpe=2` makes ASan print a symbolized stack for kernel FPEs even in
  partially instrumented builds — that is how §18.2's crash site was localized.
- `detect_leaks=0`: TRUST's exit path is not leak-clean by design; LeakSanitizer
  output is noise here (and §18.3's error-exit segfault lives in that path).
- Keep every log (`asan_<case>.log`): first report wins; later duplicates stack up.

Start small — short cases, not the full ladder. A sensible one-sitting set
(form names as they exist in `share/Validation/Rapports_automatiques/` today):
one `MagneticStandalone/GaussLaw` 2D case plus its sequential 3D case (the
NEXT §3.3 follow-up target: the divergence-projection assembly), one small
`MagneticCoupled` case (e.g. `ForceLorentzBalance` or `Coupled_Feedback`, for the
Lorentz coupling both directions), one `Misc/ErrorInputs` case (re-tests §18.3),
and the parallel fine-scale 3D dataset of `Misc/Postraitement` (re-tests the
§18.2 layout crash against the current kernel).

What a first pass is expected to surface, module-specific:

- **Divergence-correction projection assembly** (`Correction_Divergence_kernel.h`,
  opt-in `correction_divergence { }` in
  `Convection_Diffusion_Magnetic_field`): matrix/vector assembly over
  cell/face indices — watch heap-buffer-overflow on element/face index loops and
  the distributed (`4c065ff` fix) rank-local offsets.
- **Lorentz-force coupling paths** (`force_lorentz Face_PolyMAC_CDO`, one-way and
  two-way `vitesse_hydraulique` coupling, Picard iteration): cross-object reads
  between hydraulics and magnetic equation objects.
- **`Convection_Diffusion_Magnetic_field`** itself — the largest class (60 KB of
  source), boundary assembly, and the magnetic k-ε source terms
  (`Convection_Diffusion_K_Magnetic`, `Convection_Diffusion_Epsilon_Magnetic`,
  `Modele_turbulence_magnetique`).
- **VEF variants** (`Champ_Fonc_Somme_VEF`, `Champ_Fonc_Eta_Turbulent_VEF`) and
  the post-treatment fields (`Champ_Fonc_MHD`, gradient/`gradient_b_elements`
  paths audited during §18.2).
- **Any `operator new` / array-index complaint in kernel-facing loops** —
  `nu_`, `porosite`, `volumes_entrelaces`, joint-face data reads. The known open
  bug is exactly of this family (below).

Known already-localized issues (October pass — do not "rediscover" them, verify
they are still the same):

- §18.2: FPE in kernel `Op_Diff_PolyMAC_MPFA_Elem::calculer_dt_stab()` from a
  denormal `flux(n)`; guarded 2026-10-22, **root-cause uninitialized read in the
  kernel parallel init path still unpinned** — this is what a full-kernel pass is
  for.
- §18.3: coupled malformed-input datasets print their diagnostic then SIGSEGV
  (`rc=139`) inside the kernel's `Process::exit` — pure-kernel defect, upstream
  report material regardless of ASan.

How to read a TRUST/baltik ASan stack well enough to file a useful bug:

- baltik compiles everything (module + kernel .cpp) through one CMake tree into
  `MonoDir_*`; stack frames print the *original* source path under
  `src/Kernel/...` (kernel) or the module `src/...` (LiMe). The frame you care
  about is the first `src/Kernel` one for kernel bugs, first module `src/` for
  ours.
- `addr2line -f -C -i -e <binary> <hex addr>` recovers inlined chains when the
  printed frame is a helper.
- TRUST crashes are layout-sensitive (§18.2): record the exact **case name,
  directory and path string**, not just the data bytes — a rename can flip the
  crash off, and gdb with default ASLR may hide it (confirmed heisenbug).
  `set disable-randomization off` in gdb reproduces.
- A useful report contains: binary mode (`module-instrumented` vs full-kernel),
  `Cmake.custom` flags used, full first ASan/UBSan block, the `*.data`, exact
  `execOption`, host, and "reproduces N/N / layout-dependent" evidence.

## Where a result gets recorded

So coverage stops being a rumour, when a run finally happens:

1. **Machine-readable status**: `.opencode/validation_status.json`, written by
   `.opencode/scripts/record-validation-status.py --kind unit|validation
   --status ... --note "ASan pass <date> ..."` (nightly dashboard generator
   picks it up). There is no sanitizer key yet — add the pass to the `--note`
   text and update this page's status line.
2. **Narrative state**: the "Sanitizer status" section of
   `docs/content/dev_corner/kernel_reuse.md` (append dated findings, §18-style),
   and the resolved/unresolved list under "Archive: AGENTS.md status history"
   only if it changes what forms do.
3. **LiMeBOT nightly memory**: `~/.orca/bots/limebot/memory/night-shift-state.json`
   + `journal/` are how the nightly bot tracks state; a manual owner run's outcome
   should be mirrored there (or in the journal) so the night shift stops assuming
   "unreachable" after the date passes.
4. **Planner surface**: `docs/content/NEXT.md` items 3 and 6 are the owner's/planner's
   to close — an agent reports the outcome, it does not edit `NEXT.md`.
5. Validation-form level regressions go through
   `share/Validation/Rapports_automatiques/` as usual (the sanitizer binary only
   changes *how* the case is executed, not the baselines — expect the same
   numbers, plus ASan noise in the tails).

## Time budget (for scheduling the one sitting)

With the October kernel custom archives still on disk, the cheap path — symlink to
the non-instrumented archives (module-only pass) — is `./configure` (~1 min) +
module compile (minutes) + one multi-GB instrumented **link** (tens of minutes,
the RAM peak) + 4–6 short case runs (~5–20 min each): **about 1.5–3 h wall,
attended only at start and on first-report review, comfortably one night after
the v1.9.9 rebuild finishes.** The full-kernel variant adds the instrumented
kernel rebuild (`make custom`, hours — the October artifacts suggest a day+ of
wall time for a cold pass) and is a separate window. Disk: ~36 GB free tonight;
the instrumented artifacts want 15+ GB, so check `df` before a cold full-kernel
pass.
