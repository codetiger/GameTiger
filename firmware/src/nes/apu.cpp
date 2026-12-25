// The sound chip. Each sample is the exact average over its time, which keeps high notes
// clean. All times are in parts of a cycle, see NES_CYCLE.

#include "nes/nes_private.h"

#define NEVER 0x7fffffff
#define STEP_TIME (7457 * NES_CYCLE) // About a quarter of a frame

static const uint8_t lengths[32] = {
    10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14, 12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static const uint16_t noisePeriods[16] = {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
static const uint16_t samplePeriods[16] = {428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54};
static const uint8_t duties[4] = {0x40, 0x60, 0x78, 0x9f}; // The first of 8 steps is in the highest bit

// How loud each channel is, compared to the others
enum { PULSE_WEIGHT = 15, TRIANGLE_WEIGHT = 17, NOISE_WEIGHT = 10, SAMPLES_WEIGHT = 7 };

// The first pulse changes its pitch slightly differently
static int getSweepTarget(const NesPulse &pulse, bool isFirst) {
    const int change = pulse.timer >> (pulse.sweep & 7);
    return pulse.sweep & 8 ? pulse.timer - change - isFirst : pulse.timer + change;
}

static bool isSilent(const NesPulse &pulse, bool isFirst) {
    return pulse.length == 0 || pulse.timer < 8 || getSweepTarget(pulse, isFirst) > 0x7ff;
}

static void NES_CODE addPulse(NesPulse &pulse, int32_t *out, int count, int32_t length, int volume) {
    int32_t left = pulse.left;
    uint32_t position = pulse.position;
    const int32_t period = (pulse.timer + 1) * 2 * NES_CYCLE;
    const uint32_t duty = duties[pulse.duty];
    for (int i = 0; i < count; i++) {
        int32_t rest = length, sum = 0;
        while(left <= rest) {
            if(duty & (0x80 >> position))
                sum += left;
            rest -= left;
            left = period;
            position = (position + 1) & 7;
        }
        left -= rest;
        if(duty & (0x80 >> position))
            sum += rest;
        out[i] += (sum >> 4) * volume;
    }
    pulse.left = left;
    pulse.position = position;
}

static void NES_CODE addTriangle(NesTriangle &triangle, int32_t *out, int count, int32_t length, bool isRunning) {
    int32_t left = triangle.left;
    uint32_t position = triangle.position;
    const int32_t period = (triangle.timer + 1) * NES_CYCLE;
#define LEVEL() (int32_t)(position < 16 ? 15 - position : position - 16)
    if(!isRunning) { // It stays where it is
        const int32_t level = (length >> 4) * LEVEL() * TRIANGLE_WEIGHT;
        for (int i = 0; i < count; i++)
            out[i] += level;
        return;
    }
    for (int i = 0; i < count; i++) {
        int32_t rest = length, sum = 0;
        while(left <= rest) {
            sum += left * LEVEL();
            rest -= left;
            left = period;
            position = (position + 1) & 31;
        }
        left -= rest;
        sum += rest * LEVEL();
        out[i] += (sum >> 4) * TRIANGLE_WEIGHT;
    }
#undef LEVEL
    triangle.left = left;
    triangle.position = position;
}

static void NES_CODE addNoise(NesNoise &noise, int32_t *out, int count, int32_t length, int32_t period, int volume) {
    int32_t left = noise.left;
    uint32_t shift = noise.shift;
    const int tap = noise.isShort ? 6 : 1;
    for (int i = 0; i < count; i++) {
        int32_t rest = length, sum = 0;
        while(left <= rest) {
            if(!(shift & 1))
                sum += left;
            rest -= left;
            left = period;
            const uint32_t bit = (shift ^ shift >> tap) & 1;
            shift = shift >> 1 | bit << 14;
        }
        left -= rest;
        if(!(shift & 1))
            sum += rest;
        out[i] += (sum >> 4) * volume;
    }
    noise.left = left;
    noise.shift = shift;
}

static void nextSampleBit(Nes &nes) {
    NesSamples &samples = nes.samples;
    if(!samples.isSilent) {
        if(samples.bits & 1) {
            if(samples.level <= 125)
                samples.level += 2;
        } else if(samples.level >= 2)
            samples.level -= 2;
        samples.bits >>= 1;
    }
    if(--samples.bitsLeft > 0)
        return;
    samples.bitsLeft = 8;
    samples.isSilent = samples.length == 0;
    if(samples.isSilent)
        return;
    samples.bits = nesRead(nes, samples.address);
    samples.address = samples.address == 0xffff ? 0x8000 : samples.address + 1;
    if(--samples.length == 0) {
        if(samples.isLooping) {
            samples.address = samples.startAddress;
            samples.length = samples.startLength;
        } else if(samples.hasIrq)
            nes.irqs |= IRQ_SAMPLES;
    }
}

static void addSamples(Nes &nes, int32_t *out, int count, int32_t length) {
    NesSamples &samples = nes.samples;
    if(samples.length == 0 && samples.isSilent) {
        const int32_t level = (length >> 4) * samples.level * SAMPLES_WEIGHT;
        for (int i = 0; i < count && level != 0; i++)
            out[i] += level;
        return;
    }
    const int32_t period = samplePeriods[samples.rate] * NES_CYCLE;
    for (int i = 0; i < count; i++) {
        int32_t rest = length, sum = 0;
        while(samples.left <= rest) {
            sum += samples.left * samples.level;
            rest -= samples.left;
            samples.left = period;
            nextSampleBit(nes);
        }
        samples.left -= rest;
        sum += rest * samples.level;
        out[i] += (sum >> 4) * SAMPLES_WEIGHT;
    }
}

static void addAll(Nes &nes, int count) {
    int32_t *sums = nes.sums;
    for (int i = 0; i < count; i++)
        sums[i] = 0;
    const int32_t length = nes.soundStep;
    for (int i = 0; i < 2; i++) {
        NesPulse &pulse = nes.pulses[i];
        const int volume = pulse.isConstant ? pulse.volume : pulse.envelope;
        if(volume > 0 && !isSilent(pulse, i == 0))
            addPulse(pulse, sums, count, length, volume * PULSE_WEIGHT);
    }
    // Pitches that nobody can hear would only take time
    addTriangle(nes.triangle, sums, count, length, nes.triangle.length > 0 && nes.triangle.linear > 0 && nes.triangle.timer >= 2);
    const int volume = nes.noise.isConstant ? nes.noise.volume : nes.noise.envelope;
    if(volume > 0 && nes.noise.length > 0)
        addNoise(nes.noise, sums, count, length, noisePeriods[nes.noise.rate] * NES_CYCLE, volume * NOISE_WEIGHT);
    addSamples(nes, sums, count, length);

    int16_t out[NES_SOUND_CHUNK];
    for (int i = 0; i < count; i++) {
        const int32_t value = sums[i] >> 5;
        nes.soundLevel += ((value << 4) - nes.soundLevel) >> 8;
        const int32_t change = value - (nes.soundLevel >> 4);
        out[i] = change > 32767 ? 32767 : change < -32767 ? -32767 : change;
    }
    if(nes.playSound != NULL)
        nes.playSound(nes.user, out, count);
}

// Volumes that fade out
template <class T>
static void stepEnvelope(T &channel) {
    if(channel.isStarted) {
        channel.isStarted = false;
        channel.envelope = 15;
        channel.divider = channel.volume;
    } else if(channel.divider > 0)
        channel.divider--;
    else {
        channel.divider = channel.volume;
        if(channel.envelope > 0)
            channel.envelope--;
        else if(channel.isHalted)
            channel.envelope = 15;
    }
}

static void stepQuarter(Nes &nes) {
    stepEnvelope(nes.pulses[0]);
    stepEnvelope(nes.pulses[1]);
    stepEnvelope(nes.noise);
    NesTriangle &triangle = nes.triangle;
    if(triangle.isStarted)
        triangle.linear = triangle.linearReload;
    else if(triangle.linear > 0)
        triangle.linear--;
    if(!triangle.isHalted)
        triangle.isStarted = false;
}

static void stepHalf(Nes &nes) {
    for (int i = 0; i < 2; i++) {
        NesPulse &pulse = nes.pulses[i];
        if(pulse.length > 0 && !pulse.isHalted)
            pulse.length--;
        if(pulse.sweepDivider == 0 && pulse.sweep & 0x80 && pulse.sweep & 7 && !isSilent(pulse, i == 0))
            pulse.timer = getSweepTarget(pulse, i == 0);
        if(pulse.sweepDivider == 0 || pulse.sweepReload) {
            pulse.sweepDivider = pulse.sweep >> 4 & 7;
            pulse.sweepReload = false;
        } else
            pulse.sweepDivider--;
    }
    if(nes.triangle.length > 0 && !nes.triangle.isHalted)
        nes.triangle.length--;
    if(nes.noise.length > 0 && !nes.noise.isHalted)
        nes.noise.length--;
}

static void stepFrameCounter(Nes &nes) {
    const bool isLong = nes.frameMode & 0x80;
    const int step = nes.frameStep;
    nes.frameStep = step + 1;
    nes.nextStep += STEP_TIME;
    if(isLong && step == 3) // Nothing happens in this one
        return;
    const bool isLast = step == (isLong ? 4 : 3);
    stepQuarter(nes);
    if(step == 1 || isLast)
        stepHalf(nes);
    if(isLast) {
        nes.frameStep = 0;
        if((nes.frameMode & 0xc0) == 0)
            nes.irqs |= IRQ_FRAME;
    }
}

// Most games do not use interrupts of the sound chip, and need no checks
static void updateCheck(Nes &nes) {
    nes.soundCheck = NEVER;
    if((nes.frameMode & 0xc0) == 0)
        nes.soundCheck = nes.nextStep;
    if(nes.samples.hasIrq && nes.samples.length > 0) {
        const int bits = (nes.samples.length - 1) * 8 + nes.samples.bitsLeft - 1;
        const int64_t end = nes.soundTime + nes.samples.left + (int64_t)bits * samplePeriods[nes.samples.rate] * NES_CYCLE;
        if(end < nes.soundCheck)
            nes.soundCheck = end;
    }
}

void nesRunSound(Nes &nes, int32_t clock) {
    const int32_t end = clock * NES_CYCLE;
    while(true) {
        // The settings are the same until the next step
        const int32_t stop = end < nes.nextStep ? end : nes.nextStep;
        int count = stop - nes.soundTime >= 0 ? (stop - nes.soundTime) / nes.soundStep : 0;
        while(count > 0) {
            const int part = count < NES_SOUND_CHUNK ? count : NES_SOUND_CHUNK;
            addAll(nes, part);
            nes.soundTime += part * nes.soundStep;
            count -= part;
        }
        if(end < nes.nextStep)
            break;
        stepFrameCounter(nes);
    }
    updateCheck(nes);
}

void nesFinishSoundFrame(Nes &nes, int32_t cycles) {
    nesRunSound(nes, cycles);
    nes.soundTime -= cycles * NES_CYCLE;
    nes.nextStep -= cycles * NES_CYCLE;
    updateCheck(nes);
}

void nesStartSound(Nes &nes) {
    nes.noise.shift = 1;
    nes.samples.bitsLeft = 8;
    nes.samples.isSilent = true;
    nes.nextStep = STEP_TIME;
    // Off, as some games allow interrupts without expecting this one
    nes.frameMode = 0x40;
    updateCheck(nes);
}

uint8_t nesReadSound(Nes &nes) {
    nesRunSound(nes, nes.clock);
    const uint8_t value = (nes.pulses[0].length > 0) | (nes.pulses[1].length > 0) << 1 | (nes.triangle.length > 0) << 2
        | (nes.noise.length > 0) << 3 | (nes.samples.length > 0) << 4 | (nes.irqs & IRQ_FRAME ? 0x40 : 0) | (nes.irqs & IRQ_SAMPLES ? 0x80 : 0);
    nes.irqs &= ~IRQ_FRAME;
    return value;
}

static void writePulse(Nes &nes, int index, int part, uint8_t value) {
    NesPulse &pulse = nes.pulses[index];
    switch(part) {
        case 0:
            pulse.duty = value >> 6;
            pulse.isHalted = value & 0x20;
            pulse.isConstant = value & 0x10;
            pulse.volume = value & 15;
            break;
        case 1:
            pulse.sweep = value;
            pulse.sweepReload = true;
            break;
        case 2:
            pulse.timer = (pulse.timer & 0x700) | value;
            break;
        case 3:
            pulse.timer = (pulse.timer & 0xff) | (value & 7) << 8;
            pulse.position = 0;
            pulse.isStarted = true;
            if(nes.soundEnabled & (1 << index))
                pulse.length = lengths[value >> 3];
            break;
    }
}

void nesWriteSound(Nes &nes, uint32_t address, uint8_t value) {
    nesRunSound(nes, nes.clock);
    NesTriangle &triangle = nes.triangle;
    NesNoise &noise = nes.noise;
    NesSamples &samples = nes.samples;
    switch(address) {
        case 0x4000: case 0x4001: case 0x4002: case 0x4003:
        case 0x4004: case 0x4005: case 0x4006: case 0x4007:
            writePulse(nes, address >> 2 & 1, address & 3, value);
            break;
        case 0x4008:
            triangle.isHalted = value & 0x80;
            triangle.linearReload = value & 0x7f;
            break;
        case 0x400a:
            triangle.timer = (triangle.timer & 0x700) | value;
            break;
        case 0x400b:
            triangle.timer = (triangle.timer & 0xff) | (value & 7) << 8;
            triangle.isStarted = true;
            if(nes.soundEnabled & 4)
                triangle.length = lengths[value >> 3];
            break;
        case 0x400c:
            noise.isHalted = value & 0x20;
            noise.isConstant = value & 0x10;
            noise.volume = value & 15;
            break;
        case 0x400e:
            noise.isShort = value & 0x80;
            noise.rate = value & 15;
            break;
        case 0x400f:
            noise.isStarted = true;
            if(nes.soundEnabled & 8)
                noise.length = lengths[value >> 3];
            break;
        case 0x4010:
            samples.hasIrq = value & 0x80;
            samples.isLooping = value & 0x40;
            samples.rate = value & 15;
            if(!samples.hasIrq)
                nes.irqs &= ~IRQ_SAMPLES;
            break;
        case 0x4011:
            samples.level = value & 0x7f;
            break;
        case 0x4012:
            samples.startAddress = 0xc000 | value << 6;
            break;
        case 0x4013:
            samples.startLength = value << 4 | 1;
            break;
        case 0x4015:
            nes.soundEnabled = value;
            for (int i = 0; i < 2; i++)
                if(!(value & (1 << i)))
                    nes.pulses[i].length = 0;
            if(!(value & 4))
                triangle.length = 0;
            if(!(value & 8))
                noise.length = 0;
            nes.irqs &= ~IRQ_SAMPLES;
            if(!(value & 16))
                samples.length = 0;
            else if(samples.length == 0) {
                samples.address = samples.startAddress;
                samples.length = samples.startLength;
            }
            break;
        case 0x4017:
            nes.frameMode = value;
            nes.frameStep = 0;
            nes.nextStep = (nes.clock + 5) * NES_CYCLE + STEP_TIME; // The counter starts a bit later
            if(value & 0x80) {
                stepQuarter(nes);
                stepHalf(nes);
            }
            if(value & 0x40)
                nes.irqs &= ~IRQ_FRAME;
            break;
    }
    updateCheck(nes);
}
