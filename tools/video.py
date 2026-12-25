"""Convert a video for the player of the console.

Usage: video.py input.mp4 [output.gtv]    (default: the name of the input)

Copy the result to the folder "videos" on the microSD card. Needs ffmpeg and numpy. The format is
described in firmware/src/engine/video.h.

The console has about 30 pictures per second and mono sound. It reads the file while playing, so --rate limits
how much that is. Busy scenes lose some detail then, and calm ones take far less.
"""
import argparse
import struct
import subprocess
import sys
from fractions import Fraction
from pathlib import Path

import numpy as np

WIDTH, HEIGHT, BLOCK = 320, 240, 4
BLOCKS = WIDTH * HEIGHT // BLOCK ** 2
HEADER = struct.Struct("<IHHHHHHIIII")
PACKET = struct.Struct("<IHH")
MAGIC, VERSION, HEADER_SIZE = 0x44565447, 1, 512
SAMPLE_RATE = 21647 # SAMPLE_RATE in sound.h
REAL_RATE = 266e6 / 1536 / 8 # What the audio driver makes of it
AUDIO_LEAD = 900 # Samples that wait in the console. Its memory has space for 2048.
FRAME_TIME = 16742 # Microseconds, FRAME_TIME_US in main.cpp
KEY_SECONDS = 2
# The console has at least this much memory for packets that it has read ahead
BUFFER = 34000
LARGEST_PACKET = 32000

# How much the eye notices errors in red, green and blue
WEIGHTS = np.array([.9, 1.5, .6], np.float32)
LEVELS = np.array([31, 63, 31], np.float32)
SIZES = np.array([0, 2, 6, 8]) # Bytes of a block in each mode
# Of the second color, for each of the four values
MIX = np.array([0, 1, 11 / 32, 21 / 32], np.float32)

def quantize(colors):
    """To the 16 bits of the display, with red in the lowest ones"""
    levels = np.rint(np.clip(colors, 0, 255) * (LEVELS / 255)).astype(np.uint32)
    return levels[..., 0] | levels[..., 1] << 5 | levels[..., 2] << 11

def expand(values):
    levels = np.stack([values & 31, values >> 5 & 63, values >> 11 & 31], -1)
    return levels.astype(np.float32) * (255 / LEVELS)

def getPalette(first, second):
    """The four colors, calculated like the console does"""
    a, b = [np.stack([v & 31, v >> 5 & 63, v >> 11 & 31], -1) for v in (first, second)]
    levels = np.stack([a, b, (a * 21 + b * 11) >> 5, (b * 21 + a * 11) >> 5], 1)
    return levels.astype(np.float32) * (255 / LEVELS)

def assign(pixels, palette):
    """The nearest color for each pixel, and the error of each block"""
    distances = (((pixels[:, :, None] - palette[:, None]) * WEIGHTS) ** 2).sum(-1)
    chosen = distances.argmin(-1)
    return chosen, np.take_along_axis(distances, chosen[..., None], -1).sum((1, 2))

def fit(pixels, chosen, mix, old):
    """The two colors with the smallest error for these choices"""
    b = mix[chosen]; a = 1 - b
    aa, ab, bb = (a * a).sum(1), (a * b).sum(1), (b * b).sum(1)
    det = aa * bb - ab * ab
    ap, bp = np.einsum("ni,nic->nc", a, pixels), np.einsum("ni,nic->nc", b, pixels)
    ok = det > 1e-3
    det = np.where(ok, det, 1)[:, None]
    first = (ap * bb[:, None] - bp * ab[:, None]) / det
    second = (bp * aa[:, None] - ap * ab[:, None]) / det
    return [np.where(ok, quantize(new), before) for new, before in ((first, old[0]), (second, old[1]))]

