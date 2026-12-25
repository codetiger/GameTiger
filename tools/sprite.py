"""Pack source images into sprite sheets and write them as C++ headers.

Usage: sprite.py [sheet ...]    (default: all sheets)
"""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageChops
from rectpack import newPacker

ROOT_DIR = Path(__file__).resolve().parent.parent
SPRITE_DIR = ROOT_DIR / "assets" / "sprites"
OUTPUT_DIR = ROOT_DIR / "firmware" / "assets" / "generated"

class Sprite:
    tiles = []
    packer = None
    animSeq = {}
    hasIndexedColor = True

    def __init__(self, indexed):
        self.tiles = []
        self.packer = newPacker(rotation=False)
        self.animSeq = {}
        self.hasIndexedColor = indexed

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
        if(not self.hasIndexedColor):
            img = img.crop(img.getbbox())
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

        spriteImg = spriteImg.convert('RGBA')

        palette = []
        pixelStr = ""
        paletteStr = ""
        alphaStr = ""

        if(self.hasIndexedColor):
            alphaStr = "const uint8_t " + filename + "PaletteAlphas[] = {\n"
            pixelStr = "const uint8_t " + filename + "PixelData[] = {\n"
            paletteStr = "const Color " + filename + "PaletteColors[] = {\n"
        else:
            pixelStr = "const uint16_t " + filename + "PixelData[] = {\n"

        pix = spriteImg.load()
        for i in range(height):
            for j in range(width):
                if(self.hasIndexedColor):
                    if pix[j,i] not in palette:
                        palette.append(pix[j,i])
                        paletteStr += "\tColor(" + hex(pix[j,i][0]) + ", " + hex(pix[j,i][1]) + ", " + hex(pix[j,i][2]) + "),\n"
                        alphaStr += "\t" + hex(pix[j,i][3]) + ",\n"
                    pixelStr += " " + hex(palette.index(pix[j,i])) + ","
                else:
                    R5 = (pix[j,i][2] >> 3) << 11
                    G6 = (pix[j,i][1] >> 2) << 5
                    B5 = (pix[j,i][0] >> 3)
                    RGB565 = R5 | G6 | B5
                    pixelStr += " " + str(RGB565) + ","
            pixelStr += "\n"

        if(self.hasIndexedColor):
            paletteStr += "};\n"
            alphaStr += "};\n"
        pixelStr += "};\n"
        color_count = len(palette)
        if(color_count > 256):
            sys.exit(filename + " has " + str(color_count) + " colors, but only 256 are possible")

        print ("Image Width:%d Height:%d Color Count:%d" % (width, height, color_count))
        file = open(OUTPUT_DIR / (filename + ".h"), "w")
        file.write("#pragma once\n\n")
        file.write("const bool " + filename + "hasIndexedColors = " + ("true" if self.hasIndexedColor else "false") + ";\n")
        file.write("const uint16_t " + filename + "Width = " + str(width) + ";\n")
        file.write("const uint16_t " + filename + "Height = " + str(height) + ";\n")
        if(self.hasIndexedColor):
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


def processSprite(imageList, image_name, image_width, image_height, hasIndexedColor, scaledSize=None):
    sprite = Sprite(hasIndexedColor)
    for props in imageList:
        filename, name, origTileWidth, origTileHeight, colorCount, cropLeft, cropRight, cropTop, cropBottom = props
        img = Image.open(SPRITE_DIR / filename).convert('RGBA')
        if(scaledSize is not None):
            # Smooth, and with partly transparent edges
            img = img.resize((scaledSize, scaledSize), Image.LANCZOS)
            img = img.quantize(colors=colorCount, method=Image.Quantize.FASTOCTREE).convert('RGBA')
            origTileWidth = origTileHeight = scaledSize
        width, height = img.size
        origColorCount = 0 if img.getcolors() == None else len(img.getcolors())
        if(origColorCount != colorCount):
            img = img.convert('P', palette=Image.ADAPTIVE, colors=colorCount)
        img = img.convert('RGBA')
        colorCount = 0 if img.getcolors() == None else len(img.getcolors())
        print(filename, origColorCount, colorCount, "colours")
        tiles = []
        for iy in range(0, height, origTileHeight):
            for ix in range(0, width, origTileWidth):
                imgTile = img.crop((ix + cropLeft, iy + cropTop, ix + origTileWidth - cropRight, iy + origTileHeight - cropBottom))
                tiles.append(imgTile)
        sprite.addImages(tiles, name)
    sprite.save(image_width, image_height, image_name)
    sprite = None

