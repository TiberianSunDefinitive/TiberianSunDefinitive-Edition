import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
def sheets(images, out_prefix, cols=2, rows=2, cw=780, ch=520):
    n = cols * rows
    paths = []
    for i in range(0, len(images), n):
        sh = Image.new('RGB', (cols * cw, rows * ch), (0, 0, 0))
        for j, im in enumerate(images[i:i + n]):
            im = im.copy(); im.thumbnail((cw - 4, ch - 4))
            sh.paste(im, ((j % cols) * cw + 2, (j // cols) * ch + 2))
        p = '%s_%02d.png' % (out_prefix, i // n + 1)
        sh.save(p); paths.append(p)
    return paths
