@page TrustLiMe_dc_empump EM-pump POC and design note

**Status (2026-12-28):** validation form
`share/Validation/Rapports_automatiques/MagneticCoupled/EMPump/EMPump.ipynb`
added; all 12 sequential cases pass their assertions on the built
`trust-lime_semi_opt` binary (kernel `v1.9.8`). Full evidence and the report
are under `~/.orca/bots/limebot/reports/` (`em-pump-poc-report.md` and
`em-pump-poc-evidence/`).

## What the POC demonstrates

The form exercises the existing **coupled induction + Navier--Stokes** path
without any analytic outlet magnetic-pressure profile. The pump is an
imposed-field **DC conduction-pump caricature**: the spanwise current sheet is
emulated by Dirichlet tangential wall values
\f$b_x(\pm h)=\pm s h\f$ on the top/bottom walls with a uniform applied
\f$b_y=B_0\f$, so \f$J_z=-b_x'/\mu_0\f$ drives a Lorentz body force
\f$F_x=-J_z B_0\f$. Both open ends impose a **uniform** pressure only
(\f$p=0\f$ at both ends for the pump), never the
\f$p(y)=P-b_x(y)^2/(2\mu_0)\f$ crutch.

For half-height \f$h=0.5\f$, length \f$L=1\f$,
\f$\mu=\rho=\mu_0=1\f$, \f$B_0=1\f$, wall gradient \f$s=0.05\f$ and
\f$\mathrm{Ha}=h/\sqrt{\eta}\f$, the open pump has the developed
conduction-pump scaling
\f[
u(y)=\frac{\eta s}{B_0}\mathrm{Ha}\tanh\frac{\mathrm{Ha}}{2}
-\frac{\eta s\,\mathrm{Ha}}{B_0\sinh\mathrm{Ha}}
\left[\cosh\!\left(\mathrm{Ha}\frac{y}{h}\right)-1\right],\qquad
U_{\mathrm{mean}}=\frac{\eta s}{B_0}
\left(\frac{\mathrm{Ha}}{\tanh\mathrm{Ha}}-1\right),
\f]
\f[
J_z(y)=-\frac{s\,\mathrm{Ha}\cosh(\mathrm{Ha}\,y/h)}{\sinh\mathrm{Ha}}.
\f]
Closing both ends (dead head) removes the flow; the field relaxes to
\f$b_x=sy\f$, \f$J_z=-s\f$, and the uniform Lorentz force \f$sB_0=0.05\f$ is
balanced by a developed pressure gradient \f$dp/dx=sB_0\f$, i.e. a pump head
\f$\Delta p=sB_0L=0.05\f$.

The form also runs a pressure-driven **two-way Hartmann reference** with
uniform open-end pressures \f$p=1\f$ and \f$p=0\f$ (two-way coupling live),
molecular/zero-Lorentz controls, a `couplage_fort` variant, and a coarse 3D
twin with a full probe grid for the reconstructed current and its divergence.

### Measured results (2026-12-28, `trust-lime_semi_opt`)

