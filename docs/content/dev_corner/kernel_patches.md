@page TrustLiMe_dc_kernelpatches Kernel patch series

TRUST-LiMe needs a handful of TRUST kernel modifications. They are **not**
maintained as a kernel fork: the full set lives in this repository as a small
`git format-patch` series under `src/patch/`, so the kernel checkout can stay
on an official release tag and an upgrade is a rebase of four patches instead
of reconciling a branch. @ref TrustLiMe_dc_kernelreuse "Kernel reuse" covers
what the module reuses in place; this page covers the part it cannot.

## The series

- `src/patch/0001-…` … `0004-…` — four patches in application order, extracted
  from branch `trust-LiMe` of the kernel checkout (base tag `v1.9.8`, commit
  `dfa324c9e2c1046bbe8e2b748b7c6eda658840bd`, upstream
  `git@gitlab.com:cea-trust-platform/trust/trust-code.git`).
- `src/patch/MANIFEST.md` — per patch: purpose, files, **which module feature
  depends on it**, bug-fix vs feature, and the consequence if the patch cannot
  be rebased (degraded behaviour, never silent breakage).
- Each patch keeps its original commit id in the `From <sha>` header, so
  `git am` history is traceable to the old kernel branch.

| Patch | Kernel commits | Module dependency |
|---|---|---|
| 0001 | `skip_passe_update` / `skip_cond_lim` flags + idempotent `Champ_front` time ops | `MHD_Coupling::couplage_fort` Picard iteration |
| 0002 | scalar diffusivity on vector unknowns (PolyMAC/VEF `Op_Diff`) | induction equation: vector B, scalar \f$ \eta \f$ |
| 0003 | invalidate `nu_` cache when diffusivity becomes non-uniform | turbulent / runtime-variable magnetic diffusivity |
| 0004 | `paroi_conductrice_magnetique` CL in PolyMAC face operators | perfectly conducting wall BC (`Paroi_conductrice_magnetique`) |

## Applying the series to a pristine kernel

Helper: `.opencode/scripts/apply-kernel-patches.sh` (read `--help`). It
refuses dirty or unexpected-base trees, and only `--apply` ever writes to the
target. From the module repository root:

```bash
# 1. pristine kernel at the series base
git clone git@gitlab.com:cea-trust-platform/trust/trust-code.git trust-code
git -C trust-code checkout v1.9.8

# 2. dry-run, then apply, then prove
.opencode/scripts/apply-kernel-patches.sh --check  --kernel ../trust-code
.opencode/scripts/apply-kernel-patches.sh --apply  --kernel ../trust-code
.opencode/scripts/apply-kernel-patches.sh --verify --kernel ../trust-code \
    --ref <old trust-LiMe branch checkout> --ref-spec trust-LiMe
```

`--verify` compares the 11 files touched by the series byte-for-byte against
the reference revision, so a green `--verify` is the gate before building the
module. Without the script, the equivalent is
`git -C ../trust-code am src/patch/*.patch`.

The default kernel path is the sibling checkout `../trust-code` of this
module (also honours `$TRUST_CODE` / `$TRUST_ROOT`); override with
`--kernel <dir>`.

## Upgrading to a new kernel release

The owner's goal is that this section stays short in practice:

1. Fetch the new tag in the kernel checkout (`git fetch upstream tag v1.9.9`).
2. Dry-run the series against it:
   `.opencode/scripts/apply-kernel-patches.sh --check --kernel ../trust-code`
   after checking out the new tag (base guard warns instead of refusing,
   since a dry-run is read-only).
3. Rebase the patch commits like any small series:
   `git rebase --onto <new-tag> <old-base> trust-LiMe`, resolving conflicts
   with the MANIFEST open next to you; then re-export the series with
   `git format-patch <new-tag>..HEAD -o <module>/src/patch/` and update the
   MANIFEST base + dry-run table.
4. Rebuild the module and run `--verify` (against the rebased branch) before
   touching validation.

### Measured behaviour on v1.9.9 (2026-12-26)

Dry-run of the current series against a pristine `v1.9.9`
(`5bd3665e2b`), plain application and 3-way (`cherry-pick -x`) respectively:

| Patch | plain `git apply` | 3-way rebase | conflict sites (3-way) |
|---|---|---|---|
| 0001 | conflicts | conflicts | `Champ_front_txyz.cpp`, `Champ_front_var_instationnaire.cpp`, `Schema_Euler_Implicite.cpp` — 1 trivial hunk each (upstream translated the French comments / respaced the context lines) |
| 0002 | conflicts | conflicts | `Op_Diff_PolyMAC_MPFA_base.cpp` (1 hunk), `Op_Diff_PolyMAC_MPFA_Elem.cpp` (2 hunks) — v1.9.9 rewrote `update_nu()`/`calculer_dt_stab()` with new multi-scale branches; the scalar-diffusivity bug is **not** fixed upstream, the guards must be re-derived into the new code |
| 0003 | applies cleanly | applies cleanly | — |
| 0004 | conflicts | applies cleanly | — |

Takeaway for the upgrade: 0003/0004 are free, 0001 is mechanical, 0002 is the
one to think about.

## Regenerating the series (extraction was read-only)

The patches were extracted without ever modifying the kernel checkout:

```bash
git -C ../trust-code format-patch v1.9.8..HEAD -o <module>/src/patch/
```

Keep this property when re-exporting: `git format-patch` / `git diff` /
`git archive` only; never branch-switch or commit in a shared checkout.

@note If you build a test tree with `git archive v1.9.x | tar -x`, set
`GIT_LFS_SKIP_SMUDGE=1` — on this machine some LFS objects of the kernel repo
are not reachable, and smudge aborts the extraction mid-stream. Such an
initialized snapshot also lacks upstream history, so `git am -3` degrades to
plain application there; for a faithful 3-way upgrade test, work in a real
clone (a local-path clone hardlinks objects and stays cheap; combine with
`sparse-checkout` to avoid checking out the ~60 GB validation tree).

## Degradation policy

If a patch cannot be rebased onto a newer kernel, the module must not fail
silently: MANIFEST.md states per patch what degrades (e.g. without an applied
0004, any `.data` using `paroi_conductrice_magnetique` exits with “CL non
codee rencontree!”). Always run `--verify` before a build on a manually
patched kernel.
