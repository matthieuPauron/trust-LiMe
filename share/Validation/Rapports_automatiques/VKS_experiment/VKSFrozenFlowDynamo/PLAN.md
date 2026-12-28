# P2 skeleton — Frozen-flow kinematic dynamo, VKS-like (draft, no runs)

Status: **skeleton only** (data + plan). No reference results, no baseline,
no runs performed. Promote to a real validation form only after a green
baseline is captured.

## Goal

Kinematic-dynamo sanity/physics scan in a VKS-like cylindrical geometry: a
prescribed (frozen), divergence-free von-Karman-like flow advects/stretches a
magnetic seed while diffusion damps it. Measure whether/where the magnetic
field grows with magnetic Reynolds number

`Rm = U * L / eta`,  `U = omega * R`,  `L = R = 0.206 m` (cylinder radius, VKS mesh).

This is the VKS-shaped counterpart of the box kinematic scan
`MagneticStandalone/FrozenFlowRmScan/` (same frozen-velocity principle, VKS
geometry/probes) and the kinematic precursor to the coupled VKS cases
(`VKS_experiment/VKSRotating/`, `VKSLite/`, `VKSTurbulent/`). It isolates the
induction operator (no Navier-Stokes solve, no Lorentz feedback) so growth is
purely kinematic.

## Builds on (existing cases)

- `MagneticStandalone/FrozenFlowRmScan/PLAN.md` + `src/frozen_flow_rm_scan.data`:
  frozen-velocity `Pb_Induction` structure, Rm-scan template, probe/`b2_integral`.
- `VKS_experiment/VKSRotating/src/vks_cyl_rotating.data`: VKS cylinder MED mesh
  (`vks_cyl_{coarse,medium,fine}.med`), boundary names (`wall_top/bottom/cyl`),
  probe locations P1-P5, magnetic BCs (`paroi_isolante_magnetique`), VEFPreP1B.
- `VKS_experiment/VKSRotating/src/vks_cyl_matrix.data`: `vitesse_hydraulique`,
  `correction_divergence` hook, `energie_magnetique`/`divergence_magnetique`
  probes and LATA fields (matrix-driver pattern, `__COUPLAGE__`/`__CORRECTION__`).
- `VKS_experiment/VKSLite/src/vks_lite.data`: minimal coupled MHD box proxy
  (sodium properties, counter-rotating impeller BCs) — reference for property
  magnitudes and the coupled end-point.

## Case skeleton

- Data template: `src/vks_frozen_flow_dynamo.data`
- Problem: `Pb_Induction`, 3D, `VEFPreP1B`, sequential (1 rank) by default.
- Mesh: reuse VKS cylinder MED `../VKSRotating/vks_cyl_$mesh.med` (mesh name
  `vks_cyl`, groups `wall_top`, `wall_bottom`, `wall_cyl`).
- Flow (frozen): prescribed analytic counter-rotating von-Karman-like proxy,
  set as `vitesse_magnetique Champ_Fonc_xyz dom 3 ...` (no NS solve). The proxy
  encodes two counter-rotating toroidal cells (opposite azimuthal swirl near
  top/bottom lids, poloidal recirculation) with amplitude `U = $omega*R`.
  It is a kinematic proxy, not a solved VKS flow; a promoted form may swap in a
  precomputed frozen NS snapshot (documented separately).
- BCs: `paroi_isolante_magnetique` on `wall_top/bottom/cyl` (matches VKSRotating;
  conducting-wall variant is a follow-up, cf. `vks_cyl_conducting.data`).
- IC: small transverse seed `magnetic_field Champ_Uniforme 3 $bseed $bseed $bseed`
  (default `bseed=1e-4`), same as VKS matrix cases.
- Post: P1-P5 magnetic probes (VKS locations) + `energie_magnetique` and
  `divergence_magnetique` probes/fields + `b2_integral` (|B|^2 integral).
- No `vitesse_hydraulique` coupling (kinematic: velocity is prescribed, not read
  from NS). No Lorentz source.

## Rm sweep (planned)

Fix geometry `R = 0.206 m`, `H = 0.412 m` (VKS cylinder). Primary sweep varies
`eta` at fixed `omega` (fixed flow, clean Rm control); secondary optional sweep
varies `omega` at fixed `eta` (flow-amplitude scan).

`Rm = U*L/eta = omega*R*R/eta` (using `L=R`).

| label   | omega (rad/s) | eta (m^2/s) | Rm = omega*R^2/eta | note |
|--------:|--------------:|------------:|-------------------:|------|
| Rm1     | 10            | 4.244e-1    | 1                  | diffusion-dominated, decay |
| Rm5     | 10            | 8.487e-2    | 5                  | subcritical |
| Rm10    | 10            | 4.244e-2    | 10                 | near-transition candidate |
| Rm20    | 10            | 2.122e-2    | 20                 | supercritical candidate |
| Rm40    | 10            | 1.061e-2    | 40                 | advection-dominated (needs tighter dt/mesh) |

Notes: eta values are illustrative (scaled from sodium-like magnitude ~0.08 m^2/s
used in VKSLite/VKS matrix) to span sub/near/super-critical Rm. The actual VKS
dynamo threshold is flow-dependent (real VKS ~Rm~30-50); this proxy's threshold
is unknown a priori — the sweep is designed to bracket it. Record the actual
`(omega,eta,R,U,L)` used per point; recompute Rm from the run header.

## Growth-rate observable

Primary observable: magnetic-energy growth rate

- `E_b(t) = (1/2) * integral(|B|^2 dV)` via `b2_integral` (or `energie_magnetique`
  integral). Report `E_b(t)` per Rm.
