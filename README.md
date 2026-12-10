# OTT for OP–XY

Three-band upward and downward compression ("OTT"-style) for the OP–XY, in two forms:

- **OTT Send:** a send effect (FX I or FX II) for parallel processing.
- **Mix and Track OTT:** an insert on the Mix and on up to four instrument tracks. On the Mix it defaults to the **Press**, a mix-bus version built for whole mixes.

Confirmed working with **Open-XY 0.0.8** on OP–XY OS 1.2.1.

It's an unofficial community project, not made or supported by teenage engineering or Xfer Records. Custom firmware is at your own risk; keep a copy of your stock `os.ldr`.

## OTT Send

Put it on FX I or FX II and turn up a track's send to OTT it.

- **Send knob = OTT amount.** With the defaults (Dry 0%, Match Loud, Wet 50%), a track's clean level falls as its send rises and the OTT return replaces it: 0 is all clean, half is half and half, full is all OTT. Set Wet once per project so full send is as loud as no send.
- **Classic parallel compression:** set Dry to 100%. The clean track stays at full level and the OTT adds on top.
- **Phase-coherent band split:** the bands sum back to the input in phase, so blending clean and OTT doesn't hollow out the sound.
- **Match Loud:** loud material leaves at its own level and tone, and only quieter material is lifted, so turning Depth, Upward or Downward barely changes the loudness.

| Page | Encoder 1 | Encoder 2 | Encoder 3 | Encoder 4 |
|---|---|---|---|---|
| 1 | Depth | Time | Wet | Dry |
| 2 | Upward | Downward | Low | High |
| Shift | Character (Mix, Drum, Pad) | Focus (Stereo, Mid, Side, Mono) | Match (Loud, Off) | Drive (0 to +18 dB) |

Press any encoder to switch pages. Upward and Downward run 0–200% (50% is the plugin's 100%); Low and High trim those bands ±12 dB.

More detail, including how the parallel mix works: [ottsend/README.md](ottsend/README.md). A hardware test checklist: [ottsend/QA.md](ottsend/QA.md).

## Mix and Track OTT

### Where it is

- **Instrument track:** press **M2** for the Envelope page, then M2 again for **OTT**, again for **Options**, and again to go back. Up to four tracks at once.
- **Mix:** on the MIX page's EQ, press **M2** for OTT, then M2 again for Options (and Side, on the Press).
- **Encoder 4 click:** OTT on/off. Clicking encoders 1–3 swaps them to their second control (shown on screen). Settings are saved with the project.

### Character: three modes

| Character | On a track | On the Mix |
|---|---|---|
| **Drum** | OTT with the fastest gain changes (every 4 samples), for transients | Classic OTT |
| **Pad** | Smoother gain changes (every 8 samples) | Classic OTT |
| **Mix** | Lighter: smoother gain changes and three-quarter depth, cheapest on CPU | **The Press** (the default) |

**OTT controls:** Time / Level Match, Low / Character, High / Focus (Stereo, Mid, Side, Mono), Depth. **Options:** Crossover, Low Protect, Upward, Downward. On the Mix, encoder 1's second control is **Trim**.

### The Press (Mix, Character Mix)

A three-band compressor for a whole mix, aiming for OTT's character (sizzly highs, crisp compression, quiet details brought up) at mastering-chain loudness, without the crackle.

- **Squash** (Depth): holds each band toward its loud-passage level and presses what jumps above it.
- **Sizzle** (Upward): lifts what sits just under each band's peaks, most in the highs, OTT's "sizzle".
- **Speed** (Time): attack 12 to 0.5 ms, release 250 to 25 ms.
- **Low and High**: band trims. The MIX page's EQ knobs also feed the Press's bands while it's on.
- **Options:** **Pump** (ducks mids and highs as the kick rises), **Low Protect** (keeps the bass's dynamics; 50% by default), **Sizzle**, **Loudness** (drives into a soft clipper that follows the mix's own peak level; off by default).
- **Side page:** Width, Tone (tilt around 2.5 kHz), Bass Cut (sides under 110 Hz) and Focus.

**Why the Press is the default on the Mix.** Plain OTT was first put on the Mix unchanged and had two problems:

- **It barely compressed.** The OP–XY's mix bus runs about 65–75 dB below full scale, under OTT's fixed thresholds, so it acted as a constant "smile" EQ plus gain.
- **It crackled.** It still cost about 12% of the audio budget, which pushed busy projects into dropouts.

The Press measures each band against its own recent level instead of fixed thresholds, so it compresses whatever level the mix is at. Its 110 Hz / 2.5 kHz band split is phase-safe, and it costs about a quarter as much CPU. Drum and Pad on the Mix keep the classic OTT for comparison.

## Install

You need the Open-XY SDK set up as its [build guide](https://github.com/etcetc000/open-xy/blob/staging/docs/build.md) describes, including your own stock OP–XY 1.2.1 `os.ldr`. The patches are against Open-XY commit `1059d7ae`.

1. Apply the patches. The first is all OTT Send needs; the second adds Mix and Track OTT:

   ```bash
   cd open-xy
   git checkout 1059d7ae
   git apply /path/to/ott-opxy/patches/q31-multiply-rounded.patch
   git apply /path/to/ott-opxy/patches/ott-insert.patch
   ```

2. Run OTT Send's tests:

   ```bash
   python sdk.py test --machine /path/to/ott-opxy/ottsend
   ```

3. In your build collection, add `{"path": "/path/to/ott-opxy/ottsend"}` under `"machines"` for OTT Send, and `{"path": "/path/to/ott-opxy/ott-insert"}` under `"extensions"` for Mix and Track OTT. Then build and push as the build guide describes.

Mix and Track OTT can't share a build with Sample Studio, a master processor extension, a pre-filter track stage, or a machine that reads the device identity: they use the same stock hooks. The build tells you if they clash.

## Credits and licence

Known issues and what's still being worked on: [OPEN-QUESTIONS.md](OPEN-QUESTIONS.md).

The compressor is a fixed-point port of David Braun's MIT-licensed `co.xfer_ott` model in the Faust Libraries (revision `ecf019c7`). OTT is a plugin by Xfer Records; this project isn't affiliated with them.

MIT. See [ottsend/LICENSE](ottsend/LICENSE).
