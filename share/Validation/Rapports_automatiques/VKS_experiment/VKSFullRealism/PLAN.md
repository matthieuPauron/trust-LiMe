# P4 skeleton — VKS full-realism case (prep only, no runs)

Status: **skeleton/template only**. No mesh, no baseline, no runs, no build.
This form is a planning artifact for the "full VKS experiment" target; it is
not promotable to a validation claim until the P2/P3 gates and the realism
gaps below are closed.

Companion reports (external, not committed):
- `/home/matthieu/.orca/bots/limebot/reports/p4-vks-realism-prep-20261229.md`
- `/home/matthieu/.orca/bots/limebot/reports/p5-validation-campaign-prep-20261229.md`

## Goal

Define the case structure needed to move from VKS proxies (VKSLite/VKSRotating/
VKSTurbulent/VKSFrozenFlowDynamo) toward a physically meaningful VKS reproduction:
spherical-shell sodium flow driven by two counter-rotating impellers, with
two-way MHD coupling, turbulence closure, divergence control, and diagnostics
capable of supporting (not yet claiming) threshold/saturation evidence.

## What already exists (anchors)

- `VKSLite/src/vks_lite.data`: 3D box, PolyMAC_P0, counter-rotating
  `paroi_defilante`, two-way coupling, insulating Neumann magnetic walls.
- `VKSLite/src/vks_cylindrical.data`: 3D VEFPreP1B Read_MED cylinder, sodium
  properties, fixed walls, insulating magnetic walls, no coupling (smoke).
- `VKSLite/src/vks_sodium.data`: reference/template only (real sodium props,
  box, notes it is not runnable as-is; needs turbulent NS and real geometry).
- `VKSLite/geometry/salome_vks_cylindrical_9x.py` and
  `salome_vks_spherical_shell.py`: SALOME geometry/mesh scripts (cylinder
  usable; spherical shell is a simplified starting point with disk impellers).
- `VKSRotating/src/vks_cyl_*.data`: cylindrical rotating/coupling/conducting/
  ramped/restart matrix cases, VEFPreP1B, probes P1-P5, MED mesh variants.
- `VKSTurbulent/src/vks_turbulent.data`: `Pb_MHD_Turbulent` k-epsilon VEF
  smoke, box, two-way coupling, no analytic assert.
- `VKSFrozenFlowDynamo/`: kinematic frozen-flow Rm-scan skeleton (P2 prep).

## Realism target (VKS2-class, reference)

Reference values (see `share/VKS_experiment_data/*.json` and
`docs/content/plans/vks.md`): sodium near ~120 C, rho~929 kg/m3, mu~6.9e-4 Pa s,
sigma~1.03e7 S/m, eta=1/(mu0*sigma)~0.078 m2/s, Pm~1e-5, Re~10^5-10^6,
Rm~10-100 (up to O(100) depending on definition/flow), cylindrical/spherical
VKS vessel radius 0.206 m, counter-rotating impellers. Real VKS2 dynamo
threshold is configuration/material dependent (soft-iron impellers mattered).

## Geometry needs (P4)

- Domain: spherical shell fluid volume (outer R=0.206 m, inner R~0.100 m
  optional) matching `salome_vks_spherical_shell.py` starting point.
- Impellers: two counter-rotating impeller surfaces at +/- z_impeller.
  Current script uses flat disks (simplified) — production needs real blade
  geometry (STEP import) or a validated surrogate (disk/blade body-force model).
- Boundaries/groups required by `.data`: `wall_outer`, `wall_inner` (if
  present), `impeller_top`, `impeller_bottom` (names must match MED face
  groups exactly, case-sensitive).
- Mesh: tetrahedral MED 3.x, SI meters, single element family; converted by
  `Polyedriser dom` for 3D VEF/PolyMAC use as appropriate. Refined near
  impellers and boundary layers; mesh-family convergence required before any
  threshold claim.
- Provenance: record SALOME version, script hash/path, mesh size, element
  count, group names, and MED export options in a sidecar note next to the
  mesh (not committed as binary mesh unless policy allows).

## Material / conductivity jumps (explicit gap)

- Current code supports uniform fluid properties (`mu,rho,lambda,Cp,beta_th`)
  and uniform `diffusivite_magnetique` (eta = 1/(mu0*sigma)).
- Real VKS needs sodium/steel/copper/soft-iron material regions with distinct
  sigma (and possibly mu_r) and moving/bladed impellers. **Not supported** by
  current trust-LiMe module/kernel path (no sigma/phi/Ohm solve, no spatially
  varying magnetic permeability/material model, no solid moving domain).
- Proxy options (to be declared explicitly, not passed off as VKS2):
  - insulating vessel (`paroi_isolante_magnetique`) or conducting wall BC
    (`paroi_conductrice_magnetique`) as boundary surrogate;
  - impose impeller motion by `paroi_defilante` / `Champ_Front_Fonc_txyz`
    on impeller surfaces (no blades, no solid conductivity);
  - vary eta globally for Rm scans (kinematic) but do not claim material jumps.
