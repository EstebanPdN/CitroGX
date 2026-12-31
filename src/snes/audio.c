// One control interval per render. Voice-major processing keeps signed
// saturation in voice order. A final pass applies the stereo echo filter.
#include <citrogx/snes/audio.h>
#include <string.h>
#if defined(__ARM_FEATURE_SAT)
#include <arm_acle.h>
#endif

enum { Attack, Decay, Sustain, Manual, Release };
enum { Quantum = 64 };

typedef struct {
    uint8_t* bank;
    const int16_t (*kernel)[CgxSnesTapCount];
    uint8_t ended;
} Sources;

static unsigned interval(unsigned rate) {
    if (rate == 0 || rate == 31) {
        return rate != 0;
    }
    unsigned group = (rate - 1) / 3;
    unsigned base = rate % 3 == 1 ? 2048 : rate % 3 == 2 ? 1536 : 1280;
    return base >> group;
}

static inline int limit(int value) {
#if defined(__ARM_FEATURE_SAT)
    return __ssat(value, 16);
#else
    return value < -32768 ? -32768 : value > 32767 ? 32767 : value;
#endif
}

static inline int signed15(int value) {
    return (int16_t)((uint16_t)value * 2u) >> 1;
}

static inline uint16_t word(const uint8_t* data, uint16_t pos) {
    return data[pos] | ((unsigned)data[(uint16_t)(pos + 1)] << 8);
}

static inline void store(uint8_t* data, uint16_t pos, uint16_t value) {
    data[pos] = value;
    data[(uint16_t)(pos + 1)] = value >> 8;
}

void cgxSnesAudioInit(CgxSnesAudio* mix) {
    memset(mix, 0, sizeof(*mix));
    mix->noise = -16384;
    mix->remaining = mix->delayLength = 1;
    mix->master[0] = mix->master[1] = 127;
}

void cgxSnesAudioPitch(CgxSnesVoice* v, uint16_t step) {
    v->step = step & 16383;
}

void cgxSnesAudioPatch(CgxSnesVoice* v, uint8_t instrument, uint8_t attackDecay,
                       uint8_t sustain, uint8_t gain) {
    v->instrument = instrument;
    v->period[Attack] = interval(1 + 2 * (attackDecay & 15));
    v->period[Decay] = interval(16 + ((attackDecay >> 3) & 14));
    v->period[Sustain] = interval(sustain & 31);
    v->threshold = ((sustain >> 5) + 1) * 256;
    v->manual = attackDecay < 128;
    v->constant = gain < 128;
    if (v->constant) {
        v->level = gain * 16;
    } else {
        v->curve = (gain >> 5) & 3;
        v->period[Manual] = interval(gain & 31);
    }
}

void cgxSnesAudioStart(CgxSnesAudio* mix, const uint8_t* bank, uint8_t voices) {
    for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
        CgxSnesVoice* v = &mix->voice[i];
        v->released = false;
        if (voices & (1u << i)) {
            v->next = word(bank, mix->directory + 4 * v->instrument);
            v->loop = 0;
            v->gain = 0;
            v->stage = Attack; // The ADSR phase. A manual gain does not use it.
            memset(v->pcm, 0, sizeof(v->pcm));
        }
    }
}

void cgxSnesAudioRelease(CgxSnesAudio* mix, uint8_t voices) {
    for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
        CgxSnesVoice* v = &mix->voice[i];
        v->released = (voices >> i) & 1;
        if (v->released) {
            v->stage = Release;
        }
    }
}

void cgxSnesAudioRoute(CgxSnesAudio* mix, uint8_t modulation, uint8_t noise) {
    for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
        mix->voice[i].modulated = (modulation >> i) & 1;
        mix->voice[i].noise = (noise >> i) & 1;
    }
}

void cgxSnesAudioNoiseRate(CgxSnesAudio* mix, uint8_t rate) {
    mix->noisePeriod = interval(rate & 31);
}

void cgxSnesAudioSend(CgxSnesAudio* mix, uint8_t voices) {
    for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
        mix->voice[i].send = (voices >> i) & 1;
    }
}

void cgxSnesAudioDelay(CgxSnesAudio* mix, uint16_t base, uint16_t frames) {
    mix->delayBase = base;
    mix->delayLength = frames ? frames : 1;
}

