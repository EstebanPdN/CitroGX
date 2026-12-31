// Silent, synthetic vectors. No playback device or external data is needed.
#include <citrogx/snes/audio.h>
#include <stdlib.h>
#include <string.h>

static void put(uint8_t* bank, uint16_t offset, uint16_t value) {
    bank[offset] = value;
    bank[(uint16_t)(offset + 1)] = value >> 8;
}

static bool brr(uint8_t* bank, bool interpolate) {
    // The first compressed block straddles the end of the bank. At unit
    // step its first two deltas reach the output on frames 16 and 17.
    CgxSnesAudio mix;
    cgxSnesAudioInit(&mix);
    mix.directory = 256;
    put(bank, mix.directory, 0xfffc);
    put(bank, mix.directory + 2, 512);
    bank[0xfffc] = 0xa3;
    bank[0xfffd] = 0x48;
    bank[512] = 0xa1;
    bank[513] = 0x20;
    mix.master[0] = mix.master[1] = 64;
    mix.voice[0].pan[0] = 64;
    mix.voice[0].pan[1] = -64;
    cgxSnesAudioPatch(&mix.voice[0], 0, 0, 0, 64);
    cgxSnesAudioPitch(&mix.voice[0], 4096);
    cgxSnesAudioStart(&mix, bank, 1);

    // This synthetic kernel delays the output by exactly one source sample.
    // Only phase zero is visited at unit step.
    static const int16_t delay[CgxSnesPhaseCount][CgxSnesTapCount] = {{0, 0, 2048, 0}};
    int16_t samples[48 * 2];
    uint8_t ended = 0;
    if (!cgxSnesAudioRender(&mix, bank, interpolate ? delay : NULL, samples, 48, &ended) ||
        ended != 1 || mix.voice[0].gain != 0) {
        return false;
    }
    for (int i = 0; i < 48; ++i) {
        int t = i - (interpolate ? 1 : 0);
        int expected = t == 15 ? 512 : t == 16 ? -1024 : t == 31 ? 256 : 0;
        if (samples[2 * i] != expected || samples[2 * i + 1] != -expected) {
            return false;
        }
    }
    return true;
}

static bool envelope(uint8_t* bank) {
    CgxSnesAudio mix;
    cgxSnesAudioInit(&mix);
    mix.master[0] = 64;
    mix.voice[0].pan[0] = 64;
    cgxSnesAudioPatch(&mix.voice[0], 0, 0x8f, 0, 0);
    cgxSnesAudioPitch(&mix.voice[1], 4096);
    cgxSnesAudioRoute(&mix, 2, 1);
    cgxSnesAudioStart(&mix, bank, 1);
    int16_t samples[66 * 2];
    // A fixed noise source isolates the envelope. Its first value halves
    // the next voice's phase increment, then maximum gain stops that voice.
    if (!cgxSnesAudioRender(&mix, bank, NULL, samples, 2, NULL) || samples[0] != -4096 ||
        samples[2] != -8188 || mix.voice[1].phase != 2048) {
        return false;
    }
    if (!cgxSnesAudioRender(&mix, bank, NULL, samples, 64, NULL) || mix.voice[0].gain != 2039) {
        return false;
    }
    cgxSnesAudioRelease(&mix, 1);
    return cgxSnesAudioRender(&mix, bank, NULL, samples, 1, NULL) && samples[0] == -8124;
}

static bool gains(uint8_t* bank) {
    // GAIN modes: linear down, exponential down, linear up and bent up, each at the largest rate.
    static const struct {
        uint8_t gain;
        int first, last;
    } ramps[] = {{0x9f, 2015, 0}, {0xbf, 2039, 0}, {0xdf, 32, 2047}, {0xff, 32, 2047}};
    int16_t samples[2];
    for (unsigned i = 0; i < 4; ++i) {
        CgxSnesAudio mix;
        cgxSnesAudioInit(&mix);
        cgxSnesAudioRoute(&mix, 0, 1);
        CgxSnesVoice* v = &mix.voice[0];
        cgxSnesAudioPatch(v, 0, 0, 0, ramps[i].gain);
        cgxSnesAudioStart(&mix, bank, 1);
        v->gain = i < 2 ? 2047 : 0;
        int previous = v->gain;
        for (unsigned frame = 0; frame < 3000; ++frame) {
            cgxSnesAudioRender(&mix, bank, NULL, samples, 1, NULL);
            if ((!frame && v->gain != ramps[i].first) || (i < 2 ? v->gain > previous : v->gain < previous)) {
                return false; // A ramp never turns round.
            }
            previous = v->gain;
        }
        if (previous != ramps[i].last) {
            return false;
        }
    }
    // A voice in its sustain phase follows a new gain, and the next envelope continues from there.
    CgxSnesAudio mix;
    cgxSnesAudioInit(&mix);
    cgxSnesAudioRoute(&mix, 0, 1);
    CgxSnesVoice* v = &mix.voice[0];
    cgxSnesAudioPatch(v, 0, 0x8f, 0xe0, 0);
    cgxSnesAudioStart(&mix, bank, 1);
    for (unsigned frame = 0; frame < 200; ++frame) {
        cgxSnesAudioRender(&mix, bank, NULL, samples, 1, NULL);
    }
    if (v->gain < 1700) {
        return false;
    }
    cgxSnesAudioPatch(v, 0, 0, 0xe0, 0x9f);
    for (unsigned frame = 0; frame < 32; ++frame) {
        cgxSnesAudioRender(&mix, bank, NULL, samples, 1, NULL);
    }
    const int low = v->gain;
    cgxSnesAudioPatch(v, 0, 0x8f, 0xff, 0x9f);
    cgxSnesAudioRender(&mix, bank, NULL, samples, 1, NULL);
    if (low < 600 || low > 1100 || v->gain != low - ((low + 255) >> 8)) {
        return false;
    }
    // Shift values 13 to 15 are not valid. The decoder gives -2,048 or 0.
    memset(bank, 0, 64);
    put(bank, 0, 16);
    put(bank, 2, 16);
    bank[16] = 0xd3;
    memset(bank + 17, 0x87, 8);
    cgxSnesAudioInit(&mix);
    v = &mix.voice[0];
    cgxSnesAudioPatch(v, 0, 0, 0, 127);
    cgxSnesAudioPitch(v, 16383);
    cgxSnesAudioStart(&mix, bank, 1);
    int16_t output[2 * 64];
    cgxSnesAudioRender(&mix, bank, NULL, output, 64, NULL);
    for (unsigned i = 3; i < 19; ++i) {
        if (v->pcm[i] != (i & 1 ? -2048 : 0)) {
            return false;
        }
    }
    return true;
}

