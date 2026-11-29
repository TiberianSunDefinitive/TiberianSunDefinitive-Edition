"""Stage 4 path edits: scripts that read folders moved out of the game folder into the media folder (SUN-work).

    py -I repath_media.py [--write]

A reviewed list of (file, old text, new text): each old text must occur exactly once; the new text uses _SUN_MEDIA (the MEDIA
folder of modernization/paths.json, tools/sunpaths.py), which a prelude defines when the file has none. Without --write only reports.
"""
import ast
import os
import sys

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = chr(92)

PRELUDE = '''import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import MEDIA as _SUN_MEDIA
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")
'''

EDITS = [
    ('audio/assign/assign_data.py', "os.path.join(sun, 'New Sounds (Renegade)')", "os.path.join(_SUN_MEDIA, 'source', 'New Sounds (Renegade)')"),
    ('audio/build_chatter.py', 'os.path.join(ROOT, r"New Sounds (Renegade)", d)', 'os.path.join(_SUN_MEDIA, "source", "New Sounds (Renegade)", d)'),
    ('graphics/infantry_sheet/e1_port/port_check.py', 'PARKED = "C:/Westwood/SUN/_parked/e1_custom"', 'PARKED = _SUN_MEDIA + "/source/_parked/e1_custom"'),
    ('mix/build_abandoned_index.py', "r'C:" + B + "Westwood" + B + "SUN" + B + "Extras" + B + "FinalSun" + B + "*.ini'",
     "(_SUN_MEDIA.replace('/', '" + B + B + "') + r'" + B + "source" + B + "Extras" + B + "FinalSun" + B + "*.ini')"),
    ('mix/build_abandoned_index.py', "r'C:" + B + "Westwood" + B + "SUN" + B + "Extras" + B + "FinalSun" + B + "*.mix'",
     "(_SUN_MEDIA.replace('/', '" + B + B + "') + r'" + B + "source" + B + "Extras" + B + "FinalSun" + B + "*.mix')"),
    ('audio/cabal_cutscenes/cc_extract.py', 'MOVIES = os.path.join(SUN, "cutscenes", "lossless")', 'MOVIES = os.path.join(_SUN_MEDIA, "cutscenes", "lossless")'),
    ('captions/common.py', 'VQA_ROOT = os.path.join(ROOT, "cutscenes", "vqa")', 'VQA_ROOT = os.path.join(_SUN_MEDIA, "cutscenes", "vqa")'),
    ('captions/review/caption_review.py', "default=os.path.join(SUN, 'cutscenes', 'lossless')", "default=os.path.join(_SUN_MEDIA, 'cutscenes', 'lossless')"),
    ('captions/review/caption_review.py', "default=os.path.join(SUN, 'cutscenes', '_review_proxy')", "default=os.path.join(_SUN_MEDIA, 'cutscenes', '_review_proxy')"),
    ('extract_vqa_lossless.py', 'OUT_VQA = os.path.join(ROOT, "cutscenes", "vqa")', 'OUT_VQA = os.path.join(_SUN_MEDIA, "cutscenes", "vqa")'),
    ('extract_vqa_lossless.py', 'OUT_MKV = os.path.join(ROOT, "cutscenes", "lossless")', 'OUT_MKV = os.path.join(_SUN_MEDIA, "cutscenes", "lossless")'),
]


def docstring_end(text):
    tree = ast.parse(text)
    if tree.body and isinstance(tree.body[0], ast.Expr) and isinstance(getattr(tree.body[0], 'value', None), ast.Constant) and isinstance(tree.body[0].value.value, str):
        return tree.body[0].end_lineno
    return 0


def add_prelude(text):
    if '_SUN_MEDIA =' in text or 'as _SUN_MEDIA' in text:
        return text
    if 'from sunpaths import' in text and '_sun_d' in text:
        text = text.replace('from sunpaths import DEV as _SUN_DEV, WORK as _SUN_WORK', 'from sunpaths import DEV as _SUN_DEV, WORK as _SUN_WORK, MEDIA as _SUN_MEDIA')
        text = text.replace('from sunpaths import WORK as _SUN_WORK', 'from sunpaths import WORK as _SUN_WORK, MEDIA as _SUN_MEDIA')
        text = text.replace('from sunpaths import DEV as _SUN_DEV', 'from sunpaths import DEV as _SUN_DEV, MEDIA as _SUN_MEDIA')
        text = text.replace('except ImportError:\n', 'except ImportError:\n    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")\n', 1)
        return text
    lines = text.split('\n')
    at = docstring_end(text)
    # keep `from __future__` imports first
    while at < len(lines) and lines[at].startswith('from __future__'):
        at += 1
    lines[at:at] = PRELUDE.rstrip('\n').split('\n')
    return '\n'.join(lines)


def main(write):
    done = {}
    for rel, old, new in EDITS:
        p = os.path.join(TOOLS, rel)
        raw = open(p, 'rb').read()
        text = raw.decode('utf-8-sig')
        crlf = '\r\n' in text
        text = done.get(p, text.replace('\r\n', '\n'))
        n = text.count(old)
        if n != 1:
            print('NOT APPLIED (%d matches): %s :: %s' % (n, rel, old[:60]))
            continue
        done[p] = text.replace(old, new)
        print('edit', rel)
    for p, text in done.items():
        text = add_prelude(text)
        ast.parse(text)
        if write:
            raw = open(p, 'rb').read()
            bom = raw.startswith(b'\xef\xbb\xbf')
            nl = '\r\n' if b'\r\n' in raw else '\n'
            out = text.replace('\n', nl).encode('utf-8')
            open(p, 'wb').write((b'\xef\xbb\xbf' if bom else b'') + out)
    print('files', len(done), 'written' if write else '(report only)')


if __name__ == '__main__':
    main('--write' in sys.argv)
