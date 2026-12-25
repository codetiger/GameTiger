"""Puts pictures side by side. Usage: sheet.py sheet.png picture ..."""
import sys

from PIL import Image

output, *files = sys.argv[1:]
sheet = Image.new("RGB", (1300, (len(files) + 1) // 2 * 490), (90, 90, 96))
for i, file in enumerate(files):
    sheet.paste(Image.open(file).resize((640, 480), Image.NEAREST), (5 + i % 2 * 650, 5 + i // 2 * 490))
sheet.save(output)
