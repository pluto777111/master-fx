#pragma once

#include <opxy/audio.hpp>
#include <opxy/q31.hpp>
#include "ott_tables.hpp"

// Copied from METRIC-2 Geometry OTT Three-Pole Trial (ott.hpp), with the
// mix-bus limiter removed, the output block moved to caller scratch and
// a first-order, phase-coherent band split (see Split) and a fixed Loud
// anchor in place of the adaptive Level Match (see Controls).
// Fixed-point port of David Braun's MIT-licensed co.xfer_ott model in the
// Faust Libraries revision ecf019c75d9860903d854c8c72a0907c8ac3b4e4.
// The Crossover control keeps the trial's coefficient table; only its
// first-order allpass coefficient is used here.
namespace ottsend_ott {
using opxy::i32;
using opxy::i64;
using opxy::u32;
namespace q31 = opxy::q31;

enum Focus { Stereo, Mid, Side, Mono };
enum Character { Drum, Pad, Mix };

struct Controls {
    constexpr Controls(i32 d = q31::maximum, i32 c = Mix) : depth(d), character(c) {}
    i32 depth = q31::maximum;
    i32 time = q31::maximum / 2;
    i32 low_trim = q31::maximum / 2;
    i32 high_trim = q31::maximum / 2;
    i32 crossover = q31::maximum / 2;
    i32 upward = q31::maximum / 2;
    i32 downward = q31::maximum / 2;
    i32 level_match = q31::maximum;
    i32 low_protect = 0;
    i32 focus = Stereo;
    i32 character;
    // OTT Send: when anchor is set, each band's gain is offset so that a
    // band at anchor_db (envelope dB, db_unit steps) leaves at its own level:
    // loud material passes at about unity whatever the controls, and only
    // quieter material is lifted. Fixed by the controls alone, so it
    // never follows the music (no ducking).
    bool anchor = false;
    i32 anchor_db = 0;
};

class Processor {
    static constexpr i32 db_unit = 1 << 16;
    // Keep the installed build's gain timing around transients.


    struct Coefficients {
        i32 first, second1_half, second2;
    };

    static i32 average(i32 a, i32 b) {
        return (a & b) + ((a ^ b) >> 1);
    }

    struct FirstOrder {
        i32 previous_input = 0, previous_output = 0;
        bool equal_history(const FirstOrder& other) const {
            return previous_input == other.previous_input && previous_output == other.previous_output;
        }
        void fold(const FirstOrder& other) {
            previous_input = average(previous_input, other.previous_input);
            previous_output = average(previous_output, other.previous_output);
        }
        i32 tick(i32 input, i32 coefficient) {
            const i32 output = previous_input + rounded(coefficient, input - previous_output);
            previous_input = input;
            previous_output = output;
            return output;
        }
    };

    // OTT Send's crossover: first-order complementary splits. low is
    // (x + AP)/2 with a 110 Hz first-order allpass (Xfer's 88 Hz ran through
    // the middle of kick and bass fundamentals; at 110 Hz a 45-60 Hz
    // fundamental is 77-86% low band, so the sub is compressed as one), a one-pole
    // lowpass, and the rest its exact complement; mid and high split the rest
    // the same way at the Crossover frequency. The bands sum to the input, in
    // phase, and any set of positive band gains is a pair of smooth shelves,
    // so the return blends with the stock mixer's dry track without notches.
    // The insert's steep allpass split cancelled up to 10.6 dB of a half-send
    // blend near both crossovers; this one 0.3 dB. Band independence is
    // about the same (a loud 60 Hz tone moves quiet mids 3..8 dB either way).
    struct Split {
        FirstOrder bass_first, upper_first;
        bool equal_history(const Split& other) const {
            return bass_first.equal_history(other.bass_first) && upper_first.equal_history(other.upper_first);
        }
        void fold(const Split& other) {
            bass_first.fold(other.bass_first);
            upper_first.fold(other.upper_first);
        }
        void tick(i32 input, i32 (&bands)[3], const Coefficients& c) {
            const i32 low = average(input, bass_first.tick(input, -2114088551));
            const i32 rest = input - low;
            const i32 mid = average(rest, upper_first.tick(rest, c.first));
            bands[0] = low;
            bands[1] = mid;
            bands[2] = rest - mid;
        }
    };

    struct Curve {
        i32 up_threshold, down_threshold, up_width, down_width;
        i32 inv_up_width, inv_down_width, up_slope, makeup, cap, floor;
        i32 makeup_a, makeup_b, makeup_c, down_a, down_b, down_c;
        i32 attack;
        const i32* release;
    };

