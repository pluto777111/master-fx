# Master FX for OP–XY

Master Press and the Master OTT modes process the whole mix on the OP–XY. This repository also contains the earlier Track OTT and OTT Send packages.

- **Master FX:** on the Mix. The **Press**, a compressor built for whole mixes, plus stereo widening, tone controls and three OTT modes.
- **Track OTT:** three-band upward and downward compression ("OTT"-style) on up to four instrument tracks.
- **OTT Send:** the same as a send effect (FX I or FX II), for parallel processing.

Built on **Open-XY 0.0.8** for OP–XY OS 1.2.1 and used on the author's own OP–XY. This exact packaging hasn't been tried on hardware yet; see [OPEN-QUESTIONS.md](OPEN-QUESTIONS.md).

It's an unofficial community project, not made or supported by teenage engineering or Xfer Records. Custom firmware is at your own risk; keep a copy of your stock `os.ldr`.

## Build the standalone package

You need Git, Python 3.11 or newer, and your own stock OP–XY OS **1.2.1** `os.ldr`. Clone this package and the pinned Open-XY **0.0.8** SDK into sibling directories. Store your stock image and build output outside the checkouts.

```sh
git clone https://github.com/pluto777111/master-fx.git
git clone https://github.com/etcetc000/open-xy.git
cd open-xy
git switch --detach 234a769bc985f2af1344799e4b6874141d20b373
git apply ../master-fx/standalone/open-xy-0.0.8-press-and-inserts.patch
python3 sdk.py toolchain fetch
```

On Apple silicon, extract `lib/gcc/bfin-elf/8.0.0/libgcc.a` from the pinned Windows toolchain archive and copy that one file to the same relative path under `open-xy/local/toolchain/`. The patch verifies the archive member against Open-XY's Windows profile before using it for Blackfin arithmetic. The Windows toolchain already has this file. [Pinned Open-XY Windows toolchain archive](https://github.com/etcetc000/open-xy/releases/download/toolchain-1/open-xy-toolchain-windows-x86_64.zip)

```sh
python3 sdk.py build --extension ../master-fx/master_press --stock-os /path/to/stock/os.ldr --profiling off --out /path/to/new-build
```

