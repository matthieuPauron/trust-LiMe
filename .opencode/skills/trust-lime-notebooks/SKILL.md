---
name: trust-LiMe notebooks
description: >
  Author, edit, and run trust-LiMe Jupyter validation notebooks and their .data
  datasets (share/Validation/Rapports_automatiques/): trustutils pipeline
  (addCase/runCases/tablePerf), dataset syntax rules, headless nbconvert run
  recipe, baseline/RULE harness, and the sequential-by-default execution rule
  (with the documented parallel exception). Use when touching any .ipynb or .data
  file, or running validation. Test-tier concepts live in trust-lime-testing.
---

# trust-LiMe notebooks & datasets

The notebook layout follows the official TRUST 1.9.8 pipeline:
`Rapports_automatiques/<Case>/<Case>.ipynb` + `src/*.data`, driven by
`trustutils.run`.

## Validation-case formatting rules (hard requirements)

Four rules, R1–R3 enforced mechanically by
`.opencode/scripts/check-validation.sh` — run it before `/validate` or a manual
validation run (exit 0 = clean). R4 is the design rule that governs how
notebooks are split:

- **R1 — notebook placement.** Every notebook is a *validation form* and lives
  at the form root, following the official TRUST layout
  (`Validation/Rapports_automatiques/<Category>/<FormName>/`):
  `share/Validation/Rapports_automatiques/<Category>/<FormName>/<FormName>.ipynb`
  — the notebook is named after its own folder, and its datasets sit in
  `<FormName>/src/*.data` (never at `MagneticStandalone/<FormName>.ipynb` with
  a shared `src/`). For a simple case that is its own form this reduces to
  `<Case>/<Case>.ipynb`. Never put an `.ipynb` in `src/` (nor deeper;
  `build/` and `.ipynb_checkpoints/` are generated and git-ignored).
- **R4 — one form per notebook.** A notebook holds the cases of **one
  validation form** (its own folder): the baseline dataset plus additional
  runs of that same form — typically its **mesh-convergence scan levels**,
  generated from a template `src/<case>.tpl.data` via
  `run.addCaseFromTemplate(..., excluNR=True)`. Never bundle datasets of
  *different* forms in one notebook: every addCase'd dataset must be local to
  the form (`run.addCase(".", ...)`), and template target directories stay
  inside `build/`. Consequences:
  - one `.ipynb` per form, named after the form
    (`MagneticStandalone/{Diffusion,Advection,…}/`), possibly running the
    same case at several mesh levels;
  - shared code (imports, probe helpers) is duplicated in each notebook —
    keep it small and identical so a reader can run any notebook standalone;
  - the mesh-convergence scan is part of the form's notebook (see
    "Mesh-convergence scan" below) — the baseline case keeps its exact
    dataset, case name, probes and NR identity;
  - a new ASN 28 category does **not** justify a second form in a notebook —
    it justifies a second notebook. A notebook still holds cases of one
    single ASN 28 category.
  - **a 2D form may carry its 3D twin as a second dataset** in the same form
    folder (`MMS_Coupled` runs `mms_coupled.data` + `mms_coupled_3d.data`
    since 2026-10-21, retiring the separate `MagneticCoupled3D/MMS_Coupled3D`
    form). The two ladders are independent, and every case needs its **own**
    build subfolder (`build/<dataset>/<scale>/`) so the partitioned
    `DOM_000*.Zones` cannot collide — see "Mesh-convergence scan" below.
- **R5 — 2D/3D standalone coverage.** Paired forms may share one notebook and
  one `.data` template under `MagneticStandalone/<FormName>/`, with dimension-
  specific mesh, boundaries, vectors, and probes injected by template
  substitutions. This is the pattern for `Advection`, `Diffusion`,
  `ErrorInputs`, `GaussLaw`, `Hartmann1D`, `Invariance`, `Shercliff`,
  `SourceStretching`, `SteadyState`, and `VaryingVelocity`. Keep both dimension ladders and their
  assertions independent in the merged notebook. 3D meshes require
  **`Polyedriser dom` right after `Mailler`** (PolyMAC_MPFA needs polyhedra).
  The dimension-specific `MMS_3D` form remains under `MagneticStandalone3D/`.

- **VEF scheme switching via template substitution.** A single `.data` template
  can target both PolyMAC and VEF by using placeholders for the
  scheme-dependent blocks:
  - `$discretization` -> `Polymac_p0` or `VEFPreP1B`
  - `$mesh_post` -> empty (PolyMAC 2D pave), `Polyedriser dom` (PolyMAC 3D),
    or `Trianguler dom\nVerifierCoin dom { }` (VEF 2D only; VEF 3D hexa
    needs no conversion)
  - `$post_processing` -> the full `Post_processing { ... }` block for PolyMAC,
    empty for VEF (the `operateur_eqn`/`source operateur_eqn` post-processing
    block segfaults at `Solve pb` on VEF)
  The notebook passes the appropriate dict per scheme. Read the post-processing
  block from a helper file or embed as a triple-quoted string.
  See `MagneticTurbulence.ipynb` for the working example.
  The 3D MMS cases are now merged into `MagneticStandalone/MMS/`.
  (The `Case` folder is the ASN 28 category grouping.)
