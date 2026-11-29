# The engine lamp scan (code/structlights.cpp, code/structlightrules.h) ported to Python. UNIT is the unit palette as
# (r, g, b) tuples; set it before calling scan(). scan() returns the lamps of a frame: (x, y, r, g, b, count, pixels).
UNIT = None

# ---- the rules (structlightrules.h) ----
def lamp_pixel(index, overlay, glow):
    if index <= 0:
        return None
    R, G, B = UNIT[index]
    hi, lo = max(R, G, B), min(R, G, B)
    ramp = False
    if 16 <= index <= 31:
        if not overlay or glow < 16 or index > glow:
            return None
        lit, ramp = True, True
    else:
        lit = (hi >= 235 and lo >= 200) or (hi >= 240 and hi - lo >= 120)
        if overlay and index >= 240:
            lit, ramp = True, True
    if not lit or hi <= 0:
        return None
    return (R / hi, G / hi, B / hi, hi / 255.0, ramp, (hi - lo) * 2 >= hi)


def patch_limit(overlay, glow):
    return 400 if glow else (120 if overlay else 48)


def scan(frame, overlay, glow, mask=None):
    """Structure_Lamps: returns [(x, y, r, g, b, count)] in frame pixels."""
    w, h, pix = frame['w'], frame['h'], frame['pix']
    if w <= 0 or h <= 0:
        return []
    info = [None] * (w * h)
    cls = [0] * (w * h)
    for i, p in enumerate(pix):
        lp = lamp_pixel(p, overlay, glow) if p else None
        if lp is None and mask is not None and mask[i]:
            R, G, B = UNIT[p]
            hi = max(R, G, B, 1)
            lp = (R / hi, G / hi, B / hi, hi / 255.0, True, (max(R, G, B) - min(R, G, B)) * 2 >= hi)
        if lp:
            info[i] = lp
            cls[i] = 2 if (overlay and lp[5]) else 1
    seen = [False] * (w * h)
    patches = []
    limit = patch_limit(overlay, glow)
    min_px = 1 if overlay else 2
    for s in range(w * h):
        if seen[s] or not cls[s]:
            continue
        pc = cls[s]
        stack = [s]
        seen[s] = True
        P = dict(x=0.0, y=0.0, r=0.0, g=0.0, b=0.0, br=0.0, n=0, ramp=0, pix=[], fl=0)
        while stack:
            a = stack.pop()
            x, y = a % w, a // w
            lp = info[a]
            P['x'] += x; P['y'] += y; P['r'] += lp[0]; P['g'] += lp[1]; P['b'] += lp[2]; P['br'] += lp[3]; P['n'] += 1
            P['ramp'] += 1 if lp[4] else 0
            P['pix'].append(a)
            P['fl'] += 1 if (mask is not None and mask[a] and not lamp_pixel(pix[a], overlay, glow)) else 0
            for nb in ((a - 1) if x > 0 else -1, (a + 1) if x < w - 1 else -1, (a - w) if y > 0 else -1, (a + w) if y < h - 1 else -1):
                if nb >= 0 and not seen[nb] and cls[nb] == pc:
                    seen[nb] = True
                    stack.append(nb)
        ramp_patch = P['ramp'] * 2 >= P['n']
        if P['n'] < min_px or P['n'] > (limit if ramp_patch else 48) or (P['fl'] * 2 >= P['n'] and P['n'] < FLASH_MIN_PATCH):
            continue
        ring = 0.0; rc = 0; rs = 0.0; rsc = 0
        x0, y0 = int(P['x'] / P['n'] + 0.5), int(P['y'] / P['n'] + 0.5)
        span = 2 + P['n'] // 6
        for yy in range(max(0, y0 - span), min(h - 1, y0 + span) + 1):
            for xx in range(max(0, x0 - span), min(w - 1, x0 + span) + 1):
                idx = pix[yy * w + xx]
                if idx == 0 or info[yy * w + xx]:
                    continue
                R, G, B = UNIT[idx]
                hi, lo = max(R, G, B), min(R, G, B)
                ring += hi / 255.0; rc += 1
                if idx < 16 or idx > 31:
                    rs += (hi - lo) / max(hi, 1); rsc += 1
        mean = P['br'] / P['n']
        if not ramp_patch and rc > 0 and ring / rc > 0.62 * mean:
            phi = max(P['r'], P['g'], P['b'], 0.001)
            psat = 1.0 - min(P['r'], P['g'], P['b']) / phi
            rsat = rs / rsc if rsc else 1.0
            if not (overlay and P['n'] >= 3 and psat >= 0.9 and rsat <= 0.3 and ring / rc <= 0.85 * mean):
                continue
        patches.append(P)
    changed = True
    while changed:
        changed = False
        for i in range(len(patches)):
            for j in range(i + 1, len(patches)):
                a, b = patches[i], patches[j]
                dx = a['x'] / a['n'] - b['x'] / b['n']
                dy = a['y'] / a['n'] - b['y'] / b['n']
                if dx * dx + dy * dy <= 81:
                    for k in ('x', 'y', 'r', 'g', 'b', 'br', 'n', 'ramp', 'fl'):
                        a[k] += b[k]
                    a['pix'] = a['pix'] + b['pix']
                    del patches[j]
                    changed = True
                    break
            if changed:
                break
    patches.sort(key=lambda p: -p['br'])
    return [(p['x'] / p['n'], p['y'] / p['n'], p['r'] / p['n'], p['g'] / p['n'], p['b'] / p['n'], p['n'], p['pix']) for p in patches[:8]]




