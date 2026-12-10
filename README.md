# OTT for OP–XY

Three-band upward and downward compression ("OTT"-style) for the OP–XY, as a **send effect** for parallel processing.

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

## Install

You need the Open-XY SDK set up as its [build guide](https://github.com/etcetc000/open-xy/blob/staging/docs/build.md) describes, including your own stock OP–XY 1.2.1 `os.ldr`.

1. Add the rounded multiply OTT Send uses to the SDK:

   ```bash
   cd open-xy
   git apply /path/to/ott-opxy/patches/q31-multiply-rounded.patch
   ```

2. Run its tests:

   ```bash
   python sdk.py test --machine /path/to/ott-opxy/ottsend
   ```

3. Add `{"path": "/path/to/ott-opxy/ottsend"}` under `"machines"` in your build collection, then build and push as the build guide describes.

## Not here yet: Mix and Track OTT

The same OTT also runs on the author's device as an insert on the Mix and on instrument tracks. That part changes the SDK itself and isn't packaged yet; see [OPEN-QUESTIONS.md](OPEN-QUESTIONS.md).

## Credits and licence

The compressor is a fixed-point port of David Braun's MIT-licensed `co.xfer_ott` model in the Faust Libraries (revision `ecf019c7`). OTT is a plugin by Xfer Records; this project isn't affiliated with them.

MIT. See [ottsend/LICENSE](ottsend/LICENSE).
