#!/usr/bin/env python3
"""usage-audit: token burn of trust-LiMe / trust-code sessions (read-only DB).

Usage: usage-audit.py [--days N]
Scopes by session directory AND by project (worktree sessions share the
project_id of their parent checkout). Prints per-model and per-session burn
so the planner can price task cards.
"""
import argparse, json, os, sqlite3, time
from collections import defaultdict

DB = os.path.expanduser("~/.local/share/opencode/opencode.db")
SCOPES = ("trust-LiMe", "trust-code", "triocfd")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--days", type=int, default=7)
    a = ap.parse_args()
    t0 = int((time.time() - a.days * 86400) * 1000)

    db = sqlite3.connect(f"file:{DB}?mode=ro", uri=True)
    rows = db.execute(
        "select id,project_id,title,model,directory,tokens_input,tokens_output,"
        "tokens_reasoning,tokens_cache_read,time_updated from session_v2 "
        "where time_updated >= ?", (t0,)).fetchall()

    proj = {r[1] for r in rows if r[4] and any(s in r[4] for s in SCOPES)}
    hit = [r for r in rows if (r[4] and any(s in r[4] for s in SCOPES)) or r[1] in proj]

    # Fallback for session_v2.model IS NULL: the first assistant message records
    # {"model": {"providerID": ..., "id": ...}} even when the session aggregate
    # has no model (other runtimes / inherited-default sessions).
    def session_model(sid):
        r = db.execute(
            "select json_extract(data,'$.model.providerID'), "
            "json_extract(data,'$.model.id') from session_message "
            "where session_id=? and type='assistant' and "
            "json_extract(data,'$.model.id') is not null order by seq limit 1",
            (sid,)).fetchone()
        return f"{r[0]}/{r[1]}" if r and r[0] and r[1] else None

    resolved, recovered = {}, 0
    for r in hit:
        try:
            mj = json.loads(r[3])
            resolved[r[0]] = f"{mj['providerID']}/{mj['id']}"
        except (ValueError, TypeError, KeyError):
            fb = session_model(r[0])
            resolved[r[0]] = fb or r[3] or "(unset)"
            if fb:
                recovered += 1

    by_model, sess = defaultdict(lambda: [0] * 4), []
    tot = [0] * 4
    for (_id, pid, title, model, directory, ti, to, tr, cr, upd) in hit:
        p = resolved[_id]
        v = [ti or 0, to or 0, tr or 0, cr or 0]
        for i in range(4):
            by_model[p][i] += v[i]; tot[i] += v[i]
        sess.append((sum(v), title or "(untitled)", p,
                     time.strftime("%m-%d", time.localtime((upd or 0) / 1000))))

    k = lambda n: f"{n/1000:.0f}k" if n < 1_000_000 else f"{n/1e6:.1f}M"
    print(f"trust-LiMe/trust-code sessions, last {a.days}d: {len(hit)} active"
          + (f" ({recovered} model(s) recovered from assistant messages)" if recovered else ""))
    print(f"{'model':<40}{'in':>8}{'out':>8}{'reason':>8}{'cacheR':>9}")
    for p, v in sorted(by_model.items(), key=lambda x: -sum(x[1])):
        print(f"{p:<40}{k(v[0]):>8}{k(v[1]):>8}{k(v[2]):>8}{k(v[3]):>9}")
    print(f"{'TOTAL':<40}{k(tot[0]):>8}{k(tot[1]):>8}{k(tot[2]):>8}{k(tot[3]):>9}")
    print("\nTop sessions (match these to task cards):")
    for t, title, p, when in sorted(sess, reverse=True)[:10]:
        print(f"  {k(t):>7}  {when}  {title[:44]:<46} {p}")

if __name__ == "__main__":
    main()
