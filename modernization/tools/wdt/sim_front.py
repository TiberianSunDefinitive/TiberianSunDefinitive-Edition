"""Checks the tour front rules against WDTRULES.INI by playing whole cycles.

Mirrors WDT_Seed_Front_Line / WDT_Advance_Front in code/worlddom.cpp. For each
continent it plays the cycle with the player winning every battle, losing every
battle, and winning at random, and reports whether the front ever closes while
both sides still hold ground (it must not) and how many battles a cycle takes.

Usage: python sim_front.py <WDTRULES.INI>
"""
import sys, random, collections
sys.path.insert(0, __import__('os').path.dirname(__file__))
from gen_wdtrules import read_ini

CONTESTED, GDI, NOD = 0, 1, 2

def load(ini, region):
    adj, start = [], []
    for t in range(30):
        s = ini['%s%02d' % (region, t)]
        adj.append([int(v) for v in s['Adjacent'].split(',') if v])
        start.append({'GDI': GDI, 'Nod': NOD, 'Contested': CONTESTED}[s['Start']])
    return adj, start

def advance(owners, adj, captured, winner, front):
    owners[captured] = winner
    loser = NOD if winner == GDI else GDI
    contested = owners.count(CONTESTED)
    for o in adj[captured]:
        if contested >= front: break
        if owners[o] == loser:
            owners[o] = CONTESTED; contested += 1
    if contested == 0:
        for i in range(len(owners)):
            if contested >= front: break
            if owners[i] != loser: continue
            if any(owners[u] == winner for u in adj[i]):
                owners[i] = CONTESTED; contested += 1

def play(adj, start, front, policy, rng):
    owners = list(start); battles = 0
    while CONTESTED in owners:
        t = rng.choice([i for i, o in enumerate(owners) if o == CONTESTED])
        win = policy if policy is not None else rng.random() < 0.5
        advance(owners, adj, t, GDI if win else NOD, front)   # the player is GDI here
        battles += 1
        if battles > 5000: return 'unfinished', battles
    return owners, battles

if __name__ == '__main__':
    ini = read_ini(sys.argv[1])
    front = int(ini['Tour']['FrontSize'])
    rng = random.Random(1)
    ok = True
    for region in ini['Maps'].values():
        adj, start = load(ini, region)
        for a in range(30):
            for b in adj[a]:
                assert a in adj[b], (region, a, b)        # adjacency must be mutual
        for label, policy, runs in (('always win', True, 200), ('always lose', False, 200), ('coin flip', None, 2000)):
            lengths = []; stalled = 0; unfinished = 0
            for _ in range(runs):
                owners, battles = play(adj, start, front, policy, rng)
                if owners == 'unfinished':
                    unfinished += 1          # a long tug of war, not a closed front
                elif GDI in owners and NOD in owners:
                    stalled += 1
                else:
                    lengths.append(battles)
            ok = ok and stalled == 0
            print('%-13s %-11s runs=%d closed-early=%d over-5000=%d battles min/avg/max = %s' % (
                region, label, runs, stalled, unfinished,
                '%d/%.0f/%d' % (min(lengths), sum(lengths) / len(lengths), max(lengths)) if lengths else '-'))
    print('OK' if ok else 'FRONT CAN STALL')