// Two signed nibbles per byte. Prediction coefficients are constant for
// an entire 16-sample block. Even a silent looping voice advances its history.
static void unpack(CgxSnesAudio* mix, Sources* src, unsigned index) {
    CgxSnesVoice* v = &mix->voice[index];
    if (v->loop & 1) {
        if (v->loop == 1) {
            v->stage = Release;
            v->gain = 0;
        }
        v->next = word(src->bank, mix->directory + 4 * v->instrument + 2);
        src->ended |= 1u << index;
    }
    unsigned code = src->bank[v->next++];
    unsigned shift = code >> 4;
    unsigned predictor = (code >> 2) & 3;
    v->loop = code & 3;
    memcpy(v->pcm, v->pcm + 16, 3 * sizeof(int16_t));
    int a = v->recent, b = v->previous;
    int16_t* dst = v->pcm + 3;
    // Equivalent integer prediction written as two independently rounded taps.
    static const int8_t tap0[] = {0, 60, 122, 115};
    static const int8_t tap1[] = {0, 0, -15, -13};
    int ca = tap0[predictor], cb = tap1[predictor];
    int scale = 1 << shift;
    for (unsigned i = 0; i < 8; ++i) {
        unsigned pair = src->bank[v->next++];
        for (int bit = 4; bit >= 0; bit -= 4) {
            int nibble = (int)(((pair >> bit) & 15) ^ 8) - 8;
            int delta = shift < 13 ? (nibble * scale) >> 1 : (nibble < 0 ? -2048 : 0);
            int next = delta + ((a * ca) >> 6) + ((b * cb) >> 4);
            b = a;
            *dst++ = a = signed15(limit(next));
        }
    }
    v->recent = a;
    v->previous = b;
}

static inline int filtered(const CgxSnesVoice* v, const Sources* src) {
    const int16_t* s = v->pcm + (v->phase >> 12);
    if (!src->kernel) {
        return s[3];
    }
    const int16_t* k = src->kernel[(v->phase >> 4) & 255];
    int partial = ((s[0] * k[0]) >> 10) + ((s[1] * k[1]) >> 10) + ((s[2] * k[2]) >> 10);
    // The first three taps wrap at 16 bits. The last addition saturates.
    return limit((int16_t)partial + ((s[3] * k[3]) >> 10)) >> 1;
}

// Manual ramps stop at both ends of the range. Release runs every sample.
// A patch applies at once, so a note can change between ADSR and a manual gain.
static inline unsigned level(CgxSnesVoice* v) {
    int g = v->gain;
    if (v->stage >= Release) {
        return v->gain = g > 8 ? g - 8 : 0;
    }
    if (v->manual && v->constant) {
        return v->gain = v->level;
    }
    const unsigned stage = v->manual ? Manual : v->stage;
    unsigned period = v->period[stage];
    if (!period || ++v->elapsed < period) {
        return g;
    }
    v->elapsed = 0;
    if (stage == Attack) {
        g += period == 1 ? 1024 : 32;
        if (g >= 2016) {
            v->stage = Decay;
        }
        return v->gain = g > 2047 ? 2047 : g;
    }
    if (stage != Manual || v->curve == 1) {
        g -= (g + 255) >> 8;
        if (stage == Decay && g < v->threshold) {
            v->stage = Sustain;
        }
    } else {
        g += !v->curve ? -32 : (v->curve == 3 && g >= 1536 ? 8 : 32);
    }
    if (v->stage == Attack && (g < 0 || g > 2047)) {
        v->stage = Decay; // A manual gain also ends the attack at a limit.
    }
    return v->gain = g < 0 ? 0 : g > 2047 ? 2047 : g;
}

typedef struct {
    int16_t main[2], send[2];
    int16_t noise, modulator;
} Bus;

static void prepare(CgxSnesAudio* mix, Bus* bus, unsigned count) {
    memset(bus, 0, count * sizeof(*bus));
    int n = mix->noise;
    if (mix->noisePeriod) {
        for (unsigned i = 0; i < count; ++i) {
            bus[i].noise = n;
            if (++mix->noiseElapsed >= mix->noisePeriod) {
                unsigned feedback = (n ^ (n >> 1)) & 1;
                n = signed15(((n >> 1) & 16383) | (feedback << 14));
                mix->noiseElapsed = 0;
            }
        }
        mix->noise = n;
    } else {
        for (unsigned i = 0; i < count; ++i) {
            bus[i].noise = n;
        }
    }
}