- **R2 — sequential-only datasets (default).** A `.data` file **must not
  contain any TRUST parallelism machinery**: `Decouper`, `Partitionneur`,
  `Partition`, `Partition_tool`, `Scatter`, `Larg_joint`, `Nom_Zones`,
  `zones_name`, nor the `# BEGIN PARTITION #` / `# BEGIN SCATTER #` section
  markers. Keep meshes self-contained in the dataset (`Mailler`/`Pave`), not
  in partitioned files (`*.Zones`). If you copy a kernel dataset as a
  template, strip all parallel machinery before adapting it.
  **Exception:** paths listed in `parallel_ok[]` in `check-validation.sh`
  are allowed to carry the parallel machinery (see "Parallel exception"
  below). Add a path there deliberately — never disable R2/R3 globally.
- **R3 — sequential-only notebooks (default).** Never `case.partition()`, never
  `nbProcs > 1`, never `trust -partition` on the command line.
  **Exception:** the same `parallel_ok[]` paths.

## Execution rule (sequential by default)

**trust-LiMe test cases run sequentially unless explicitly allowlisted.** Always:

- `run.addCase(".", "case.data")` — no `nbProcs`, or `nbProcs=1`
  explicitly; never `case.partition()`.
- Never a processor count on the `trust` command line.

```bash
.opencode/scripts/check-validation.sh   # R1-R4; exit 0 = clean
```

### Parallel exception

A case may run on `N` cores only if its path is listed in `parallel_ok[]` in
`check-validation.sh`. The dataset must then carry the three comment-marker
regions that `trust -partition` toggles (upstream convention, see
`Verification/PolyMAC_MPFA/grad_rot/src/grad_rot.data` in trust-code):

```c
# PARALLEL OK #                       <- rewritten to '# PARALLEL ONLY N #' by make_PAR.data

# BEGIN MESH #                        <- nominal: self-closed, mesh body ACTIVE
Mailler dom { ... }
# END MESH #                          <- PAR: pair becomes a skip region (mesh read from .Zones)

# BEGIN PARTITION                     <- nominal: body commented; DEC: active
Partition dom
{
    Partition_tool metis { nb_parts 2 }
    Larg_joint 2
    zones_name DOM
}
End
END PARTITION #

# BEGIN SCATTER                       <- nominal: inert; PAR: Scatter becomes active
Scatter DOM.Zones dom
END SCATTER #
```

and the notebook:

```python
NB_PROCS = 2
case = run.addCase(".", "case.data", nbProcs=NB_PROCS)
case.partition()      # trust -partition case.data 2 -> PAR_case.data + DOM_000*.Zones
run.runCases()        # trust PAR_case 2
```

Traps:

- After `partition()`, the dataset (and every output file) is named
  `PAR_<case>` — read probes as `read_son(case.dataFileName_, ...)`.
- `#` is a **token-level open/close pair** in the data-file lexer
  (`src/Kernel/Utilitaires/LecFicDiffuse_JDD.cpp`), not a line comment. A
  `# … #` line inside a region that `make_PAR.data` turns into a skip-region
  (the MESH / PARTITION blocks) closes the skip early and desynchronises the
  whole file — use `/* … */` there instead (as upstream `Obstacle.data` does).
- In 3D, `Polyedriser dom` goes **inside** `# BEGIN MESH # … # END MESH #`
  (the polyhedra must come from the pre-partitioned `.Zones`).
- trustutils' *suite* sequential mode is unaffected: `nbProcs` sets the number
  of ranks per case, not suite concurrency.

## Notebook skeleton (trustutils)

```python
from trustutils import run

run.introduction("Author", "date")
run.TRUST_parameters("1.9.8")

run.reset()
run.addCase(".", "my_case.data")          # sequential, no nbProcs
run.printCases()
run.runCases()
run.tablePerf()                           # always the last cell
```

- Use `run.addCaseFromTemplate("case.data", targetDirectory=..., dic={...})`
  for mesh-refinement / parameter sweeps — see "Mesh-convergence scan" below.
- Read results from `run.BUILD_DIRECTORY/<dataset name>/` — never
  hardcode `./build`.

## Mesh-convergence scan (every non-negative form)

Every validation form that actually solves carries a mesh-convergence scan
in its own notebook. The **RULE** governs any notebook edit: an operation is
validated only if the notebook's existing computations reproduce exactly —
enforced by `.opencode/scripts/notebook-baseline.sh execute|compare`
(snapshot → edit → re-run → compare outputs + probe values).

- **Baseline = the coarse scale.** The historical baseline dataset *is* the
  `coarse` entry of the ladder: same case name, same probes, same NR
  identity, same mesh — now instantiated through the same template as the
  other scales instead of a separate `addCase(".")`.
