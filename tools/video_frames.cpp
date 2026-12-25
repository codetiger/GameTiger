// Writes the pictures of a .gtv video as red, green and blue bytes, for tools/record.py.
// Uses the decoder of the firmware, so they are the same as on the console.
// Usage: video_frames input.gtv output.raw first-second last-second pictures-per-second

#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "engine/common.h"
#include "engine/video.h"

static void check(bool ok, const char *text) {
    if(!ok) {
        printf("%s\n", text);
        exit(1);
    }
}

int main(int argc, char **argv) {
    check(argc == 6, "Usage: video_frames input.gtv output.raw first-second last-second pictures-per-second");
    FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
    check(in != NULL && out != NULL, "Cannot open the files");
    const double start = atof(argv[3]), end = atof(argv[4]), step = 1 / atof(argv[5]);
    VideoHeader header;
    check(fread(&header, sizeof(header), 1, in) == 1 && header.magic == VIDEO_MAGIC && header.version == VIDEO_VERSION, "This is not a video for this firmware");
    check(fseek(in, VIDEO_HEADER_SIZE, SEEK_SET) == 0, "Cannot read the video");

    static Color pixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    std::vector<uint8_t> data;
    double next = start;
    for (uint32_t i = 0; i < header.pictureCount && next < end; i++) {
        VideoPacket packet;
        check(fread(&packet, sizeof(packet), 1, in) == 1 && packet.size >= sizeof(packet) + packet.sampleCount * 2 && packet.size <= header.largestPacket, "The video is damaged");
        const size_t size = packet.size - sizeof(packet);
        data.assign(size + VIDEO_MAX_ROW_SIZE, 0);
        check(fread(data.data(), 1, size, in) == size, "The video is incomplete");
        const uint16_t *row = (const uint16_t*)(data.data() + packet.sampleCount * 2);
        for (int y = 0; y < DISPLAY_HEIGHT; y += VIDEO_BLOCK) {
            check((const uint8_t*)row < data.data() + size, "The video is damaged");
            row = drawVideoRow(row, pixels + y * DISPLAY_WIDTH);
        }
        for (; next < end && next < (i + 1) * (header.pictureTime / 1e6); next += step)
            for (const Color &c : pixels) {
                const uint8_t rgb[] = {(uint8_t)(c.Colors.red * 255 / 31), (uint8_t)(c.Colors.green * 255 / 63), (uint8_t)(c.Colors.blue * 255 / 31)};
                fwrite(rgb, 1, 3, out);
            }
    }
    return fclose(out) == 0 ? 0 : 1;
}
