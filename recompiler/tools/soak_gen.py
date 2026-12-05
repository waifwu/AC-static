# tools/soak_gen.py SEED FRAMES OUT [--f12] [--esc]: a random-key input script for the port (MBR_INPUT).
# Both players' keys and F5 (the pause menu), pressed at random from frame 1300 on. Confirm (N, Z)
# is weighted up so the run gets through menus into matches. ESC (quits) and F12 only on request.
import random, sys
seed, frames, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
r = random.Random(seed)
P1 = ['UP', 'DOWN', 'LEFT', 'RIGHT', 'N', 'M', 'COMMA', 'PERIOD', 'J', 'K']
P2 = ['T', 'G', 'F', 'H', 'Z', 'X', 'C', 'V', 'A', 'S']
keys = P1 * 3 + P2 * 2 + ['N'] * 10 + ['Z'] * 4 + ['F5']
if '--f12' in sys.argv: keys += ['F12']
if '--esc' in sys.argv: keys += ['ESC']
# the run starts in the mode its seed picks: ARCADE, VERSUS, SURVIVAL, PRACTICE or OPTIONS
L = ['1300 press N 6'] + [f'{1500 + 20 * i} press DOWN 6' for i in range(seed % 5)] + ['1700 press N 6']
f = 1800
while f < frames:
    # stretches of busy mashing, of slow menu-like presses, and of nothing at all
    mode = r.choice(['mash', 'mash', 'menu', 'menu', 'idle'])
    end = f + r.randint(200, 1500)
    while f < end and f < frames:
        if mode == 'idle': f = end; break
        k = r.choice(keys)
        d = r.choice([2, 4, 6, 6, 10, 20, 40]) if mode == 'mash' else 6
        L.append(f'{f} press {k} {d}')
        if mode == 'mash' and r.random() < 0.4: L.append(f'{f} press {r.choice(keys)} {d}')
        f += r.randint(3, 14) if mode == 'mash' else r.randint(25, 90)
open(out, 'w').write('\n'.join(L) + '\n')
