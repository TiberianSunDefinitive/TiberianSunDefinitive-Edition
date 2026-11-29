"""vehicles_check_jeep -- redo the JEEP preview with HVA matrices matched by section NAME (new file, review pass).

JEEP.VXL has sections [GUN01, BODY]; JEEP.HVA has one section named BODY. The first preview paired the single matrix with
layer 0 (GUN01) and left BODY at identity, which dropped the body 45 units too low against JEEPTUR. Here BODY gets BODY's matrix,
and JEEP.VXL's own GUN01 gets JEEPTUR's matrix (it is the same 7x3x3 gun), so it coincides with the JEEPTUR part.
Usage: py -I vehicles_check_jeep.py
"""
import os, struct, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import vehicles_abandoned as VA
vr, vc = VA.vr, VA.vc
folder = os.path.join(VA.OUT, 'JEEP')
body = open(os.path.join(folder, 'JEEP.HVA'), 'rb').read()
tur = open(os.path.join(folder, 'JEEPTUR.HVA'), 'rb').read()
mb = body[24 + 16:24 + 16 + 48]; mt = tur[24 + 16:24 + 16 + 48]
b = bytearray(body[:16]) + struct.pack('<II', 1, 2) + b'GUN01'.ljust(16, b'\0') + b'BODY'.ljust(16, b'\0') + mt + mb
tmp = os.path.join(tempfile.gettempdir(), 'jeep_fixed.hva'); open(tmp, 'wb').write(bytes(b))
vr._MODELS['JEEP'] = vc.Model('JEEP', vxl=os.path.join(folder, 'JEEP.VXL'), hva=tmp)
vr._MODELS['JEEPTUR'] = vc.Model('JEEPTUR', vxl=os.path.join(folder, 'JEEPTUR.VXL'), hva=os.path.join(folder, 'JEEPTUR.HVA'))
print(VA.render_sheet(folder, 'JEEP', ['JEEP', 'JEEPTUR'], False))