Use the Open-XY guide to install the entire generated `candidate/` folder and keep a copy of the stock image for recovery. The native build reproduced the firmware byte for byte from a fresh source compilation on Apple silicon. Device testing of this standalone package and Windows validation are pending. [Open-XY build and installation guide](https://github.com/etcetc000/open-xy/blob/234a769bc985f2af1344799e4b6874141d20b373/docs/build.md)

### Build Press and Track Inserts together

Clone [`shaper-ott-opxy`](https://github.com/pluto777111/shaper-ott-opxy) beside the other checkouts. Both repositories carry the same SDK patch. Apply it once in a fresh Open-XY checkout and select both extensions in the build command.

```sh
python3 sdk.py build --extension ../master-fx/master_press --extension ../shaper-ott-opxy/track_inserts --stock-os /path/to/stock/os.ldr --profiling off --out /path/to/new-combined-build
```

Press and Track Inserts passed native rebuild verification separately and together. Each registers its own audio and control hooks. The SDK reports conflicts when selected extensions require the same stock hook.

## Master FX

On the MIX page's EQ, press **M2** for Master FX. Press M2 again for page 2, then Side, then out (the OTT modes have an extra Options page before Side). Settings are saved with the project.

**Page 1** (click encoders 1–4 to switch between the two rows):

| | Encoder 1 | Encoder 2 | Encoder 3 | Encoder 4 |
|---|---|---|---|---|
| Top | Squash | Speed | Sizzle | Loudness |
| Bottom (click) | Wide | Pump | Low Protect | Calm |

- **Shift + click encoder 4:** on / bypass.
- **Shift + click encoder 1:** Match (Auto / Off). Match Auto keeps the output as loud as the mix going in, so you hear the effect and not just the volume.

**Page 2:** Mode, Output (−12 to +12 dB), Clean, Tape. **Hold Shift and turn encoder 1** to change the mode; it's locked otherwise. The OTT modes are level-matched to the dry mix, by how loud they sound, as you switch to them, even with Match off.

**Side:** Focus (Stereo, Mid, Side, Mono). On the Press, with Focus on Mid or Side, also Side Level (or Side Gain), Tone and Bass Cut.

**On every page,** the bottom corners show Match (left) and On / Bypass (right), above the encoders that switch them.

**The screen moves with the music.** Behind page 1's text, each Press knob bends a grey layer in its own way: Squash closes like a sandwich press, Speed leaves a streak, Sizzle crackles, Loudness swells, Wide pulls everything outwards, Pump shatters, Low Protect thickens and Calm sags. Each hit bursts bits of the text into sparks, more of them the harder the effect works. On the other pages the text only pumps a little. It's still when the music stops or the effect is bypassed. The drawing only reads the OP–XY's own output level and adds no audio code.

### The Press (the default mode)

A three-band compressor for a whole mix, aiming for OTT's character (sizzly highs, crisp compression, quiet details brought up) without the crackle.

With every sound knob at zero, Focus on Stereo and Output centred, it's an exact bypass, and each knob fades in from nothing:

- **Squash:** holds each band toward its loud-passage level and presses what jumps above it.
- **Speed:** attack 12 to 0.5 ms, release 250 to 25 ms.
- **Sizzle:** lifts what sits just under each band's peaks, most in the highs.
- **Loudness:** up to +9 dB of drive into a soft clipper that follows the mix's own peak level. The bass stays clean until it's really pushed, and distorts towards the top.
- **Wide:** lifts the sides above about 700 Hz and trims their bass. The mono sum of its output is unchanged.
- **Pump:** ducks the mids and highs as the kick rises.
- **Low Protect:** keeps the bass's dynamics (50% by default).
- **Calm:** pulls back the 5 kHz area only when it sticks out.
- **Clean:** cuts mud around 200 Hz.
- **Tape:** lifted lows, rounded highs and light saturation.

While the Press is on, the MIX page's EQ knobs feed its bands.

### The OTT modes

**OTT** (lighter, cheapest on CPU), **OTT Drum** (fastest gain changes, for transients) and **OTT Pad** (smoother). Page 1 becomes Depth / Wide, Time, Low, High / Calm, and Options has Crossover, Low Protect, Upward and Downward.

**Why the Press is the default on the Mix.** Plain OTT was first put on the Mix unchanged and had two problems:

- **It barely compressed.** The OP–XY's mix bus runs about 65–75 dB below full scale, under OTT's fixed thresholds, so it acted as a constant "smile" EQ plus gain.
- **It crackled.** It still cost about 12% of the audio budget, which pushed busy projects into dropouts.

The Press measures each band against its own recent level instead of fixed thresholds, so it compresses whatever level the mix is at. Its 110 Hz / 2.5 kHz band split is phase-safe, and the original Press cost about a quarter as much CPU (the current one hasn't been measured). The OTT modes keep the classic sound for comparison.

## Track OTT

- On an instrument track, press **M2** for the Envelope page, then M2 again for **OTT**, again for **Options**, and again to go back. Up to four tracks at once.
- **Encoder 4 click:** on/off. Clicking encoders 1–3 swaps them to their second control.
- **OTT:** Time / Level Match, Low / Character (Drum, Pad, Mix), High / Focus (Stereo, Mid, Side, Mono), Depth.
- **Options:** Crossover, Low Protect, Upward, Downward.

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

## Install the earlier Master FX, Track OTT and OTT Send packages

You need the Open-XY SDK set up as its [build guide](https://github.com/etcetc000/open-xy/blob/staging/docs/build.md) describes, including your own stock OP–XY 1.2.1 `os.ldr`. The patches are against Open-XY commit `1059d7ae`.

1. Apply the patches. The first is all OTT Send needs; the second adds Master FX and Track OTT:

   ```bash
   cd open-xy
   git checkout 1059d7ae
   git apply /path/to/master-fx/patches/q31-multiply-rounded.patch
   git apply /path/to/master-fx/patches/ott-insert.patch
   ```

2. Run OTT Send's tests:

   ```bash
   python sdk.py test --machine /path/to/master-fx/ottsend
   ```

3. In your build collection, add `{"path": "/path/to/master-fx/ottsend"}` under `"machines"` for OTT Send, and `{"path": "/path/to/master-fx/ott-insert"}` under `"extensions"` for Master FX and Track OTT. Then build and push as the build guide describes.

Master FX and Track OTT can't share a build with Sample Studio, a master processor extension, a pre-filter track stage, or a machine that reads the device identity: they use the same stock hooks. The build tells you if they clash.

## Credits and licence

Known issues and what's still being worked on: [OPEN-QUESTIONS.md](OPEN-QUESTIONS.md).

The compressor is a fixed-point port of David Braun's MIT-licensed `co.xfer_ott` model in the Faust Libraries (revision `ecf019c7`). OTT is a plugin by Xfer Records; this project isn't affiliated with them.

MIT. See [ottsend/LICENSE](ottsend/LICENSE).

The SDK patch includes Open-XY code under the [Open-XY MIT license](LICENSE-OPEN-XY).