    struct Band {
        i64 envelope = 0; // stereo mean power, Q44
        i64 gain_envelope = 0;
        i32 gain = 0, step = 0;
    };

public:
    // Output ceilings in Q25.
    static constexpr i32 track_ceiling = 29905418; // -1 dBFS
    static constexpr i32 mix_ceiling = 23754718;   // -3 dBFS
    constexpr Processor(i32 ceiling = track_ceiling) : ceiling_(ceiling) {}
    void reset() { *this = Processor{ceiling_}; }
    void reset_signal() {
        const i32 correction = match_db_;
        reset();
        match_db_ = correction;
    }
    bool settled() const { return silent_blocks_ >= tail_blocks; }

    // scratch: 2 * opxy::block_frames words of 64-bit working space, kept
    // off the audio stack by the send effect, which owns it.
    void process(i32* sum, const Controls& controls, i64* scratch) {
        if (!controls.depth) {
            if (initialized_) reset();
            return;
        }
        const bool matching = controls.level_match != 0;
        const bool lean = controls.character == Mix;
        bool silent = true;
        bool mono = true;
        const bool force_mono = controls.focus == Mono;
        // Side focus corrects only the Side component, so Level Match meters
        // Side energy there.
        const bool side_focus = controls.focus == Side;
        i64 dry_power = 0;
        i32 dry_low = 0, dry_high = 0;
        repair_block_start(sum, force_mono);
        for (u32 frame = 0; frame < opxy::block_frames; ++frame) {
            if (force_mono) {
                const i32 mean = static_cast<i32>((static_cast<i64>(sum[2 * frame]) + sum[2 * frame + 1]) >> 1);
                sum[2 * frame] = sum[2 * frame + 1] = mean;
            }
            const i32 left = sum[2 * frame], right = sum[2 * frame + 1];
            if (matching) {
                dry_low = min(dry_low, min(left, right));
                dry_high = max(dry_high, max(left, right));
            }
            mono = mono && left == right;
            silent = silent && left == 0 && right == 0;
            if (matching && (!lean || (frame & 1) == meter_parity_))
                dry_power += side_focus ? 2 * meter_square(((left >> 1) - (right >> 1)) >> 16)
                                        : meter_square(left >> 16) + meter_square(right >> 16);
        }
        // The input's recent peak: instant rise, about 0.74 s fall.
        if (matching) {
            const i32 dry_peak = max(dry_high, magnitude(dry_low));
            if (dry_peak >= input_peak_) input_peak_ = dry_peak;
            else input_peak_ -= (input_peak_ - dry_peak) >> 9;
        } else {
            input_peak_ = 0;
        }
        if (!silent) silent_blocks_ = 0;
        else if (++silent_blocks_ >= tail_blocks) {
            for (u32 i = 0; i < 2 * opxy::block_frames; ++i) sum[i] = 0;
            return;
        }
        update_crossover(controls.crossover);
        if (force_mono || (mono && !side_focus && (!stereo_seen_ || split_[0].equal_history(split_[1])))) {
            if (force_mono && stereo_seen_) split_[0].fold(split_[1]);
            stereo_seen_ = false;
            if (lean) process_channels<1, true>(sum, controls, dry_power, scratch);
            else process_channels<1, false>(sum, controls, dry_power, scratch);
            meter_parity_ ^= 1;
            return;
        }
        if (!stereo_seen_) {
            // Restore the other channel's filter history when the input first
            // differs. Mono can resume when both filter histories agree.
            split_[1] = split_[0];
            stereo_seen_ = true;
        }
        if (lean) process_channels<2, true>(sum, controls, dry_power, scratch);
        else process_channels<2, false>(sum, controls, dry_power, scratch);
        meter_parity_ ^= 1;
    }

private:
    static constexpr u32 crossover_batch = 8;

    template <u32 channels>
    __attribute__((noinline)) void split_batch(const i32* sum, i32 (&bands)[crossover_batch][2][3]) {
        for (u32 ch = 0; ch < channels; ++ch)
            for (u32 frame = 0; frame < crossover_batch; ++frame)
                split_[ch].tick(q31::shift_right(sum[2 * frame + ch], 3), bands[frame][ch], upper_);
    }

