"""What the installed hook probe logged: python report.py <state folder>

A hook that started and never arrived was killed. Those of the last ten seconds may still be on their way.
"""
import pathlib, sys, time
from collections import Counter

d = pathlib.Path(sys.argv[1])
rows, seen = [], set()
for l in (d / "log.tsv").read_text().splitlines():
    at, via, dup, id_, event, label, created, main, read, size = l.split("\t")
    if id_ not in seen:
        seen.add(id_)
        rows.append((int(at), via, event, label, int(created), int(main), int(read)))
lost = Counter()
for p in (d / "witness").iterdir():
    event, id_ = p.name.split(".")
    if id_ not in seen and p.stat().st_mtime < time.time() - 10:
        lost[event] += 1
print(f"{len(rows)} events, {(rows[-1][0] - rows[0][0]) / 3.6e9:.1f} h, by label {dict(Counter(r[3] for r in rows))}, "
      f"through the spool {sum(r[1] == 'spool' for r in rows)}, waiting in it {len(list((d / 'spool').glob('*.json')))}")
for e in sorted({r[2] for r in rows} | set(lost)):
    print(f"  {e:20} arrived {sum(r[2] == e for r in rows):5}  started but lost {lost[e]}")
def pct(name, v):
    v.sort()
    print(f"  {name:24} p50 {v[len(v) // 2]:6.1f}  p90 {v[int(len(v) * .9)]:6.1f}  p99 {v[int(len(v) * .99)]:6.1f}  max {v[-1]:6.1f} ms")
http = [r for r in rows if r[1] == "http" and r[4]]
if http:
    pct("created to arrival", [(r[0] - r[4]) / 1000 for r in http])
    pct("  created to main", [(r[5] - r[4]) / 1000 for r in http])
    pct("  waiting for the input", [(r[6] - r[5]) / 1000 for r in http])
    pct("  input read to arrival", [(r[0] - r[6]) / 1000 for r in http])
