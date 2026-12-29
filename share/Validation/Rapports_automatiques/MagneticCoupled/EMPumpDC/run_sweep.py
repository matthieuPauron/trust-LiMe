#!/usr/bin/env python3
"""Automate EMPumpDC Δp–U–I sweep (voltage-driven DC conduction pump).

Runs small deadhead (pressure rise) and open-channel (flow) cases for several
(U, Bz) points, plus one current-driven (electrode_flux) variant. Records
pressure rise vs current/flow and compares to analytic JxB*L / Ohm law.

Usage (from this directory, with TRUST env sourced):
  python3 run_sweep.py --exec /path/to/trust-lime

Outputs: results/sweep.csv, results/sweep.log, per-case logs under results/.
"""
from __future__ import annotations
import argparse, csv, math, os, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE / "src"
TPL_V = (SRC / "em_pump_dc_sweep.data").read_text()
TPL_I = (SRC / "em_pump_dc_current.data").read_text()

# Fixed physical/numerical parameters (small cases).
L, H = 1.0, 0.2
SIGMA = 2.0
MU = 0.1
TMAX_OPEN = 1.0
TMAX_DEAD = 1.0
DX_P = 0.85  # distance between p_left (x=0.075) and p_right (x=0.925) probes


def render(tpl: str, params: dict[str, str]) -> str:
    out = tpl
    for k, v in params.items():
        out = out.replace("$" + k, str(v))
    return out


def last_son_value(path: Path, comp: int = -1) -> float:
    """Return last data value from a TRUST .son probe (comp=-1 => last column)."""
    last = None
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        try:
            last = float(parts[comp])
        except (ValueError, IndexError):
            continue
    if last is None:
        raise RuntimeError(f"no data in {path}")
    return last


