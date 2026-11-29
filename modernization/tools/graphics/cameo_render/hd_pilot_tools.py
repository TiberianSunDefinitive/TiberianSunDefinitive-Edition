"""hd_pilot_tools -- input preparation, subject drift measurement, downsampling, and proof sheets for the HD cameo pilot."""
import os, sys, json
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cameolib as cl, themes, specs, cutout, fullset_spr as fs, post

GAME_HD = os.path.join(cl.GFX, '_cameo_study', 'hd')
ARCHIVE = os.path.join(cl.GFX, '_cameo_study', 'archive')
WIKI = os.path.join(cl.GFX, '_cameo_study', 'wiki')
CAND = os.path.join(cl.OUT, '_cand')

W, H = 256, 192
W8, H8 = 512, 384

PILOT_CAMEOS = [
    'SMCHICON',  # 1. Wolverine
    'MMCHICON',  # 2. Titan
    'WEAPICON',  # 3. GDI War Factory
    'BRRKICON',  # 4. GDI Barracks
    'IONCICON',  # 5. Ion Cannon
    'MLTIICON',  # 6. Multi-Missile (Nod SW)
    'ORCAICON',  # 7. Orca Fighter
    'PROICON',   # 8. Banshee
    'E1ICON',    # 9. Light Infantry
    'CYBIICON',  # 10. Cyborg
    'GOSTICON',  # 11. Ghost Stalker
    'LPSTICON',  # 12. Mobile Sensor Array (deployed)
    'HANDICON',  # 13. Hand of Nod
    'TICKICON',  # 14. Tick Tank
    'TWR1ICON',  # 15. Vulcan Cannon upgrade
    'WALLICON',  # 16. GDI Concrete Wall section
]

LABELS = {
    'SMCHICON': 'Wolverine',
    'MMCHICON': 'Titan',
    'WEAPICON': 'GDI War Factory',
    'BRRKICON': 'GDI Barracks',
    'IONCICON': 'Ion Cannon (SW)',
    'MLTIICON': 'Multi-Missile (Nod SW)',
    'ORCAICON': 'Orca Fighter',
    'PROICON':  'Banshee',
    'E1ICON':   'Light Infantry',
    'CYBIICON': 'Cyborg',
    'GOSTICON': 'Ghost Stalker',
    'LPSTICON': 'Mobile Sensor Array (deployed)',
    'HANDICON': 'Hand of Nod',
    'TICKICON': 'Tick Tank',
    'TWR1ICON': 'Vulcan Cannon Upgrade',
    'WALLICON': 'Concrete Wall Section',
}

SKY_CAMEOS = {'ORCAICON', 'PROICON'}


def theme_kind(cam):
    return specs.THEME[cam], ('sky' if cam in SKY_CAMEOS else 'ground')


def make_backdrop_256(theme, kind):
    bg, hz = themes.make(theme, kind, W, H)
    return Image.fromarray(np.clip(bg, 0, 255).astype(np.uint8)), hz


def make_backdrop_512(theme, kind):
    im, _ = make_backdrop_256(theme, kind)
    return im.resize((W8, H8), Image.LANCZOS)


def _render_custom_sprite(cam, layers, side='GDI'):
    theme, kind = theme_kind(cam)
    bg, hz = themes.make(theme, kind, W, H)
    cv, _ = fs.compose_layers(layers, side)
    a = cv[..., 3]
    ys, xs = np.nonzero(a > 0.05)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    big = cv[y0:y1, x0:x1]
    f = max(1.0, min(0.84 * W / (x1 - x0), 0.80 * H / (y1 - y0)))
    f = min(f, 12.0)
    up, _ = fs.pixel_scale(big, f, 0.32)
    left = int(round(0.5 * W - up.shape[1] / 2))
    top = int(round(0.88 * H - up.shape[0]))
    sub, _ = fs.paste(up, left, top)
    img, _ = fs.composite(sub, None, bg, hz)
    return Image.fromarray(img)