static bool echo(uint8_t* bank) {
    CgxSnesAudio mix;
    cgxSnesAudioInit(&mix);
    cgxSnesAudioDelay(&mix, 384, 1);
    mix.writeDelay = true;
    mix.feedback = 64;
    mix.taps[7] = 64;
    mix.wet[0] = mix.wet[1] = 64;
    put(bank, 384, 4096);
    put(bank, 386, (uint16_t)-8192);
    int16_t samples[4];
    return cgxSnesAudioRender(&mix, bank, NULL, samples, 2, NULL) &&
           samples[0] == 1024 && samples[1] == -2048 && samples[2] == 256 && samples[3] == -512;
}

static bool partition(uint8_t* first, uint8_t* second, bool overlap) {
    // Compare one long render with single-frame calls. Include a delay
    // line that can overwrite BRR data during the same render.
    CgxSnesAudio block, scalar;
    cgxSnesAudioInit(&block);
    block.directory = 768;
    block.writeDelay = true;
    block.feedback = -71;
    block.wet[0] = 100;
    block.wet[1] = -96;
    for (unsigned i = 0; i < CgxSnesVoiceCount; ++i) {
        unsigned offset = 1024 + 16 * i;
        put(first, block.directory + 4 * i, offset);
        put(first, block.directory + 4 * i + 2, offset);
        first[offset] = 0xb3 | ((i & 3) << 2);
        for (unsigned j = 1; j <= 8; ++j) {
            first[offset + j] = i * 37 + j * 13;
        }
        block.taps[i] = 97 - 27 * (int)i;
        CgxSnesVoice* voice = &block.voice[i];
        voice->pan[0] = 96;
        voice->pan[1] = -89;
        cgxSnesAudioPitch(voice, 8191 + 859 * i);
        cgxSnesAudioPatch(voice, i, 0, 0, 127);
    }
    cgxSnesAudioNoiseRate(&block, 30);
    cgxSnesAudioRoute(&block, 0xfa, 0x42);
    cgxSnesAudioSend(&block, 0xf7);
    cgxSnesAudioDelay(&block, overlap ? 1024 : 2048, 53);
    cgxSnesAudioStart(&block, first, 255);
    memcpy(second, first, CgxSnesBankBytes);
    memcpy(&scalar, &block, sizeof(block));
    int16_t output[179 * 2];
    uint8_t ended, combined = 0;
    if (!cgxSnesAudioRender(&block, first, NULL, output, 179, &ended)) {
        return false;
    }
    for (unsigned i = 0; i < 179; ++i) {
        int16_t pair[2];
        uint8_t bits;
        if (!cgxSnesAudioRender(&scalar, second, NULL, pair, 1, &bits) ||
            memcmp(pair, output + 2 * i, sizeof(pair))) {
            return false;
        }
        combined |= bits;
    }
    return ended == combined && !memcmp(&block, &scalar, sizeof(block)) &&
           !memcmp(first, second, CgxSnesBankBytes);
}

bool checkSnesAudio(void) {
    uint8_t* memory = calloc(2, CgxSnesBankBytes);
    if (!memory) {
        return false;
    }
    uint8_t* copy = memory + CgxSnesBankBytes;
    bool ok = brr(memory, false) && brr(memory, true) && envelope(memory) && gains(memory) && echo(memory) &&
              partition(memory, copy, false) && partition(memory, copy, true);
    free(memory);
    return ok;
}
