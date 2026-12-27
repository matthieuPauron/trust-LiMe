#!/usr/bin/env python3
"""model-health: check every OpenCode model pin against the live catalog,
and cross-check the agent-team docs model table against the agent pins.

Scans: global opencode.jsonc, ~/.config/opencode/agents/*.md,
<repo>/.opencode/agents/*.md, and <repo>/docs/content/dev_corner/agent_team.md.
Exit 1 if any pin is stale (or, with --strict, if any docs drift exists).
"""
import difflib, os, re, subprocess, sys, glob

HOME = os.path.expanduser("~")
SOURCES = [
    (f"{HOME}/.config/opencode/opencode.jsonc", "any"),
    (f"{HOME}/.config/opencode/agents", "agents"),
    (f"{HOME}/.orca/bots", "agents"),
]
repo = sys.argv[1] if len(sys.argv) > 1 else None
if repo:
    SOURCES.insert(1, (os.path.join(repo, ".opencode/agents"), "agents"))

def catalog():
    try:
        out = subprocess.run(["opencode", "models"], capture_output=True, text=True, timeout=30,
                             env={**os.environ, "PATH": f"{HOME}/.local/bin:{os.environ['PATH']}"})
        return {l.strip() for l in out.stdout.splitlines() if "/" in l}
    except Exception as e:
        sys.exit(f"model-health: cannot list catalog: {e}")

def pins():
    found = []  # (file, label, pin)
    def add(path, m):
        found.append((path, "model", m))
    for src, kind in SOURCES:
        if not src or not os.path.exists(src):
            continue
        files = [src] if os.path.isfile(src) else sorted(glob.glob(src + "/*.md"))
        for f in files:
            try:
                text = open(f, encoding="utf-8", errors="ignore").read()
            except OSError:
                continue
            for m in re.finditer(r'"?model"?\s*[:=]\s*"?([a-z0-9][\w./-]*/[\w./-]+)"?', text):
                add(f, m.group(1))
    return found

def docs_drift(repo):
    """Compare docs/content/dev_corner/agent_team.md role/model table to agent files."""
    doc = os.path.join(repo, "docs/content/dev_corner/agent_team.md")
    if not os.path.exists(doc):
        return 0
    drifts = 0
    for ln, line in enumerate(open(doc, encoding="utf-8", errors="ignore"), 1):
        if not line.lstrip().startswith("|"):
            continue
        cols = [c.strip().strip("`").strip("*") for c in line.strip().strip("|").split("|")]
        if len(cols) < 4:
            continue
        role, model = cols[0], cols[3]
        if "/" not in model or not re.match(r"^(opencode|nvidia|ollama|openai)", model):
            continue
        agent = os.path.join(repo, ".opencode/agents", role + ".md")
        if not os.path.exists(agent):
            print(f"WARN  docs/runtime drift: role '{role}' in agent_team.md:{ln} has no agent file")
            drifts += 1
            continue
        m = re.search(r'^model:\s*([a-z0-9][\w./-]*/[\w./-]+)',
                      open(agent, encoding="utf-8", errors="ignore").read(), re.M)
        actual = m.group(1) if m else "(none)"
        if actual != model:
            print(f"WARN  docs/runtime drift: {role} — docs says {model} "
                  f"(agent_team.md:{ln}), agent says {actual} ({os.path.basename(agent)})")
            drifts += 1
    if drifts:
        print(f"{drifts} docs/runtime drift(s) — agent_team.md is owned by LiMeBOT; hand off the doc fix.")
    return drifts

def main():
    strict = "--strict" in sys.argv
    cat = catalog()
    if not cat:
        sys.exit("model-health: empty catalog (opencode models failed?)")
    stale = 0
    for f, _lab, pin in pins():
        short = pin.split("#")[0]
        base = short[:-5] if short.endswith("-fast") else short  # '-fast' = variant suffix in pins
        ok = pin in cat or short in cat or base in cat or any(c.startswith(base) for c in cat)
        if ok:
            continue
        stale += 1
        same_prov = [c for c in cat if c.split("/")[0] == base.split("/")[0]]
        sugg = (difflib.get_close_matches(base, same_prov or list(cat), n=2, cutoff=0.35)
                or difflib.get_close_matches(base, list(cat), n=2, cutoff=0.3))
        print(f"STALE  {pin}\n   in: {f}\n   try: {', '.join(sugg) or 'no close match — check /best'}")
    total = len(pins())
    drift = docs_drift(repo) if repo else 0
    if stale == 0:
        print(f"OK — {total} pin(s) match the live catalog.")
    else:
        print(f"{stale}/{total} pin(s) stale.")
    return 1 if stale or (strict and drift) else 0

if __name__ == "__main__":
    sys.exit(main())
