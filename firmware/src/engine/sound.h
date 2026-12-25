#ifndef _GAME_TIGER_SOUND_H
#define _GAME_TIGER_SOUND_H

#include <stddef.h>
#include <stdint.h>

// Samples per second. The audio driver gets as close to this as its clock allows.
#define SAMPLE_RATE 21647

enum Wave : uint8_t { SQUARE, TRIANGLE, NOISE };

// Part of a sound effect. The pitch and volume move from the first to the
// second value. For NOISE, the pitch sets how dark or bright it sounds.
struct Tone {
    Wave wave;
    uint16_t fromHz, toHz;
    uint16_t ms;
    uint8_t fromVolume, toVolume; // 0 to 100, where 0 is silent
};

// Tones played one after the other
struct SoundEffect {
    const Tone *tones;
    uint8_t count;

    template <size_t N>
    constexpr SoundEffect(const Tone (&tones)[N]) : tones(tones), count(N) {}
};

extern const SoundEffect SOUND_CLICK;   // Moving in a menu
extern const SoundEffect SOUND_SELECT;  // Choosing something
extern const SoundEffect SOUND_MOVE;    // A soft tick
extern const SoundEffect SOUND_DROP;    // Something lands
extern const SoundEffect SOUND_PICKUP;  // Collecting or scoring
extern const SoundEffect SOUND_BONUS;   // A bigger success
extern const SoundEffect SOUND_JUMP;
extern const SoundEffect SOUND_HIT;
extern const SoundEffect SOUND_EXPLOSION;
extern const SoundEffect SOUND_WIN;
extern const SoundEffect SOUND_LOSE;

// Plays an effect and returns at once. Up to three play at the same time, a
// further one replaces the oldest. The tones must stay in memory.
void playSound(const SoundEffect &sound);

// Plays a tune in the background, in RTTTL format. The bass is a second part
// that plays along. Both texts must stay in memory.
void playMusic(const char *melody, const char *bass = NULL, bool loop = true);
void pauseMusic(bool paused);
void stopMusic();

// Sound that a game makes on its own, such as an emulator. The game writes and the audio
// interrupt reads. Both only change their own counter.
struct SoundStream {
    static constexpr uint32_t SIZE = 2048; // A power of 2
    int16_t samples[SIZE];
    volatile uint32_t written = 0, read = 0; // Since the start
    volatile bool isPlaying = false; // Waits for START samples first, also after a gap
    static constexpr uint32_t START = 512;

    uint32_t getLevel() const { return this->written - this->read; }
    // Drops what does not fit
    void write(const int16_t *samples, int count);
};

// Plays it together with the effects, until this is called with NULL
void setSoundStream(SoundStream *stream);

// From 0 (off) to MAX_VOLUME
void setVolume(uint8_t volume);
// What the samples are multiplied with, 0 to 256
int getGain();
void setMusicEnabled(bool enabled);

// Called by the audio driver, from an interrupt, to get the next samples.
// Returns false if they are all silent.
bool mixSound(int16_t *samples, int count);

#endif
