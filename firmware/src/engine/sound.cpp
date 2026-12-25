#include "engine/sound.h"

#include <algorithm>

#include "pico.h"

#include "drivers/audio.h"
#include "engine/savedata.h"

static const Tone clickTones[] = {{SQUARE, 1200, 1200, 12, 25, 0}};
static const Tone selectTones[] = {{SQUARE, 660, 660, 45, 30, 25}, {SQUARE, 990, 990, 80, 30, 0}};
static const Tone moveTones[] = {{TRIANGLE, 500, 350, 30, 50, 0}};
static const Tone dropTones[] = {{TRIANGLE, 220, 90, 80, 90, 0}};
static const Tone pickupTones[] = {{SQUARE, 988, 988, 60, 30, 25}, {SQUARE, 1319, 1319, 160, 30, 0}};
static const Tone bonusTones[] = {{SQUARE, 523, 523, 70, 30, 25}, {SQUARE, 659, 659, 70, 30, 25}, {SQUARE, 784, 784, 70, 30, 25}, {SQUARE, 1047, 1047, 220, 30, 0}};
static const Tone jumpTones[] = {{SQUARE, 260, 620, 130, 30, 5}};
static const Tone hitTones[] = {{NOISE, 6000, 1500, 60, 60, 40}, {SQUARE, 300, 80, 220, 35, 0}};
static const Tone explosionTones[] = {{NOISE, 5000, 300, 700, 90, 0}};
static const Tone winTones[] = {{SQUARE, 523, 523, 110, 30, 25}, {SQUARE, 659, 659, 110, 30, 25}, {SQUARE, 784, 784, 110, 30, 25}, {SQUARE, 1047, 1047, 180, 30, 25}, {SQUARE, 784, 784, 90, 30, 25}, {SQUARE, 1047, 1047, 450, 30, 0}};
static const Tone loseTones[] = {{SQUARE, 392, 392, 160, 30, 25}, {SQUARE, 330, 330, 160, 30, 25}, {SQUARE, 262, 262, 160, 30, 25}, {SQUARE, 196, 180, 500, 30, 0}};

const SoundEffect SOUND_CLICK(clickTones);
const SoundEffect SOUND_SELECT(selectTones);
const SoundEffect SOUND_MOVE(moveTones);
const SoundEffect SOUND_DROP(dropTones);
const SoundEffect SOUND_PICKUP(pickupTones);
const SoundEffect SOUND_BONUS(bonusTones);
const SoundEffect SOUND_JUMP(jumpTones);
const SoundEffect SOUND_HIT(hitTones);
const SoundEffect SOUND_EXPLOSION(explosionTones);
const SoundEffect SOUND_WIN(winTones);
const SoundEffect SOUND_LOSE(loseTones);

#define EFFECT_VOICES 3
#define MUSIC_PARTS 2
#define MAX_SAMPLES 128

// Loudness of a voice at volume 100. All voices together can go over the limit,
// which is then cut off.
#define VOICE_PEAK 16384
// Largest change of the loudness per sample, which avoids clicks
#define LEVEL_STEP (VOICE_PEAK / 64)
// Phase steps for a pitch of 1 Hz. A wave takes 2^32 steps.
#define STEPS_PER_HZ (uint32_t)((1ull << 32) / SAMPLE_RATE)

struct Voice {
    const Tone *tones;
    uint8_t tonesLeft;
    uint32_t age;

    Wave wave;
    uint32_t phase, step;
    int32_t stepChange;
    // The volume to reach, in 1/65536 of a loudness step, and the current one
    int32_t target, targetChange;
    int32_t level;
    uint32_t samplesLeft;
    int32_t noise;

    void startTone(Wave wave, uint32_t fromStep, uint32_t toStep, uint32_t samples, int fromVolume, int toVolume);
    void nextTone();
    void mix(int32_t *out, int count);
};

// One part of a tune in RTTTL format
struct MusicPart {
    const char *text;     // First note, or NULL without music
    const char *position; // Next note
    uint8_t duration, octave;
    uint32_t wholeNote; // Length in samples
    uint32_t wait;      // Samples until the next note
    Voice voice;

    void load(const char *tune);
    bool nextNote();
};

static Voice effects[EFFECT_VOICES];
static MusicPart music[MUSIC_PARTS];
static bool musicPlaying, musicPaused, musicLoops, musicEnabled = true;
static int32_t gain = 256; // 256 is full volume
static uint32_t soundCount;
static uint32_t noiseState = 1;

