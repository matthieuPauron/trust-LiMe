# Kernel patch series — `src/patch/`

Patch files that carry every trust-LiMe modification of the TRUST kernel, so
the kernel checkout can stay pristine on an official release tag. Apply with
`.opencode/scripts/apply-kernel-patches.sh` (see `--help`) or manually:

```bash
git -C <kernel> checkout v1.9.9
git -C <kernel> am /path/to/trust-LiMe/src/patch/*.patch
```

## Base

| Item | Value |
|---|---|
| Kernel series base tag | `v1.9.9` |
| Base commit | `5bd3665e2b7ae496f8198b63707f152be5e27814` |
| Upstream remote | `git@gitlab.com:cea-trust-platform/trust/trust-code.git` |
| Extracted from | branch `trust-LiMe` of `~/Development/trust-code` (original tip `55f3d2b1c3`), rebased onto `v1.9.9` 2026-12-26 |
| Raw upstream commit ids | kept per patch below as "Original upstream commit"; `From <sha>` headers in the patch files carry the rebased v1.9.9 commit ids |
| Previous base | `v1.9.8` (`dfa324c9e2`) — the whole v1.9.8-targeted series is recoverable from git history (commit `d2db0a5`) |

Series total: 4 commits, 11 files, +108/−20 (the v1.9.8 series was
+109/−20; one 0001 copyright-year hunk became a no-op on v1.9.9).

## Patches

Applied strictly in numeric order; patches 2 and 3 both touch
`Op_Diff_PolyMAC_MPFA_base.cpp` and 3 builds on 2.

### 0001-feat-add-skip_passe_update-and-skip_cond_lim-flags-f.patch

- **Rebased commit (patch `From`):** `6350cb243f636052f73785503e9c3d1393d0f6f0`
- **Original upstream commit:** `4b9258490a34846d6c6055d192440adb1eb2a3b8`
- **Type:** feature (additive; both flags default to `false`, upstream
  behaviour unchanged for every other kernel user).
- **Files:** `src/Kernel/Framework/Schema_Temps_base.h`,
  `src/Kernel/Schemas_Temps/Schema_Euler_Implicite.cpp`,
  `src/Kernel/Framework/Champ_front_base.cpp`,
  `src/Kernel/Framework/Champ_front_var_instationnaire.cpp`,
  `src/Kernel/Champs/Champ_front_txyz.cpp`
- **What:** adds `skip_passe_update_` / `skip_cond_lim_` to
  `Schema_Temps_base` (honoured by `Schema_Euler_Implicite`) and makes the
  `Champ_front` time-wheel operations (`avancer`, `mettre_a_jour`,
  `calculer_derivee_en_temps`) idempotent / no-ops when a requested time is
  not available.
- **Module dependency:** `MHD_Coupling::couplage_fort` Picard iteration
  (`src/MHD_Coupling.cpp` calls `set_skip_passe_update(true)` /
  `set_skip_cond_lim(true)`), used by `Pb_MHD` one-/two-way Lorentz coupling.
- **If it no longer applies:** `couplage_fort` sweeps would overwrite `passe`
  and re-impose BCs each iteration — the coupled time derivative becomes wrong
  and `Champ_front` time lookups can abort. Do not ship without it.
- **v1.9.9 port notes:** three hunks conflicted, all cosmetic — upstream
  translated French comments to English (`Schema_Euler_Implicite.cpp`,
  `Champ_front_var_instationnaire.cpp`) and respaced (`Champ_front_txyz.cpp`).
  Resolution kept upstream's English comments/spacing and re-injected the
  guards unchanged. The `Copyright 2025→2026` hunk of `Champ_front_txyz.cpp`
  became a no-op (already 2026 in v1.9.9) and dropped out of the re-export;
  the `Schema_Temps_base.h`, `Champ_front_base.cpp` hunks applied as-is.

### 0002-Fix-scalar-diffusivity-for-vector-fields.patch

- **Rebased commit (patch `From`):** `d8ff6e1802f3fc8ce9d6dba7f981786b76ae6021`
- **Original upstream commit:** `d6731ea27053690400843a93a4bacffd8dd2fdff`
- **Type:** bug fix (latent upstream out-of-bounds read; harmless for scalar
  problems, fatal for multi-component unknowns with scalar diffusivity).