- Instantaneous log-growth rate `gamma(t) = (1/2) * d/dt ln(E_b(t))` (units 1/s),
  estimated by linear regression of `ln(E_b)` over a late-time window after
  initial transient (seed relaxation). Positive `gamma` = kinematic growth
  (dynamo action); negative = decay.
- Normalised rate `gamma' = gamma * L^2 / eta` (dimensionless) vs Rm.

Secondary observables:
- Point-probe `|B|(t)` at P1-P5 (VKS locations): exponential fit for consistency
  with `gamma` (same late window); flags spatial structure of the growing/decaying mode.
- Peak/final `E_b` and `max|B|` vs Rm.

Acceptance for the observable itself: `gamma` stable over the fit window
(residual of log-linear fit reported); two window choices agree within tolerance.

## divB / energy diagnostics

- `divergence_magnetique` field: L2 norm `||div(B)||_2` and max over domain,
  sampled each post step (probe + LATA field). For a healthy run stays bounded
  and small relative to `||B||/h`.
- `energie_magnetique` field/probe: point energy at P1 and volume integral.
- `b2_integral`: volume integral of `|B|^2` (drives `gamma`).
- Per-component energy `E_x,E_y,E_z` (optional post) to detect axisymmetry /
  mode structure.
- Energy-balance sanity (kinematic): `dE_b/dt = production(induction) - ohmic
  dissipation`; with frozen flow, no Lorentz back-reaction. Report `E_b(t)`
  monotonicity class (decay / marginal / growth) per Rm; do not claim a
  closed budget without an explicit dissipation diagnostic.

## Mesh / dt convergence matrix

Convergence target: `gamma` (and its sign) and late-time `E_b` level.

| axis | values | purpose |
|---|---|---|
| mesh | `coarse`, `medium`, `fine` (`vks_cyl_*.med`) | spatial convergence of `gamma`, `div(B)` |
| dt   | `dt0`, `dt0/2`, `dt0/4` (dt0 per Rm, see below) | time integration / stiffness |
| Rm   | Rm1, Rm5, Rm10, Rm20, Rm40 | growth/decay trend |

Recommended `dt0` (CFL/stability starting point, to confirm by smoke):
- Rm <= 5:  `dt0 = 5e-3` (diffusion-limited, implicit)
- Rm 10-20: `dt0 = 2e-3`
- Rm >= 40: `dt0 = 1e-3` (tighter advection/CFL; confirm `U*dt/h <= C`)

Minimum convergence matrix before any "green":
- one anchor Rm (Rm5, expected decay) x {coarse,medium} x {dt0,dt0/2}: `gamma`
  agrees in sign and within 20% across mesh and within 10% across dt.
- one challenging Rm (Rm20) x {medium,fine} x {dt0,dt0/2}: same criterion.
- `||div(B)||_2` decreases or stays bounded under mesh refinement.

Do NOT run the full matrix by default; run the anchor pair first, then expand.

## Go / no-go criteria

**Go (promote to runnable validation / baseline capture):**
- Data skeleton parses and runs a short sequential smoke (`tmax` small, coarse
  mesh) for one subcritical Rm without NaN/blow-up (no build/run in this prep;
  this is the first gate when execution is authorised).
- `E_b(t)` decays monotonically for Rm1 and Rm5 (subcritical) with stable
  negative `gamma`.
- `gamma` sign is reproducible across the anchor convergence pair (mesh/dt).
- `||div(B)||_2` remains bounded (no secular growth) over the smoke window.
- Probes P1-P5 produce finite values; `b2_integral` > 0.

**No-go (stop / redesign before promoting):**
- Any NaN/Inf or solver blow-up at subcritical Rm on coarse mesh.
- `gamma` sign flips under mesh or dt refinement at fixed Rm (unresolved).
- `||div(B)||_2` grows secularly or dominates `||B||/h` (needs correction_divergence
  review / BC review before proceeding).
- Frozen flow is not divergence-free on the discrete mesh (check mass/flux) —
  fix velocity proxy before dynamo claims.

**Promote-to-dynamo-claim (later, not this skeleton):**
- At least one Rm shows robust positive `gamma` converged under mesh/dt
  refinement, with bounded `div(B)` and reproducible across two reruns.

## Execution plan (when authorised; no runs in this prep)

1. Render template per (Rm, mesh, dt) point (substitute $omega,$eta,$mesh,$tmax,$dt,$bseed).
2. Sequential smoke: Rm5 / coarse / dt0 / short `tmax` (confirm parse + decay).
3. Anchor convergence pair (Rm5 coarse/medium x dt0/dt0/2).
4. Rm sweep on coarse, then confirm sign-changing/critical neighbourhood on medium.
5. Record `gamma`, `E_b` final/peak, `||div(B)||` per point; plot `gamma'(Rm)`.
6. Add to `Validation.md` and capture baseline only after green anchor pair
   (RULE harness, sequential, no `partition()`, no `nbProcs>1`).

## Notes / risks

- Kinematic only (frozen `vitesse_magnetique`); no Lorentz feedback, no saturation.
- The analytic s2t2 proxy is not a true VKS solution; threshold Rm will differ
  from experimental/CFD VKS. Treat as an induction-operator test, not a VKS
  prediction.
- Real frozen-flow option: precompute NS VKS flow to a field snapshot, then load
  as frozen velocity (future; needs a stable snapshot/export path).
- High Rm needs tighter dt/finer mesh; confirm stability before enlarging matrix.
- `correction_divergence` is OFF in the skeleton (kinematic proxy); enable and
  compare if `div(B)` grows (see matrix case).
- Sequential by default. Parallel only with documented justification and the
  parallel_ok markers (not planned here).