- **One template dataset.** `src/<case>.data` **is** the trustutils
  template: its `Nombre_de_Noeuds` values are Python-`Template` keys
  (`$nx $ny [$nz]`); the `# PARALLEL OK #` and the three
  `# BEGIN MESH/PARTITION/SCATTER` markers are kept verbatim. There is no
  `.tpl.data` twin any more — one data file, substituted per scale.
- **Scale naming.** `coarse` = the baseline mesh, `standard` = cells ×2
  (`nodes N → 2N-1`), `fine` = cells ×4 (`nodes N → 4N-3`), applied to the
  directions the solution varies in (quasi-1D forms refine the active
  direction only; genuinely 3D fields refine everything). Never use
  `L1`/`L2` — they read like the L¹/L² metric spaces.
- **Registration** — the whole Run cell registers the three scales; the
  **same data-file name** runs in every scale (the case name *is* the data
  file name), one build subfolder per scale:

  ```python
  NX0, NY0 = ..., ...                    # baseline node counts (coarse)
  meshes = {
      "coarse":   {"nx": NX0,     "ny": NY0},        # the baseline mesh
      "standard": {"nx": 2*NX0-1, "ny": 2*NY0-1},    # cells x2 -> h/2
      "fine":     {"nx": 4*NX0-3, "ny": 4*NY0-3},    # cells x4 -> h/4
  }
  cases = {}
  for lvl, dic in meshes.items():
      cases[lvl] = run.addCaseFromTemplate(f"{CASE}.data", lvl, dic=dic,
                                           nbProcs=NB_PROCS, excluNR=True)
      cases[lvl].partition()      # one DOM_000*.Zones set PER SCALE DIR
  ```

- **Probes.** Probes land next to their dataset:
  `build/<scale>/PAR_<case>_<sonde>.son` (and
  `build/<Case>/<scale>/…` for the merged multi-case MMS forms), plus the
  build root for plain `addCase(".")` datasets. `read_son()` looks in
  `build/coarse/` (and `build/<Case>/coarse/`) first, then the build root.
  Read the *effective* probe coordinates from the `.son` header
  (`# Temps x= … y= …`) and evaluate the analytic solution there — the
  metric is then mesh-independent; `coarse` reuses the baseline probes
  unchanged.
- **Zones locality.** Every partitioned case must live in its own build
  subfolder: `trust -partition` writes `DOM_000*.Zones` **in the case's
  directory**, and several root-level cases would silently overwrite each
  other's zones (all solves would then run on the *last* partition's mesh —
  the M4 merge-era MMS notebooks shipped with exactly this bug).
- **Output.** A compact table only (scale, nodes, h, error, observed order
  `log2(e_k/e_{k+1})`) before the Computer Performance cell. Assert:
  strict error decrease across scales for analytic-solution forms; error
  below the form's existing tolerance at every scale for invariance /
  machine-zero forms. The observed order is printed, never asserted.
  Negative (`ErrorInputs`) forms get no scan (the abort is
  mesh-independent) — a one-sentence markdown note says so.

### Hard rules (TRUST upstream)

- Never import `matplotlib` or `trustutils.plot` **before** `runCases()`
  — it breaks non-regression extraction. Import them in the analysis
  cells after.
- Custom files produced by a cell need `run.saveFileAccumulator()`.
- For PDF export, embed images as markdown `![](src/fig.png)`, not HTML.
- A notebook must contain cases from **one ASN 28 category** (see
  `trust-lime-testing` skill and `docs/content/test_cases.md`).

### Post-processing API

- Probes: `plot.Graph(...).addPoint(son_file)` / `.addSegment(son_file)`
- Residuals: `.addResidu(dt_ev_file)`
- Probe extraction: `run.extraitCoupe(data_file, probe_name, ...)`
- VisIt/lata: `trustutils.visit` (`showMesh`, `showField`,
  `export_lata_base`) — always guard with `if not
  visit.VisItDisabled():`.

### Probe file placement

After `runCases()`, the individual `.son` probe files are created by TRUST
in `src/` (next to the `.data` file), e.g.:

  `share/Validation/Rapports_automatiques/MagneticStandalone/src/advection_SONDE_X025.son`

The notebook's `read_son()` function expects them in `BUILD_DIRECTORY`:

  `path = f"{BUILD}/{case}_{name}.son"`  →  `/home/.../build/advection_SONDE_X025.son`

Since TRUST does **not** automatically place them there, add this copy step
after `runCases()` and before the analysis cells:

```python
import shutil, pathlib
src_dir = pathlib.Path("src")
build_dir = pathlib.Path(run.BUILD_DIRECTORY)
for son in src_dir.glob(f"*{case}*.son"):
    shutil.copy2(son, build_dir / son.name)
```

Or, alternatively, use `run.extraitCoupe()` to extract probe data programmatically
instead of relying on the `.son` files.

### Non-regression mechanics