def prepare_inputs(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    # 1. Backdrops at 512x384
    for th in ('gdi', 'nod', 'forgotten'):
        for kd in ('ground', 'sky'):
            make_backdrop_512(th, kd).save(os.path.join(out_dir, f'bg_{th}_{kd}.png'))

    # 2. Originals at 8x nearest (512x384) and detail references
    manifest = {}
    for cam in PILOT_CAMEOS:
        th, kd = theme_kind(cam)
        orig_path = os.path.join(out_dir, f'{cam}_orig8x.png')
        cl.orig_cameo(cam).resize((W8, H8), Image.NEAREST).save(orig_path)
        bg_path = os.path.join(out_dir, f'bg_{th}_{kd}.png')

        ref_path = os.path.join(out_dir, f'{cam}_ref.png')
        ref_desc = None
        if cam == 'SMCHICON':
            im = Image.open(os.path.join(ARCHIVE, 'hirezfir.tga')).convert('RGB')
            im.crop((140, 0, 1100, 720)).save(ref_path)
            ref_desc = 'cybergooch: archive/hirezfir.tga (crop 140,0,960,720)'
        elif cam == 'MMCHICON':
            im = Image.open(os.path.join(ARCHIVE, 'hi_res_titans.jpg')).convert('RGB')
            im.crop((60, 80, 1500, 1680)).save(ref_path)
            ref_desc = 'cybergooch: archive/hi_res_titans.jpg (crop 60,80,1440,1600)'
        elif cam == 'WEAPICON':
            im = Image.open(os.path.join(ARCHIVE, 'davepotter_GDIW0001.jpg')).convert('RGB')
            im.crop((60, 35, 580, 425)).save(ref_path)
            ref_desc = 'cybergooch: archive/davepotter_GDIW0001.jpg (crop 60,35,520,390)'
        elif cam == 'BRRKICON':
            im = Image.open(os.path.join(ARCHIVE, 'davepotter_GDIB0001.jpg')).convert('RGB')
            im.crop((40, 20, 600, 440)).save(ref_path)
            ref_desc = 'cybergooch: archive/davepotter_GDIB0001.jpg (crop 40,20,560,420)'
        elif cam == 'ORCAICON':
            im = Image.open(os.path.join(WIKI, 'Orca Fighter 3.jpg')).convert('RGB')
            im.crop((40, 60, 40 + 560, 60 + 420)).save(ref_path)
            ref_desc = 'wiki/Orca Fighter 3.jpg (crop 40,60,560,420 - no Orca Fighter on cybergooch)'
        elif cam == 'PROICON':
            im = Image.open(os.path.join(WIKI, 'TS Banshee render.jpg')).convert('RGB')
            im.crop((80, 40, 80 + 880, 40 + 660)).save(ref_path)
            ref_desc = 'wiki/TS Banshee render.jpg (crop 80,40,880,660 - no Banshee on cybergooch)'
        elif cam == 'E1ICON':
            im = Image.open(os.path.join(WIKI, 'LightInfantryGDI CC2 Cine2.jpg')).convert('RGB')
            im.crop((540, 150, 795, 420)).save(ref_path)
            ref_desc = 'wiki/LightInfantryGDI CC2 Cine2.jpg (crop 540,150,255,270 - cybergooch has NodTrooper only)'
        elif cam == 'CYBIICON':
            im = Image.open(os.path.join(ARCHIVE, 'cy_01.jpg')).convert('RGB')
            im.crop((90, 15, 90 + 480, 15 + 360)).save(ref_path)
            ref_desc = 'cybergooch: archive/cy_01.jpg (crop 90,15,480,360)'
        elif cam == 'LPSTICON':
            im = Image.open(os.path.join(ARCHIVE, 'hi_res_msa.jpg')).convert('RGB')
            im.crop((0, 0, 1100, 1340)).save(ref_path)
            ref_desc = 'cybergooch: archive/hi_res_msa.jpg (crop 0,0,1100,1340 - left deployed MSA)'
        elif cam == 'HANDICON':
            im = Image.open(os.path.join(ARCHIVE, 'NodBarracks.jpg')).convert('RGB')
            im.crop((70, 20, 560, 380)).save(ref_path)
            ref_desc = 'cybergooch: archive/NodBarracks.jpg (crop 70,20,490,360)'
        elif cam == 'TICKICON':
            im = Image.open(os.path.join(CAND, 'TICKICON_vox.png')).convert('RGB')
            im.save(ref_path)
            ref_desc = 'render_own/_cand/TICKICON_vox.png (no Tick Tank on cybergooch)'
        elif cam == 'TWR1ICON':
            im = Image.open(os.path.join(WIKI, 'Componet towers combinedimage.jpg')).convert('RGB')
            im.crop((0, 10, 240, 190)).save(ref_path)
            ref_desc = 'wiki/Componet towers combinedimage.jpg (crop 0,10,240,180 - no tower upgrade on cybergooch)'
        elif cam == 'WALLICON':
            layers = [
                dict(shp=os.path.join(cl.GFX, 'buildings', 'GAWALL', 'GAWALL.SHP'), frame=5),
            ]
            _render_custom_sprite(cam, layers, side='GDI').save(ref_path)
            ref_desc = 'GAWALL frame 5 diagonal concrete wall sprite (no wall on cybergooch)'
        else:
            ref_path = None
            ref_desc = 'None'

        manifest[cam] = dict(
            label=LABELS[cam],
            theme=th,
            kind=kd,
            orig=orig_path,
            ref=ref_path,
            ref_desc=ref_desc,
            bg=bg_path,
        )
    with open(os.path.join(out_dir, 'manifest.json'), 'w') as f:
        json.dump(manifest, f, indent=2)
    return manifest


def orig_subject_mask_256(cam):
    """4x nearest upscale of cleaned original subject mask -> (192, 256) bool mask."""
    from origmask import _components, _dil, _ero, fill_holes
    if cam in ('ORCAICON', 'PROICON'):
        a_orca = np.array(cl.orig_cameo('ORCAICON')).astype(np.float32)
        a_pro = np.array(cl.orig_cameo('PROICON')).astype(np.float32)
        diff = np.abs(a_orca - a_pro).sum(axis=2)
        a = a_orca if cam == 'ORCAICON' else a_pro
        mx = a.max(2); mn = a.min(2)
        sat = (mx - mn) / np.maximum(mx, 1.0)
        if cam == 'ORCAICON':
            # Orca: gold/tan fuselage + dark cockpit, differing from Banshee's sky/rock backdrop
            fg = (diff > 28.0) & ((sat > 0.20) | (a.mean(2) < 38.0))
        else:
            # Banshee: red wings + dark/metallic grey fuselage, differing from Orca's sky/rock backdrop
            fg = (diff > 28.0) & ((a[..., 0] > a[..., 2] + 15.0) | (a.mean(2) < 62.0) | (sat > 0.18))
            # Also exclude dark rock band at top/bottom corners outside aircraft
            fg[:8, :] = False
            fg[43:, :] = False
        lab, sizes = _components(fg)
        if len(sizes) > 1:
            m64 = lab == (int(np.argmax(sizes[1:])) + 1)
        else:
            m64 = fg
        m64 = fill_holes(_ero(_dil(m64, 1), 1))
    else:
        m64, _ = cutout.cutout(cam)
        if cam == 'E1ICON':
            a = np.array(cl.orig_cameo(cam)).astype(np.float32)
            mx = a.max(2); mn = a.min(2)
            sat = (mx - mn) / np.maximum(mx, 1.0)
            L = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
            rows = np.arange(48)[:, None] * np.ones((1, 64))
            # Blue-grey metallic infantry floor at y >= 31 connected to left/right border
            floor = (rows >= 31) & (sat < 0.26) & (L > 22.0) & (L < 120.0)
            seen = np.zeros((48, 64), bool)
            st = [(y, x) for y in range(31, 48) for x in (0, 1, 62, 63) if floor[y, x]]
            for p in st:
                seen[p] = True
            while st:
                y, x = st.pop()
                for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < 48 and 0 <= xx < 64 and floor[yy, xx] and not seen[yy, xx]:
                        seen[yy, xx] = True
                        st.append((yy, xx))
            m64 = m64 & ~seen
            lab, sizes = _components(m64)
            if len(sizes) > 1:
                keep = sizes >= 0.15 * sizes[1:].max()
                keep[0] = False
                m64 = keep[lab]
            m64 = fill_holes(m64)
    im = Image.fromarray((m64.astype(np.uint8) * 255), 'L').resize((W, H), Image.NEAREST)
    return np.array(im) > 127


def prop_subject_mask_256(prop_img_or_path, cam):
    """Estimate the subject mask at 256x192 by aligning and subtracting the known faction backdrop."""
    if isinstance(prop_img_or_path, str):
        im = Image.open(prop_img_or_path).convert('RGB')
    else:
        im = prop_img_or_path.convert('RGB')
    if im.size != (W, H):
        im = im.resize((W, H), Image.LANCZOS)
    p = np.array(im).astype(np.float32)

    th, kd = theme_kind(cam)
    bg_im, hz = make_backdrop_256(th, kd)
    bg0 = np.array(bg_im).astype(np.float32)

    # Search small vertical shift (-6..+6 px) to handle minor horizon drift by the generator
    best_score = 1e18
    best_bg = bg0
    best_hz = hz
    for dy in range(-6, 7, 2):
        if dy == 0:
            bg_s = bg0
        elif dy > 0:
            bg_s = np.concatenate([np.repeat(bg0[:1], dy, axis=0), bg0[:-dy]], axis=0)
        else:
            bg_s = np.concatenate([bg0[-dy:], np.repeat(bg0[-1:], -dy, axis=0)], axis=0)
        d_raw = np.abs(p - bg_s).sum(axis=2)
        thresh = np.percentile(d_raw, 35)
        bg_mask = d_raw <= thresh
        shift = np.median(p[bg_mask] - bg_s[bg_mask], axis=0)
        shift = np.clip(shift, -30, 30)
        bg_fit = np.clip(bg_s + shift[None, None, :], 0, 255)
        res = np.abs(p[bg_mask] - bg_fit[bg_mask]).mean()
        if res < best_score:
            best_score = res
            best_bg = bg_fit
            best_hz = hz + dy

    diff = p - best_bg
    dist = np.sqrt((diff ** 2).sum(axis=2))
    lum_p = 0.299 * p[..., 0] + 0.587 * p[..., 1] + 0.114 * p[..., 2]
    lum_b = 0.299 * best_bg[..., 0] + 0.587 * best_bg[..., 1] + 0.114 * best_bg[..., 2]
    dlum = lum_p - lum_b
    chroma_diff = np.sqrt(((diff - dlum[..., None]) ** 2).sum(axis=2))

    gy, gx = np.gradient(lum_p)
    bgy, bgx = np.gradient(lum_b)
    edge_excess = np.sqrt(gx * gx + gy * gy) - np.sqrt(bgx * bgx + bgy * bgy)

    if kd == 'sky':
        # Sky backdrops have smooth cloud luma variations; isolate aircraft via strong chroma or edges
        raw = (
            ((chroma_diff > 26.0) & (dist > 26.0))
            | ((dist > 30.0) & (edge_excess > 6.0))
            | ((dist > 14.0) & (edge_excess > 12.0))
        )
    else:
        is_floor_shadow = (np.arange(H)[:, None] >= best_hz * 0.85) & (dlum < 4.0) & (chroma_diff < 16.0) & (edge_excess < 10.0)
        raw = (
            ((dist > 28.0) & ~is_floor_shadow)
            | (dlum > 26.0)
            | (chroma_diff > 16.0)
            | ((dist > 14.0) & (edge_excess > 14.0))
        )

    from origmask import _components, _dil, _ero, fill_holes
    m = _ero(_dil(raw, 1), 1)
    lab, sizes = _components(m)
    if len(sizes) > 1:
        max_s = sizes[1:].max()
        keep = sizes >= max(25, 0.03 * max_s)
        keep[0] = False
        m = keep[lab]
    m = fill_holes(m)
    return m


def mask_stats(m):
    ys, xs = np.nonzero(m)
    if len(xs) == 0:
        return None
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    cx, cy = float(xs.mean()), float(ys.mean())
    return dict(
        bbox=(x0, y0, x1, y1),
        w=x1 - x0,
        h=y1 - y0,
        cx=cx,
        cy=cy,
        area=int(m.sum()),
    )


def measure_drift(prop_path, cam):
    om = orig_subject_mask_256(cam)
    pm = prop_subject_mask_256(prop_path, cam)
    os_ = mask_stats(om)
    ps_ = mask_stats(pm)
    if os_ is None or ps_ is None:
        return dict(error='empty mask', orig=os_, prop=ps_)
    dx = ps_['cx'] - os_['cx']
    dy = ps_['cy'] - os_['cy']
    dw = ps_['w'] - os_['w']
    dh = ps_['h'] - os_['h']
    inter = int((om & pm).sum())
    union = int((om | pm).sum())
    iou = inter / union if union else 0.0
    return dict(
        orig=os_,
        prop=ps_,
        dx=round(dx, 1),
        dy=round(dy, 1),
        dw=dw,
        dh=dh,
        iou=round(iou, 3),
    )


def downsample_to_256(src_path, dst_path):
    im = Image.open(src_path).convert('RGB')
    w, h = im.size
    if w < W or h < H:
        raise ValueError(f'Source {src_path} is {w}x{h}, smaller than {W}x{H} (upscaling forbidden)')
    # If aspect ratio is slightly off 4:3, center-crop to exact 4:3 before Lanczos
    target_ratio = 4.0 / 3.0
    cur_ratio = w / h
    if abs(cur_ratio - target_ratio) > 0.01:
        if cur_ratio > target_ratio:
            nw = int(round(h * target_ratio))
            x0 = (w - nw) // 2
            im = im.crop((x0, 0, x0 + nw, h))
        else:
            nh = int(round(w / target_ratio))
            y0 = (h - nh) // 2
            im = im.crop((0, y0, w, y0 + nh))
    out = im.resize((W, H), Image.LANCZOS)
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    out.save(dst_path)
    return out


def build_tuning_sheet(brain_dir):
    import shutil
    pf = os.path.join(GAME_HD, 'pilot_full')
    p256 = os.path.join(GAME_HD, 'pilot')
    os.makedirs(pf, exist_ok=True)
    os.makedirs(p256, exist_ok=True)

    runs = [
        ('SMCHICON', 'test1', os.path.join(brain_dir, 'test_smchicon_a_1794801389645.jpg')),
        ('SMCHICON', 'test2', os.path.join(brain_dir, 'tune_smchicon_1794801499828.jpg')),
        ('WEAPICON', 'test1', os.path.join(brain_dir, 'test_weapicon_a_1794801397632.jpg')),
        ('WEAPICON', 'test2', os.path.join(brain_dir, 'tune_weapicon_1794801506756.jpg')),
        ('ORCAICON', 'test1', os.path.join(brain_dir, 'tune_orcaicon_1794801514164.jpg')),
        ('IONCICON', 'test1', os.path.join(brain_dir, 'tune_ioncicon_1794801521589.jpg')),
    ]

    results = {}
    for cam, tag, src in runs:
        full_dst = os.path.join(pf, f'{cam}_{tag}.jpg')
        shutil.copy2(src, full_dst)
        p256_dst = os.path.join(p256, f'{cam}_{tag}.png')
        downsample_to_256(src, p256_dst)
        dr = measure_drift(p256_dst, cam)
        results.setdefault(cam, []).append((tag, p256_dst, dr))

    pad = 12
    hdr = 44
    row_h = H + 42
    col_w = W + pad
    cams_order = ['SMCHICON', 'WEAPICON', 'ORCAICON', 'IONCICON']
    sh = Image.new('RGB', (pad + 3 * col_w, hdr + len(cams_order) * row_h + 10), (18, 20, 24))
    d = ImageDraw.Draw(sh)
    d.text((pad, 8), 'HD Cameo Pilot - Tuning Runs Before Quota Exhaustion (4/16 cameos, 6 images)', fill=(255, 220, 100))
    d.text((pad, 24), 'Model unverified via tool API (429 error reported gemini-3.1-flash-image; quota reset ~2h)', fill=(255, 130, 130))

    for r_idx, cam in enumerate(cams_order):
        y0 = hdr + r_idx * row_h
        orig = cl.orig_cameo(cam).resize((W, H), Image.NEAREST)
        sh.paste(orig, (pad, y0))
        d.text((pad, y0 + H + 4), f'{cam} ({LABELS[cam]}) - Orig 4x', fill=(220, 220, 220))
        for c_idx, (tag, p256_dst, dr) in enumerate(results[cam]):
            x0 = pad + (c_idx + 1) * col_w
            im = Image.open(p256_dst).convert('RGB')
            sh.paste(im, (x0, y0))
            txt = f"{tag}: dx={dr['dx']:+.1f} dy={dr['dy']:+.1f} dw={dr['dw']:+d} dh={dr['dh']:+d} IoU={dr['iou']:.2f}"
            d.text((x0, y0 + H + 4), txt, fill=(140, 235, 160))

    sheet_path = os.path.join(GAME_HD, 'pilot_tuning.png')
    sh.save(sheet_path)
    return sheet_path, {c: [(t, dr) for t, _, dr in v] for c, v in results.items()}


def export_cybergooch_refs(inp_dir):
    import shutil
    man = json.load(open(os.path.join(inp_dir, 'manifest.json')))
    cg_dir = os.path.join(GAME_HD, 'cybergooch_refs')
    os.makedirs(cg_dir, exist_ok=True)
    cg_cams = ['SMCHICON', 'MMCHICON', 'WEAPICON', 'BRRKICON', 'CYBIICON', 'LPSTICON', 'HANDICON']
    pad = 10
    hdr = 36
    row_h = H + 26
    sh = Image.new('RGB', (pad + 3 * (W + pad), hdr + len(cg_cams) * row_h + 8), (18, 20, 24))
    d = ImageDraw.Draw(sh)
    d.text((pad, 10), 'Cybergooch 3D Model References Prepared for Image-to-Image Pilot (7/16 Pilot Cameos)', fill=(255, 220, 100))

    for i, cam in enumerate(cg_cams):
        m = man[cam]
        ref_dst = os.path.join(cg_dir, f'{cam}_cybergooch_ref.png')
        shutil.copy2(m['ref'], ref_dst)
        y0 = hdr + i * row_h
        orig = cl.orig_cameo(cam).resize((W, H), Image.NEAREST)
        ref_im = Image.open(ref_dst).convert('RGB')
        ref_thumb = ref_im.copy()
        ref_thumb.thumbnail((W, H), Image.LANCZOS)
        bg_im = Image.open(m['bg']).resize((W, H), Image.LANCZOS)
        sh.paste(orig, (pad, y0))
        rx = pad + (W + pad) + (W - ref_thumb.width) // 2
        ry = y0 + (H - ref_thumb.height) // 2
        sh.paste(ref_thumb, (rx, ry))
        sh.paste(bg_im, (pad + 2 * (W + pad), y0))
        lbl, rdesc, th, kd = m['label'], m['ref_desc'], m['theme'], m['kind']
        d.text((pad, y0 + H + 4), f'{cam} ({lbl}) Orig 4x', fill=(220, 220, 220))
        d.text((pad + W + pad, y0 + H + 4), rdesc[:44], fill=(140, 220, 255))
        d.text((pad + 2 * (W + pad), y0 + H + 4), f'{th}/{kd} backdrop', fill=(200, 200, 140))

    out_sheet = os.path.join(GAME_HD, 'cybergooch_refs.png')
    sh.save(out_sheet)
    return out_sheet


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'prep'
    if cmd == 'prep':
        out_dir = sys.argv[2]
        m = prepare_inputs(out_dir)
        print(f'Prepared {len(m)} cameo inputs in {out_dir}')
    elif cmd == 'drift':
        cam = sys.argv[2]
        prop = sys.argv[3]
        print(json.dumps(measure_drift(prop, cam), indent=2))
    elif cmd == 'tuning_sheet':
        brain_dir = sys.argv[2]
        sp, res = build_tuning_sheet(brain_dir)
        print('Saved', sp)
        print(json.dumps(res, indent=2))
    elif cmd == 'cybergooch_sheet':
        inp_dir = sys.argv[2]
        print('Saved', export_cybergooch_refs(inp_dir))
