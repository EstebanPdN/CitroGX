// Native eight-voice, block-based audio for source ports. No device or GPU setup.
#ifndef CITROGX_SNES_AUDIO_H
#define CITROGX_SNES_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    CgxSnesVoiceCount = 8,
    CgxSnesBankBytes = 65536,
    CgxSnesPhaseCount = 256,
    CgxSnesTapCount = 4
};

// Caller-owned state. Initialize it once. Keep it and the bank alive between
// render calls. Each instance is independent and belongs to one thread.
// Set signed pan gains directly, in left/right order (64 = unity). The rest
// of the voice state is maintained by the functions below.
typedef struct {
    uint16_t step, phase;
    bool modulated;
    int16_t pcm[19]; // Three previous samples and one decoded BRR block.
    uint8_t instrument;
    uint16_t next;
    uint8_t loop;
    int16_t recent, previous;
    bool noise;
    uint16_t period[4], elapsed;
    uint8_t stage;
    uint16_t threshold;
    bool manual;
    uint8_t curve;
    bool constant;
    uint16_t level, gain;
    uint8_t reserved;
    bool released;
    int16_t output;
    int8_t pan[2];
    bool send;
} CgxSnesVoice;

// directory is a byte offset within the bank. Each instrument has two
// little-endian 16-bit offsets, first block and loop block. Addresses wrap
// at 64 KiB. Set master, wet and feedback directly as signed Q7 gains.
// taps are the eight signed Q6 echo coefficients, oldest sample first.
// Set muted to silence output while advancing the state. Set reset to hold
// envelopes at zero. writeDelay enables writes to the caller's bank.
// All other fields carry history across blocks. This is an in-memory API,
// not a persistent file format.
typedef struct {
    CgxSnesVoice voice[CgxSnesVoiceCount];
    uint16_t directory;
    bool parity, muted, reset;
    int8_t master[2];
    int16_t noise;
    uint16_t noisePeriod, noiseElapsed;
    bool writeDelay;
    int8_t wet[2], feedback;
    uint16_t delayBase, delayLength, remaining, head;
    uint8_t historyPos;
    int8_t taps[8];
    int16_t history[2][8];
} CgxSnesAudio;

// Start silent with zero pan, master gains 127 and echo writes off.
// Control calls take valid pointers. Bit i of each mask selects voice i.
void cgxSnesAudioInit(CgxSnesAudio* audio);
// Low 14 bits, in units of 1/4096 source sample per output frame.
void cgxSnesAudioPitch(CgxSnesVoice* voice, uint16_t step);
// Native ADSR1, ADSR2 and GAIN fields. ADSR1 bit 7 selects ADSR.
// In gain mode, bit 7 of gain selects a ramp instead of a constant level.
// A ramp stops at zero or at 2,047. A patch applies at once to a voice that plays.
void cgxSnesAudioPatch(CgxSnesVoice* voice, uint8_t instrument, uint8_t attackDecay,
                       uint8_t sustain, uint8_t gain);
// Start restarts the selected sources and envelopes immediately. It retains
// phase and predictor history. BRR decode occurs at the next block boundary.
// Release reduces the selected gains by eight per frame down to zero.
void cgxSnesAudioStart(CgxSnesAudio* audio, const uint8_t* bank, uint8_t mask);
void cgxSnesAudioRelease(CgxSnesAudio* audio, uint8_t mask);
// Pitch modulation uses the preceding voice. Voice zero has no predecessor.
// Noise replaces the interpolated sample. The rate uses the low five bits.
void cgxSnesAudioRoute(CgxSnesAudio* audio, uint8_t modulation, uint8_t noise);
void cgxSnesAudioNoiseRate(CgxSnesAudio* audio, uint8_t rate);
void cgxSnesAudioSend(CgxSnesAudio* audio, uint8_t mask);
// Echo storage uses four bytes per frame. The base changes immediately.
// The length applies at the next wrap, with zero treated as one frame.
void cgxSnesAudioDelay(CgxSnesAudio* audio, uint16_t base, uint16_t frames);

// Fill exactly frames pairs of signed 16-bit stereo samples at the native
// 32 kHz rate. The output and bank must be distinct. Split at any control
// boundary. No allocation, device access or sequencing occurs here.
// kernel may be NULL for direct sampling. Otherwise supply 256 rows of four
// signed Q11 weights, oldest to newest. The mixer reproduces intermediate
// truncation and saturation. The caller supplies all coefficients and data.
// If ended is non-NULL, receive the mask of sources reaching a BRR end flag,
// including loops, in this call. Returns false on missing required buffers.
bool cgxSnesAudioRender(CgxSnesAudio* audio, uint8_t* bank,
                        const int16_t kernel[][CgxSnesTapCount], int16_t* output,
                        size_t frames, uint8_t* ended);

#ifdef __cplusplus
}
#endif
#endif
