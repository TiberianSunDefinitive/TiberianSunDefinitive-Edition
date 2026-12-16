"""Helpers for the clean pods CA0010/0015/0016 (wave-3800, owner-12). Coordinates are master pixels (sprite pixel x4)."""
import sys, os, json, shutil
sys.path.insert(0, 'F:/SUN-DEV/modernization/tools/garrison_art')
import prep as P, numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter as gf, zoom, shift as nshift, maximum_filter
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/'; W = np.array([.30, .59, .11]); S = 6
def ss(x, a, b): t = ((x-a)/(b-a)).clip(0, 1); return t*t*(3-2*t)
def load(k):
    f = json.load(open(G+'fitted/%s/fit.json' % k)); o, _ = P.body(f['name'], f['th'], 0); sp = P.crop(o, (o.shape[1]//2, o.shape[0]//2), f['box'], 0).astype(np.float32)
    return np.asarray(Image.open(G+'fitted/%s/master4x.png' % k).convert('RGBA'), np.float32), sp, f
class Pic:
    def __init__(s, im): s.C, s.A = im[..., :3].copy(), im[..., 3].copy()/255; s.h, s.w = s.A.shape
    def copy(s): return Pic(s.im())
    def im(s): return np.dstack([s.C, s.A*255])
    def mask(s, ps):
        i = Image.new('L', (s.w*S, s.h*S)); ImageDraw.Draw(i).polygon([(x*S, y*S) for x, y in ps], fill=255); return np.asarray(i.resize((s.w, s.h), Image.BOX), np.float32)/255
    def line(s, ps, w):
        i = Image.new('L', (s.w*S, s.h*S)); ImageDraw.Draw(i).line([(x*S, y*S) for x, y in ps], fill=255, width=max(1, int(round(w*S))), joint='curve'); return np.asarray(i.resize((s.w, s.h), Image.BOX), np.float32)/255
    def over(s, col, m):
        """colour (tuple or array) with cover m over what is there, alpha right"""
        col = np.asarray(col, np.float32); a = m+s.A*(1-m); n = (col*m[..., None]+s.C*(s.A*(1-m))[..., None])/np.maximum(a, 1e-4)[..., None]; s.C = np.where(a[..., None] > 1e-4, n, s.C); s.A = a
    def replace(s, im, m):
        """take picture im (colour and alpha) where m"""
        b = im[..., 3]/255; a = b*m+s.A*(1-m); n = (im[..., :3]*(b*m)[..., None]+s.C*(s.A*(1-m))[..., None])/np.maximum(a, 1e-4)[..., None]; s.C = np.where(a[..., None] > 1e-4, n, s.C); s.A = a
    def clear(s, m): s.A = s.A*(1-m)
    def mul(s, f, m): s.C = s.C*(1+(np.asarray(f)-1)*m)[..., None]
def mv(im, dx, dy):
    """integer shift, empty where nothing comes in"""
    r = np.zeros_like(im); h, w = im.shape[:2]; y0, y1, x0, x1 = max(dy, 0), min(h, h+dy), max(dx, 0), min(w, w+dx); r[y0:y1, x0:x1] = im[y0-dy:y1-dy, x0-dx:x1-dx]; return r
def off(m, dx, dy): return nshift(m, (dy, dx), order=1)
def noise(shape, seed, s):
    x = gf(np.random.default_rng(seed).standard_normal(shape), s); return x/x.std()
def derust(im, reg, seed=5, lo=14, sig=5, grain=1.0):
    """take paint wear out of a donor panel: neighbouring clean metal and the panel's own fine grain"""
    c = im[..., :3]; warm = (c[..., 0]-c[..., 2]) > lo; warm = maximum_filter(warm, 5) & (reg > 0); k = ((~warm) & (reg > 0) & (im[..., 3] > 250)).astype(np.float32); d = gf(k, sig)+1e-4
    fill = np.dstack([gf(c[..., i]*k, sig)/d for i in range(3)])+(grain*noise(k.shape, seed, .7))[..., None]; m = gf(warm.astype(np.float32), .7)[..., None]; r = im.copy(); r[..., :3] = c*(1-m)+fill*m; return r
def chips(p, sp, reg, seed=1, amt=.82, st=.86, tone=.92, thr=(22, 60), dx=0, dy=0):
    """paint wear where the sprite has it: crisp chips in the sprite's own colour"""
    rgb, a = sp[..., :3], (sp[..., 3] > 0).astype(np.float32); rb = ss(rgb[..., 0]-rgb[..., 2], *thr)*a; col = np.dstack([gf(rgb[..., i]*rb, .6) for i in range(3)])/(gf(rb, .6)+1e-4)[..., None]
    up = lambda v, o=1: np.dstack([zoom(v[..., i], 4, order=o, mode='nearest', grid_mode=True) for i in range(v.shape[2])]) if v.ndim == 3 else zoom(v, 4, order=o, mode='nearest', grid_mode=True)
    v = mv(up(gf(rb, .38)), dx, dy); cc = mv(up(col), dx, dy); n = noise(v.shape, seed, .7)*.6+noise(v.shape, seed+1, 1.6)+noise(v.shape, seed+2, 3.2)*.7; n = n.ravel().argsort().argsort().reshape(n.shape)/n.size
    m = ss(v*(1+amt)-n-.35, -.03, .13)*reg; t = 1+.07*noise(v.shape, seed+3, 1.)+.05*noise(v.shape, seed+4, 3.)
    p.over(cc*(t*tone)[..., None], m*st); lip = (m-off(m, 1, 1)).clip(0); p.mul(.80, lip); return m
def save(k, p, old, f, script):
    r = p.im().clip(0, 255).round(); r[r[..., 3] < 3] = 0; o = old.copy(); o[o[..., 3] < 3] = 0; ch = (np.abs(r-o).max(-1) > 0) | ((r[..., 3] == 0) & (old.max(-1) > 0)); a = r[ch == 0]; r = np.where(ch[..., None], r, old); d = G+'clean/%s/' % k; b = G+'superseded/clean_from_redraw/%s' % k
    if os.path.isdir(d) and not os.path.isdir(b) and 'cleanpod' not in open(d+'fit.json').read(): shutil.copytree(d, b)
    os.makedirs(d, exist_ok=True); Image.fromarray(r.astype(np.uint8), 'RGBA').save(d+'master4x.png'); Image.fromarray((ch*255).astype(np.uint8)).save(d+'mask.png'); f = dict(f); f['touched'] = script; f['clean'] = {'source': script, 'garrisoned_from': 'fitted/'+k}; json.dump(f, open(d+'fit.json', 'w')); print(k, 'changed', round(float(ch.mean()), 3))
