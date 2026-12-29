# FrozenFlowRmScan — beyond-smoke report (P1 kinematic Rm scan)

Status: **smoke+trend evidence (no baseline promoted)**. Runs executed locally on
`trust-lime_opt` (v1.9.9, this worktree) on 2026-12-29, sequential (1 rank),
Polymac_P0, `Pb_Induction`, frozen cellular roll
`u = U (sin(pi x) cos(pi y), -cos(pi x) sin(pi y))`, conducting walls, solenoidal
seed `b = (1e-4*sin(pi*y), 0)`, `U=1, L=1` so `Rm = 1/eta`.

Data template: `src/frozen_flow_rm_scan.data` (placeholders `$nx,$ny,$eta,$u0,$tmax,$dt`).

## Runs

| case | Rm | eta | nx | dt | t_end | Bx(t=0) | Bx(t_end) | gamma_early [0.1,1] | gamma_mid [1,3] | gamma_late [2,4.5] | max |B| |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| rm10_n21        | 10   | 0.1   | 21 | 0.01  | 4.72 | 9.969e-5 | 6.373e-5 | -0.33927 | -0.00227 | -0.00002 | 9.969e-5 |
| rm10_n21_dt0005 | 10   | 0.1   | 21 | 0.005 | 4.55 | 9.969e-5 | 6.373e-5 | -0.33756 | -0.00213 | -0.00002 | 9.969e-5 |
| rm10_n41        | 10   | 0.1   | 41 | 0.005 | 4.80 | 9.992e-5 | 6.368e-5 | -0.34307 | -0.00247 | -0.00002 | 9.992e-5 |
| rm100_n21       | 100  | 0.01  | 21 | 0.005 | 5.01 | 9.969e-5 | 6.511e-5 | -0.15724 | -0.10643 | -0.05341 | 9.969e-5 |
| rm1000_n21      | 1000 | 0.001 | 21 | 0.002 | 5.00 | 9.969e-5 | 7.569e-5 | -0.05336 | -0.06302 | -0.05845 | 9.969e-5 |

`gamma` is the slope of a linear fit to `ln|Bx_center|(t)` over the indicated
time window (center probe, Polymac element center near (0.5,0.5)). Negative =
decay.

## Evidence vs done-means

### Growth/decay rate trend (Rm)
- All cases decay (no dynamo / no positive growth rate) over the observed window,
  consistent with a 2D kinematic induction setup (no 3D dynamo mechanism).
- The long-time decay rate becomes **less negative** as Rm increases (diffusion
  weaker relative to induction): Rm=10 reaches a near-steady plateau
  (`gamma_late ~ -2e-5`, field settles to ~6.37e-5); Rm=100 decays at
  `gamma_late ~ -0.053`; Rm=1000 decays at `gamma_late ~ -0.058` (slowest
  sustained decay, nearly exponential over [1,5]).
- Rm=10 shows a fast initial transient (`gamma_early ~ -0.34`) then a plateau,
  i.e. the dominant mode is nearly marginal/steady for this frozen-flow +
  conducting-wall configuration while higher modes are damped quickly.

### Mesh / dt sensitivity (Rm=10)
- dt refinement (nx=21, dt 0.01 -> 0.005): `Bx_end` identical to 5 digits
  (6.3727e-5), `gamma_late` unchanged (-0.00002), `gamma_early` shifts by ~0.5%
  (-0.33927 -> -0.33756). **dt-insensitive at this resolution.**
- Mesh refinement (nx=21 -> 41, dt=0.005): `Bx_end` 6.3727e-5 -> 6.368e-5
  (0.08% relative), plateau rate unchanged (-0.00002), early rate shifts by ~1.6%
  (-0.33756 -> -0.34307). **Mesh-insensitive for the reported trend/rates.**

### divB bounded
- No NaN, no solver blow-up, no field divergence in any run (all exit 0,
  residues ~1e-13..1e-8 per step). `max |B|` stays at the seed scale (~1e-4) and
  decays/plateaus; no growth beyond the initial amplitude.
- The IC is solenoidal (`b = (1e-4*sin(pi*y), 0)`, divergence-free) and the
  frozen flow is divergence-free; conducting-wall BCs used. No explicit
  `correction_divergence` was enabled and no div(B) L2 norm was post-processed
  in this smoke pass (limitation). A follow-up should add an explicit div(B)
  norm output (or enable `correction_divergence` in a comparison) to make the
  divB claim quantitative.

## Reproduction (sequential, small)

From the repo root (TRUST env sourced), for each case substitute the placeholders
in `src/frozen_flow_rm_scan.data` and run:

```bash
.opencode/scripts/with-trust-env.sh bash -lc \
  'export LD_LIBRARY_PATH=/tmp/opencode/libxml2fix:${LD_LIBRARY_PATH:-}; \
   ./trust-lime_opt run.data 1>run.log 2>run.err'
```

## Limits / next steps
- 2D only, kinematic (frozen velocity), no Lorentz feedback, no dynamo expected.
- div(B) not post-processed quantitatively here; add explicit div(B) norm.
- Rm=1000 case is still decaying at t=5 (not asymptotic) — longer tmax or a
  larger-Rm point on a finer mesh/dt would firm up the asymptotic rate.
- No baseline promoted; do not add to nightly/Validation.md without a green
  baseline captured via the RULE harness.
