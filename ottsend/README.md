# OTT Send

OTT as an OP-XY send effect (ID `ottsend`), for parallel compression. Its DSP
is the METRIC-2 Geometry OTT Three-Pole Trial's compressor (`ott_dsp.hpp`,
`ott_tables.hpp`): a fixed-point port of David Braun's MIT-licensed
`co.xfer_ott` Faust model, here in its own namespace so it links beside the
METRIC track and Mix inserts in one firmware.

## How the parallel mix works

Tracks feed the send (FX I or FX II) with their send knobs. The effect returns
only the OTT'd copy; the clean tracks keep playing through the mixer.

- **Clean track** = track x (1 - send x (1 - Dry))
- **Into OTT** = track x send
- **OTT return** = OTT(that) x Wet x the FX track's level

**Send knob as an OTT amount (the defaults).** Dry 0%, Match Loud, Wet 50%. As a
track's send rises, its clean level falls as (1 - send) and the OTT return
replaces it: 0 is all clean, 50% half and half, 100% all OTT. Set **Wet** once,
per project, so full send is as loud as no send; the send knob then changes
character, not level (within about 1.5 dB in host tests). FX II's send knob is
linear; FX I's follows stock's curve (0.8x^2 + 0.2x), so half its knob is about
30% OTT.

**Classic parallel compression.** Dry 100%: the clean track stays at full
level and the OTT adds on top, louder as the send rises. In between, Dry
keeps part of the clean track at full send.

Two things make the crossfade clean:

- **A phase-coherent band split.** The insert's steep crossover shifts phase,
  so its output partly cancels against the clean track (up to 10.6 dB at half
  send, near 100 Hz and 2.5 kHz). OTT Send splits its bands with first-order
  complementary filters that sum back to the input in phase: a half-send blend
  cancels at most 0.3 dB. Band independence is about the same as the insert's.
- **Match Loud, a fixed anchor instead of Level Match.** The insert's Level
  Match follows the music, so it ducks when the dynamics change. Match Loud
  never listens to the music: from the controls alone, it sets each band's
  gain so that loud material (about -30 dB on the send bus, plus Drive) leaves
  at its own level and tonal balance, and only quieter material is lifted.
  Moving Depth, Upward or Downward then barely moves the loud level (under
  0.5 dB in host tests); Low and High stay as band trims. Match Off gives OTT's
  own makeup gain.

**Depth** is OTT's own amount inside the return: at 0 the return is the
clean send.

## Controls

Press any encoder to switch pages.

| Page 1 | Depth | Time | Wet | Dry |
| --- | --- | --- | --- | --- |
| **Page 2** | **Upward** | **Downward** | **Low** | **High** |
| **Shift** | **Character** (Mix, Drum, Pad) | **Focus** (Stereo, Mid, Side, Mono) | **Match** (Loud, Off) | **Drive** (0, +6, +12, +18 dB) |

Upward and Downward run 0..200% (50% is the plugin's 100%), Low and High trim
those bands +/-12 dB. Match: Loud (fixed anchor, above) or Off. Drive raises the send into OTT and lowers the result by the
same amount, so it moves where the thresholds fall, not the return's level.
Crossover stays at its default and Low Protect at 0.

Send buses run quieter than a track sum, at a level that depends on the
project. Drive's 0 dB already raises the bus 12 dB (`kBaseShift` in `fx.cpp`)
and Match Loud anchors at -30 dB on the bus (`kAnchorBusDb`); both still need
listening on hardware. If a project's bus runs hotter or quieter, the return
is louder or quieter by a fixed amount: set Wet once. Very hot sends at high
Drive clip before OTT.

## Develop

Keep the [SDK](https://github.com/etcetc000/open-xy) beside this repository as
`../open-xy`, on `staging`; adjust the commands if yours is elsewhere. The
[first-machine guide](https://github.com/etcetc000/open-xy/blob/staging/docs/first-machine.md)
covers prerequisites. Read the
[core machines](https://github.com/etcetc000/open-xy-core-machines) as worked
examples and the [machine API](https://github.com/etcetc000/open-xy/blob/staging/docs/api.md)
for the supported interfaces. Follow the
[UX conventions](https://github.com/etcetc000/open-xy/blob/staging/docs/ux.md);
Macro Osc is the two-page reference. Synth starters with five to eight controls
use the [shared header](https://github.com/etcetc000/open-xy/blob/staging/docs/display.md#two-page-header):
keep its SVG block and update the labels/value captions with your controls.
Columns without alternates repeat the same saved parameter on both rows.


Effects have no browser preview. Run the host tests below, then audition on your XY
using the hardware workflow linked below.

For synth previews, the workbench's **Graphics** selector compares Colorful and
Grayscale with the same sound and animation code. To control grayscale yourself,
declare SDK 1.5 and `"graphics": {"grayscale": "panel.grayscale.svg.fragment"}`
in machine.json and supply that SVG fragment. Follow the SDK's
[grayscale artwork contract](https://github.com/etcetc000/open-xy/blob/staging/docs/display.md#grayscale-artwork).
Already-grayscale originals remain unchanged; without a variant, the installer
converts colors automatically. Effects retain their stock screens.

```sh
python ../open-xy/sdk.py test --machine .
```

Extend `tests/` as the machine's behavior grows. The starter is a minimal
implementation, not a finished instrument. Keep generated output outside this
repository. The generated workflow checks source, sound tests and synth previews
on Linux, and compiles the native module on Windows; it never uses a device.
Its `OPEN_XY_REF` starts at `staging`; pin a compatible SDK commit for a release.

## Hardware and publication

Check the machine on the device with [QA.md](QA.md): one pass, top to bottom,
in one project. Host tests can't hear the sound or see the screen. Keep it in
step with the machine: its controls, and sections for its own behavior.

Follow the SDK's [firmware build guide](https://github.com/etcetc000/open-xy/blob/staging/docs/build.md)
and [hardware profiling workflow](https://github.com/etcetc000/open-xy/blob/staging/docs/profiling.md).
Keep firmware and stock content outside every checkout. Commit the machine,
build with profiling enabled, install when authorized and collect a run
(see its "Collect a run" section). Run `sdk.py profile report` and inspect both
average CPU (`block_percent`) and worst observed block CPU (`peak_percent`).
The peak is the largest measured block across all settings and captures, never
an average of peaks. A clipped peak cannot be published as an exact measurement.
Aim for at most 3.5% of the block budget for both average and peak CPU;
exceeding either recommendation warns but does not reject the submission.
The host estimate printed by `test` cannot substitute for those measurements.

For the builder, follow [catalog submission](https://github.com/etcetc000/open-xy/blob/staging/docs/catalog.md#submit-a-machine).
Every new or changed draft/published entry needs a hardware CPU record tied to
its pinned commit, including average and peak CPU. Copy the complete `cpu` member
from the generated `catalog-cpu.json` into the catalog entry before submitting.
Existing captures can be reprocessed offline to add the peak; no new device run
is needed if the exact source and measured package still match.
Hardware validation may be performed by a maintainer if you
do not own an XY. Publication remains pending until that evidence is available.

The generated starter is covered by [LICENSE](LICENSE). Preserve notices for
code you reuse and include the licences of any dependencies or ports.
