// OTT Send's own sound checks, compiled for the host and run by
// python sdk.py test --machine <folder>.
#include "../fx.cpp"
#include <array>
#include <cmath>
#include <cstdio>

namespace {
using opxy::i32;
using opxy::u32;
const i32 kMax = 0x7fffffff;
const u32 kFrames = opxy::block_frames;

// Shift-row enum word for choice `index` of `count`, the middle of its range.
i32 choice_word(u32 index, u32 count) {
    const unsigned long long span = 0x80000000ull / count;
    return static_cast<i32>(span * index + span / 2);
}

struct Params {
    i32 words[12];
    Params() {
        const double defaults[8] = {1, 0.5, 0.5, 1, 0.5, 0.5, 0.5, 0.5};
        for (u32 i = 0; i < 8; ++i) words[i] = static_cast<i32>(defaults[i] * kMax);
        words[8] = choice_word(0, 3);   // Mix
        words[9] = choice_word(0, 4);   // Stereo
        words[10] = choice_word(0, 2);  // Match Loud
        words[11] = choice_word(0, 4);  // Drive 0 dB
    }
};

struct Run {
    ottsend::State state;
    i32 memory[ottsend::kBufferWords + 1];
    opxy::Buffer buffer;
    explicit Run(bool unaligned = false) {
        // Garbage, as stock leaves the buffer: process must not read it.
        for (auto& word : memory) word = 0x5a5a5a5a;
        buffer = {memory + (unaligned ? 1 : 0), ottsend::kBufferWords};
        ottsend::initialize(state);
    }
    // One block of a stereo sine at `amplitude` (full scale 1); returns output RMS
    // and input RMS of the block in *in_rms.
    double block(const Params& p, double amplitude, double hz, u32 n, double* in_rms = nullptr,
                 bool stereo = false) {
        i32 left[kFrames], right[kFrames];
        double in = 0, out = 0;
        for (u32 i = 0; i < kFrames; ++i) {
            const double t = static_cast<double>(n * kFrames + i) / 44100.0;
            const double s = amplitude * std::sin(2 * M_PI * hz * t);
            left[i] = static_cast<i32>(s * kMax);
            right[i] = stereo ? static_cast<i32>(0.5 * s * kMax) : left[i];
            in += s * s;
        }
        ottsend::process(state, buffer, left, right, p.words);
        for (u32 i = 0; i < kFrames; ++i) {
            const double l = left[i] / static_cast<double>(kMax);
            out += l * l;
        }
        if (in_rms) *in_rms = std::sqrt(in / kFrames);
        return std::sqrt(out / kFrames);
    }
    // Average RMS over blocks [from, to).
    double steady(const Params& p, double amplitude, double hz, u32 from, u32 to, double* in_rms = nullptr,
                  bool stereo = false) {
        double sum = 0, in_sum = 0;
        for (u32 n = 0; n < to; ++n) {
            double in = 0;
            const double out = block(p, amplitude, hz, n, &in, stereo);
            if (n >= from) { sum += out * out; in_sum += in * in; }
        }
        if (in_rms) *in_rms = std::sqrt(in_sum / (to - from));
        return std::sqrt(sum / (to - from));
    }
};

double db(double ratio) { return 20 * std::log10(ratio); }
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
}