| Case | \f$U_{\mathrm{mean}}\f$ | Analytic | Relative error | Notes |
|---|---:|---:|---:|---|
| Pump Ha=2.5, 64 cells in y | \f$3.06963\times10^{-3}\f$ | \f$3.06784\times10^{-3}\f$ | \f$5.85\times10^{-4}\f$ | profile error \f$6.52\times10^{-4}\f$, \f$dp/dx=-2.76\times10^{-8}\f$ |
| Pump Ha=2.5, 128 cells | \f$3.06841\times10^{-3}\f$ | \f$3.06784\times10^{-3}\f$ | \f$1.86\times10^{-4}\f$ | profile error \f$2.26\times10^{-4}\f$ |
| Pump Ha=2.5, 256 cells | \f$3.06799\times10^{-3}\f$ | \f$3.06784\times10^{-3}\f$ | \f$5.07\times10^{-5}\f$ | profile error \f$1.13\times10^{-4}\f$ |
| Pump Ha=5, 64 cells | \f$1.99942\times10^{-3}\f$ | \f$2.00023\times10^{-3}\f$ | \f$4.03\times10^{-4}\f$ | profile error \f$1.41\times10^{-3}\f$ |
| Dead-head pump Ha=2.5 | \f$\max\|u\|=1.12\times10^{-10}\f$ | \f$u=0\f$ | --- | \f$F_x=0.05\f$, \f$dp/dx=0.05\f$, head \f$0.05\f$ |
| Hartmann Ha=2.5, 64 cells | \f$2.42121\times10^{-2}\f$ | \f$2.42142\times10^{-2}\f$ | \f$8.75\times10^{-5}\f$ | \f$dp/dx=-0.99979\f$, profile err \f$4.91\times10^{-3}\f$ |
| Hartmann Ha=5, 64 cells | \f$7.94348\times10^{-3}\f$ | \f$8.00018\times10^{-3}\f$ | \f$7.09\times10^{-3}\f$ | \f$dp/dx=-0.99841\f$, profile err \f$2.69\times10^{-2}\f$ |
| Hartmann Ha=5, 128 cells | \f$7.93634\times10^{-3}\f$ | \f$8.00018\times10^{-3}\f$ | \f$7.98\times10^{-3}\f$ | profile err \f$2.71\times10^{-2}\f$ |

Controls and diagnostics:

- **Zero-Lorentz control** (\f$s=0,B_0=1\f$, uniform field, uniform zero
  pressure): \f$\max|u|=0\f$, \f$p=0\f$, \f$\max|J|=0\f$,
  \f$\max|\nabla\cdot B|=0\f$ exactly.
- **Molecular Poiseuille control** (\f$s=0,B_0=0\f$, \f$\Delta p=1\f$):
  \f$U_{\mathrm{mean}}=8.33740\times10^{-2}\f$ vs \f$1/12=8.33333\times10^{-2}\f$
  (relative \f$4.88\times10^{-4}\f$), centreline
  \f$1.24999929\times10^{-1}\f$ vs \f$0.125\f$, profile error
  \f$2.48\times10^{-4}\f$, \f$dp/dx=-1.000000\f$.
- **Wall-adjacent behaviour (pump Ha=2.5, mesh ladder):** wall-velocity
  relative error \f$1.44\times10^{-2}\to8.71\times10^{-3}\to4.84\times10^{-3}\f$;
  wall-adjacent current error \f$7.34\times10^{-2}\to3.76\times10^{-2}\to
  1.91\times10^{-2}\f$ (observed order \f$\approx0.96,0.98\f$, first order).
  This is the documented `gradient_b_elements` Pass-2 wall-cell gradient
  replacement by interior BFS neighbours; the Dirichlet wall gradient (the
  Hartmann current peak) is not represented at first order. Core velocity and
  profile errors decrease under refinement (\f$U\f$ order \f$1.65,1.88\f$;
  profile order \f$1.53,1.00\f$).
- **Divergence diagnostics:** 2D post-treatment current has only \f$J_z\f$
  and is invariant in \f$z\f$, so \f$\nabla\cdot J\equiv0\f$ identically in
  2D; the scalar `divergence_magnetique` is \f$\nabla\cdot B\f$. Pump
  \f$\max|\nabla\cdot B|=8.12\times10^{-6}\f$ at the wall-adjacent cell
  (centre \f$1.89\times10^{-7}\f$) at Ha=2.5 coarse; \f$1.73\times10^{-5}\f$
  at Ha=5 coarse. In the 3D twin (4×16×4 cells, no-slip side walls),
  finite-differencing the post-treatment `courant_magnetique` vector on the
  probe grid gives \f$\max|\nabla\cdot J|=9.90\times10^{-3}\f$ (interior RMS
  \f$6.78\times10^{-3}\f$; scaled \f$\max|\nabla\cdot J|\Delta y/\max|J|
  =9.12\times10^{-3}\f$) and \f$\max|\nabla\cdot B|=8.82\times10^{-6}\f$.
  Dead-head \f$\max|\nabla\cdot B|=8.34\times10^{-10}\f$.