- **Files:** `src/PolyMAC_family/Operateurs/Op_Diff_Dift/Op_Diff_Dift_base/Op_Diff_PolyMAC_MPFA_base.cpp`,
  `src/PolyMAC_family/Operateurs/Op_Diff_Dift/Op_Diff_PolyMAC_MPFA_Elem.cpp`,
  `src/VEF/Operateurs/Op_Diff_Dift/Op_Diff_VEF_Face.cpp`
- **What:** when the diffusivity has one component but the unknown has N > 1,
  index the source field at component 0 instead of `n` (which read past the
  row: silent overflow with `NDEBUG`, `TRUSTTab` assert in `semi_optim`);
  plus denormal/zero guards in `calculer_dt_stab` (tiny `volumes_entrelaces`
  on parallel joint faces, `1/flux` overflow).
- **Module dependency:** the magnetic induction equation — vector B with a
  scalar magnetic diffusivity — on PolyMAC_P0 and VEF
  (`Convection_Diffusion_Magnetic_field`, all `MagneticStandalone` and
  Hartmann/Shercliff validation forms).
- **If it no longer applies:** assertion failures (semi_optim/debug) or
  silent memory corruption / garbage `dt_stab` when solving B with a scalar
  diffusivity. Hard blocker for the magnetic equation.
- **v1.9.9 port notes (hand-port, not mechanical):** v1.9.9 rewrote both
  patched PolyMAC functions and did **not** fix the underlying bug — the
  guards were re-derived against the new bodies:
  - `update_nu()`: v1.9.9 added a leading multi-scale branch
    (`multi && N_nu == N*N && N_nu_src == N*N`) and moved loop counters to
    inline `int e/n/d/db` declarations. The scalar-diffusivity fallback
    (`nu_src_scalaire` flag + `nu_src_scalaire ? 0 : n` indexing) was
    re-injected into the three original branches (easy / diagonal / complet)
    only. The new multi-scale branch is deliberately left untouched: it is
    selected only when `N_nu_src == N*N`, so it never runs with a one-component
    source against an `n > 0` index.
  - `calculer_dt_stab()` (`Op_Diff_PolyMAC_MPFA_Elem.cpp`): v1.9.9 introduced
    the `mix` flag and folded the accumulation into a `for (m = mix ? 0 : n;
    m < (mix ? N : n + 1); m++)` loop calling
    `nu_dot(..., mix ? m : -1) / vf(f)`, with the dt expression
    `(mix ? 1. : lambda/diffu)`. The `vf(f) > 1e-30` guard was moved to wrap
    the whole `m` loop (it protects the `/ vf(f)` inside `coeff`; for
    `mix == false` the loop degenerates to exactly the v1.9.8 patched line),
    the `flux(n)` truthiness test became `std::fabs(flux(n)) > 1e-30`, the
    `pe/ve > 1e-30` gate is kept, and the component-index fallbacks
    `(nl > 1) ? n : 0` / `(nd > 1) ? n : 0` were re-inserted in the non-mix
    side of the ternary only (multi-scale mode never reads `lambda`/`diffu`
    there, so `nl`/`nd` are moot when `mix` is true).
  - `Op_Diff_VEF_Face.cpp`: applied by 3-way merge (upstream only respaced /
    translated comments); all three `nu(elem, (nu.dimension(1) == 1) ? 0 : nc)`
    sites verified present.
  - Guard rationale comments were reworded in English to match upstream's
    translated files; semantics unchanged from the v1.9.8 series.

### 0003-fix-invalidate-nu_-cache-when-diffusivity-becomes-non-uniform.patch

- **Rebased commit (patch `From`):** `f51d3212590d0815d9cff4e3581b3d40d845fc7e`
- **Original upstream commit:** `382448ab02c5a577839c1f741bab6d9038b26141`
- **Type:** bug fix.
- **Files:** `src/PolyMAC_family/Operateurs/Op_Diff_Dift/Op_Diff_Dift_base/Op_Diff_PolyMAC_MPFA_base.cpp`
- **What:** `mettre_a_jour` must invalidate the cached `nu_` when the
  diffusivity becomes non-uniform at runtime even if `nu_constant_` was set at
  discretisation time (when it was still the uniform molecular value).
  Depends on patch 0002 (same file, same function context).
- **Module dependency:** time-varying / spatially varying magnetic
  diffusivity rebuilt in `completer()` — `Champ_Fonc_Somme` and the turbulent
  magnetic diffusivity paths (`Modele_turbulence_magnetique`,
  `Convection_Diffusion_K_Magnetic` / `Epsilon_Magnetic`).