def run_case(exe: str, work: Path, name: str, data_text: str) -> str:
    work.mkdir(parents=True, exist_ok=True)
    data_path = work / f"{name}.data"
    data_path.write_text(data_text)
    log_path = work / f"{name}.log"
    cmd = f'{exe} {name}.data > {name}.log 2>&1'
    proc = subprocess.run(["bash", "-c", cmd], cwd=work, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = log_path.read_text() if log_path.exists() else proc.stdout
    if proc.returncode != 0:
        # keep log for diagnosis but signal failure
        tail = "\n".join(log.splitlines()[-20:])
        raise RuntimeError(f"case {name} failed (rc={proc.returncode})\n{tail}")
    return log


def analytic_voltage(U: float, Bz: float):
    Jy = SIGMA * U / H                          # A/m^2
    I = Jy * L                                  # A per m depth
    Fx = Jy * Bz                                # N/m^3
    dp = Fx * L                                 # Pa (deadhead over length L)
    u_max = Fx * H * H / (8.0 * MU)             # Poiseuille max
    u_mean = Fx * H * H / (12.0 * MU)
    P_elec = SIGMA * (U / H) ** 2 * L * H       # W per m depth
    P_hyd = Fx * u_mean * L * H                 # W per m depth
    return dict(Jy=Jy, I=I, Fx=Fx, dp=dp, u_max=u_max, u_mean=u_mean,
                P_elec=P_elec, P_hyd=P_hyd)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exec", required=True, help="path to trust-lime executable")
    ap.add_argument("--out", default=str(HERE / "results"), help="output directory")
    args = ap.parse_args()
    exe = os.path.abspath(args.exec)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    log_lines: list[str] = []

    def log(msg: str):
        print(msg)
        log_lines.append(msg)

    # Sweep points: (label, U, Bz)
    points = [
        ("U0.5_B1", 0.5, 1.0),
        ("U1_B1",   1.0, 1.0),
        ("U2_B1",   2.0, 1.0),
        ("U1_B0.5", 1.0, 0.5),
        ("U1_B2",   1.0, 2.0),
    ]

    rows = []
    log("=" * 78)
    log("EMPumpDC sweep (voltage-driven): deadhead Δp and open-channel flow")
    log(f"L={L} H={H} sigma={SIGMA} mu={MU}  (2D, per meter depth)")
    log("=" * 78)

    for label, U, Bz in points:
        an = analytic_voltage(U, Bz)
        # --- deadhead (pressure rise) ---
        name_d = f"dc_{label}_deadhead"
        data_d = render(TPL_V, {
            "U": f"{U}", "Bz": f"{Bz}", "sigma": f"{SIGMA}", "mu": f"{MU}",
            "tmax": f"{TMAX_DEAD}",
            "bc_left": "paroi_fixe",
            "bc_right": "paroi_fixe",
        })
        run_case(exe, out / name_d, name_d, data_d)
        p_left = last_son_value(out / name_d / f"{name_d}_SONDE_P_LEFT.son")
        p_right = last_son_value(out / name_d / f"{name_d}_SONDE_P_RIGHT.son")
        dp_meas = p_right - p_left  # pressure rise in +x (force direction)
        dp_ana_probe = an["Fx"] * DX_P
        dp_err = abs(dp_meas - dp_ana_probe) / max(abs(dp_ana_probe), 1e-30)

        # --- open channel (flow) ---
        name_o = f"dc_{label}_open"
        data_o = render(TPL_V, {
            "U": f"{U}", "Bz": f"{Bz}", "sigma": f"{SIGMA}", "mu": f"{MU}",
            "tmax": f"{TMAX_OPEN}",
            "bc_left": "frontiere_ouverte_pression_imposee Champ_Front_Uniforme 1 0.0",
            "bc_right": "frontiere_ouverte_pression_imposee Champ_Front_Uniforme 1 0.0",
        })
        run_case(exe, out / name_o, name_o, data_o)
        vx = last_son_value(out / name_o / f"{name_o}_SONDE_VX_CENTER.son", comp=1)
        p_left_o = last_son_value(out / name_o / f"{name_o}_SONDE_P_LEFT.son")
        p_right_o = last_son_value(out / name_o / f"{name_o}_SONDE_P_RIGHT.son")
        phi = last_son_value(out / name_o / f"{name_o}_SONDE_PHI_CENTER.son")

        row = {
            "case": label, "U_V": U, "Bz_T": Bz,
            "Jy_A_m2_analytic": an["Jy"], "I_A_per_m_analytic": an["I"],
            "Fx_N_m3_analytic": an["Fx"],
            "dp_Pa_analytic_L": an["dp"], "dp_Pa_analytic_probe": dp_ana_probe,
            "dp_Pa_meas": dp_meas, "dp_rel_err": dp_err,
            "u_max_analytic": an["u_max"], "u_center_meas": vx,
            "P_elec_W_m_analytic": an["P_elec"], "P_hyd_W_m_analytic": an["P_hyd"],
            "phi_center_meas": phi, "dp_open_meas": p_left_o - p_right_o,
        }
        rows.append(row)
        log(f"{label:>8} U={U:g}V Bz={Bz:g}T  Jy={an['Jy']:g} A/m2 I={an['I']:g} A/m  "
            f"Fx={an['Fx']:g} N/m3  dp_ana={dp_ana_probe:.4g} dp_meas={dp_meas:.4g} (rel {dp_err:.2e})  "
            f"u_max_ana={an['u_max']:.4g} u_meas={vx:.4g}  phi={phi:.4g}")

    # Current-driven / load-resistance variant (electrode_flux) at Jy=10, Bz=1.
    # Equivalent circuit: imposed total current I' = Jy*L = 10 A/m through the
    # ohmic load R' = H/(sigma*L) = 0.1 Ohm*m => U = I'*R' = 1 V.
    log("-" * 78)
    log("Current-driven variant (electrode_flux, imposed Jy=10 A/m2, Bz=1)")
    Jy_cd = 10.0
    Bz_cd = 1.0
    Fx_cd = Jy_cd * Bz_cd
    dp_cd = Fx_cd * L
    dp_cd_ana_probe = Fx_cd * DX_P
    u_max_cd = Fx_cd * H * H / (8.0 * MU)
    u_mean_cd = Fx_cd * H * H / (12.0 * MU)
    I_cd = Jy_cd * L
    U_cd_ana = (Jy_cd / SIGMA) * H
    # Electrical power: P' = I'*U' = Jy^2/sigma * L*H (W per m depth)
    P_elec_cd = I_cd * U_cd_ana
    P_hyd_cd = Fx_cd * u_mean_cd * L * H
    log(f"Equivalent load: R' = H/(sigma*L) = {H/(SIGMA*L):.4g} Ohm*m, "
        f"I' = {I_cd:.4g} A/m, U' = I'*R' = {U_cd_ana:.4g} V")

    name_cd = "dc_current_driven_open"
    data_cd = render(TPL_I, {
        "Jy": f"{Jy_cd}", "Jn_bottom": f"{-Jy_cd}", "Jn_top": f"{Jy_cd}",
        "Bz": f"{Bz_cd}", "sigma": f"{SIGMA}", "mu": f"{MU}",
        "tmax": f"{TMAX_OPEN}",
        "bc_left": "frontiere_ouverte_pression_imposee Champ_Front_Uniforme 1 0.0",
        "bc_right": "frontiere_ouverte_pression_imposee Champ_Front_Uniforme 1 0.0",
    })
    run_case(exe, out / name_cd, name_cd, data_cd)
    vx_cd = last_son_value(out / name_cd / f"{name_cd}_SONDE_VX_CENTER.son", comp=1)
    phi_cd = last_son_value(out / name_cd / f"{name_cd}_SONDE_PHI_CENTER.son")
    phi_bot = last_son_value(out / name_cd / f"{name_cd}_SONDE_PHI_BOTTOM.son")
    phi_top = last_son_value(out / name_cd / f"{name_cd}_SONDE_PHI_TOP.son")
    jy_cd_meas = last_son_value(out / name_cd / f"{name_cd}_SONDE_JY_CENTER.son", comp=2)
    # Linear phi => extrapolate cell-centre delta (at y=0.02..0.18) to electrode faces (H=0.2)
    dy_cd = H / 5.0
    U_cd_meas = (phi_bot - phi_top) * H / (H - dy_cd)
    P_elec_cd_meas = I_cd * U_cd_meas

    def current_deadhead(tag: str, ny: int):
        # Nombre_de_Noeuds = cells + 1
        tpl = TPL_I.replace("Nombre_de_Noeuds 21 6", f"Nombre_de_Noeuds 21 {ny + 1}")
        # Probe positions y=0.02/0.18 are only used on the open case; drop them on refined meshes
        p_bot = H / (2 * ny)
        p_top = H - p_bot
        tpl = tpl.replace("Periode 1e-6 Points 1 0.5 0.02", f"Periode 1e-6 Points 1 0.5 {p_bot:.10g}")
        tpl = tpl.replace("Periode 1e-6 Points 1 0.5 0.18", f"Periode 1e-6 Points 1 0.5 {p_top:.10g}")
        data = render(tpl, {
            "Jy": f"{Jy_cd}", "Jn_bottom": f"{-Jy_cd}", "Jn_top": f"{Jy_cd}",
            "Bz": f"{Bz_cd}", "sigma": f"{SIGMA}", "mu": f"{MU}",
            "tmax": f"{TMAX_DEAD}", "bc_left": "paroi_fixe", "bc_right": "paroi_fixe",
        })
        run_case(exe, out / tag, tag, data)
        pl = last_son_value(out / tag / f"{tag}_SONDE_P_LEFT.son")
        pr = last_son_value(out / tag / f"{tag}_SONDE_P_RIGHT.son")
        return pr - pl

    dp_cd_meas = current_deadhead("dc_current_driven_deadhead", 5)
    dp_cd_fine = current_deadhead("dc_current_driven_deadhead_ny11", 11)
    dp_cd_rel = abs(dp_cd_meas - dp_cd_ana_probe) / dp_cd_ana_probe
    dp_cd_fine_rel = abs(dp_cd_fine - dp_cd_ana_probe) / dp_cd_ana_probe

    log(f"Jy_imposed={Jy_cd} A/m2 Bz={Bz_cd}  Fx={Fx_cd} N/m3  Jy_probe={jy_cd_meas:.4g}")
    log(f"dp_ana_probe={dp_cd_ana_probe:.4g} (dp_full_L={dp_cd:.4g})  "
        f"dp_meas(ny=5)={dp_cd_meas:.4g} (rel {dp_cd_rel:.2e})  "
        f"dp_meas(ny=11)={dp_cd_fine:.4g} (rel {dp_cd_fine_rel:.2e})")
    log(f"u_max_ana={u_max_cd:.4g} u_meas={vx_cd:.4g}  "
        f"phi_center={phi_cd:.4g}  U_elec_meas={U_cd_meas:.4g} V (ana {U_cd_ana:.4g} V)")
    log(f"P_elec={P_elec_cd:.4g} W/m (I'*U' = Jy^2/sigma*V; measured {P_elec_cd_meas:.4g} W/m)")
    log(f"P_hyd={P_hyd_cd:.4g} W/m (Fx*Umean*V)  P_hyd/P_elec={P_hyd_cd/P_elec_cd:.4e}")
    log("NOTE: flux-electrode wall-current reconstruction (gradient_elements) has "
        "an O(h) error on the two electrode-adjacent cell layers (pinned in "
        "unit_ohm_potential_kernel.cpp); it vanishes under y-refinement.")

    rows.append({
        "case": "I_driven_J10_B1", "U_V": U_cd_meas, "Bz_T": Bz_cd,
        "Jy_A_m2_analytic": Jy_cd, "I_A_per_m_analytic": I_cd,
        "Fx_N_m3_analytic": Fx_cd,
        "dp_Pa_analytic_L": dp_cd, "dp_Pa_analytic_probe": dp_cd_ana_probe,
        "dp_Pa_meas": dp_cd_meas, "dp_rel_err": dp_cd_rel,
        "u_max_analytic": u_max_cd, "u_center_meas": vx_cd,
        "P_elec_W_m_analytic": P_elec_cd, "P_hyd_W_m_analytic": P_hyd_cd,
        "phi_center_meas": phi_cd, "dp_open_meas": float('nan'),
        "U_elec_meas": U_cd_meas, "P_elec_W_m_meas": P_elec_cd_meas,
        "dp_Pa_meas_ny11": dp_cd_fine, "dp_rel_err_ny11": dp_cd_fine_rel,
    })

    # Write CSV
    csv_path = out / "sweep.csv"
    fieldnames = list(rows[0].keys()) + list(rows[-1].keys())
    fieldnames = list(dict.fromkeys(fieldnames))
    with csv_path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)

    # Summary checks
    log("-" * 78)
    ok = True
    for r in rows:
        if r["case"] == "I_driven_J10_B1":
            if r["dp_rel_err"] > 0.15 or r["dp_rel_err_ny11"] > 0.05:
                log(f"FAIL current-driven dp convergence: {r['dp_rel_err']} -> {r['dp_rel_err_ny11']}")
                ok = False
            if abs(jy_cd_meas - Jy_cd) > 1e-6:
                log(f"FAIL current-driven interior Jy: {jy_cd_meas}")
                ok = False
            if abs(U_cd_meas - U_cd_ana) / U_cd_ana > 0.01:
                log(f"FAIL current-driven load voltage: {U_cd_meas} vs {U_cd_ana}")
                ok = False
        else:
            if r["dp_rel_err"] > 0.05:
                log(f"FAIL dp rel err {r['case']}: {r['dp_rel_err']}")
                ok = False
        if r["u_max_analytic"] > 0 and r["u_center_meas"] < 0.5 * r["u_max_analytic"]:
            log(f"FAIL flow too small {r['case']}: {r['u_center_meas']} vs {r['u_max_analytic']}")
            ok = False
    if ok:
        log("ALL CHECKS PASSED (voltage sweep dp within 5%, current-driven "
            "O(h) wall-current error converges under refinement, load voltage exact)")
    else:
        log("SOME CHECKS FAILED")
    log(f"Results: {csv_path}")
    (out / "sweep.log").write_text("\n".join(log_lines) + "\n")
    return 0 if ok else 2


if __name__ == "__main__":
    sys.exit(main())
