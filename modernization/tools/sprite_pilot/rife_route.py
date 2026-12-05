"""RIFE 4.25 middle frames for sprite_pilot.py. Runs in the ComfyUI embedded Python (torch), CPU only.

usage: python -I rife_route.py <in.npz with A, B: N x H x W x 3 float32> <out.npy> <tools/upscale/interp folder>
Each pair is enlarged 4x (bicubic), padded to a multiple of 64, interpolated at t = 0.5 and reduced back (area).
"""
import os
import sys

os.environ['CUDA_VISIBLE_DEVICES'] = '-1'   # CPU: the GPU may belong to other jobs.

import numpy as np
import torch
import torch.nn.functional as F

src, dst, interp = sys.argv[1], sys.argv[2], sys.argv[3]
sys.path.insert(0, os.path.join(interp, 'weights', 'rife'))
sys.path.insert(0, os.path.join(interp, 'Practical-RIFE'))
from train_log.RIFE_HDv3 import Model  # noqa: E402

data = np.load(src)
A, B = data['A'], data['B']
model = Model()
model.load_model(os.path.join(interp, 'weights', 'rife', 'train_log'), -1)
model.eval()
model.device()
S = 4
out = np.zeros_like(A)
with torch.no_grad():
    for n in range(len(A)):
        ta = torch.from_numpy(np.ascontiguousarray(A[n].transpose(2, 0, 1))).unsqueeze(0)
        tb = torch.from_numpy(np.ascontiguousarray(B[n].transpose(2, 0, 1))).unsqueeze(0)
        h, w = A[n].shape[:2]
        ta = F.interpolate(ta, scale_factor=S, mode='bicubic', align_corners=False)
        tb = F.interpolate(tb, scale_factor=S, mode='bicubic', align_corners=False)
        H, W = ta.shape[2], ta.shape[3]
        ph, pw = ((H - 1) // 64 + 1) * 64, ((W - 1) // 64 + 1) * 64
        ta = F.pad(ta, (0, pw - W, 0, ph - H))
        tb = F.pad(tb, (0, pw - W, 0, ph - H))
        mid = model.inference(ta, tb, 0.5)[:, :, :H, :W]
        mid = F.interpolate(mid, size=(h, w), mode='area')
        out[n] = mid[0].numpy().transpose(1, 2, 0)
np.save(dst, np.clip(out, 0, 1))
print('rife', len(A), 'pairs')