- **If it no longer applies:** the operator keeps solving with a stale
  constant-`nu_` cache — turbulent/non-uniform diffusivity is silently
  ignored (wrong physics, no crash).
- **v1.9.9 port notes:** applied cleanly, no changes (the `mettre_a_jour()`
  context is unchanged upstream).

### 0004-Support-paroi_conductrice_magnetique-CL-in-PolyMAC-f.patch

- **Rebased commit (patch `From`):** `83e5b2abb1a2231550ddebda408158bf858d0c63`
- **Original upstream commit:** `55f3d2b1c3190574b8c17c9aae134f052a717a87`
- **Type:** feature (new CL code recognised by face operators; other CLs
  unaffected).
- **Files:** `src/Kernel/Champs_dis/Champ_Inc_P0_base.cpp`,
  `src/Kernel/Framework/Champ_Face_base.cpp`,
  `src/PolyMAC_family/Geometrie/Domaine_Cl_PolyMAC_family.cpp`
- **What:** maps the module's `paroi_conductrice_magnetique` condition limit
  onto the kernel face-operator code tables (homogeneous Dirichlet for
  tangential components, normal component untouched) in `init_fcl` and
  `imposer_cond_lim`.
- **Module dependency:** `src/Paroi_conductrice_magnetique.{h,cpp}` —
  perfectly conducting wall BC for B (Hartmann / Shercliff-type forms with
  conducting walls).
- **If it no longer applies:** kernel exits with “CL non codee rencontree!”
  at `init_fcl` as soon as a `.data` file uses
  `paroi_conductrice_magnetique` on a PolyMAC/VEF face field. The module
  class itself still exists; only that BC becomes unusable.
- **v1.9.9 port notes:** 3-way application was conflict-free, but the
  kernel **compile** caught a semantic conflict: v1.9.9 refactored
  `imposer_cond_lim()` so each CL branch declares its own `ndeb`, `nfin`,
  `num_face` and `n` locally, where v1.9.8 relied on function-scope
  declarations. The added `paroi_conductrice_magnetique` block therefore now
  declares its own locals (`const int ndeb/nfin`, `for (int num_face …)`,
  `for (int n …)`), matching the adjacent upstream blocks. First 1.9.9 build
  attempt failed with “'ndeb' was not declared in this scope” ×4 in
  `Domaine_Cl_PolyMAC_family.cpp`; fixed, amended into the kernel commit,
  and re-exported (this patch file). Context also changed (upstream
  translated comments / bumped copyright years in the two `init_fcl` files).

## v1.9.9 rebase record (2026-12-26)

The series was rebased from `v1.9.8` onto `v1.9.9` (`5bd3665e2b`) in an
isolated worktree (`~/Development/trust-code-1.9.9`, detached) with
`git am -3`: patch 0001 conflicts resolved (cosmetic, see its port notes),
patch 0002 hand-ported (see its port notes), 0003/0004 merged automatically.
The rebased commits were re-exported with `git format-patch v1.9.9..HEAD`
into `src/patch/` (this is now the v1.9.9 series; the v1.9.8 one lives in
history at `d2db0a5`).

Verification after re-export: each of the four patches applies **plainly**
(no `-3`, sequential, dependencies included) to a pristine v1.9.9 export of
the 11 touched files, and the result is byte-identical to the patched
worktree files. **Lesson from the first compile (22:5x–23:1x):** clean
3-way application did not imply compilability — patch 0004 needed a
variable-scope fix caught by the kernel build (see its port notes); after
the amend, the series was re-exported and remains the verified v1.9.9
series. Re-check anytime with:
`TRUST_LIME_KERNEL_BASE=5bd3665e2b apply-kernel-patches.sh --check --kernel <v1.9.9 tree>`
(once the committed base below is updated, the env override is unnecessary).

Upgrade procedure: `git rebase --onto <new-tag> <old-base> trust-LiMe`, then
re-export with `git format-patch` and update this manifest — see
`docs/content/dev_corner/kernel_patches.md`.

## Degradation policy

If a patch cannot be rebased onto a newer kernel, the module must **not**
fail silently: the affected feature degrades as described per patch above,
and `apply-kernel-patches.sh --verify` will report the mismatch before any
build is attempted.
