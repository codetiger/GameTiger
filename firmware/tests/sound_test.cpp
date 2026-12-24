// Checks the sound mixer on a computer.
//
// Usage: sound_test [folder for recordings]

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

#include "drivers/pwmshaper.h"
#include "engine/savedata.h"
#include "engine/sound.h"

#define CHECK(condition) \
    do { if(!(condition)) { printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

using Samples = std::vector<int16_t>;

static Samples record(int ms) {
    Samples result;
    while(result.size() < (size_t)ms * SAMPLE_RATE / 1000) {
        int16_t block[128];
        mixSound(block, 128);
        result.insert(result.end(), block, block + 128);
    }
    return result;
}

// Records until it has been silent for a while
static Samples recordAll() {
    Samples result;
    int silent = 0;
    while(silent < 20) {
        CHECK(result.size() < SAMPLE_RATE * 60);
        int16_t block[128];
        silent = mixSound(block, 128) ? 0 : silent + 1;
        result.insert(result.end(), block, block + 128);
    }
    result.resize(result.size() - 20 * 128);
    return result;
}

static int peak(const Samples &samples) {
    int result = 0;
    for (int16_t sample : samples)
        result = std::max(result, abs(sample));
    return result;
}

// Pitch in Hz, from the number of waves
static double pitch(const Samples &samples, int from, int to) {
    int waves = 0;
    for (int i = from; i < to; i++)
        waves += samples[i-1] < 0 && samples[i] >= 0;
    return (double)waves * SAMPLE_RATE / (to - from);
}

static void testEffects() {
    static const Tone tone[] = {{TRIANGLE, 1000, 1000, 500, 100, 100}};
    playSound(tone);
    Samples samples = recordAll();
    CHECK(abs((int)samples.size() - SAMPLE_RATE / 2) < 256);
    CHECK(fabs(pitch(samples, 1000, 10000) - 1000) < 5);
    CHECK(peak(samples) > 16000 && peak(samples) <= 16384);
    // No clicks at the start and end
    for (size_t i = 1; i < samples.size(); i++)
        CHECK(abs(samples[i] - samples[i-1]) < 4000);
    CHECK(abs(samples[0]) < 1000 && abs(samples.back()) < 1000);

    // Each voice alone fits, and too many are cut off instead of wrapping around
    static const Tone loud[] = {{SQUARE, 100, 100, 300, 100, 100}};
    for (int i = 0; i < 10; i++)
        playSound(loud);
    samples = recordAll();
    CHECK(peak(samples) == 32767);
    CHECK(fabs(pitch(samples, 100, 6000) - 100) < 5);

    static const Tone sweep[] = {{SQUARE, 500, 2000, 1000, 50, 50}};
    playSound(sweep);
    samples = recordAll();
    CHECK(fabs(pitch(samples, 10, 2000) - 570) < 40 && fabs(pitch(samples, 19000, 21000) - 1880) < 60);
}

static void testVolume() {
    static const Tone tone[] = {{SQUARE, 500, 500, 100, 100, 100}};
    int last = -1;
    for (int volume = 0; volume <= MAX_VOLUME; volume++) {
        setVolume(volume);
        playSound(tone);
        int loudness = peak(record(200));
        CHECK(volume == 0 ? loudness == 0 : loudness > last);
        last = loudness;
    }
}

static void testMusic() {
    playMusic("Test:d=4,o=4,b=120:a,8a5,8p,2a.", NULL, false);
    Samples samples = recordAll();
    // 0.5 s, 0.25 s, 0.25 s silence, 1.5 s with a gap at the end
    const int second = SAMPLE_RATE;
    CHECK(fabs(pitch(samples, second * 5/100, second * 40/100) - 440) < 5);
    CHECK(fabs(pitch(samples, second * 51/100, second * 70/100) - 880) < 10);
    CHECK(peak(Samples(samples.begin() + second * 76/100, samples.begin() + second * 99/100)) == 0);
    CHECK(fabs(pitch(samples, second * 105/100, second * 220/100) - 440) < 3);
    CHECK(abs((int)samples.size() - second * 5/2) < 512);

    // Pausing keeps the place, stopping does not
    playMusic("Test:d=4,o=4,b=120:a,a5");
    record(200);
    pauseMusic(true);
    record(50);
    CHECK(peak(record(1000)) == 0);
    pauseMusic(false);
    // The rest of the note is silent, and then comes the second one
    CHECK(peak(record(200)) == 0);
    record(150);
    CHECK(fabs(pitch(record(200), 1, 4000) - 880) < 10);
    CHECK(peak(record(60000)) > 0); // It loops
    setMusicEnabled(false);
    record(50);
    CHECK(peak(record(1000)) == 0);
    setMusicEnabled(true);
    stopMusic();
    CHECK(recordAll().size() < 512);

    // Bad tunes must not hang or read past the end
    const char *bad[] = {"", ":", "a:b", "a:d=:", "a:d=0,o=99,b=0:c", "x:d=4,o=5,b=100:", "x::,,,", "x:o=5:16", "x:b=99999999999:1c99#.", "x:d=4:zzz"};
    for (const char *tune : bad) {
        playMusic(tune, tune);
        record(500);
        stopMusic();
        recordAll();
    }
    for (int i = 0; i < 20000; i++) {
        static char text[40];
        const char letters[] = "abcdefgp#.,:=0123456789 do";
        int length = rand() % 39;
        for (int j = 0; j < length; j++)
            text[j] = letters[rand() % (sizeof(letters) - 1)];
        text[length] = 0;
        playMusic(text, i % 2 ? text + length / 2 : NULL);
        record(30);
        stopMusic();
    }
    recordAll();
}

static void testShaper() {
    PwmShaper shaper;
    int16_t samples[1000] = {};
    uint16_t levels[8000];
    // The center rises slowly and then stays exactly in place
    int last = 0;
    for (int i = 0; i < 40; i++) {
        shaper.convert(samples, levels, 1000);
        for (uint16_t level : levels) {
            CHECK(level >= last - 2 && level <= last + 2);
            last = level;
        }
    }
    CHECK(last == PwmShaper::CENTER);
    for (uint16_t level : levels)
        CHECK(level == PwmShaper::CENTER);

    // The average of the levels follows the samples much closer than one level
    for (int value = -32767; value <= 32767; value += 1234) {
        std::fill(samples, samples + 1000, value);
        shaper.convert(samples, levels, 1000);
        double sum = 0;
        for (int i = 4000; i < 8000; i++)
            sum += levels[i];
        CHECK(fabs(sum / 4000 - (PwmShaper::CENTER + PwmShaper::AMPLITUDE * value / 32768.0)) < 0.002);
    }
}

static void saveWav(const std::string &path, const Samples &samples) {
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file != NULL);
    uint32_t size = samples.size() * 2, sizes[2] = {36 + size, 16};
    uint32_t rates[2] = {SAMPLE_RATE, SAMPLE_RATE * 2};
    uint16_t format[2] = {1, 1}, bits[2] = {2, 16};
    fwrite("RIFF", 1, 4, file); fwrite(&sizes[0], 4, 1, file); fwrite("WAVEfmt ", 1, 8, file); fwrite(&sizes[1], 4, 1, file);
    fwrite(format, 2, 2, file); fwrite(rates, 4, 2, file); fwrite(bits, 2, 2, file);
    fwrite("data", 1, 4, file); fwrite(&size, 4, 1, file);
    fwrite(samples.data(), 2, samples.size(), file);
    fclose(file);
}

int main(int argc, char *argv[]) {
    setVolume(MAX_VOLUME);
    struct { const char *name; const SoundEffect &sound; } sounds[] = {
        {"click", SOUND_CLICK}, {"select", SOUND_SELECT}, {"move", SOUND_MOVE}, {"drop", SOUND_DROP},
        {"pickup", SOUND_PICKUP}, {"bonus", SOUND_BONUS}, {"jump", SOUND_JUMP}, {"hit", SOUND_HIT},
        {"explosion", SOUND_EXPLOSION}, {"win", SOUND_WIN}, {"lose", SOUND_LOSE},
    };
    if(argc > 1) {
        for (auto &sound : sounds) {
            playSound(sound.sound);
            saveWav(std::string(argv[1]) + "/" + sound.name + ".wav", recordAll());
        }
        return 0;
    }

    testEffects();
    testVolume();
    testMusic();
    testShaper();
    for (auto &sound : sounds) {
        playSound(sound.sound);
        Samples samples = recordAll();
        CHECK(peak(samples) > 1000 && peak(samples) < 32767 && samples.size() > 100);
    }
    printf("All sound tests passed\n");
    return 0;
}