Every `addCase`'d case becomes an NR test truncated to 3 timesteps.
Override with `# NB_PAS_DT_MAX n #` inside the `.data`; exclude with
`excluNR=True`. Python `pre_run`/`post_run` callables hook cases (pre_run
participates in NR extraction; post_run doesn't).

## Dataset (.data) syntax gotchas

- Comments are `# ... #` — **opened AND closed**, `#` surrounded by
  blanks. `"# bla"` alone is NOT a comment. `/* ... */` also works;
  `//` does not exist.
- Braces and commas need surrounding whitespace: `Read_MED { ... }`,
  not `Read_MED{...}`.
- Not a programming language — no loops or conditionals.
- Keywords are case-insensitive; object identifiers are case-sensitive.
- `Solve my_problem` is mandatory — without it nothing runs.
- Canonical order: `Dimension` → problem → `Domaine`/`Mailler` →
  discretization object → time scheme → `Associate` → `Discretize` →
  `Read pb { ... }` → `Solve`.
- Medium since 1.9.1: `gravity Uniform_field <dim> gx gy` sits **inside**
  the `Fluide_Incompressible { ... }` block.
- Restart: adding/removing an equation on restart requires `.xyz` saves,
  not `.sauv` (same-equation-set only). Use `resume_last_time binaire`.
- If the dataset rejects `Convection_Diffusion_Magnetic_field` as
  unknown, the module isn't linked/registered — check the build, not the
  syntax.
- Fast syntax examples for any keyword: `trust -search "<keyword>"`.

### 3D twin pitfalls

- `Polyedriser dom` must come right after `Mailler` (PolyMAC needs polyhedra).
- All six boundary faces must be defined in both the NS and magnetic blocks.
- Comment markers: `# BEGIN MESH #` stays closed; `# BEGIN PARTITION` and
  `# BEGIN SCATTER` must stay **open** (no trailing `#`). Never bulk-close
  with a global sed — it activates partitioning and can skip the solve.
- `check-validation.sh` defaults to git-tracked files; use `--all` for new
  untracked forms.
- A dataset with `$nx`/`$ny`/`$nz` placeholders is a template: the notebook
  must use `addCaseFromTemplate(..., dic=...)`, not `addCase(".", ...)`.
- Read probes with `SonFile(path, None)` (single-arg form unsupported), then
  `getEntries()`/`getValues()`; evaluate analytics at effective coordinates
  from the `.son` header.

## Running a notebook (headless)

Must run in the **TRUST Python environment**, not the OpenCode venv.

**The executable MUST be the trust-LiMe module binary**, not the plain TRUST
kernel. trustutils picks its binary from the `$exec` environment variable;
only `env_trust_LiMe.sh` sets it to `trust-lime_opt`. If you run without it,
`$exec` points at the kernel and every case fails with
`PB_MHD is not a recognized keyword`. **Always verify before executing:**

```bash
[ -n "$exec" ] && [[ "$exec" == *trust-lime* ]] || { echo "WRONG exec: $exec"; exit 1; }
```

```bash
source ../trust-code/env_TRUST.sh
source ../trust-code/env_for_python.sh
source ~/Development/venv_trust/bin/activate
source env_trust_LiMe.sh   # REQUIRED — see below
jupyter nbconvert --to notebook --execute \
  --output-dir /tmp/opencode/trust-lime-notebooks \
  share/Validation/Rapports_automatiques/<Case>/<Case>.ipynb
```

Before re-running, clean stale artifacts in the case src/ directory
(`.stop`, `.out`, `.err`, `*.son`, `*.TU`) — a leftover `.stop` stops the
solve early. Use a generous timeout; summarize results; on a cell error
show the traceback and stop.

## PDF export & the repository report

Every form can be exported to PDF and all forms concatenated into a **single
validation report at the trust-LiMe repository root**
(`trust-lime_validation.pdf`). Rule: **never commit per-form PDFs or
the concatenated report** — they are generated artifacts (like `build/`) and
stay untracked.

```bash
# per form: execute, then export to PDF (trustutils plot images are embedded
# already; use markdown "![](…)" not HTML for any custom figure)
jupyter nbconvert --to notebook --execute --output-dir /tmp/opencode/lime_pdf/notebooks <Form>/<Form>.ipynb
jupyter nbconvert --to pdf --output-dir /tmp/opencode/lime_pdf/pdf <executed>.ipynb

# concatenate into one report at the repo root (the runner visits the five
# categories in order — MagneticStandalone, MagneticStandalone3D,
# MagneticCoupled, MagneticCoupled3D, Postraitement_fields — and names each
# per-form PDF <Category>_<FormName>.pdf)
pdfunite /tmp/opencode/lime_pdf/pdf/*.pdf "$repo/trust-lime_validation.pdf"
```

- The full pipeline (execute → PDF → `pdfunite`) is
  `.opencode/scripts/run-validation-pdf.sh` — run it from the repo root with
  the TRUST Python env sourced (see "Running a notebook (headless)"), after
  `check-validation.sh` is green.
- **Inline math in a table cell must close without a space before `$`**
  (write `$\nabla\times b$`, never `$\nabla\times b $`): pandoc mis-parses the
  trailing space, emits the macros in text mode and XeTeX aborts with
  "Missing $ inserted" (first hit by the pre-merge `DivergenceMagnetique`
  form, now part of `Champs2D`).
- The concatenated report is named after the repository
  (`trust-lime_validation.pdf`) and covers every category; add a new category
  to the runner's `cats` list when a form lands there. Negative (diagnostic)
  forms end with a summary print instead of
  `run.tablePerf()` — they run `trust` directly and have no suite; do not add
  `run.tablePerf()` to them (it crashes on `defaultSuite_ == None`).
- Trigger the same pipeline from `.opencode/scripts/after-trust-optim.sh`
  (step 4) so a full optim build ends with the report regenerated.

## Baseline / non-regression (RULE harness)

Notebook operations are gated by the RULE harness:

```bash
.opencode/scripts/notebook-baseline.sh execute <FormName>   # run + record baseline
.opencode/scripts/notebook-baseline.sh compare  <FormName>   # verify unchanged cells
```

Unchanged cells must print identically and baseline probes must be reproduced
exactly. Run the gate before `/validate` (or a manual validation run).

## Running a single case with `trust` (Run_fiche)

For a quick single-case run (no notebook), use the TRUST runner:

```bash
cd share/Validation/Rapports_automatiques/<Category>/<FormName>
source .../env_TRUST.sh  (or use with-trust-env.sh)
$TRUST_ROOT/bin/trust <case>.data 2>&1 | tail -15
```

Or `Run_fiche -export_pdf` for a full PDF. Always source the env first (see
`trust-lime-env` skill) or use `.opencode/scripts/with-trust-env.sh`.

## Reference (upstream)

- https://cea-trust-platform.readthedocs.io/en/v1.9.8/TRUST_Validation.html
- https://cea-trust-platform.readthedocs.io/en/v1.9.8/UserGuide.html
- Datafile-from-scratch and Validation-form tutorials:
  https://cea-trust-platform.readthedocs.io/en/v1.9.8/UserTutorials.html


## Hermes usage

In Hermes there are no OpenCode slash commands. Run the scripts above via the
`terminal` tool (paths are repo-relative), read/edit files with `read_file` /
`patch` / `write_file`, use `execute_code` for bulk checks, and `delegate_task`
for parallel analysis. Heavy builds must pass `.opencode/scripts/check-heavy-build.sh`
and follow the RAM guard in `AGENTS.md`.

## Templating convention (standard practice)

When a value varies across cases in a form (mesh level, tmax, dt, material
properties, boundary-condition toggles, coupling flags), prefer a **single
templated `.data` file** using Python `string.Template` placeholders (`$key`)
over duplicated hardcoded files:

- Template file: `src/<case>.data` (or `src/<case>.tpl.data`) with `$mesh`,
  `$tmax`, `$dt`, `$mu`, ... placeholders.
- Notebook: `run.addCaseFromTemplate("<case>.data", "<mesh>", dic={...},
  nbProcs=..., excluNR=True)`, one call per mesh level / variant, all sharing
  the same template.
- Keep the dictionary (`dic`) in one place in the notebook so a parameter
  change propagates to every case.
- Reserve separate `.data` files only when the *structure* differs (different
  equations, different BC types), not when only values differ.
- Variants that toggle a feature (e.g. coupling on/off, conducting vs
  insulating walls) may be separate templates when the equation/BC structure
  differs, but still templated for mesh/material values.

This keeps mesh-convergence scans and feature toggles DRY and makes a
parameter change a one-line edit.

## Runtime pitfalls

- **Run from the form directory, not `src/`.** `trustutils.run` expects `src/` as a
  subdirectory of the current working directory (`copySrc()` raises "src subdirectory
  not found" otherwise). Invoke notebooks/scripts with cwd = the form folder
  (`.../<FormName>/`), never `.../<FormName>/src/`.
- **`paroi_defilante` cannot be partitioned.** The sequential (DEC) partition step
  does not recognize `paroi_defilante` (module BC not registered in that context), so
  cases with rotating impellers fail at partition. Run them sequentially (`nbProcs=1`,
  skip `case.partition()`) or partition manually. Fixed-wall (`paroi_fixe`) cases
  partition normally.
- **TRUST data-file comments.** Lines beginning with `#` are comments, but comment
  text containing parentheses, pipes, or `$`-placeholders (e.g. `(coarse|medium|fine)`,
  `$mesh`) can be mis-parsed or substituted. Keep comment text plain; put templating
  notes in the notebook or a separate `.md`, not in the `.data` file.
- **VEF/tetra coupling.** `force_lorentz` on tetra meshes requires `dt <= 0.02`
  (`dt = 0.05` diverges with `KSP_DIVERGED_NANORINF`). A fine-mesh `tmax = 2.0`
  run takes ~340 s — schedule as a night task.
- **Keep artifacts.** Never delete `build/`, logs, or `.med`-derived outputs from VKS
  experiments; inspect them manually.

## Field dumping / full 3D output (ParaVis)

TRUST dumps full 3D fields via a `Champs` block inside `Postraitement` (sibling of
`Sondes`, at the `Pb` level). For ParaVis (SALOME's ParaView-based visualizer,
which ships a LATA V2.1 reader plugin), use **LATA format**:

```
Postraitement
{
    Sondes { ... }
    format lata champs binaire dt_post 0.1
    {
        vitesse
        magnetic_field
        pression
    }
}
```

- `dt_post 0.1` dumps every 0.1 s of simulated time (user preference for ParaVis).
- LATA is TRUST's native post-processing format; no conversion needed.
- Fields are written as `<case>.lata.<FIELD>.SOM.dom.<time>` (node-centred) plus
  `<case>.lata` (master index). Open the `.lata` file in ParaVis.
- LML (`format lml`) is for VisIt, not ParaVis — avoid for this workflow.
- Field names are the equation variable names (`vitesse`, `magnetic_field`,
  `pression`); derived MHD fields (`energie_magnetique`, `divergence_magnetique`,
  etc.) are also available. Do not use `elem`/`sommets` qualifiers in LATA mode.
- `dt_post` must be a multiple of the solver's output cadence; too-frequent
  dumping (e.g. every timestep) on fine meshes produces large files.

## Long-running computations (chunking + restart)

When a computation exceeds the process-manager time limit (~2-3 min), split it into chunks and restart from `.sauv` files:

1. **Run chunk 1** (e.g. tmax=40) with adaptive timestep. TRUST saves `PAR_<case>_pb_0000.sauv` and `_0001.sauv` (parallel) at the last adaptive step (e.g. t=40.05, not exactly 40.0).
2. **Restart chunk 2**: create a restart template that uses `Champ_fonc_reprise binaire $sauv_file pb vitesse last_time` (and `magnetic_field`) instead of uniform initial conditions. Set `tinit` to the `.sauv` time (40.05), `tmax` to the next target.
3. **.sauv naming for parallel**: TRUST expects `<case>_pb_<name>_<proc>.sauv` (base name + processor suffix). Copy the pre-run `.sauv` files and rename them to match the restart case name with `_0000`/`_0001` suffixes.
4. **Avoid discontinuities**: the restart chunk's first LATA dump at `t=tinit` is actually the restarted state (from `.sauv` at t=tinit+0.05), not the original computation's value. **Remove the duplicate `t=tinit` files from the restart chunk** before combining — each time step then has a single value.
5. **Combine LATA files**: rename all files to a common prefix, regenerate the `.lata` index with `TEMPS`/`Champ` entries for every available time step (10 decimal places in filenames), fix the case name in the header, and replace `restart.lata` → `lata` in all references.

**Pitfalls:**
- `.sauv` saves at the last adaptive timestep, not exactly at `tmax`. Set `tinit` to the `.sauv` time, not `tmax`.
- `Champ_fonc_reprise` is not bit-exact for velocity (max diff ~1.8e-2 vs original); magnetic field is exact. The discontinuity is avoided by removing duplicate time steps, not by fixing the restart.
- `facsec 1.0` (fixed timestep) would land exactly on `tmax` but is much slower. Prefer adaptive timestep + skip duplicates.

## Mesh and probe notes

- TRUST's bundled libmed is 2.3.6; meshes generated by SALOME 9.x are MED 3.2.0
  and crash at `Read_MED` (SIGFPE). Validate meshes with `medconforme` (SALOME) and
  regenerate in MED 2.x or convert before running. A valid MED file is not
  necessarily TRUST-readable.
- Add experimental probes via a `Postraitement { Sondes { ... } }` block using
  the P1-P5 coordinates from `share/VKS_experiment_data/geometry.json`
  (Monchaux2009). Reference thresholds (dynamo Rm ~31-43) are in
  `share/VKS_experiment_data/dynamo_threshold_saturation.json`.


## Ramp-up stabilization for rotating impellers (`paroi_defilante`)

When a case uses `paroi_defilante` (rotating impeller walls) with two-way MHD
coupling (`force_lorentz` + `vitesse_hydraulique`), starting the impellers at
full speed (e.g. 0.1 rad/s) from rest can trigger `KSP_DIVERGED_NANORINF` on
fine meshes — even with dt ≤ 0.02. The initial transient (sudden velocity
jump) destabilizes the pressure solver.

**Fix:** ramp the impeller speed from 0 to full speed using a smooth profile
in `Champ_Front_Fonc_txyz`:

```
wall_top  paroi_defilante Champ_Front_Fonc_txyz 3 (-0.1*y)*tanh(t/0.1) (0.1*x)*tanh(t/0.1) 0.
```

- `tanh(t/0.1)` ramps from 0 to ~1 over ~0.5 s (adjust the time constant to
  the case's transient scale).
- `Champ_Front_Fonc_txyz` (time-dependent) is required instead of
  `Champ_Front_Fonc_xyz`; `paroi_defilante` accepts both.
- This stabilizes all mesh levels (coarse/medium/fine) at dt=0.02 for the
  conducting-wall variant. Without the ramp, the conducting case diverges on
  fine mesh even at dt=0.0025.

**When to use:** any coupled (`force_lorentz`) case with rotating walls
(`paroi_defilante`) on meshes finer than coarse. For fixed-wall cases
(`paroi_fixe`), no ramp is needed.

## Mesh generation — MED version compatibility (hard requirement)

TRUST's bundled `libmed` is version **2.3.6**. Meshes exported as MED 3.x
(SALOME's default `ExportMED(..., 32, ...)`) crash at `Read_MED` with
`SIGFPE`/`SIGABRT` and are unreadable by TRUST. Always export meshes in a
MED 2.x format compatible with libmed 2.3.6:

- In SALOME `SMESH`, use `mesh.ExportMED(out_file, overwrite, 23, ...)`
  (version `23` = MED 2.3), **not** `32` (MED 3.2).
- Verify readability before committing: run a minimal TRUST case
  (`Read_MED` + `Solve`) or `trust -partition` on the mesh; a SIGFPE at
  `Read_MED` means the MED version is too new.
- `medconforme`/`gmsh` may report the file as valid (they use newer libmed) —
  that does **not** imply TRUST can read it. Always validate with TRUST itself.
- If a mesh must be regenerated, keep the same geometry and mesh sizes; only
  change the ExportMED version argument.

This applies to every `.med` under `share/Validation/.../src/` and
`share/VKS_experiment_data/`.


## Mesh sizes — VKS cylindrical (documented)

| Level | MESH_SIZE | Nodes | Elements |
|---|---|---|---|
| coarse | 0.04 | 85 | 143 |
| medium | 0.02 | 376 | 700 |
| fine | 0.01 | 1477 | 2852 |

Recorded in `share/VKS_experiment_data/mesh_sizes.json`. Regenerate with
SALOME `ExportMED(..., 23, ...)` (MED 2.3) and these sizes. Do not change
sizes without updating the sidecar.


## VKS cylindrical probes (P1-P5)

Probe locations from `share/VKS_experiment_data/geometry.json` (Monchaux2009),
normalized (r/Rc, theta, x/Rc) with R_c=0.206 m:

| Probe | Normalized | Physical (x, y, z) [m] |
|---|---|---|
| P1 | (1, pi/2, 0) | (0, 0.206, 0) |
| P2 | (1, pi/2, 0.53) | (0, 0.206, 0.109) |
| P3 | (0.25, pi/2, -0.53) | (0, 0.0515, -0.109) |
| P4 | (0.25, pi/2, 0.53) | (0, 0.0515, 0.109) |
| P5 | (1, pi, 0) | (-0.206, 0, 0) |

TRUST `Sondes` block syntax (inside `Postraitement`):
```
Sondes { sonde_P1 grav magnetic_field Periode 1e-2 Points 1 0. 0.206 0. ... }
```
Experimental reference data: `share/VKS_experiment_data/` (dimensionless params,
dynamo thresholds Rm~31-43, induction low-Rm, geometry). Pointwise probe
time series are not in the repo; compare via dimensionless thresholds.


## MHD coupling syntax (Pb_MHD / Convection_Diffusion_Magnetic_field)

- `force_lorentz` is a **source term** in `Navier_Stokes_standard` and must be
  written as `sources { force_lorentz { } }` inside that block — never as a
  bare keyword in `Convection_Diffusion_Magnetic_field`.
- `vitesse_hydraulique` is a **bare keyword** (no braces) inside
  `Convection_Diffusion_Magnetic_field`, selecting the solved NS velocity as
  the transporting velocity.
- `Postraitement { Sondes { ... } }` is a **sibling of the equation blocks**
  inside `Read pb { ... }`, never nested inside `Convection_Diffusion_Magnetic_field`.
- Coupling stability on tetra meshes requires `dt_max <= 0.02`; larger dt
  diverges (`KSP_DIVERGED_NANORINF`). Fixed-wall cases are stable at dt=0.01
  on fine meshes; rotating-impeller cases (`paroi_defilante`) diverge on fine
  mesh even at dt=0.0025 — use coarse/medium meshes or reduce impeller speed.


## TRUST data-file comment quirk (hard-won)

- A **leading `#` comment line on line 1** before `dimension 3` can cause
  TRUST to misparse a later `# BEGIN MESH #` marker as the keyword `BEGIN`
  ("BEGIN is not a type"). Symptom: `Error triggered at line 6: BEGIN is not
  a recognized keyword`.
- Fix: put `dimension 3` on line 1, or remove leading descriptive comments.
  Descriptive comments are safe after the mesh block or inside equation blocks.
- This is a TRUST parser quirk, not a syntax error in the comment itself —
  `# this is a comment` on line 2 works fine.


## MHD coupling syntax (TRUST VEF)

- `force_lorentz { }` must be inside a `sources { }` block in
  `Navier_Stokes_standard`, NOT a bare keyword in
  `Convection_Diffusion_Magnetic_field`.
- `vitesse_hydraulique` is a standalone keyword (no braces) in the magnetic
  field block; it tells the magnetic equation to use the solved NS velocity.
- `couplage_fort` + `nb_iterations_couplage N` + `tolerance_couplage 1e-6`
  enable strong Picard coupling (iterated within each timestep).
- `correction_divergence { solveur_divergence Petsc Gmres { precond diag { } }
  frequence_correction 1 seuil_divergence 1e-8 }` goes in the magnetic field
  block (not NS). It projects the magnetic field to be divergence-free.
- `Postraitement { Sondes { ... } }` must be at the `Pb` level (sibling of
  the equation blocks), NOT nested inside `Convection_Diffusion_Magnetic_field`.

## VKS cylindrical — Rm and stability

- Current parameters: omega=0.1 rad/s, R_impeller=0.1545 m, R_c=0.206 m,
  eta=0.078 m²/s → Rm ≈ 0.04 (low-Rm induction regime, well below dynamo
  threshold Rm≈31–43). Pm ≈ 9.5e-6 (sodium-like).
- Stability on fine mesh depends on wall type and coupling:
  - Fixed walls (path 1): stable on all meshes (coarse/medium at dt=0.02,
    fine at dt=0.01).
  - Insulating walls + rotating: stable on medium, diverges on coarse.
  - Conducting walls + rotating: stable on coarse/medium, diverges on fine.
- **Ramp solution**: `Champ_Front_Fonc_txyz` with `tanh(t/0.1)` ramp of
  impeller speed stabilizes all meshes (coarse/medium/fine) at dt=0.02. The
  instantaneous full-speed start causes `KSP_DIVERGED_NANORINF`; the ramp
  avoids the initial transient. See "Ramp-up stabilization" section above.
- dt <= 0.02 required for force_lorentz on tetra meshes (dt=0.05 diverges).


## Boundary layer / local refinement — practical notes

Per-face 2D refinement via the SMESH Python API is **not straightforward**:
`mesh.AddHypothesis(algo, sub_shape)` fails with "hypothesis of the same
dimension is already assigned to this shape" when a global 2D algo exists.
Sub-meshes (`GetSubMesh`) do not expose `Triangle()`. Full boundary layers
require MeshGems (commercial, bundled with SALOME but not in the standard
Python API).

**Working alternatives:** (partitioned inner/outer cylinder mesh via `geom.MakePartition` was tried and abandoned — the conformal interface works but per-region mesh sizes require per-face 2D algos, which conflict with the global 2D algo in SMESH Python API; group assignment also splits boundary faces, requiring careful re-grouping.)

1. **Ramp solution** (recommended): ramp the impeller speed with `tanh(t/0.1)`
   in `Champ_Front_Fonc_txyz` — stabilizes all meshes without mesh changes.
2. **Global refinement**: reduce `MESH_SIZE` everywhere (increases node count
   but avoids the discontinuity issue).
3. **SALOME GUI**: use MeshGems boundary layer algorithms interactively, then
   export as MED 2.3.
4. **Gmsh**: define the geometry in Gmsh with `BoundaryLayer` fields and export
   to MED (requires OpenCASCADE or built-in geometry, which may not support
   cylinders directly).

The uniform mesh + ramp solution is sufficient for the current validation work.


## MHD coupling syntax (`Convection_Diffusion_Magnetic_field`)

- `force_lorentz` goes inside a `sources { force_lorentz { } }` block in
  `Navier_Stokes_standard`, NOT bare in the magnetic field block.
- `vitesse_hydraulique` is a standalone keyword (no braces) in the magnetic
  field block — it makes the magnetic equation use the solved NS velocity.
- `couplage_fort` + `nb_iterations_couplage N` + `tolerance_couplage X` enable
  Picard iteration for the Lorentz-force/velocity coupling.
- `correction_divergence { solveur_divergence Petsc Gmres { precond diag { } } frequence_correction 1 seuil_divergence 1e-8 }`
  goes in the magnetic field block (not NS). Syntax is accepted but may cause
  solver errors on some meshes.
- `vitesse_hydraulique` + `couplage_fort` is the two-way coupling; without
  `couplage_fort`, coupling is single-pass (less stable).

## VKS cylindrical — stability findings

- Rm ≈ 0.04 (low-Rm induction regime), Re ≈ 4300, Pm ≈ 9.5e-6 (sodium-like).
- `paroi_defilante` + coupling diverges on coarse mesh at full speed (initial
  transient). **Ramp solution**: use `Champ_Front_Fonc_txyz` with `tanh(t/0.1)`
  factor to smoothly ramp impeller speed from 0 to 0.1 over ~0.5 s. This
  stabilizes all meshes (coarse/medium/fine) at dt=0.02.
- Fixed-wall coupling (`paroi_fixe`) is stable on all meshes (dt=0.01 on fine).
- Conducting walls (`paroi_conductrice_magnetique`) stable on coarse/medium,
  diverge on fine even at dt=0.0025.
- Insulating walls (`paroi_isolante_magnetique`) diverge on coarse, stable on
  medium at dt=0.01.
- `force_lorentz` requires `dt <= 0.02` on tetra meshes (larger diverges).
- `min()` is NOT available in TRUST's function parser; use `tanh()` for ramps.
