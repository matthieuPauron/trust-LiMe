# EMPumpDC — rectangular DC conduction pump benchmark (Phase-1b ohmic)

Small, fast 2D dead-head DC conduction pump used as a first Δp–U–I benchmark.
It uses the existing Phase-1b ohmic framework (`Equation_potentiel_electrique`
+ `force_lorentz` + `champ_induit_impose`).

## Setup

- Rectangular channel `Lx=1.0`, `H=0.2` (PolyMAC_P0, 20x5 cells).
- Electrodes: bottom `y=0` at `V=1 V`, top `y=0.2` at `V=0 V` (imposed).
- Uniform transverse field `Bz = 1 T` (`champ_induit_impose 0 0 1`).
- Electrical conductivity `sigma = 2 S/m`, viscosity `mu = 0.1`, `rho = 1`.
- Dead-head: all four boundaries `paroi_fixe` for velocity (closed cavity),
  so the Lorentz body force is balanced by a static pressure rise.
- Steady Euler-implicit run to `tmax=2.0 s` (converged in ~0.16 s wall clock).

## Analytic (uniform ohmic solution)

- `E_y = U/H = 1/0.2 = 5 V/m`
- `J_y = sigma * E_y = 10 A/m^2` (uniform)
- `I = J_y * Lx * 1 m(depth) = 10 A` (total electrode current, per unit depth)
- `F_x = J_y * Bz = 10 N/m^3`
- `Delta_p = F_x * Lx = 10 Pa` over the full length, i.e. `7.5 Pa` between the
  two pressure probes at `x=0.125` and `x=0.875` (`dx = 0.75 m`).

## Measured evidence (patched v1.9.9, TRUST_ROOT=/home/matthieu/Development/trust-code)

Run (from this folder, with trust-lime env sourced):

```bash
TRUST_ROOT=/home/matthieu/Development/trust-code \
LIBRARY_PATH=$TRUST_ROOT/exec/python/lib:$LIBRARY_PATH \
LD_LIBRARY_PATH=$TRUST_ROOT/exec/python/lib:$LD_LIBRARY_PATH \
$exec em_pump_dc   # in src/
```

Steady-state probe values (`em_pump_dc_SONDE_*`, last sample, t=2.039 s):

| Quantity | Probe / definition | Value |
|---|---:|---:|
| `U` (imposed) | electrode boundary condition | `1.0 V` |
| `I` (analytic, uniform) | `sigma*U/H*Lx` | `10.0 A` (per m depth) |
| `phi` center | `sonde_phi_center` (x=0.5,y=0.1) | `0.5 V` |
| `p` left | `sonde_p_gauche` (x=0.125,y=0.1) | `1.0 Pa` |
| `p` right | `sonde_p_droite` (x=0.875,y=0.1) | `8.5 Pa` |
| `Delta_p` | `p_right - p_left` | `7.5 Pa` (= `F_x*dx`, exact) |
| `v_x` center | `sonde_vx_center` (x=0.5,y=0.1) | `~0` (dead-head) |

The pressure rise matches the Lorentz body force exactly (`Delta_p = J_y*Bz*dx`)
and the potential is linear, confirming the Δp–U–I chain for this DC conduction
pump configuration on the patched v1.9.9 kernel.

## Files

- `src/em_pump_dc.data` — TRUST input deck.