    template <u32 channels, bool lean>
    void process_channels(i32* sum, const Controls& controls, i64 dry_power, i64* output) {
        static constexpr Curve curves[] = {
            {-3015777,-2551978,3618,32768,1187246,131072,49012,919785,2352808,-1720975,
             120468,-79576,24645,63248,2067,221,15274,faust_tables::release_low_q22},
            {-3053224,-2281990,29550,34736,145345,123647,49546,593234,2377974,-2077491,
             107381,-54542,12696,63020,1445,1071,15822,faust_tables::release_mid_q22},
            {-3108982,-2732058,2215,32768,1938935,131072,48980,921698,2350907,-1700659,
             120875,-80428,25090,63757,3787,-2008,9836,faust_tables::release_high_q22},
        };
        const i32 depth = lean ? controls.depth - controls.depth / 4 : controls.depth;
        const i32 gain_period = lean || controls.character == Pad ? 8 : 4;
        const bool focus = channels == 2 && (controls.focus == Mid || controls.focus == Side);
        const bool side = controls.focus == Side;
        // Keep a modest fixed depth trim for headroom. The stronger legacy
        // trim compounded the downward compression on dense material.
        constexpr i32 depth_trim = 3 * db_unit;
        const i32 added_db = -q31::multiply(depth, depth_trim);
        const i32 protected_depth = controls.low_protect ? q31::multiply(depth, q31::maximum - controls.low_protect) : depth;
        i32 trims[] = {trim_db(controls.low_trim) - q31::multiply(protected_depth, depth_trim),
                       added_db, trim_db(controls.high_trim) + added_db};
        i32 rise[3], fall[3], fixed_db[3], attack[3], release[3], segment_attack[3], segment_release[3];
        i64 first_power[3] = {};
        const i32 downward = down_strength(controls.downward);
        for (u32 band = 0; band < 3; ++band) {
            const auto& curve = curves[band];
            const i32 band_depth = band == 0 ? protected_depth : depth;
            const i32 makeup = depth_curve(band_depth, curve.makeup_a, curve.makeup_b, curve.makeup_c);
            const i32 down = depth_curve(band_depth, curve.down_a, curve.down_b, curve.down_c);
            rise[band] = q31::multiply(band_depth, q31::multiply(controls.upward, 2 * curve.up_slope));
            fall[band] = min(db_unit, mul_q16(down, downward));
            fixed_db[band] = mul_q16(makeup, curve.makeup);
            const i32 decay = lookup_control(curve.release, controls.time, 6);
            attack[band] = lean ? pair_coefficient(curve.attack) : curve.attack;
            release[band] = lean ? pair_coefficient(decay) : decay;
            segment_attack[band] = segment_coefficient(curve.attack);
            segment_release[band] = segment_coefficient(decay);
        }
        // The anchor: each band's gain at anchor_db, from the same curve the
        // loop below evaluates, is cancelled, along with the depth headroom
        // trim, so loud material keeps its level and tonal balance. Low and
        // High stay as the user's band trims.
        if (controls.anchor) {
            for (u32 band = 0; band < 3; ++band) {
                const auto& curve = curves[band];
                const i32 db = controls.anchor_db;
                const i32 up = mul_q16(rise[band],
                    soft_hinge(curve.up_threshold - db, curve.up_width, curve.inv_up_width));
                const i32 down = mul_q16(fall[band],
                    soft_hinge(db - curve.down_threshold, curve.down_width, curve.inv_down_width));
                const i32 user = band == 0 ? trim_db(controls.low_trim) : band == 2 ? trim_db(controls.high_trim) : 0;
                trims[band] = user - max(curve.floor, fixed_db[band] + min(curve.cap, up) - down);
            }
        }
        for (u32 band = 0; band < 3; ++band) trims[band] += match_db_;

        i64 peak = 0;
        i64 wet_power = 0;
        // Ignore blocks below approximately -60 dBFS RMS, including tails.
        const bool matching = controls.level_match != 0;
        const bool meter_active = matching && dry_power >= (lean ? 69000 : 138000);
        i32 bands[crossover_batch][2][3];
        // The send's fast path (Stereo or Mono focus, Mix or Pad character,
        // no Level Match: every send setting except Mid, Side and Drum).
        // Same crossover, gain law and gain timing; per 8-frame segment:
        //  - the band gain multiply is one word wide below +18 dB, with the
        //    same truncation as the wide product (exact);
        //  - the detector squares each band shifted by its own segment peak
        //    to 13 bits (16-bit products, about 0.001 dB of resolution at
        //    any level) and updates the envelope once, with the segment's
        //    equivalent coefficient, 1 - (1 - c)^8.
        if (!matching && !focus && gain_period == 8) {
            for (u32 start = 0; start < opxy::block_frames; start += crossover_batch) {
                split_batch<channels>(sum + 2 * start, bands);
                i64 wet[crossover_batch][2] = {};
                for (u32 band = 0; band < 3; ++band) {
                    auto& state = bands_[band];
                    const auto& curve = curves[band];
                    const i64 difference = state.envelope - state.gain_envelope;
                    const i64 tolerance = state.gain_envelope >> 5;
                    if (!start || difference < -tolerance || difference > tolerance) {
                        state.gain_envelope = state.envelope;
                        const i32 db = level_db(state.envelope);
                        const i32 up = mul_q16(rise[band],
                            soft_hinge(curve.up_threshold - db, curve.up_width, curve.inv_up_width));
                        const i32 down = mul_q16(fall[band],
                            soft_hinge(db - curve.down_threshold, curve.down_width, curve.inv_down_width));
                        const i32 gain_db = max(curve.floor, fixed_db[band] + min(curve.cap, up) - down) +
                            trims[band];
                        const i32 next = gain_linear(gain_db);
                        if (!initialized_ && start == 0) state.gain = next;
                        state.step = (next - state.gain) / 8;
                    } else {
                        state.step = 0;
                    }
                    i32 gain = state.gain;
                    const i32 step = state.step;
                    const i32 last = gain + 8 * step;
                    if (gain >= 0 && last >= 0 && gain < (1 << 22) && last < (1 << 22)) {
                        for (u32 frame = 0; frame < crossover_batch; ++frame) {
                            gain += step;
                            const i32 scaled = gain << 9;
                            for (u32 ch = 0; ch < channels; ++ch)
                                wet[frame][ch] += q31::multiply(bands[frame][ch][band], scaled);
                        }
                    } else {
                        for (u32 frame = 0; frame < crossover_batch; ++frame) {
                            gain += step;
                            for (u32 ch = 0; ch < channels; ++ch)
                                wet[frame][ch] += q31::wide(bands[frame][ch][band], gain) >> 22;
                        }
                    }
                    state.gain = gain;

                    u32 bits = 0;
                    for (u32 frame = 0; frame < crossover_batch; ++frame)
                        for (u32 ch = 0; ch < channels; ++ch) {
                            const i32 x = bands[frame][ch][band];
                            bits |= static_cast<u32>(x ^ (x >> 31));
                        }
                    i64 measured = 0;
                    if (bits) {
                        const i32 length = 32 - static_cast<i32>(leading_zeros(bits));
                        const i32 shift = length > 13 ? length - 13 : 0;
                        i32 total = 0;
                        for (u32 frame = 0; frame < crossover_batch; ++frame)
                            for (u32 ch = 0; ch < channels; ++ch) {
                                const i32 level = static_cast<short>(bands[frame][ch][band] >> shift);
                                total += level * level;
                            }
                        // The mean over the segment of the per-frame power
                        // (L^2 + R^2) >> 13, or L^2 >> 12 in mono.
                        const i32 scale = 2 * shift - (channels == 1 ? 15 : 16);
                        // A multiply, not a 64-bit shift (a runtime call on the device);
                        // scale is at most 2 * 19 - 15 = 23.
                        measured = scale >= 0 ? q31::wide(total, 1 << scale) : total >> -scale;
                    }
                    const i64 delta = measured - state.envelope;
                    const i32 coefficient = delta > 0 ? segment_attack[band] : segment_release[band];
                    const i32 whole = static_cast<i32>(delta >> 22);
                    const i32 fraction = static_cast<i32>(delta) & ((1 << 22) - 1);
                    state.envelope += q31::wide(whole, coefficient) + (q31::wide(fraction, coefficient) >> 22);
                }
                for (u32 frame = 0; frame < crossover_batch; ++frame)
                    for (u32 ch = 0; ch < channels; ++ch) {
                        const i64 sample = wet[frame][ch];
                        output[2 * (start + frame) + ch] = sample;
                        const i64 magnitude = sample < 0 ? -sample : sample;
                        if (magnitude > peak) peak = magnitude;
                    }
            }
        } else
        for (u32 frame = 0; frame < opxy::block_frames; ++frame) {
            const u32 in_batch = frame & (crossover_batch - 1);
            if (!in_batch) split_batch<channels>(sum + 2 * frame, bands);
            const auto& stereo = bands[in_batch];

            i64 wet[2] = {};
            for (u32 band = 0; band < 3; ++band) {
                auto& state = bands_[band];
                const auto& curve = curves[band];
                const i64 left_power = square(stereo[0][band]);
                const i32 selected = focus ? static_cast<i32>((static_cast<i64>(stereo[0][band]) +
                    (side ? -static_cast<i64>(stereo[1][band]) : stereo[1][band])) >> 1) : 0;
                // Side follows the whole signal's level, Mid^2 + Side^2. On its
                // own, near-silent Side would draw the full upward gain.
                const i64 power = focus && !side ? square(selected) >> 12 : channels == 1 ? left_power >> 12
                    : (left_power + square(stereo[1][band])) >> 13;
                // Mix integrates both samples of the pair with the equivalent
                // two-sample time constant. Audio and crossover stay full rate.
                if (!lean || (frame & 1)) {
                    const i64 measured = lean ? (power + first_power[band]) >> 1 : power;
                    const i64 delta = measured - state.envelope;
                    const i32 coefficient = delta > 0 ? attack[band] : release[band];
                    const i32 whole = static_cast<i32>(delta >> 22);
                    const i32 fraction = static_cast<i32>(delta) & ((1 << 22) - 1);
                    state.envelope += q31::wide(whole, coefficient) +
                        (q31::wide(fraction, coefficient) >> 22);
                } else {
                    first_power[band] = power;
                }
                if (!(frame & (gain_period - 1))) {
                    // Recompute at each block boundary so knob and Level Match
                    // changes apply immediately. Within the block, a 1/32
                    // change in envelope power is about 0.14 dB.
                    const i64 difference = state.envelope - state.gain_envelope;
                    const i64 tolerance = state.gain_envelope >> 5;
                    if (!frame || difference < -tolerance || difference > tolerance) {
                        state.gain_envelope = state.envelope;
                        const i32 db = level_db(state.envelope);
                        const i32 up = mul_q16(rise[band],
                            soft_hinge(curve.up_threshold - db, curve.up_width, curve.inv_up_width));
                        const i32 down = mul_q16(fall[band],
                            soft_hinge(db - curve.down_threshold, curve.down_width, curve.inv_down_width));
                        const i32 gain_db = max(curve.floor, fixed_db[band] + min(curve.cap, up) - down) +
                            trims[band];
                        const i32 next = gain_linear(gain_db);
                        if (!initialized_ && frame == 0) state.gain = next;
                        const i32 change = next - state.gain;
                        state.step = gain_period == 8 ? change / 8 : change / 4;
                    } else {
                        state.step = 0;
                    }
                }
                state.gain += state.step;
                if (focus) {
                    // Preserve the other component with the same crossover phase.
                    const i64 delta = (q31::wide(selected, state.gain) >> 22) - (selected >> 3);
                    wet[0] += (stereo[0][band] >> 3) + delta;
                    wet[1] += (stereo[1][band] >> 3) + (side ? -delta : delta);
                } else {
                    for (u32 ch = 0; ch < channels; ++ch)
                        wet[ch] += q31::wide(stereo[ch][band], state.gain) >> 22;
                }
            }
            const bool metered = meter_active && (!lean || (frame & 1) == meter_parity_);
            if (metered && focus && side)
                wet_power += 2 * meter_square(((wet[0] >> 1) - (wet[1] >> 1)) >> 10);
            for (u32 ch = 0; ch < channels; ++ch) {
                const i64 sample = wet[ch];
                output[2 * frame + ch] = sample;
                if (metered && !(focus && side))
                    wet_power += (channels == 1 ? 2 : 1) * meter_square(sample >> 10);
                const i64 magnitude = sample < 0 ? -sample : sample;
                if (magnitude > peak) peak = magnitude;
            }
        }
        initialized_ = true;
        // With Level Match on, the output matches the input's loudness, and
        // its peaks stay within about 2 dB (x1.25) of the input's recent peak:
        // upward compression otherwise turns each onset into a spike far above
        // anything the stock mixer after the insert expects. The 2 dB leaves
        // room for the band balance to reshape a steady waveform.
        const i32 input_ceiling = (input_peak_ >> 6) + (input_peak_ >> 8);
        const i32 ceiling = matching ? min(ceiling_, max(input_ceiling, 64)) : ceiling_;
        const i32 limit = peak_limit(peak, ceiling);
        if (limiter_ < limit) limiter_ += (limit - limiter_) / 4 + 1;
        else limiter_ = limit;
        if (lean && meter_active && limiter_ < q31::maximum) {
            const i32 gain = limiter_ >> 16;
            const i32 power_gain = (gain * gain) >> 15;
            const i32 low = static_cast<i32>(wet_power) & 32767;
            wet_power = q31::wide(static_cast<i32>(wet_power >> 15), power_gain) +
                        (q31::wide(low, power_gain) >> 15);
        }
        update_level_match(matching, meter_active, dry_power, wet_power, lean, limiter_ < q31::maximum);
        for (u32 frame = 0; frame < opxy::block_frames; ++frame) {
            for (u32 ch = 0; ch < channels; ++ch)
                sum[2 * frame + ch] = q31::shift_left(apply_limit(output[2 * frame + ch], limiter_), 6);
            if (channels == 1) sum[2 * frame + 1] = sum[2 * frame];
        }
    }