- Kernel-vs-module gap: real material jumps require a conduction/solid MHD
  formulation (sigma/phi or multi-domain induction) — kernel/cross-cutting
  work, beyond module-only keywords.

## Sodium properties / BCs

- Default sodium (120 C): mu=6.9e-4 Pa s, rho=929 kg/m3, lambda=85 W/m/K,
  Cp=1380 J/kg/K, beta_th=0 (isothermal proxy) or documented value; eta=0.0772
  to 0.078 m2/s (use `share/VKS_experiment_data/sodium_properties.json` as
  source of record; record chosen value).
- Hydrodynamic BCs:
  - `wall_outer`/`wall_inner`: `paroi_fixe` (or no-slip wall function only with
    explicit turbulence-wall treatment decision).
  - `impeller_top`/`impeller_bottom`: counter-rotating `paroi_defilante`
    `Champ_Front_Fonc_xyz`/`txyz` (tanh ramp for startup), axisymmetric about z.
- Magnetic BCs (choose and justify):
  - `paroi_isolante_magnetique` (insulating, proxy baseline);
  - `paroi_conductrice_magnetique` (perfect-conductor surrogate; validate
    wall-gradient/current behavior before use — known risk).
  - Real sodium/steel interface is neither ideal; document mismatch.
- Initial conditions: fluid at rest (or spun-up restart), small magnetic seed
  (e.g. 1e-4 T axial/uniform) documented per run.

## Long statistics / probes

- Needs long physical time (many impeller turnover times) for threshold/
  saturation statistics — far beyond 0.1 s smoke runs.
- Probe plan (map to VKS arrays qualitatively; exact VKS probe coordinates
  must be transcribed from `share/VKS_experiment_data/geometry.json` before
  any comparison claim):
  - magnetic field components at fixed probes (center/edge/midplane/off-axis),
  - `b2_integral` (magnetic energy proxy),
  - `energie_magnetique`, `divergence_magnetique` domain/point diagnostics,
  - pressure/velocity probes for torque/power proxies.
- Statistics: running mean/variance, growth-rate fit window, saturation mean
  +/- std over stationary window, spectra only after stationary regime.
- Output cadence: separate small-dt statistics from coarse LATA post (`dt_post`)
  to control size.

## Coupling / numerics checklist (must be explicit per run)

- Two-way coupling: `force_lorentz` in NS sources + `vitesse_hydraulique` in
  magnetic equation.
- `couplage_fort` Picard: set `nb_iterations_couplage`, `tolerance_couplage`;
  enable `fail_fast_couplage` for any production/saturation candidate.
- `correction_divergence` ON for coupled candidates (log pre/post divB); OFF
  only for controlled diagnostics with justification.
- Time scheme/solver: implicit Euler is the existing pattern; dt constrained by
  flow/Alfven/advection scales — document CFL/Remesh criteria used.
- Turbulence: `Pb_MHD_Turbulent` + k-epsilon is available as a smoke-level
  closure; no validated turbulent EMF/alpha closure. Declare closure limits.

## Kernel-vs-module gaps (must not be papered over)

Module can do now (with limits): induction + NS coupling, Lorentz source,
stretching source, Picard coupling, divergence projection, magnetic k-eps
eta_t plumbing, MED boundaries, VEF/PolyMAC paths used in VKS proxies.

Needs kernel/cross-cutting/new formulation:
- sigma/phi/Ohm-law solve and solid conducting domains (electrodes/material jumps).
- Spatially varying magnetic permeability / ferromagnetic impellers.
- Moving solid impeller geometry/ALE/rotating mesh coupling to magnetic solve.
- Robust high-Rm induction discretization (implicit stretching, CT/divergence-
  preserving transport), not explicit lagged sources.
- Validated turbulent EMF closure (alpha/beta), LES-MHD, MHD-modified turbulence.
- HPC/GPU production path and long-run checkpoint/restart campaign tooling.

## Minimal promotion ladder

1. P2 kinematic frozen-flow Rm scan (no NS feedback) — growth-rate observable.
2. P3 coupled nonlinear saturation checklist satisfied (fail-fast, divB, budget).
3. Cylindrical VKS proxy: coupled rotating run, long enough for statistics,
   mesh/dt convergence, divB bounded, energy budget closed to residual.
4. Spherical-shell smooth-impeller proxy (this skeleton) — same diagnostics.
5. Realistic impeller/material surrogate — only after kernel/module gaps closed.
6. VKS2 reproduction claim — only with P5 go/no-go gates satisfied.

## Files in this skeleton

- `PLAN.md` (this file)
- `src/vks_full_realism.data` — template data skeleton (NOT runnable as-is;
  placeholders and comments mark missing geometry/material/closure decisions).