void Voice::startTone(Wave wave, uint32_t fromStep, uint32_t toStep, uint32_t samples, int fromVolume, int toVolume) {
    samples = std::max(samples, (uint32_t)1);
    this->wave = wave;
    this->step = fromStep;
    this->stepChange = (int32_t)(toStep - fromStep) / (int32_t)samples;
    this->target = fromVolume * (VOICE_PEAK / 100) * 65536;
    this->targetChange = (toVolume - fromVolume) * (VOICE_PEAK / 100) * 65536 / (int32_t)samples;
    this->samplesLeft = samples;
}

void Voice::nextTone() {
    if(this->tonesLeft == 0) {
        this->target = this->targetChange = 0;
        return;
    }
    const Tone &tone = *this->tones++;
    this->tonesLeft--;
    this->startTone(tone.wave, tone.fromHz * STEPS_PER_HZ, tone.toHz * STEPS_PER_HZ, tone.ms * SAMPLE_RATE / 1000,
        std::min(tone.fromVolume, (uint8_t)100), std::min(tone.toVolume, (uint8_t)100));
}

// Runs from RAM, as the flash is slow
void __not_in_flash_func(Voice::mix)(int32_t *out, int count) {
    for (int i = 0; i < count; i++) {
        if(this->samplesLeft == 0) {
            this->nextTone();
            if(this->samplesLeft == 0 && this->level == 0)
                return;
        }

        int32_t change = (this->target >> 16) - this->level;
        this->level += std::max(std::min(change, (int32_t)LEVEL_STEP), (int32_t)-LEVEL_STEP);

        uint32_t last = this->phase;
        this->phase += this->step;
        if(this->wave == SQUARE)
            out[i] += (this->phase >> 31) ? -this->level : this->level;
        else if(this->wave == TRIANGLE) {
            // From -32768 to 32767 and back
            int32_t value = (this->phase >> 15) & 0xffff;
            value = (this->phase >> 31) ? 32767 - value : value - 32768;
            out[i] += value * this->level >> 15;
        } else {
            if(this->phase < last) {
                noiseState = noiseState * 1664525 + 1013904223;
                this->noise = (int32_t)noiseState >> 16;
            }
            out[i] += this->noise * this->level >> 15;
        }

        if(this->samplesLeft > 0) {
            this->samplesLeft--;
            this->step += this->stepChange;
            this->target += this->targetChange;
        }
    }
}

static int readNumber(const char *&text) {
    int number = 0;
    while(*text >= '0' && *text <= '9') {
        if(number < 10000)
            number = number * 10 + *text - '0';
        text++;
    }
    return number;
}

// RTTTL is "name:d=4,o=5,b=120:8c,p,c#6,4a.", with the default duration, octave
// and beats per minute in the middle
void MusicPart::load(const char *tune) {
    this->text = NULL;
    if(tune == NULL)
        return;
    int duration = 4, octave = 6, beats = 63;
    while(*tune && *tune != ':')
        tune++;
    if(*tune)
        tune++;
    while(*tune && *tune != ':') {
        char name = *tune++;
        if(*tune != '=')
            continue;
        tune++;
        int value = readNumber(tune);
        if(name == 'd' && value > 0)
            duration = value;
        else if(name == 'o')
            octave = value;
        else if(name == 'b' && value > 0)
            beats = value;
    }
    if(*tune)
        tune++;
    this->text = this->position = tune;
    this->duration = std::min(duration, 64);
    this->octave = octave;
    this->wholeNote = SAMPLE_RATE * 240 / beats;
    this->wait = 0;
}

// Starts the next note. Returns false at the end of the tune.
bool MusicPart::nextNote() {
    const char *&text = this->position;
    while(*text) {
        int duration = readNumber(text);
        char name = *text;
        if(name == 0)
            return false;
        text++;
        if(name >= 'A' && name <= 'Z')
            name += 'a' - 'A';
        if(name != 'p' && (name < 'a' || name > 'g'))
            continue; // A comma, a space or something unknown

        // Semitones above C, for a to g
        static const uint8_t semitones[7] = {9, 11, 0, 2, 4, 5, 7};
        int semitone = name == 'p' ? 0 : semitones[name - 'a'];
        bool isDotted = false;
        int octave = this->octave;
        for (;; text++) {
            if(*text == '#')
                semitone++;
            else if(*text == '.')
                isDotted = true;
            else if(*text >= '0' && *text <= '9')
                octave = *text - '0';
            else
                break;
        }

        uint32_t length = this->wholeNote / (duration > 0 ? std::min(duration, 64) : this->duration);
        if(isDotted)
            length += length / 2;
        this->wait = std::max(length, (uint32_t)1);
        if(name == 'p')
            return true;

        // Pitches of octave 9 in Hz, from C to B and the C above for b#
        static const uint16_t pitches[13] = {8372, 8870, 9397, 9956, 10548, 11175, 11840, 12544, 13290, 14080, 14917, 15804, 16744};
        uint32_t step = pitches[std::min(semitone, 12)] * STEPS_PER_HZ >> (9 - std::max(std::min(octave, 8), 0));
        // A short gap separates notes of the same pitch
        bool isBass = this != &music[0];
        this->voice.startTone(isBass ? TRIANGLE : SQUARE, step, step, length - length / 8, isBass ? 60 : 18, isBass ? 40 : 9);
        return true;
    }
    return false;
}