    // The stock engine starts notes on block boundaries, and the first
    // sample of such a block can dip below its neighbours. Inaudible in the
    // dry mix, the send's high band turns it into a pop. Before processing,
    // the first sample of each block may stray from the midpoint of its
    // neighbours (the previous block's last sample and its own second) by
    // at most 1/16 of the input's recent peak (-24 dB); every other sample
    // is untouched.
    void repair_block_start(i32* sum, bool force_mono) {
        i32 peak = 0;
        for (u32 i = 0; i < 2 * opxy::block_frames; ++i) peak = max(peak, magnitude(sum[i]));
        // Instant rise, about 0.74 s fall.
        if (peak >= repair_peak_) repair_peak_ = peak;
        else repair_peak_ -= (repair_peak_ - peak) >> 9;
        const i64 limit = repair_peak_ >> 4;
        for (u32 ch = 0; ch < 2; ++ch) {
            i32 first = sum[ch];
            if (force_mono) first = static_cast<i32>((static_cast<i64>(sum[0]) + sum[1]) >> 1);
            const i32 second = force_mono
                ? static_cast<i32>((static_cast<i64>(sum[2]) + sum[3]) >> 1) : sum[2 + ch];
            const i64 middle = (static_cast<i64>(last_input_[ch]) + second) >> 1;
            const i64 deviation = first - middle;
            // middle +/- limit can pass full scale near it: saturate.
            if (deviation > limit) sum[ch] = static_cast<i32>(middle + limit > q31::maximum ? q31::maximum : middle + limit);
            else if (deviation < -limit) sum[ch] = static_cast<i32>(middle - limit < q31::minimum ? q31::minimum : middle - limit);
            const u32 last = 2 * (opxy::block_frames - 1) + ch;
            last_input_[ch] = force_mono
                ? static_cast<i32>((static_cast<i64>(sum[last - ch]) + sum[last - ch + 1]) >> 1) : sum[last];
        }
    }