class Encoder:
    def __init__(self, quality):
        self.last = np.zeros((BLOCKS, 16), np.uint32) # What the console shows
        self.quality = quality

    def encode(self, picture, limit, isKey):
        """The bytes of a picture, which are at most limit"""
        blocks = picture.reshape(HEIGHT // BLOCK, BLOCK, WIDTH // BLOCK, BLOCK, 3).swapaxes(1, 2).reshape(BLOCKS, 16, 3)
        errors = np.full((BLOCKS, 4), np.inf, np.float32)
        if not isKey:
            errors[:, 0] = (((blocks - expand(self.last)) * WEIGHTS) ** 2).sum((1, 2))
        mean = blocks.mean(1)
        single = quantize(mean)
        errors[:, 1] = (((blocks - expand(single)[:, None]) * WEIGHTS) ** 2).sum((1, 2))
        # Most blocks are the same as before or have only one color
        rest = np.flatnonzero(errors[:, :2].min(1) > 4 * self.quality)
        pixels, center = blocks[rest], mean[rest]
        colors = np.zeros((BLOCKS, 4), np.uint32)
        choices = np.zeros((BLOCKS, 2, 16), np.uint32)
        if len(rest):
            # The direction in which the colors of the block differ the most
            offsets = (pixels - center[:, None]) * WEIGHTS
            spread = np.einsum("nic,nid->ncd", offsets, offsets)
            axis = np.take_along_axis(spread, spread.diagonal(0, 1, 2).argmax(1)[:, None, None], 1)[:, 0]
            for _ in range(4):
                axis = np.einsum("ncd,nd->nc", spread, axis)
                axis /= np.maximum(np.abs(axis).max(1), 1e-6)[:, None]
            along = np.einsum("nic,nc->ni", offsets, axis)
            # Two colors: the pixels on both sides of the middle
            chosen = ((along > (along.max(1) + along.min(1))[:, None] / 2)).astype(int)
            pair = [quantize(center)] * 2
            pair = fit(pixels, chosen, MIX, pair)
            chosen, errors[rest, 2] = assign(pixels, getPalette(*pair)[:, :2])
            colors[rest, 0], colors[rest, 1], choices[rest, 0] = *pair, chosen
            # Four colors: start with the pixels at both ends
            each = np.arange(len(rest))
            pair = [quantize(pixels[each, along.argmin(1)]), quantize(pixels[each, along.argmax(1)])]
            chosen, best = assign(pixels, getPalette(*pair))
            for _ in range(2):
                new = fit(pixels, chosen, MIX, pair)
                newChosen, newErrors = assign(pixels, getPalette(*new))
                better = newErrors < best
                pair = [np.where(better, n, o) for n, o in zip(new, pair)]
                chosen = np.where(better[:, None], newChosen, chosen)
                best = np.minimum(best, newErrors)
            errors[rest, 3] = best
            colors[rest, 2], colors[rest, 3], choices[rest, 1] = *pair, chosen
        # What a byte has to be worth. Only more if the picture would get too large.
        limit -= BLOCKS // 4
        choose = lambda cost: (errors + cost * SIZES).argmin(1)
        modes = choose(self.quality)
        if SIZES[modes].sum() > limit:
            low, high = self.quality, 1e7
            while high / low > 1.02:
                cost = (low * high) ** .5
                if SIZES[choose(cost)].sum() > limit: low = cost
                else: high = cost
            modes = choose(high)
            if SIZES[modes].sum() > limit: sys.exit("The rate is too low for a whole picture")
        return self.write(modes, single, colors, choices)

    def write(self, modes, single, colors, choices):
        # Up to four values of 16 bits for each block
        words = np.zeros((BLOCKS, 4), np.uint32)
        bits = np.arange(16, dtype=np.uint32)
        one, two, four = modes == 1, modes == 2, modes == 3
        words[one, 0] = single[one]
        words[two, :2] = colors[two, :2]
        words[two, 2] = (choices[two, 0] << bits).sum(1)
        words[four, :2] = colors[four, 2:]
        words[four, 2] = (choices[four, 1, :8] << 2 * bits[:8]).sum(1)
        words[four, 3] = (choices[four, 1, 8:] << 2 * bits[:8]).sum(1)
        groups = (modes.reshape(-1, 8) << 2 * np.arange(8)).sum(1)
        # In front of each group of 8 blocks are their modes
        table = np.zeros((BLOCKS // 8, 33), "<u2")
        table[:, 0], table[:, 1:] = groups, words.reshape(-1, 32)
        used = np.ones_like(table, bool)
        used[:, 1:] = (np.arange(4) < (SIZES[modes] // 2)[:, None]).reshape(-1, 32)
        # What the console shows now
        self.last[one] = single[one, None]
        for mode, start in ((two, 0), (four, 2)):
            if mode.any():
                palette = quantize(getPalette(colors[mode, start], colors[mode, start + 1]))
                self.last[mode] = np.take_along_axis(palette, choices[mode, start // 2].astype(int), 1)
        return table[used].tobytes()

def probe(path):
    def ask(stream, entries):
        run = subprocess.run(["ffprobe", "-v", "error", "-select_streams", stream, "-show_entries", entries, "-of", "default=nw=1:nk=1", str(path)],
                             capture_output=True, text=True)
        if run.returncode: sys.exit(run.stderr.strip() or "ffprobe has failed")
        return run.stdout.split()
    rates = ask("v:0", "stream=avg_frame_rate,r_frame_rate")
    rates = [Fraction(rate) for rate in rates if not rate.endswith("/0") and Fraction(rate) > 0]
    if not rates: sys.exit("There is no video in " + str(path))
    return rates[0], bool(ask("a:0", "stream=index"))

def getTiming(rate):
    """Pictures per second of the input to use, and how long the console shows each one"""
    while rate > 31: rate /= 2
    while rate < 20: rate *= 2
    time = 1e6 / float(rate)
    # A bit slower, so that each picture takes exactly two frames of the display
    if abs(time / (2 * FRAME_TIME) - 1) < .006: time = 2 * FRAME_TIME
    return rate, round(time)

def convert(args):
    rate, pictureTime = getTiming(probe(args.input)[0])
    hasSound = probe(args.input)[1]
    # Samples for each picture on the console, and for each second of the input
    perPicture = REAL_RATE * pictureTime / 1e6
    soundRate = round(perPicture * float(rate))
    perPicture = soundRate / float(rate)
    fit = "increase,crop=%d:%d" if args.fill else "decrease,pad=%d:%d:-1:-1"
    filters = "fps=%s,scale=iw*sar:ih,setsar=1,scale=%d:%d:flags=area:force_original_aspect_ratio=" % (rate, WIDTH, HEIGHT) + fit % (WIDTH, HEIGHT)
    source = ["ffmpeg", "-v", "error", "-nostdin"] + (["-ss", args.start] if args.start else []) + (["-t", args.duration] if args.duration else []) + ["-i", str(args.input)]
    video = subprocess.Popen(source + ["-map", "0:v:0", "-vf", filters, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
    sound = subprocess.Popen(source + ["-map", "0:a:0", "-ac", "1", "-ar", str(soundRate), "-f", "s16le", "-"], stdout=subprocess.PIPE) if hasSound else None
    readSound = lambda count: (sound.stdout.read(2 * count) if sound else b"").ljust(2 * count, b"\0")
    readSound(AUDIO_LEAD) # The first ones come too early for the sound that waits in the console

    encoder = Encoder(args.quality)
    keyInterval = round(KEY_SECONDS * float(rate))
    perTime = args.rate * 1000 * pictureTime / 1e6
    index, count, played, largest, level = [], 0, AUDIO_LEAD, 0, BUFFER
    with open(args.output, "wb") as out:
        out.write(bytes(HEADER_SIZE))
        while len(data := video.stdout.read(WIDTH * HEIGHT * 3)) == WIDTH * HEIGHT * 3:
            samples = AUDIO_LEAD + round((count + 1) * perPicture) - played
            played += samples
            isKey = count % keyInterval == 0
            if isKey: index.append(out.tell())
            start = PACKET.size + 2 * samples
            picture = np.frombuffer(data, np.uint8).reshape(HEIGHT, WIDTH, 3).astype(np.float32)
            body = readSound(samples) + encoder.encode(picture, int(min(level, LARGEST_PACKET)) - start - 2, isKey)
            body += bytes(-len(body) % 4)
            size = PACKET.size + len(body)
            out.write(PACKET.pack(size, samples, isKey) + body)
            # The console reads the next part in the meantime
            level = min(level - size + perTime, BUFFER)
            largest = max(largest, size)
            count += 1
            if count % 100 == 0:
                print("\r%d:%02d, %.1f MB" % (count / float(rate) // 60, count / float(rate) % 60, out.tell() / 1e6), end="", flush=True)
        if video.wait() or not count: sys.exit("ffmpeg could not read the video")
        indexStart = out.tell()
        out.write(struct.pack("<%dI" % len(index), *index))
        end = out.tell()
        if end >= 1 << 32: sys.exit("The file is too large for the card")
        out.seek(0)
        out.write(HEADER.pack(MAGIC, VERSION, WIDTH, HEIGHT, SAMPLE_RATE, AUDIO_LEAD, keyInterval, pictureTime, count, indexStart, largest))
    if sound:
        sound.stdout.close()
        sound.wait()
    seconds = count * pictureTime / 1e6
    print("\r%s: %d pictures, %d:%02d, %.1f MB, %.0f KB per second, largest picture %.1f KB" % (args.output, count, seconds // 60, seconds % 60, end / 1e6, end / 1000 / seconds, largest / 1000))

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--fill", action="store_true", help="cut off the sides instead of adding black bars")
    parser.add_argument("--start", help="skip the beginning, such as 90 or 1:30")
    parser.add_argument("--duration", help="convert only this much, such as 10")
    parser.add_argument("--rate", type=float, default=800, help="most KB per second that the card has to deliver (default: %(default)s)")
    parser.add_argument("--quality", type=float, default=12, help="lower is better and larger (default: %(default)s)")
    args = parser.parse_args()
    args.output = args.output or args.input.with_suffix(".gtv")
    if not 200 <= args.rate <= 1500: parser.error("the rate must be from 200 to 1500")
    if args.quality <= 0: parser.error("the quality must be above 0")
    convert(args)

if __name__ == "__main__":
    main()
