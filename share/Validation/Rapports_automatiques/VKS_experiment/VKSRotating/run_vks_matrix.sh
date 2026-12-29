#!/usr/bin/env bash
# P0 VKS baseline hardening matrix (item 61).
# Runs VKSRotating coarse proxy with couplage_fort on/off, dt sweep,
# correction_divergence on/off. Records residuals, divB, energy drift,
# Picard non-convergence. No build performed.
#
# Usage:
#   PRESET=smoke ./run_vks_matrix.sh      # coarse/short smoke (low-cost)
#   PRESET=default ./run_vks_matrix.sh    # full matrix (default)
# Env overrides: TMAX, MESH, DTS, OUT_BASE, TRUST_ROOT, TRUST_ENV, TRUST_EXEC
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
FORM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$FORM_DIR/src"
TEMPLATE="$SRC/vks_cyl_matrix.data"

TRUST_ROOT="${TRUST_ROOT:-/home/matthieu/Development/trust-code}"
TRUST_ENV="${TRUST_ENV:-$TRUST_ROOT/env_TRUST.sh}"
EXEC="${TRUST_EXEC:-$TRUST_ROOT/build/src/TRUST_LiMe/O3_icpc_module_opt/trust-lime_opt}"

# Presets: default (matrix sweep) or smoke (coarse/short, low-cost).
PRESET="${PRESET:-default}"
case "$PRESET" in
  default)
    TMAX="${TMAX:-0.2}"
    MESH="${MESH:-coarse}"
    DTS="${DTS:-0.02 0.01}"
    ;;
  smoke)
    # Coarse/short smoke: minimal matrix for a quick low-RAM check.
    TMAX="${TMAX:-0.02}"
    MESH="${MESH:-coarse}"
    DTS="${DTS:-0.01}"
    ;;
  *)
    echo "Unknown PRESET='$PRESET' (expected: default|smoke)" >&2
    exit 2
    ;;
esac

OUT_BASE="${OUT_BASE:-$FORM_DIR/build/matrix}"
mkdir -p "$OUT_BASE"

if [[ ! -f "$TRUST_ENV" ]]; then
  echo "Missing TRUST env: $TRUST_ENV" >&2
  exit 2
fi
if [[ ! -x "$EXEC" ]]; then
  echo "Missing trust-lime exec: $EXEC" >&2
  echo "Build module first (module_semi_optim/module_optim). No build done by this script." >&2
  exit 2
fi
if [[ ! -f "$TEMPLATE" ]]; then
  echo "Missing template: $TEMPLATE" >&2
  exit 2
fi

# Source TRUST env (env_TRUST.sh may return non-zero under set -e).
set +eu
# shellcheck disable=SC1090
source "$TRUST_ENV"
# Preserve caller-provided extra lib dirs (e.g. local compat shims).
if [[ -n "${EXTRA_LD_LIBRARY_PATH:-}" ]]; then
  export LD_LIBRARY_PATH="$EXTRA_LD_LIBRARY_PATH:${LD_LIBRARY_PATH:-}"
fi
# Ensure python libs needed by trust-lime exec are visible (v1.9.9 env).
if [[ -d "$TRUST_ROOT/exec/python/lib" ]]; then
  export LD_LIBRARY_PATH="$TRUST_ROOT/exec/python/lib:${LD_LIBRARY_PATH:-}"
fi
set -euo pipefail

SUMMARY="$OUT_BASE/summary.csv"
SUMMARY_COMPACT="$OUT_BASE/summary_compact.csv"
echo "preset,case,couplage_fort,correction_divergence,dt,tmax,exit_code,picard_nonconverged_count,last_picard_change,last_picard_tol,divb_max,divb_last,divb_samples,energy_first,energy_last,energy_drift_rel,energy_samples,log" > "$SUMMARY"
echo "preset,case,coup,corr,dt,rc,picard_nonconv,divb_max,divb_last,divb_samples,energy_first,energy_last,energy_drift_rel,energy_samples" > "$SUMMARY_COMPACT"