    static constexpr u32 tail_blocks = 128;
    i32 ceiling_;
    Split split_[2];
    Coefficients upper_{}, upper_target_{};
    i32 crossover_value_ = -1;
    Band bands_[3];
    u32 silent_blocks_ = 0;
    bool stereo_seen_ = false;
    bool initialized_ = false;
    i32 limiter_ = q31::maximum;
    i32 input_peak_ = 0;
    i32 repair_peak_ = 0;
    i32 last_input_[2] = {};
    i32 match_db_ = 0;
    u32 metered_blocks_ = 0, limited_blocks_ = 0, meter_parity_ = 0;
    i64 dry_meter_ = 0, wet_meter_ = 0;

    void update_crossover(i32 value) {
        static constexpr Coefficients table[] = {
            {-1861414001, -1984808451, 1862767229},
            {-1829141867, -1963917658, 1831019614},
            {-1793513839, -1940240204, 1796114776},
            {-1754241928, -1913389482, 1757837541},
            {-1711025211, -1882925153, 1715985256},
            {-1663551139, -1848346648, 1670377385},
            {-1611496923, -1809086343, 1620867626},
            {-1554530841, -1764502565, 1567358979},
            {-1492313148, -1713872602, 1509822168},
            {-1415701887, -1648755945, 1440442451},
            {-1331512832, -1573686627, 1366320671},
            {-1239216742, -1487212035, 1287963571},
            {-1138248712, -1387710207, 1206187645},
            {-1027983385, -1273381080, 1122199496},
            {-907694011, -1142235993, 1037693203},
            {-776487430, -992081593, 954972547},
            {-633202617, -820491969, 877113600},
        };
        if (value != crossover_value_) {
            crossover_value_ = value;
            const u32 segment = static_cast<u32>(value) >> 27;
            const i32 fraction = (value & ((1 << 27) - 1)) * 16;
            const auto& a = table[segment];
            const auto& b = table[segment + 1];
            if (value == q31::maximum / 2) upper_target_ = table[8];
            else upper_target_ = {
                a.first + q31::multiply(b.first - a.first, fraction),
                a.second1_half + q31::multiply(b.second1_half - a.second1_half, fraction),
                a.second2 + q31::multiply(b.second2 - a.second2, fraction)
            };
        }
        const auto update = [&](i32 current, i32 target) {
            const i32 delta = target - current;
            return !initialized_ || (delta >= -8 && delta <= 8) ? target : current + delta / 8;
        };
        upper_.first = update(upper_.first, upper_target_.first);
        upper_.second1_half = update(upper_.second1_half, upper_target_.second1_half);
        upper_.second2 = update(upper_.second2, upper_target_.second2);
    }