static void voiceBlock(CgxSnesAudio* mix, Sources* src, unsigned index, Bus* bus, unsigned count) {
    CgxSnesVoice* v = &mix->voice[index];
    bool modulated = index && v->modulated;
    bool provide = index + 1 < CgxSnesVoiceCount && mix->voice[index + 1].modulated;
    bool echo = mix->writeDelay && v->send;
    if (mix->reset) {
        v->stage = Release;
        v->gain = 0;
    }
    if (!modulated && v->stage == Release && !v->gain) {
        // One phase advance per block. Sample history must still reach the
        // exact boundary used by the next trigger.
        unsigned end = v->phase + count * v->step;
        for (unsigned n = end >> 16; n; --n) {
            unpack(mix, src, index);
        }
        v->phase = end;
        v->output = 0;
        if (provide) {
            for (unsigned i = 0; i < count; ++i) {
                bus[i].modulator = 0;
            }
        }
    } else {
        for (unsigned i = 0; i < count; ++i) {
            Bus* b = &bus[i];
            unsigned step = v->step;
            if (modulated) {
                step = (step * (1024 + (b->modulator >> 4))) >> 10;
                if (step > 16383) {
                    step = 16383;
                }
            }
            unsigned next = v->phase + step;
            v->phase = next;
            if (next >= 65536) {
                unpack(mix, src, index);
            }
            int gain = level(v);
            int sample = gain ? ((v->noise ? b->noise : filtered(v, src)) * gain) >> 11 : 0;
            v->output = sample;
            if (provide) {
                b->modulator = sample;
            }
            if (!sample) {
                continue;
            }
            int l = (sample * v->pan[0]) >> 6, r = (sample * v->pan[1]) >> 6;
            b->main[0] = limit(b->main[0] + l);
            b->main[1] = limit(b->main[1] + r);
            if (echo) {
                b->send[0] = limit(b->send[0] + l);
                b->send[1] = limit(b->send[1] + r);
            }
        }
    }
}

static inline int reverb(const CgxSnesAudio* mix, const int16_t* history, unsigned pos) {
    int sum = 0;
    for (unsigned tap = 0; tap < 7; ++tap) {
        sum += (history[(pos + tap + 1) & 7] * mix->taps[tap]) >> 6;
    }
    return limit((int16_t)sum + ((history[pos] * mix->taps[7]) >> 6));
}

static void outputBlock(CgxSnesAudio* mix, Sources* src, const Bus* bus, unsigned count,
                        int16_t* output) {
    bool filter = mix->wet[0] || mix->wet[1] || (mix->writeDelay && mix->feedback);
    unsigned pos = mix->historyPos & 7;
    for (unsigned i = 0; i < count; ++i) {
        uint16_t base = mix->delayBase + mix->head * 4;
        for (unsigned ch = 0; ch < 2; ++ch) {
            uint16_t addr = base + ch * 2;
            mix->history[ch][pos] = (int16_t)word(src->bank, addr) >> 1;
            int room = filter ? reverb(mix, mix->history[ch], pos) : 0;
            if (mix->writeDelay) {
                int send = bus[i].send[ch] + ((room * mix->feedback) >> 7);
                store(src->bank, addr, limit(send) & 0xfffe);
            }
            int dry = limit((bus[i].main[ch] * mix->master[ch]) >> 7);
            int wet = (room * mix->wet[ch]) >> 7;
            output[i * 2 + ch] = mix->muted ? 0 : limit(dry + wet);
        }
        pos = (pos + 1) & 7;
        ++mix->head;
        if (!--mix->remaining) {
            mix->remaining = mix->delayLength;
            mix->head = 0;
        }
    }
    mix->historyPos = pos;
    mix->parity ^= count & 1;
}

// The sample bank and delay line share a 64 KiB circular address space.
// Normally they are disjoint. Keep read-before-write ordering even for a
// custom bank which places a compressed block or loop pointer in the delay.
static bool overlaps(uint16_t a, unsigned n, uint16_t b, unsigned m) {
    return (uint16_t)(a - b) < m || (uint16_t)(b - a) < n;
}

static unsigned safeSpan(const CgxSnesAudio* mix, const Sources* src, unsigned count) {
    if (!mix->writeDelay || count < 2) {
        return count;
    }
    if (mix->remaining && count > mix->remaining) {
        count = mix->remaining;
    }
    uint16_t dst = mix->delayBase + 4 * mix->head;
    for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
        const CgxSnesVoice* v = &mix->voice[i];
        unsigned step = v->modulated ? 16383 : v->step;
        unsigned blocks = (v->phase + step * count) >> 16;
        if (!blocks) {
            continue;
        }
        uint16_t loop = mix->directory + v->instrument * 4 + 2;
        if (overlaps(dst, count * 4, v->next, 9 * blocks) ||
            overlaps(dst, count * 4, loop, 2) ||
            overlaps(dst, count * 4, word(src->bank, loop), 9 * blocks)) {
            return 1;
        }
    }
    return count;
}

bool cgxSnesAudioRender(CgxSnesAudio* mix, uint8_t* bank,
                        const int16_t kernel[][CgxSnesTapCount], int16_t* output,
                        size_t frames, uint8_t* ended) {
    if (!mix || !bank || (frames && !output) || frames > SIZE_MAX / (2 * sizeof(*output))) {
        return false;
    }
    Sources src = {bank, kernel, 0};
    Bus bus[Quantum];
    while (frames) {
        unsigned n = safeSpan(mix, &src, frames > Quantum ? Quantum : (unsigned)frames);
        prepare(mix, bus, n);
        for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
            voiceBlock(mix, &src, i, bus, n);
        }
        outputBlock(mix, &src, bus, n, output);
        frames -= n;
        output += n * 2;
    }
    if (ended) {
        *ended = src.ended;
    }
    return true;
}
