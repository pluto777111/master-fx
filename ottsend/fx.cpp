#include "core.h"
#include <opxy/q31.hpp>
#include "ott_dsp.hpp"

// OTT as a send effect, for parallel ("New York") compression.
//
// The send carries a copy of each track; this effect returns only the
// three-band OTT of that copy, scaled by Wet. Dry is the stock source mixer's
// dry control (machine.json dryParameter): it sets how much of each track's
// clean sound stays as its send rises. At Dry 0 a track's send knob
// crossfades it from clean to OTT: the clean level falls as (1 - send) while
// the return carries send x OTT. The bands sum back to the input exactly
// (ott_dsp.hpp's Split), so the blend has no phase notches, and Match (Loud)
// holds loud material at its own level, so set Wet once for the track.
namespace ottsend {
namespace {
using opxy::i32;
using opxy::i64;
using opxy::u32;
namespace q31 = opxy::q31;
using Processor = ottsend_ott::Processor;
using Controls = ottsend_ott::Controls;

// Send buses sit well below full scale (bits 23..28 with one track sending
// fully, in one observation), while OTT's thresholds assume track-level
// audio near Q31. Drive raises the send by kBaseShift + 0..3 bits before OTT
// and lowers the result by the same amount after it, so it moves where the
// compression thresholds fall, not the return's level. Calibration of
// kBaseShift is pending hardware listening.
const u32 kBaseShift = 2;

// Match (Loud): a band at this send-bus level (dB of full scale) leaves OTT
// at its own level, on average over the three bands, whatever the controls.
// Quieter material is lifted, louder is pulled down. A fixed offset from the
// controls, never from the music, so it cannot duck. It follows Drive, so
// loud parts stay put as Drive changes.
const i32 kAnchorBusDb = -30;
const i32 kDbUnit = 1 << 16;
const i32 kDbPerBit = 394566;  // 6.0206 dB, Q16

const u32 kWords = 2 * opxy::block_frames;
const u32 kScratchWords = 2 * kWords;  // i64 output block, in words

i32 control(i32 word) { return word < 0 ? 0 : word; }

// A shift-row enum word as a choice 0..count-1 (api.md: Effect pages and shift rows).
u32 choice(i32 word, u32 count) {
    const u32 index = ((static_cast<u32>(word) >> 16) * count) >> 15;
    return index < count ? index : count - 1;
}

// About a 1.5 ms glide so Wet changes do not click.
i32 smooth(i32 value, i32 target) {
    const i32 difference = target - value, step = difference / 64;
    return value + (step ? step : (difference > 0) - (difference < 0));
}

struct Layout {
    Processor* processor;
    i64* scratch;
    i32* sum;
};

const u32 kProcessorWords = (sizeof(Processor) + 7) / 8 * 2;

// Carve the buffer into 8-byte aligned pieces. False if it is too small.
bool layout(opxy::Buffer buffer, Layout& out) {
    if (!buffer.words) return false;
    const u32 skip = (reinterpret_cast<__UINTPTR_TYPE__>(buffer.words) & 7) ? 1 : 0;
    if (skip + kProcessorWords + kScratchWords + kWords > buffer.count) return false;
    i32* at = buffer.words + skip;
    out.processor = reinterpret_cast<Processor*>(at);
    at += kProcessorWords;
    out.scratch = reinterpret_cast<i64*>(at);
    at += kScratchWords;
    out.sum = at;
    return true;
}
}

static_assert(kProcessorWords + 1 + kScratchWords + kWords <= kBufferWords,
              "bufferBytes must hold the processor, its scratch and the interleaved block");

void initialize(State& state) { state = State(); }

void process(State& state, opxy::Buffer buffer, opxy::Channel left, opxy::Channel right,
             opxy::Parameters parameters) {
    Layout memory;
    if (!layout(buffer, memory)) {
        for (u32 i = 0; i < opxy::block_frames; ++i) left[i] = right[i] = 0;
        return;
    }
    Processor& processor = *memory.processor;
    if (!state.ready) {
        // The buffer is never cleared: start from a fresh processor.
        processor = Processor();
        state.wet = control(parameters[2]);
        state.ready = 1;
    }

    static constexpr i32 characters[] = {ottsend_ott::Mix, ottsend_ott::Drum, ottsend_ott::Pad};
    const u32 shift = kBaseShift + choice(parameters[11], 4);
    Controls controls;
    controls.depth = control(parameters[0]);
    controls.time = control(parameters[1]);
    controls.upward = control(parameters[4]);
    controls.downward = control(parameters[5]);
    controls.low_trim = control(parameters[6]);
    controls.high_trim = control(parameters[7]);
    controls.character = characters[choice(parameters[8], 3)];
    controls.focus = static_cast<i32>(choice(parameters[9], 4));
    // The insert's adaptive Level Match ducks on dynamic material; the send
    // uses the fixed Loud anchor instead (Match Off: OTT's own makeup).
    controls.level_match = 0;
    controls.anchor = choice(parameters[10], 2) == 0;
    controls.anchor_db = kAnchorBusDb * kDbUnit + static_cast<i32>(shift) * kDbPerBit;
    // Crossover and Low Protect stay at the insert's defaults.
    const i32 wet = control(parameters[2]);

    i32* const sum = memory.sum;
    for (u32 i = 0; i < opxy::block_frames; ++i) {
        sum[2 * i] = q31::shift_left(left[i], shift);
        sum[2 * i + 1] = q31::shift_left(right[i], shift);
    }
    // Depth 0 returns the raised send unchanged (and resets OTT), as the insert does.
    processor.process(sum, controls, memory.scratch);
    for (u32 i = 0; i < opxy::block_frames; ++i) {
        state.wet = smooth(state.wet, wet);
        left[i] = q31::multiply(q31::shift_right(sum[2 * i], shift), state.wet);
        right[i] = q31::multiply(q31::shift_right(sum[2 * i + 1], shift), state.wet);
    }
}
}
