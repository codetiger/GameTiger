"""Pack source images into sprite sheets and write them as C++ headers.

Usage: sprite.py [sheet ...]    (default: all sheets)
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops
from rectpack import newPacker

ROOT_DIR = Path(__file__).resolve().parent.parent
SPRITE_DIR = ROOT_DIR / "assets" / "sprites"
OUTPUT_DIR = ROOT_DIR / "firmware" / "assets" / "generated"

def quantizeSheet(img, colors=256):
    """One palette for the whole sheet, chosen by the colors and alphas the display can show"""
    a = np.asarray(img).astype(float).reshape(-1, 4)
    a[:, 3] = np.round(a[:, 3] / 17) * 17
    a[:, :3] = np.round(a[:, :3] / 255 * [31, 63, 31]) / [31, 63, 31] * 255
    a[a[:, 3] == 0] = 0
    unique, inverse, counts = np.unique(a, axis=0, return_inverse=True, return_counts=True)
    if len(unique) > colors:
        # k-means, where colors of faint pixels matter less
        scale = np.concatenate([unique[:, :3] * unique[:, 3:] / 255, unique[:, 3:]], 1)
        centers = scale[np.argsort(-counts)[:colors]].copy()
        for _ in range(30):
            near = np.concatenate([((part[:, None] - centers) ** 2).sum(2).argmin(1) for part in np.array_split(scale, 20)])
            for i in range(1, colors):
                own = near == i
                if own.any(): centers[i] = np.average(scale[own], axis=0, weights=counts[own])
        centers = np.concatenate([centers[:, :3] * 255 / np.maximum(centers[:, 3:], 1), centers[:, 3:]], 1)
        unique = centers[near]
    out = unique[inverse.reshape(-1)].round().clip(0, 255).astype("uint8")
    return Image.fromarray(out.reshape(img.height, img.width, 4), "RGBA")

class Sprite:
    tiles = []
    packer = None
    animSeq = {}

    def __init__(self):
        self.tiles = []
        self.packer = newPacker(rotation=False)
        self.animSeq = {}

    def areImagesSame(self, img1, img2):
        equal_size = img1.height == img2.height and img1.width == img2.width

        if img1.mode == img2.mode == "RGBA":
            img1_alphas = [pixel[3] for pixel in img1.getdata()]
            img2_alphas = [pixel[3] for pixel in img2.getdata()]
            equal_alphas = img1_alphas == img2_alphas
        else:
            equal_alphas = True

        equal_content = not ImageChops.difference(img1.convert("RGB"), img2.convert("RGB")).getbbox()
        return equal_size and equal_alphas and equal_content

    def imageExists(self, image):
        for i, tile in enumerate(self.tiles):
            if(self.areImagesSame(tile, image)):
                return i
        return None

    def addImage(self, img):
        index = self.imageExists(img)
        if(index == None):
            index = len(self.tiles)
            self.tiles.append(img)
            self.packer.add_rect(img.size[0], img.size[1], index)
        return index

    def addImages(self, images, name):
        for img in images:
            index = self.addImage(img)
            if name not in self.animSeq:
                self.animSeq[name] = []
            self.animSeq[name].append(index)

    def save(self, width, height, filename):
        self.packer.add_bin(width, height)
        self.packer.pack()
        rects = {}
        for rect in self.packer.rect_list():
            b, x, y, w, h, rid = rect
            rects[rid] = (x, y, w, h)
        spriteImg = None
        spriteData = ""
        if(len(rects) == len(self.tiles)):
            spriteImg = Image.new(mode='RGBA', size=(width, height), color=(0,0,0,0))
            for rid in range(len(rects)):
                x, y, w, h = rects[rid]
                spriteData += "\t" + str(x) + ", " + str(y) + ", " + str(w) + ", " + str(h) + ",\n"
                spriteImg.paste(self.tiles[rid], (x, y))
            spriteImg.save(SPRITE_DIR / (filename + ".png"))
        else:
            sys.exit("Unable to fit " + filename + " in " + str(width) + "x" + str(height))

        spriteImg = quantizeSheet(spriteImg.convert('RGBA'))

        palette = []
        alphaStr = "const uint8_t " + filename + "PaletteAlphas[] = {\n"
        pixelStr = "const uint8_t " + filename + "PixelData[] = {\n"
        paletteStr = "const Color " + filename + "PaletteColors[] = {\n"

        pix = spriteImg.load()
        for i in range(height):
            for j in range(width):
                if pix[j,i] not in palette:
                    palette.append(pix[j,i])
                    paletteStr += "\tColor(" + hex(pix[j,i][0]) + ", " + hex(pix[j,i][1]) + ", " + hex(pix[j,i][2]) + "),\n"
                    alphaStr += "\t" + hex(pix[j,i][3]) + ",\n"
                pixelStr += " " + hex(palette.index(pix[j,i])) + ","
            pixelStr += "\n"

        paletteStr += "};\n"
        alphaStr += "};\n"
        pixelStr += "};\n"
        color_count = len(palette)
        if(color_count > 256):
            sys.exit(filename + " has " + str(color_count) + " colors, but only 256 are possible")

        print ("Image Width:%d Height:%d Color Count:%d" % (width, height, color_count))
        file = open(OUTPUT_DIR / (filename + ".h"), "w")
        file.write("#pragma once\n\n")
        file.write("const uint16_t " + filename + "Width = " + str(width) + ";\n")
        file.write("const uint16_t " + filename + "Height = " + str(height) + ";\n")
        file.write("const uint16_t " + filename + "ColorCount = " + str(color_count) + ";\n")
        file.write(paletteStr)
        file.write(alphaStr)
        file.write("\n")
        file.write(pixelStr)
        file.write("\nconst uint16_t " + filename + "SpriteData[] = {\n")
        file.write(spriteData)
        file.write("};\n")
        for key, seq in self.animSeq.items():
            if(len(seq) > 1):
                file.write("\nconst uint16_t " + key + "[" + str(len(seq)) + "] = {" + ','.join(map(str, seq)) + "};")
            else:
                file.write("\nconst uint16_t " + key + " = " + str(seq[0]) + ";")
        file.close()


def processSprite(imageList, image_name, image_width, image_height):
    sprite = Sprite()
    for props in imageList:
        filename, name, origTileWidth, origTileHeight, colorCount, cropLeft, cropRight, cropTop, cropBottom = props
        img = Image.open(SPRITE_DIR / filename).convert('RGBA')
        width, height = img.size
        tiles = []
        for iy in range(0, height, origTileHeight):
            for ix in range(0, width, origTileWidth):
                imgTile = img.crop((ix + cropLeft, iy + cropTop, ix + origTileWidth - cropRight, iy + origTileHeight - cropBottom))
                tiles.append(imgTile)
        sprite.addImages(tiles, name)
    sprite.save(image_width, image_height, image_name)
    sprite = None

logoSpriteList = [
    ("menu/tiger.png", "tigerFrame", 128, 128, 0, 0, 0, 0, 0),
    ("menu/wordmark.png", "wordFrame", 236, 66, 0, 0, 0, 0, 0),
]

menuSpriteList = [
    ("menu/snake.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/gameboy.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/g2048.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/tetris.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/mine.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/ttt.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/ninjafrog.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/settings.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/about.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/python.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/doom.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/nes.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/video.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
    ("menu/pc.png", "menuItemFrames", 48, 48, 0, 0, 0, 0, 0),
]

# The same models, drawn for the home screen
largeSpriteList = [(props[0].replace(".png", "-large.png"), "largeItemFrames", 96, 96) + props[4:] for props in menuSpriteList]

# name: (images, sheet width, sheet height)
SHEETS = {
    "logoSprite": (logoSpriteList, 236, 194),
    "menuSprite": (menuSpriteList, 192, 192),
    "largeSprite": (largeSpriteList, 384, 384),
}


def main():
    parser = argparse.ArgumentParser(description="Generate sprite sheet headers")
    parser.add_argument("sheets", nargs="*", metavar="sheet",
                        help="sheets to generate: " + ", ".join(SHEETS) + " (default: all)")
    names = parser.parse_args().sheets or list(SHEETS)
    for name in names:
        if name not in SHEETS:
            parser.error("unknown sheet: " + name)
    for name in names:
        images, width, height = SHEETS[name]
        processSprite(images, name, width, height)


if __name__ == "__main__":
    main()