allGameAlphaSpriteList = [
    ("ninjafrog/fruits/Apple.png", "AppleAnimSeq", 32, 32, 10, 8, 8, 5, 9),
    ("ninjafrog/fruits/Bananas.png", "BananasAnimSeq", 32, 32, 12, 7, 7, 5, 8),
    ("ninjafrog/fruits/Cherries.png", "CherriesAnimSeq", 32, 32, 8, 7, 7, 7, 7),
    ("ninjafrog/fruits/Kiwi.png", "KiwiAnimSeq", 32, 32, 12, 8, 8, 8, 8),
    ("ninjafrog/fruits/Melon.png", "MelonAnimSeq", 32, 32, 12, 5, 5, 8, 8),
    ("ninjafrog/fruits/Orange.png", "OrangeAnimSeq", 32, 32, 14, 8, 4, 8, 8),
    ("ninjafrog/fruits/Pineapple.png", "PineappleAnimSeq", 32, 32, 9, 9, 9, 6, 5),
    ("ninjafrog/fruits/Strawberry.png", "StrawberryAnimSeq", 32, 32, 14, 9, 9, 8, 8),
    ("ninjafrog/fruits/Collected.png", "CollectedAnimSeq", 32, 32, 6, 5, 5, 5, 5),
    ("ninjafrog/enemies/mushroomHit.png", "mushroomHitAnimSeq", 32, 32, 9, 2, 2, 11, 0),
    ("ninjafrog/enemies/mushroomIdle.png", "mushroomIdleAnimSeq", 32, 32, 9, 2, 2, 11, 0),
    ("ninjafrog/enemies/mushroomRun.png", "mushroomRunAnimSeq", 32, 32, 12, 2, 2, 11, 0),
    ("ninjafrog/enemies/bunnyHit.png", "bunnyHitAnimSeq", 34, 44, 10, 0, 0, 0, 0),
    ("ninjafrog/enemies/bunnyIdle.png", "bunnyIdleAnimSeq", 34, 44, 10, 0, 0, 0, 0),
    ("ninjafrog/enemies/bunnyRun.png", "bunnyRunAnimSeq", 34, 44, 10, 0, 0, 0, 0),
    ("ninjafrog/enemies/chickenHit.png", "chickenHitAnimSeq", 32, 34, 40, 0, 0, 0, 0),
    ("ninjafrog/enemies/chickenIdle.png", "chickenIdleAnimSeq", 32, 34, 51, 0, 0, 0, 0),
    ("ninjafrog/enemies/chickenRun.png", "chickenRunAnimSeq", 32, 34, 41, 0, 0, 0, 0),
    ("ninjafrog/enemies/rinoHit.png", "rinoHitAnimSeq", 52, 34, 10, 0, 0, 4, 0),
    ("ninjafrog/enemies/rinoIdle.png", "rinoIdleAnimSeq", 52, 34, 10, 0, 0, 4, 0),
    ("ninjafrog/enemies/rinoRun.png", "rinoRunAnimSeq", 52, 34, 10, 0, 0, 4, 0),
    ("ninjafrog/hero/doublejump.png", "heroDoubleJumpAnimSeq", 32, 32, 12, 0, 0, 0, 0),
    ("ninjafrog/hero/jump.png", "heroDoubleJumpAnimSeq", 32, 32, 12, 0, 0, 0, 0),
    ("ninjafrog/hero/jump.png", "heroJumpFrame", 32, 32, 12, 0, 0, 0, 0),
    ("ninjafrog/hero/fall.png", "heroFallFrame", 32, 32, 12, 0, 0, 0, 0),
    ("ninjafrog/hero/hit.png", "heroHitAnimSeq", 32, 32, 12, 0, 0, 0, 0),
    ("ninjafrog/hero/idle.png", "heroIdleAnimSeq", 32, 32, 12, 0, 0, 0, 0),
    ("ninjafrog/hero/run.png", "heroRunAnimSeq", 32, 32, 12, 0, 0, 0, 0),
]

allGameSpriteList = [
    ("ninjafrog/background/Blue.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/background/Brown.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/background/Gray.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/background/Green.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/background/Pink.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/background/Purple.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/background/Yellow.png", "bgFrames", 64, 64, 2, 0, 0, 0, 0),
    ("ninjafrog/terrain/terrain.png", "terrainFrames", 16, 16, 48, 0, 0, 0, 0),
    ("sweeper.png", "sweeperFrames", 16, 16, 32, 0, 0, 0, 0),
    ("tttblocks.png", "tttBlockFrames", 60, 60, 32, 0, 0, 0, 0),
]

logoSpriteList = [
    ("menu/tiger.png", "tigerFrame", 128, 128, 96, 0, 0, 0, 0),
]

menuSpriteList = [
    ("menu/snake.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/gameboy.png", "menuItemFrames", 96, 96, 32, 0, 0, 0, 0),
    ("menu/g2048.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/tetris.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/mine.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/ttt.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/ninjafrog.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/settings.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/about.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/python.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/doom.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
    ("menu/nes.png", "menuItemFrames", 96, 96, 20, 0, 0, 0, 0),
]

# name: (images, sheet width, sheet height, has indexed colors, size to scale the images to)
SHEETS = {
    "allGameAlphaSprite": (allGameAlphaSpriteList, 380, 380, True, None),
    "allGameSprite": (allGameSpriteList, 330, 256, False, None),
    "logoSprite": (logoSpriteList, 128, 128, True, None),
    "menuSprite": (menuSpriteList, 192, 144, True, 48),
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
        images, width, height, indexed, scaledSize = SHEETS[name]
        processSprite(images, name, width, height, indexed, scaledSize)


if __name__ == "__main__":
    main()
