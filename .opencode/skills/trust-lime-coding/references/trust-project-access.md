# Efficient Access to the TRUST Project

The TRUST kernel is large (the `compile_commands.json` is ~25 MB and module‑unaware), so full‑tree indexing (e.g. clangd) is deliberately disabled on both dev hosts. The following rules capture the fast‑path workflows that keep productiv​ity high.

## Canonical diagnostic loop

After every meaningful edit, run:

```bash
bash .opencode/scripts/syntax-check.sh src/<file>.cpp
```

This reuses the real flags from `compile_commands.json`, runs `g++ -fsyntax-only` with `-std=c++20`, and finishes in seconds. If the file uses module‑local includes, append `EXTRA_CXXFLAGS="-I/path"` to the command.

## Avoid full kernel rebuilds

- **`make module_semi_optim`** — rebuilds only the trust‑Lime module (`-O3`, asserts on). Fast path for code changes.
- **`make module_debug`** — module with debug symbols/asserts (for gdb, valgrind).
- **`UNIT_TEST_SUFFIX`** / **`UNIT_TEST_BUILD_DIR`** — point the unit‑test script at a specific build flavour (`_semi_opt`, `_opt`) so you don’t need the full kernel for arithmetic kernels.

## Symbol and pattern lookup

- Use **`search_files(pattern, target="content")`** (ripgrep‑backed) to locate keywords, `// XD` tags, or C++ symbols without indexing the whole codebase.
- When you need to find where a kernel keyword or class is registered, check `docs/content/dev_corner/kernel_reuse.md` first — it accumulates class choices, keyword‑reading order, and CL compatibility rules.

## Reference

- `docs/content/dev_corner/kernel_reuse.md` (repo root) — kernel class choices, `Champ_Inc_base` transporting‑velocity requirement, field factories, and pointers to exact kernel sources. Append new findings when done.
- `compile_commands.json` — valid flags but not module‑aware; always prefer the syntax‑check loop over re‑indexing.