# The screenshots as PNGs, and one contact sheet of them all (sheet_<lang>.png)
import sys
from PIL import Image
files = sorted(sys.argv[1:])
for f in files:
    Image.open(f).save(f[:-4] + '.png')
langs = sorted({f.split('_')[0] for f in files})
for lang in langs:
    fs = [f for f in files if f.startswith(lang + '_')]
    cols = 4
    rows = (len(fs) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * 330, rows * 250), (60, 60, 60))
    for i, f in enumerate(fs):
        sheet.paste(Image.open(f), ((i % cols) * 330 + 5, (i // cols) * 250 + 5))
    sheet.save('sheet_%s.png' % lang)