- **`couplage_fort`:** 1015 Picard sweep records, exactly one warning on the
  first transient step (sweeps 2--8 residual \f$0.667\to0.0212\f$, exceeding
  the default 8-iteration cap); later steps converge in 2 sweeps to
  \f$\approx1.4\times10^{-10}\f$. Final \f$U_{\mathrm{mean}}\f$ differs from
  the default lagged run by \f$4.1\times10^{-12}\f$.

## What is NOT demonstrated (honest limits)

- **No electrical conductivity \f$\sigma\f$, no electric potential \f$\phi\f$,
  no Ohm law \f$J=\sigma(-\nabla\phi+u\times B)\f$.** The current is a
  Dirichlet-emulated sheet passed through the induction variable \f$b_x\f$;
  there is no electrode, power supply, current path or circuit coupling.
- **No stator, coil, AC/travelling-field or harmonic physics.** Only a DC
  imposed field is exercised; slip, phase windings, skin effect, end effects
  of a finite stator and induction-pump torque/slip curves are absent.
- **No permeability map, saturation, yoke or ferromagnetic wall model**;
  \f$\mu_0\f$ is a uniform scalar.
- **No conducting-wall/electrode boundary model in this POC**; insulating
  magnetic walls and Dirichlet \f$b_x\f$ are used. The kernel's
  `paroi_conductrice_magnetique` path is not exercised here.
- **No high-Re / high-Rm, turbulence or Joule-heating energy coupling**; the
  flow is laminar and the mechanical efficiency/power balance is not computed.
- **Limited parameter range.** Only \f$\mathrm{Ha}=2.5,5\f$ at one imposed
  gradient \f$s=0.05\f$; the Hartmann reference with uniform pressure shows
  the cost of removing the analytic outlet profile: at Ha=5 a \f$0.71\%\f$
  (coarse) / \f$0.80\%\f$ (standard) mean-velocity error, \f$2.7\%\f$ profile
  error, a small residual cross-flow \f$\max|u_y|\approx2.1\times10^{-4}\f$
  and \f$b_y\f$ drift \f$\approx0.65\%\f$ (Ha=2.5: \f$8.8\times10^{-5}\f$
  mean error, \f$0.49\%\f$ profile error, \f$1.6\times10^{-4}\f$ cross-flow,
  \f$0.53\%\f$ drift).
- **3D divergence is a coarse-grid post-treatment diagnostic**
  (4×16×4 cells, finite differences of reconstructed current), not a
  convergence study and not a statement of exact discrete solenoidal current.
- **No Shercliff/Hunt conducting-wall or travelling-field scaling
  validation.** The POC checks the conduction-pump scaling and the classical
  pressure-driven Hartmann reference; Shercliff/Hunt scaling requires
  conducting walls, wall conductance ratio and (for Hunt) a transverse field
  with conducting duct walls, none of which is modeled here.
- **No mechanical design, efficiency, losses, NPSH, cavitation, corrosion /
  erosion, thermal management or cost validation.**

## Cost-ranked design note for a real EM pump

The cost figures below are **order-of-magnitude planning classes** (2026 EUR,
not vendor quotes) and depend strongly on flow, head, liquid metal
(Na/NaK vs PbLi), duty cycle and safety class. They are ranked from lowest to
highest expected total cost for a first real pump.