// Mixes all parts of the music
static void mixMusic(int32_t *out, int count) {
    while(count > 0) {
        // Samples until any part needs a new note
        uint32_t length = count;
        bool isOver = true;
        for (MusicPart &part : music) {
            if(part.text == NULL)
                continue;
            if(part.wait == 0)
                part.nextNote();
            if(part.wait > 0) {
                length = std::min(length, part.wait);
                isOver = false;
            }
        }
        if(isOver) {
            // All parts start again together. Stop if there was not a single note.
            bool hasNotes = false;
            for (MusicPart &part : music) {
                if(part.text == NULL)
                    continue;
                part.position = part.text;
                hasNotes |= musicLoops && part.nextNote();
            }
            if(!hasNotes) {
                musicPlaying = false;
                return;
            }
            continue;
        }

        for (MusicPart &part : music) {
            if(part.text == NULL)
                continue;
            part.voice.mix(out, length);
            if(part.wait > 0)
                part.wait -= length;
        }
        out += length;
        count -= length;
    }
}

void SoundStream::write(const int16_t *samples, int count) {
    uint32_t position = this->written;
    count = std::min(count, (int)(SIZE - this->getLevel()));
    for (int i = 0; i < count; i++)
        this->samples[position++ % SIZE] = samples[i];
    this->written = position;
}

static SoundStream *stream;

void setSoundStream(SoundStream *newStream) {
    AudioLock lock;
    stream = newStream;
}

static bool mixStream(int32_t *out, int count) {
    const uint32_t level = stream->getLevel();
    if(!stream->isPlaying && level < SoundStream::START)
        return false;
    count = std::min((uint32_t)count, level);
    stream->isPlaying = count > 0;
    uint32_t position = stream->read;
    for (int i = 0; i < count; i++)
        out[i] += stream->samples[position++ % SoundStream::SIZE];
    stream->read = position;
    return count > 0;
}

bool __not_in_flash_func(mixSound)(int16_t *samples, int count) {
    static int32_t sum[MAX_SAMPLES];
    count = std::min(count, MAX_SAMPLES);

    bool isSilent = true;
    std::fill(sum, sum + count, 0);
    for (Voice &voice : effects)
        if(voice.tonesLeft > 0 || voice.samplesLeft > 0 || voice.level > 0) {
            voice.mix(sum, count);
            isSilent = false;
        }
    if(musicPlaying && !musicPaused && musicEnabled) {
        mixMusic(sum, count);
        isSilent = false;
    } else
        // Let the last notes fade out
        for (MusicPart &part : music)
            if(part.voice.level > 0) {
                part.voice.samplesLeft = 0;
                part.voice.mix(sum, count);
                isSilent = false;
            }

    if(stream != NULL && mixStream(sum, count))
        isSilent = false;

    if(isSilent || gain == 0) {
        std::fill(samples, samples + count, 0);
        return false;
    }
    for (int i = 0; i < count; i++)
        samples[i] = std::max(std::min(sum[i] * gain >> 8, (int32_t)32767), (int32_t)-32767);
    return true;
}

void playSound(const SoundEffect &sound) {
    AudioLock lock;
    Voice *voice = &effects[0];
    for (Voice &other : effects) {
        bool isFree = other.tonesLeft == 0 && other.samplesLeft == 0;
        if(isFree || other.age < voice->age)
            voice = &other;
        if(isFree)
            break;
    }
    voice->tones = sound.tones;
    voice->tonesLeft = sound.count;
    voice->samplesLeft = 0;
    voice->age = ++soundCount;
}

void playMusic(const char *melody, const char *bass, bool loop) {
    AudioLock lock;
    music[0].load(melody);
    music[1].load(bass);
    musicLoops = loop;
    musicPlaying = true;
    musicPaused = false;
}

void pauseMusic(bool paused) {
    AudioLock lock;
    musicPaused = paused;
}

void stopMusic() {
    AudioLock lock;
    musicPlaying = false;
}

void setVolume(uint8_t volume) {
    volume = std::min(volume, (uint8_t)MAX_VOLUME);
    // Steps that sound even to the ear
    gain = 256 * volume * volume / (MAX_VOLUME * MAX_VOLUME);
}

int getGain() { return gain; }

void setMusicEnabled(bool enabled) {
    musicEnabled = enabled;
}
