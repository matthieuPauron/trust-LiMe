# P1 skeleton — Frozen-flow kinematic Rm-scan (draft, no runs)

Status: **skeleton only** (data + plan). No reference results, no baseline,
no runs performed. Promote to a real validation form only after a green
baseline is captured.

## Goal

Kinematic induction sanity/physics scan: a prescribed (frozen) divergence-free
flow advects/stretches a magnetic seed while diffusion damps it. Measure how
the magnetic energy / induced field scales with magnetic Reynolds number

`Rm = U * L / eta`  (U = velocity scale, L = box size = 1, eta = magnetic diffusivity).

This isolates the induction operator (frozen velocity, no Navier-Stokes, no
Lorentz feedback) and is the P1 counterpart to the VKS frozen-flow proxy.

## Case skeleton

- Data template: `src/frozen_flow_rm_scan.data`
- Problem: `Pb_Induction`, 2D, `Polymac_p0`, sequential (1 rank).
- Flow: frozen cellular roll
  `u = U (sin(pi x) cos(pi y), -cos(pi x) sin(pi y))` (`vitesse_magnetique Champ_Fonc_xyz`),
  divergence-free, `u.n = 0` on the unit box.
- BCs: `paroi_conductrice_magnetique` on all walls (consistent with tangential
  B = 0 / normal-free conductor; matches the conducting-wall BC fix).
- IC: small transverse seed `b = (1e-4*sin(pi*y), 0)`.
- Outputs: point probes (`magnetic_field_x/y` at center) and integral of `|b|^2`.

## Rm scan (planned)

Fix `U = 1`, `L = 1`, vary `eta`:

| label | eta   | Rm = U*L/eta | note |
|------:|------:|-------------:|------|
| Rm10  | 1e-1  | 10           | diffusion-dominated |
| Rm100 | 1e-2  | 100          | mixed |
| Rm1000| 1e-3  | 1000         | advection-dominated (needs smaller dt / finer mesh) |

Mesh/time stepping to be selected per Rm (higher Rm => finer mesh and/or
smaller dt for stability/accuracy). Start coarse (`nx=ny=21`), `dt` capped so
`U*dt/dx <= C` and diffusion resolved.

## Metrics / acceptance (to define at implementation)

- `E_b(t) = integral(|b|^2)` decay/growth trend vs Rm (kinematic: no saturation).
- Center probe `B_x` amplitude/phase vs time.
- No NaN, no solver blow-up, `div(B)` stays controlled (report if correction enabled).
- Reproducible across rerun on same mesh/rank.

## Notebook plan (when promoted)

1. Build case list over `(Rm, eta)` with `trustutils.run.addCase`.
2. Run sequentially (`runCases()`), no `partition()`, no `nbProcs>1`.
3. Plot `E_b(t)` per Rm and center-probe time series.
4. Tabulate final/peak `E_b` vs Rm.
5. Add to `Validation.md` only after a green baseline is recorded (RULE harness).

## Script plan (low-cost smoke, later)

- Small driver (bash/python) that renders the template for one Rm point and
  runs a short `tmax` smoke (coarse mesh) to confirm the data set parses.
- Keep smoke sequential, coarse, short `tmax`; no matrix, no parallel.

## Notes / risks

- High Rm (>=1000) may need upwind/amont (already set) and tight dt; confirm
  stability before adding to nightly.
- Conducting-wall BC is used here; relies on the conducting-wall normal/tangent
  trace handling in the gradient/divergence-correction path.
- This is kinematic (frozen `vitesse_magnetique`), not a coupled MHD dynamo.