    // The envelope coefficient for one update per 8 frames, 1 - (1 - c)^8.
    static i32 segment_coefficient(i32 single) {
        i32 hold = (1 << 22) - single;
        for (u32 i = 0; i < 3; ++i) hold = static_cast<i32>(q31::wide(hold, hold) >> 22);
        return (1 << 22) - hold;
    }

    static i32 pair_coefficient(i32 single) {
        return 2 * single - static_cast<i32>(q31::wide(single, single) >> 22);
    }

    static i64 meter_square(i64 sample) {
        constexpr i32 bound = 8 << 15;
        const i32 value = sample > bound ? bound : sample < -bound ? -bound : static_cast<i32>(sample);
        return q31::wide(value, value);
    }

    void update_level_match(bool matching, bool active, i64 dry, i64 wet, bool lean, bool limiting) {
        if (!matching) {
            metered_blocks_ = limited_blocks_ = 0;
            dry_meter_ = wet_meter_ = 0;
            // Ramp back to the uncorrected Faust gain without an audible jump.
            match_db_ += max(-1024, min(1024, -match_db_));
            return;
        }
        if (!active) return;
        dry_meter_ += dry;
        wet_meter_ += wet;
        if (limiting) ++limited_blocks_;
        if (++metered_blocks_ < 16) return;
        if (wet_meter_) {
            // The reference and processed energy have the same units, so
            // their dB difference needs no calibration for meter window size.
            // Reuse the band gain stages for correction before the limiter.
            const i32 limit = lean ? db_unit / 4 : db_unit / 8;
            const i32 error = level_db(dry_meter_) - level_db(wet_meter_);
            const i32 offset = lean ? error / 4 : q31::multiply(error, 178956971);
            const i32 step = max(-limit, min(limit, offset));
            // A few isolated peaks can hit the ceiling while the mix is still
            // quieter overall. Only block small positive corrections during
            // persistent limiting.
            if (!lean || step <= 0 || limited_blocks_ < 12 || error > db_unit / 2)
                match_db_ = max(-12 * db_unit, min(12 * db_unit, match_db_ + step));
        }
        metered_blocks_ = limited_blocks_ = 0;
        dry_meter_ = wet_meter_ = 0;
    }

