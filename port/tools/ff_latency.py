#!/usr/bin/env python3
"""ff_latency.py LOG -- read a ZEL_LAT_LOG file (port/tools/ff_latency.sh) and print, before and after the
fast-forward hold: each tap's key -> step (the first engine step that read a direction) and key -> picture (the
first new picture after that step), the step cadence by second after the release, and how long the presents
blocked.  Lines: "<ms> K <sym> 1" key down, "<ms> S <frame> <dirs> <btns> <turbo> ..." a step's input,
"<ms> P F|H <ms blocked>" a present (F a new picture, H a held one), "<ms> T 0|1" fast-forward, "<ms> G ..." a shop
picture / effect between boundaries."""
import statistics, sys

RIGHT, LEFT = 1073741903, 1073741904
ev = []
for line in open(sys.argv[1]):
    p = line.split()
    if len(p) >= 2:
        ev.append((float(p[0]), p[1], p[2:]))
ton = [t for t, k, a in ev if k == 'T' and a[0] == '1']
toff = [t for t, k, a in ev if k == 'T' and a[0] == '0']
taps = []
for i, (t, k, a) in enumerate(ev):
    if k != 'K' or int(a[0]) not in (RIGHT, LEFT):
        continue
    step = next(((tt, j) for j, (tt, kk, aa) in enumerate(ev[i + 1:], i + 1) if kk == 'S' and int(aa[1], 16)), None)
    if not step:
        continue
    pic = next((tt for tt, kk, aa in ev[step[1] + 1:] if kk == 'P' and aa[0] == 'F'), None)
    if pic is None:
        continue
    phase = 'before' if not ton or t < ton[0] else 'during' if toff and t < toff[0] else 'after'
    taps.append((phase, t, step[0] - t, pic - t))
for ph in ('before', 'after'):
    r = [x for x in taps if x[0] == ph]
    if r:
        print(f"{ph:6}: {len(r):2} taps  key->step mean {statistics.mean(x[2] for x in r):7.1f} max {max(x[2] for x in r):7.1f} ms"
              f"   key->picture mean {statistics.mean(x[3] for x in r):7.1f} max {max(x[3] for x in r):7.1f} ms")
    if ph == 'after':
        for x in r:
            print(f"        {x[1] - toff[0]:7.0f} ms after the release: key->step {x[2]:7.1f}  key->picture {x[3]:7.1f}")
steps = [t for t, k, a in ev if k == 'S']
def cadence(lo, hi):
    d = [b - a for a, b in zip(steps, steps[1:]) if lo <= b < hi]
    return f"{len(d):3} steps, mean {statistics.mean(d):6.1f} ms, longest {max(d):8.1f}" if d else "no step"
pres = [(t, float(a[1])) for t, k, a in ev if k == 'P']
def blocked(lo, hi):
    d = [b for t, b in pres if lo <= t < hi]
    return f"{len(d):4} presents, blocked mean {statistics.mean(d):5.2f} max {max(d):6.2f} ms" if d else "no present"
if ton and toff:
    print(f"before the hold : {cadence(0, ton[0])}   {blocked(0, ton[0])}")
    print(f"during the hold : {cadence(ton[0], toff[0])}   {blocked(ton[0], toff[0])}")
    for s in range(5):
        lo = toff[0] + 1000 * s
        print(f"{s}-{s + 1} s after     : {cadence(lo, lo + 1000)}   {blocked(lo, lo + 1000)}")
