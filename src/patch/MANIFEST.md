# Kernel patch series — `src/patch/`

Patch files that carry every trust-LiMe modification of the TRUST kernel, so
the kernel checkout can stay pristine on an official release tag. Apply with
`.opencode/scripts/apply-kernel-patches.sh` (see `--help`) or manually:

```bash
git -C <kernel> checkout v1.9.8
git -C <kernel> am /path/to/trust-LiMe/src/patch/*.patch
```

## Base

| Item | Value |
|---|---|
| Kernel series base tag | `v1.9.8` |
| Base commit | `dfa324c9e2c1046bbe8e2b748b7c6eda658840bd` |
| Upstream remote | `git@gitlab.com:cea-trust-platform/trust/trust-code.git` |
| Extracted from | branch `trust-LiMe` of `~/Development/trust-code` (tip `55f3d2b1c3`) |
| Raw upstream commit ids | kept in each patch's `From <sha>` header |
| Latest tested next release | `v1.9.9` (`5bd3665e2b`) — dry-run status below |

Series total: 4 commits, 11 files, +109/−20.

## Patches

Applied strictly in numeric order; patches 2 and 3 both touch
`Op_Diff_PolyMAC_MPFA_base.cpp` and 3 builds on 2.

### 0001-feat-add-skip_passe_update-and-skip_cond_lim-flags-f.patch

- **Upstream commit:** `4b9258490a34846d6c6055d192440adb1eb2a3b8`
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

### 0002-Fix-scalar-diffusivity-for-vector-fields.patch

- **Upstream commit:** `d6731ea27053690400843a93a4bacffd8dd2fdff`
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

### 0003-fix-invalidate-nu_-cache-when-diffusivity-becomes-non-uniform.patch

- **Upstream commit:** `382448ab02c5a577839c1f741bab6d9038b26141`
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

### 0004-Support-paroi_conductrice_magnetique-CL-in-PolyMAC-f.patch

- **Upstream commit:** `55f3d2b1c3190574b8c17c9aae134f052a717a87`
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

## v1.9.9 dry-run status (verified 2026-12-26, tag `5bd3665e2b`)

Measured two ways against a pristine v1.9.9 tree — plain application
(`apply-kernel-patches.sh --check`, what `git am` does without history) and
3-way (`git cherry-pick -x`, what a rebase does):

| Patch | plain | 3-way | Conflict sites (3-way) |
|---|---|---|---|
| 0001 | conflicts | conflicts | `Champ_front_txyz.cpp`, `Champ_front_var_instationnaire.cpp`, `Schema_Euler_Implicite.cpp` — one trivial hunk each (upstream translated comments / respaced context) |
| 0002 | conflicts | conflicts | `Op_Diff_PolyMAC_MPFA_base.cpp` (1 hunk), `Op_Diff_PolyMAC_MPFA_Elem.cpp` (2 hunks) — v1.9.9 rewrote `update_nu()` / `calculer_dt_stab()` with new multi-scale branches; the scalar-diffusivity bug is NOT fixed upstream, so the guards must be re-derived |
| 0003 | applies | applies | — |
| 0004 | conflicts | applies | — |

Re-run anytime: `apply-kernel-patches.sh --check --each --kernel <v1.9.9 tree>`.
Upgrade procedure: `git rebase --onto <new-tag> <old-base> trust-LiMe`, then
re-export with `git format-patch` and update this manifest — see
`docs/content/dev_corner/kernel_patches.md`.

## Degradation policy

If a patch cannot be rebased onto a newer kernel, the module must **not**
fail silently: the affected feature degrades as described per patch above,
and `apply-kernel-patches.sh --verify` will report the mismatch before any
build is attempted.