# ---- flashing house-colour lights (Flash_Masks in structlightrules.h) ----
FLASH_MIN_STEP = 4
FLASH_BRIGHT_MAX = 24
FLASH_OFF = 32
FLASH_INPLACE_PERCENT = 60
FLASH_MIN_PATCH = 3
FLASH_FRAME_MAX = 128


def flash_masks(frames):
    """frames: the frames of one animation loop (dicts x,y,w,h,pix). Returns one bytearray mask (w*h, 1 = lit flashing
    house-colour pixel) per frame. A position qualifies when something is drawn there in 60% of the loop and its ramp
    brightness (16 brightest .. 31 darkest) swings by FLASH_MIN_STEP or more, or the ramp pixel comes and goes (off = 32)."""
    n = len(frames)
    masks = [bytearray(f['w'] * f['h']) for f in frames]
    boxes = [f for f in frames if f['w'] > 0 and f['h'] > 0]
    if n < 2 or not boxes:
        return masks
    x0 = min(f['x'] for f in boxes); y0 = min(f['y'] for f in boxes)
    x1 = max(f['x'] + f['w'] for f in boxes); y1 = max(f['y'] + f['h'] for f in boxes)
    cw, ch = x1 - x0, y1 - y0
    if cw > 1024 or ch > 1024:
        return masks
    size = cw * ch
    present = [0] * size; lo = [255] * size; hi = [0] * size
    for f in boxes:
        for yy in range(f['h']):
            row = (f['y'] + yy - y0) * cw + f['x'] - x0
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v:
                    p = row + xx
                    present[p] += 1
                    if 16 <= v <= 31:
                        lo[p] = min(lo[p], v); hi[p] = max(hi[p], v)
    thr = [0] * size
    for p in range(size):
        if present[p] * 100 < n * FLASH_INPLACE_PERCENT or lo[p] > FLASH_BRIGHT_MAX:
            continue
        off = FLASH_OFF if present[p] < n else hi[p]
        step = max(FLASH_MIN_STEP, (off - lo[p]) // 2)
        if off - lo[p] >= FLASH_MIN_STEP:
            thr[p] = off - step
    for fi, f in enumerate(frames):
        for yy in range(f['h']):
            row = (f['y'] + yy - y0) * cw + f['x'] - x0
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if 16 <= v <= 31 and v <= thr[row + xx]:
                    masks[fi][yy * f['w'] + xx] = 1
        if sum(masks[fi]) > FLASH_FRAME_MAX:
            masks[fi] = bytearray(f['w'] * f['h'])
    return masks