int main() {
    // Outside a send: silence.
    {
        ottsend::State state;
        ottsend::initialize(state);
        i32 left[kFrames], right[kFrames];
        for (u32 i = 0; i < kFrames; ++i) left[i] = right[i] = 1 << 28;
        Params p;
        ottsend::process(state, opxy::Buffer{nullptr, 0}, left, right, p.words);
        bool silent = true;
        for (u32 i = 0; i < kFrames; ++i) silent = silent && !left[i] && !right[i];
        check(silent, "no buffer must give silence");
    }
    // Silence in, silence out, from garbage buffer contents.
    {
        Run run;
        Params p;
        bool silent = true;
        for (u32 n = 0; n < 40; ++n) silent = silent && run.block(p, 0, 100, n) == 0;
        check(silent, "silence in must give silence out");
    }
    // Depth 0: the send returns unchanged, scaled by Wet.
    {
        Run run;
        Params p;
        p.words[0] = 0;
        p.words[2] = kMax;
        double in = 0;
        const double out = run.steady(p, 0.1, 440, 4, 20, &in);
        check(std::fabs(db(out / in)) < 0.05, "Depth 0 at full Wet must pass the send through");
        Params half = p;
        half.words[2] = kMax / 2;
        Run run2;
        const double out2 = run2.steady(half, 0.1, 440, 8, 20, &in);
        check(std::fabs(db(out2 / in) - db(0.5)) < 0.1, "Wet 50% must return half the level");
        Params mute = p;
        mute.words[2] = 0;
        Run run3;
        check(run3.steady(mute, 0.1, 440, 8, 20) < 1e-6, "Wet 0 must return silence");
    }
    // Upward compression: with Level Match off, a quiet send comes back louder
    // relative to its input than a loud one (the OTT squash).
    {
        Params p;
        p.words[2] = kMax;
        p.words[10] = choice_word(1, 2);  // Match off
        double quiet_in = 0, loud_in = 0;
        Run quiet, loud;
        const double quiet_out = quiet.steady(p, 0.003, 660, 200, 400, &quiet_in);
        const double loud_out = loud.steady(p, 0.3, 660, 200, 400, &loud_in);
        const double quiet_gain = db(quiet_out / quiet_in), loud_gain = db(loud_out / loud_in);
        std::printf("Upward: quiet %+.1f dB, loud %+.1f dB\n", quiet_gain, loud_gain);
        check(quiet_gain > loud_gain + 6, "OTT must lift quiet sends more than loud ones");
        check(loud_out < 0.95, "loud send must stay under full scale");
    }
    // Match Loud: a tone at the anchor's send level (-30 dB) leaves at about its
    // own level in each band, quieter ones are lifted, and the controls barely
    // move the loud level. Levels here are the send bus's, full scale 1.
    {
        const double anchor = std::pow(10, -30 / 20.0) * std::sqrt(2.0);  // band envelope near -30 dB
        const double freqs[] = {60, 660, 6000};
        double mean = 0;
        for (double hz : freqs) {
            Params p;
            p.words[2] = kMax;
            Run run;
            double in = 0;
            const double out = run.steady(p, anchor, hz, 300, 500, &in);
            mean += db(out / in) / 3;
            Params quiet = p;
            Run run2;
            double qin = 0;
            const double qout = run2.steady(quiet, anchor / 16, hz, 300, 500, &qin);
            std::printf("Match Loud, %.0f Hz: anchor level %+.1f dB, 24 dB under it %+.1f dB\n", hz, db(out / in),
                        db(qout / qin));
            // A sine's band envelope reads 1.3..2.6 dB under its peak, by band, so
            // the test tone sits up to 2.6 dB under the anchor and is lifted a little.
            check(std::fabs(db(out / in)) < 2.5, "Match Loud must pass a band at the anchor near its own level");
            check(db(qout / qin) > db(out / in) + 6, "Match Loud must lift quieter material");
        }
        check(std::fabs(mean) < 1.5, "Match Loud must hold the anchor level on average");
        // Controls: Depth, Upward and Downward move the loud level only a little.
        double lowest = 1e9, highest = -1e9;
        const double settings[][3] = {{0.25, 0.5, 0.5}, {1, 0.5, 0.5}, {1, 0, 0.5}, {1, 1, 0.5},
                                      {1, 0.5, 0}, {1, 0.5, 1}, {0.5, 1, 1}};
        for (const auto& setting : settings) {
            Params p;
            p.words[2] = kMax;
            p.words[0] = static_cast<i32>(setting[0] * kMax);
            p.words[4] = static_cast<i32>(setting[1] * kMax);
            p.words[5] = static_cast<i32>(setting[2] * kMax);
            Run run;
            double in = 0;
            const double gain = db(run.steady(p, anchor, 660, 300, 500, &in) / in);
            if (gain < lowest) lowest = gain;
            if (gain > highest) highest = gain;
        }
        std::printf("Match Loud across Depth/Upward/Downward: %+.1f..%+.1f dB\n", lowest, highest);
        check(highest - lowest < 1.5, "Match Loud must keep the loud level steady as the controls move");
    }
    // Phase-coherent bands: at a near-neutral Depth, the clean track plus the
    // return (the stock mixer's sum) has no notches at any send amount.
    {
        const double freqs[] = {40, 80, 120, 300, 1000, 2500, 3500, 8000};
        for (double hz : freqs) {
            Params p;
            p.words[0] = 1 << 20;             // Depth near 0: the split, at unity gains
            p.words[2] = kMax;                // Wet 100%
            p.words[10] = choice_word(1, 2);  // Match off
            Run run;
            double sum[3] = {}, in_energy = 0;
            for (u32 n = 0; n < 400; ++n) {
                i32 left[kFrames], right[kFrames];
                double x[kFrames];
                for (u32 i = 0; i < kFrames; ++i) {
                    x[i] = 0.05 * std::sin(2 * M_PI * hz * (n * kFrames + i) / 44100.0);
                    left[i] = right[i] = static_cast<i32>(x[i] * kMax);
                }
                ottsend::process(run.state, run.buffer, left, right, p.words);
                if (n < 300) continue;
                for (u32 i = 0; i < kFrames; ++i) {
                    const double wet = left[i] / static_cast<double>(kMax);
                    in_energy += x[i] * x[i];
                    for (u32 k = 0; k < 3; ++k) {
                        const double send = 0.25 * (k + 1), y = (1 - send) * x[i] + send * wet;
                        sum[k] += y * y;
                    }
                }
            }
            for (u32 k = 0; k < 3; ++k)
                if (std::fabs(10 * std::log10(sum[k] / in_energy)) > 0.2) {
                    std::printf("%.0f Hz, send %u%%: %+.2f dB\n", hz, 25 * (k + 1), 10 * std::log10(sum[k] / in_energy));
                    check(false, "clean track plus return must not notch");
                }
        }
    }
    // Crossfade: Dry 0, Match Loud. The track's clean level falls as
    // (1 - send) while the effect gets send * track. The workflow: set Wet
    // once so full send is as loud as no send; then every send in between
    // must stay near that level, with no dip or bulge. A drum-like burst
    // pattern with a quiet bed, its hits near the anchor on the send bus
    // (bus = track / 16).
    {
        auto run_send = [](double send, double* energy_in) {
            Params p;
            p.words[2] = kMax;
            Run run;
            double clean = 0, wet = 0, cross = 0, in_energy = 0;
            for (u32 n = 0; n < 1600; ++n) {
                i32 left[kFrames], right[kFrames];
                double x[kFrames];
                for (u32 i = 0; i < kFrames; ++i) {
                    const u32 t = n * kFrames + i;
                    const double beat = std::exp(-static_cast<double>(t % 11025) / 1500.0);
                    x[i] = 0.3 * beat * (std::sin(2 * M_PI * 70 * t / 44100.0) +
                                         0.5 * std::sin(2 * M_PI * 1900 * t / 44100.0)) +
                           0.01 * std::sin(2 * M_PI * 440 * t / 44100.0);
                    left[i] = right[i] = static_cast<i32>(send * x[i] / 16 * kMax);
                }
                ottsend::process(run.state, run.buffer, left, right, p.words);
                if (n < 1000) continue;
                for (u32 i = 0; i < kFrames; ++i) {
                    const double r = 16.0 * left[i] / static_cast<double>(kMax);
                    clean += (1 - send) * x[i] * (1 - send) * x[i];
                    wet += r * r;
                    cross += 2 * (1 - send) * x[i] * r;
                    in_energy += x[i] * x[i];
                }
            }
            *energy_in = in_energy;
            return std::array<double, 3>{clean, wet, cross};
        };
        double in = 0;
        const auto full = run_send(1, &in);
        const double w = std::sqrt(in / full[1]);  // Wet, set once for full send
        std::printf("Crossfade: Wet set to %.0f%% so full send matches\n", 100 * w);
        for (u32 step = 1; step <= 3; ++step) {
            const auto e = run_send(0.25 * step, &in);
            const double change = 10 * std::log10((e[0] + w * w * e[1] + w * e[2]) / in);
            std::printf("Crossfade, send %3.0f%%: %+.2f dB against the clean track\n", 25.0 * step, change);
            check(std::fabs(change) < 2, "with Wet set once, a Dry 0 crossfade must hold the track's loudness");
        }
    }
    // Drive, Character, Focus, unaligned buffer and stereo: stable, bounded output.
    for (u32 drive = 0; drive < 4; ++drive)
        for (u32 character = 0; character < 3; ++character)
            for (u32 focus = 0; focus < 4; ++focus) {
                Params p;
                p.words[2] = kMax;
                p.words[8] = choice_word(character, 3);
                p.words[9] = choice_word(focus, 4);
                p.words[11] = choice_word(drive, 4);
                Run run(focus & 1);
                double in = 0;
                const double out = run.steady(p, 0.2, 220, 100, 160, &in, true);
                if (!(out > 0.001 && out < 1.0)) {
                    std::printf("drive %u character %u focus %u: %.4f\n", drive, character, focus, out);
                    check(false, "output must stay audible and bounded across Drive, Character and Focus");
                }
            }
    // Silence after sound returns to silence (the send can idle).
    {
        Run run;
        Params p;
        p.words[2] = kMax;
        run.steady(p, 0.2, 220, 0, 50);
        double last = 1;
        for (u32 n = 50; n < 50 + 8192 / kFrames + 4; ++n) last = run.block(p, 0, 220, n);
        check(last == 0, "the return must fall silent within tailFrames");
    }
    if (!failures) std::puts("OTT Send sound checks passed");
    return failures ? 1 : 0;
}