    static i32 min(i32 a, i32 b) { return a < b ? a : b; }
    static i32 magnitude(i32 x) { return x < 0 ? (x == q31::minimum ? q31::maximum : -x) : x; }
    static i32 max(i32 a, i32 b) { return a > b ? a : b; }
    static i32 mul_q16(i32 a, i32 b) { return static_cast<i32>(q31::wide(a, b) >> 16); }
    static i32 rounded(i32 coefficient, i32 sample) {
        // One rounded fractional multiply on the device, instead of a 64-bit
        // product, add and shift.
        return q31::multiply_rounded(coefficient, sample);
    }
    static i64 square(i32 x) {
        constexpr i32 bound = 4 << 28;
        x = min(bound, max(-bound, x));
        return q31::wide(x, x);
    }
    static i32 trim_db(i32 value) {
        return q31::multiply(value - q31::maximum / 2, 24 * db_unit);
    }
    static i32 depth_curve(i32 depth, i32 a, i32 b, i32 c) {
        return q31::multiply(depth, a + q31::multiply(depth, b + q31::multiply(depth, c)));
    }
    static i32 lookup_control(const i32* table, i32 value, u32 bits) {
        const u32 index = static_cast<u32>(value) >> (31 - bits);
        const i32 fraction = (value & (q31::maximum >> bits)) << bits;
        return table[index] + q31::multiply(table[index + 1] - table[index], fraction);
    }
    static i32 down_strength(i32 value) {
        // Upstream's fitted curve below 1, then a straight line up to 2.
        if (value >= q31::maximum / 2) return value >> 14;
        constexpr i32 points[] = {0, 12433, 25517, 38669, 51978, 65536, 65536};
        const u32 step = static_cast<u32>(value >> 15) * 10;
        const u32 index = step >> 16;
        return points[index] + mul_q16(points[index + 1] - points[index], step & 65535u);
    }
    static i32 soft_hinge(i32 value, i32 width, i32 inverse) {
        const i32 distance = value < 0 ? -value : value;
        const i32 positive = max(0, value);
        if (distance >= 8 * width) return positive;
        const i32 position = 4 * mul_q16(distance, inverse);
        const u32 index = static_cast<u32>(position) >> 16;
        if (index >= 32) return positive;
        const auto* table = faust_tables::softplus_q16;
        return positive + mul_q16(width, table[index] + mul_q16(table[index + 1] - table[index], position & 65535));
    }
    static i32 level_db(i64 energy) {
        if (!energy) return -200 * db_unit;
        const u32 hi = static_cast<u32>(energy >> 32);
        const u32 word = hi ? hi : static_cast<u32>(energy);
        const u32 shift = leading_zeros(word);
        const u32 low = static_cast<u32>(energy);
        const u32 normalized = hi ? (hi << shift) | (low >> (32 - shift)) : low << shift;
        const u32 index = (normalized >> 26) & 31u;
        const i32 fraction = (normalized >> 10) & 65535u;
        const auto* table = faust_tables::log2_q16;
        const i32 octave = (hi ? 63 : 31) - static_cast<i32>(shift) - 44;
        return mul_q16(197283, octave * db_unit + table[index] +
                       mul_q16(table[index + 1] - table[index], fraction));
    }
    static u32 leading_zeros(u32 word) {
        // Machine code carries no platform conditionals or runtime calls
        // (__builtin_clz becomes a libgcc call on the device): a five-step
        // binary search. word is never 0 here.
        u32 count = 0;
        if (!(word & 0xffff0000u)) { count += 16; word <<= 16; }
        if (!(word & 0xff000000u)) { count += 8; word <<= 8; }
        if (!(word & 0xf0000000u)) { count += 4; word <<= 4; }
        if (!(word & 0xc0000000u)) { count += 2; word <<= 2; }
        if (!(word & 0x80000000u)) { count += 1; }
        return count;
    }
    static i32 gain_linear(i32 db) {
        const i32 octave = mul_q16(db, 10885);
        const i32 shift = q31::shift_right(octave, 16);
        const u32 fraction = static_cast<u32>(octave) & 65535u;
        const u32 index = fraction >> 11;
        const auto* table = faust_tables::exp2_q20;
        const i32 gain = (table[index] +
            mul_q16(table[index + 1] - table[index], (fraction & 2047u) << 5)) >> 1; // Q19
        return shift < 0 ? q31::shift_right(gain, -shift) : q31::shift_left(gain, shift);
    }
    template <class Unsigned>
    static i32 limiter_ratio(Unsigned peak, Unsigned remainder) {
        u32 gain = 0;
        for (u32 bit = 0; bit < 23; ++bit) {
            remainder <<= 1;
            gain <<= 1;
            if (remainder >= peak) {
                remainder -= peak;
                ++gain;
            }
        }
        return static_cast<i32>(gain << 8);
    }
    static i32 peak_limit(i64 peak, i32 ceiling) {
        if (peak <= ceiling) return q31::maximum;
        // The doubled remainder fits in one word when peak is at most 2^31.
        // Keep the same quotient and use the wide path only on overloads.
        if (peak <= (static_cast<i64>(1) << 31))
            return limiter_ratio(static_cast<u32>(peak), static_cast<u32>(ceiling));
        using u64 = __UINT64_TYPE__;
        return limiter_ratio(static_cast<u64>(peak), static_cast<u64>(ceiling));
    }
    static i32 apply_limit(i64 sample, i32 gain) {
        if (gain == q31::maximum) return static_cast<i32>(sample);
        if (sample <= q31::maximum && sample >= q31::minimum)
            return q31::multiply(static_cast<i32>(sample), gain);
        // Keep overloads in wide precision until after the shared gain.
        const i64 upper = q31::wide(static_cast<i32>(sample >> 16), gain);
        const i64 lower = q31::wide(static_cast<i32>(sample & 65535), gain);
        return static_cast<i32>((upper + (lower >> 16)) >> 15);
    }
};

}