| Rank | Concept | Typical role | Indicative CAPEX | Indicative OPEX / life | TRL / maturity | Fit with current trust-LiMe |
|---:|---|---|---|---|---|---|
| 1 | **Permanent-magnet DC conduction pump** | lab / short-duty NaK or Na, low flow and modest head | Lowest, roughly €5k--€50k for a small unit (magnet, duct, electrodes, DC supply) | Moderate: electrode corrosion/erosion, high-current supply, low--moderate efficiency; periodic electrode replacement | Mature for small liquid-metal loops | **Closest POC analogue** (emulated current sheet), but still missing \f$\sigma\f$/Ohm/electrodes |
| 2 | **DC conduction pump with resistive or superconducting coils** | higher head / larger duct; PbLi or high-field needs | Resistive coil: medium (€50k--€250k); superconducting magnet + cryogenics: high (€250k--€1M+) | Resistive: high coil power; superconducting: cryocooler/auxiliary power and cryogenic maintenance | Mature; superconducting systems niche | Needs the same Ohm/µ/φ missing physics plus magnet field map |
| 3 | **Annular linear induction pump (ALIP)** | continuous Na/NaK circulation in test or nuclear loops; medium flow, moderate head | Medium--high, roughly €100k--€500k incl. 3-phase stator, VFD, cooling | Medium: stator copper losses and cooling; low maintenance (no electrodes/seals); efficiency improves with size | High for alkali metals (nuclear heritage) | **Not modelable yet**: needs AC travelling field, conducting walls, \f$\sigma\f$ and harmonic/circuit model |
| 4 | **Flat / linear induction pump (LIP)** | large-flow liquid-metal loops; PbLi blanket circulation at scale | High, roughly €250k--€1M+ for industrial stator and power electronics | Medium--high: end effects, VFD, cooling; good scalability | High for large liquid-metal systems | **Not modelable yet**: same gaps plus 3D end-effect/travelling-field physics |
| 5 | **Superconducting high-field DC conduction / helical induction** | niche high-head or low-conductivity PbLi applications | Highest: magnet, cryostat, quench protection, facility interfaces | High auxiliary/cryogenic cost; maintenance specialist | Lower deployments, engineering-heavy | Far beyond current module |

### Recommendation and GO/NO-GO

- **Cost-leader for a first physical demonstrator:** a small **permanent-magnet
  DC conduction pump** (rank 1) on a low-melting alkali metal (e.g. NaK) is the
  cheapest credible hardware route and the only concept close to the POC's
  imposed-current caricature. Budget a small test rig plus electrodes and a
  high-current DC supply, and validate head/flow and electrode life before
  scaling.
- **For continuous or blanket-scale duty:** an **ALIP or flat LIP** (ranks 3--4)
  is the mature engineering choice, but neither can be predicted by
  trust-LiMe today; the induction/conduction POC must not be sold as an ALIP
  design capability.

**GO/NO-GO on a larger EM-pump card:**

- **NO-GO** for a larger *predictive design* card that claims to size,
  optimize or guarantee a real EM pump with the current trust-LiMe physics.
  The missing Ohm law (\f$\sigma,\phi\f$), electrode/conduction-wall boundary
  conditions, AC/travelling-field stator model, Joule heating and efficiency
  closure are exactly the physics that determine real pump head, losses and
  cost. The present POC validates only the Lorentz-force + induction plumbing
  and the idealized conduction-pump scalings.
- **CONDITIONAL GO** for a **bounded Phase-1 physics-upgrade card** (weeks to
  a few months, one module/validation workstream) **only if** it is scoped to:
  (1) add \f$\sigma\f$ and an electric-potential \f$\phi\f$ solve with
  \f$J=\sigma(-\nabla\phi+u\times B)\f$ and charge conservation; (2) add
  electrode/conducting-wall boundary conditions and a consistent Joule
  heating/energy path; (3) validate a 2D/3D conduction pump against analytic
  and, if possible, experimental head/flow data; (4) leave AC induction pumps
  explicitly out of scope until a separate stator/travelling-field model is
  funded. If the card cannot include (1)--(3), it should remain a small
  validation/hardware scoping exercise, not a pump-design program.