run_one() {
  local name="$1" coup="$2" corr="$3" dt="$4"
  local cdir="$OUT_BASE/$name"
  rm -rf "$cdir"
  mkdir -p "$cdir"

  local coup_block=""
  if [[ "$coup" == "on" ]]; then
    coup_block=$'        couplage_fort\n        nb_iterations_couplage 8\n        tolerance_couplage 1.e-2'
  fi
  local corr_block=""
  if [[ "$corr" == "on" ]]; then
    # Use iterative GCP/SSOR if direct Cholesky cannot converge.
    corr_block=$'        correction_divergence {\n            methode_correction matricielle_petsc\n            solveur_divergence Petsc cholesky { }\n            frequence_correction 1\n            seuil_divergence 1.e30\n        }'
  fi

  local data="$cdir/case.data"
  TEMPLATE="$TEMPLATE" DATA="$data" MESH="$MESH" TMAX="$TMAX" DT="$dt" \
  COUP_BLOCK="$coup_block" CORR_BLOCK="$corr_block" python3 - <<'PY'
import os
tpl = open(os.environ['TEMPLATE']).read()
repl = {
    "$mesh": os.environ['MESH'],
    "$tmax": os.environ['TMAX'],
    "$dt": os.environ['DT'],
    "$mu": "6.9e-4",
    "$rho": "929",
    "$lambda": "85",
    "$Cp": "1380",
    "$eta": "0.078",
    "$bseed": "1e-4",
    "$omega": "0.1",
    "__COUPLAGE__": os.environ['COUP_BLOCK'],
    "__CORRECTION__": os.environ['CORR_BLOCK'],
}
for k, v in repl.items():
    tpl = tpl.replace(k, v)
open(os.environ['DATA'], 'w').write(tpl)
PY

  # Link mesh into case dir so ../vks_cyl_$mesh.med resolves from case.data location.
  ln -sf "$SRC/vks_cyl_${MESH}.med" "$OUT_BASE/vks_cyl_${MESH}.med"

  local log="$cdir/run.log"
  echo "=== RUN $name (preset=$PRESET coup=$coup corr=$corr dt=$dt tmax=$TMAX mesh=$MESH) ==="
  local rc=0
  (cd "$cdir" && "$EXEC" case.data) > "$log" 2>&1 || rc=$?

  local picard_nonconverged
  picard_nonconverged=$(grep -c "Picard coupling NON-CONVERGED" "$log" || true)
  local last_change last_tol
  last_change=$(grep "relative change =" "$log" | tail -1 | sed -n 's/.*relative change = \([^ ]*\).*/\1/p' || true)
  last_tol=$(grep "relative change =" "$log" | tail -1 | sed -n 's/.*tol=\([^ )]*\).*/\1/p' || true)
  last_change="${last_change:-NA}"
  last_tol="${last_tol:-NA}"

  local divb_max divb_last divb_samples
  divb_max=$(grep "post-correction divergence" "$log" | awk '{for(i=1;i<=NF;i++) if($i=="divergence") print $(i+1)}' | sort -g | tail -1 || true)
  divb_last=$(grep "post-correction divergence" "$log" | awk '{for(i=1;i<=NF;i++) if($i=="divergence") print $(i+1)}' | tail -1 || true)
  divb_samples="NA"
  if [[ -z "${divb_max:-}" ]]; then
    local sfile
    sfile=$(ls "$cdir"/case_SONDE_DIVB.son "$cdir"/*SONDE_DIVB*.son "$cdir"/*sonde_divB*.son 2>/dev/null | head -1 || true)
    if [[ -n "$sfile" ]]; then
      divb_samples=$(awk '!/^#/{n++} END{print n+0}' "$sfile")
      divb_max=$(awk '!/^#/{v=$NF; gsub(/.*\|/,"",v); if(v!=""){v=v+0; if(v<0)v=-v; if(v>m+0)m=v}} END{if(m=="") print "NA"; else print m}' "$sfile")
      divb_last=$(awk '!/^#/{v=$NF; gsub(/.*\|/,"",v); if(v!="") last=v} END{if(last=="") print "NA"; else print last}' "$sfile")
    fi
  else
    # Log gave divergence values; also count sonde samples if present.
    local sfile
    sfile=$(ls "$cdir"/case_SONDE_DIVB.son "$cdir"/*SONDE_DIVB*.son "$cdir"/*sonde_divB*.son 2>/dev/null | head -1 || true)
    if [[ -n "$sfile" ]]; then
      divb_samples=$(awk '!/^#/{n++} END{print n+0}' "$sfile")
      # Prefer the sonde last value as the nonzero-time probe evidence.
      divb_last=$(awk '!/^#/{v=$NF; gsub(/.*\|/,"",v); if(v!="") last=v} END{if(last=="") print "NA"; else print last}' "$sfile")
    fi
  fi
  divb_max="${divb_max:-NA}"
  divb_last="${divb_last:-NA}"

  local efirst elast edrift energy_samples
  local efile
  efile=$(ls "$cdir"/case_SONDE_E.son "$cdir"/*SONDE_E*.son "$cdir"/*sonde_E*.son 2>/dev/null | head -1 || true)
  energy_samples="NA"
  if [[ -n "$efile" ]]; then
    energy_samples=$(awk '!/^#/{n++} END{print n+0}' "$efile")
    efirst=$(awk '!/^#/{v=$2; gsub(/.*\|/,"",v); print v; exit}' "$efile")
    elast=$(awk '!/^#/{v=$2; gsub(/.*\|/,"",v); last=v} END{print last}' "$efile")
    if [[ -n "$efirst" && -n "$elast" ]]; then
      edrift=$(awk -v a="$efirst" -v b="$elast" 'BEGIN{den=(a<0?-a:a); if(den==0) den=1; print (b-a)/den}')
    fi
  fi
  efirst="${efirst:-NA}"
  elast="${elast:-NA}"
  edrift="${edrift:-NA}"

  echo "$PRESET,$name,$coup,$corr,$dt,$TMAX,$rc,$picard_nonconverged,$last_change,$last_tol,$divb_max,$divb_last,$divb_samples,$efirst,$elast,$edrift,$energy_samples,$log" >> "$SUMMARY"
  echo "$PRESET,$name,$coup,$corr,$dt,$rc,$picard_nonconverged,$divb_max,$divb_last,$divb_samples,$efirst,$elast,$edrift,$energy_samples" >> "$SUMMARY_COMPACT"
  echo "  -> rc=$rc picard_nonconverged=$picard_nonconverged divb_max=$divb_max divb_last=$divb_last divb_samples=$divb_samples energy_last=$elast energy_drift=$edrift energy_samples=$energy_samples"
}

for dt in $DTS; do
  dt_tag=$(echo "$dt" | tr '.' 'p')
  run_one "coupOFF_corrOFF_dt${dt_tag}" off off "$dt"
  run_one "coupON_corrOFF_dt${dt_tag}"  on  off "$dt"
  run_one "coupOFF_corrON_dt${dt_tag}"  off on  "$dt"
  run_one "coupON_corrON_dt${dt_tag}"   on  on  "$dt"
done

echo ""
echo "Summary CSV: $SUMMARY"
echo "Compact CSV: $SUMMARY_COMPACT"
echo "preset=$PRESET mesh=$MESH tmax=$TMAX dts=$DTS cases=$(($(wc -l < "$SUMMARY") - 1))"
column -s, -t < "$SUMMARY_COMPACT" 2>/dev/null || cat "$SUMMARY_COMPACT"
