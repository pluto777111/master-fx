# Open questions

Where things stand, from the latest device tests (5–7 December 2026).

## OTT Send

- **Clicks on drum attacks at high Wet.** Drum hits start with a tiny step on their first sample; the send's high band, lifted by OTT's band balance, turns that into a one-sample click. Turning High down to −12 dB removes it on the device, but High is needed as a tone control. A fix that repairs only the first sample of each block before the send is in this version: it removes the clicks in a host model of a recorded mix (143 → 0 per 30 s) but hasn't been confirmed on the device yet, because the clicks didn't show up at the levels in the later test. A listening check at the original levels is still to do.
- **The 88 Hz low split.** The split between the low and mid bands is first-order (6 dB/octave) at 88 Hz, Xfer's default. Kick and bass fundamentals sit in both bands at once, so the low end's level and phase move a little with the compression (up to about 2 dB and 19° around the corner). To try: the same loop at 60, 88, 110 and 150 Hz, matched for level.
- **Two levels are still estimates.** Drive's 0 dB raises the send bus 12 dB and Match Loud anchors at −30 dB on the bus. Neither has been checked by listening on hardware yet; a project whose send bus runs hotter or quieter needs its own Wet, and very hot sends at high Drive clip before OTT.
- **CPU.** The host estimate is about 21,000–35,000 Blackfin instructions a block at the heaviest setting (stereo Drum or Pad), against a 30,000 aim. It hasn't been profiled on the device on its own. Running it alongside the Mix OTT insert gives occasional audio dropouts (about 8–11 in 20–30 s on a busy project).
- **Fixed settings.** Crossover and Low Protect have no control slots left and stay at their defaults.

## Mix and Track OTT (insert, not in this repository yet)

- **Packaging.** The insert changes the SDK itself. On the author's device it's only built alongside METRIC (a separate machine), uses a 4 MiB module area instead of the SDK's 2 MiB, and still contains timing-probe and diagnostic code. It needs separating from those before it can be shared.
- **CPU dropouts** when the Mix insert and OTT Send run together (see above).
- **Mix EQ.** While the Mix OTT is fully on, the OP–XY's master EQ knobs drive the OTT's own band gains instead of the stock EQ. Within about 1 dB at normal settings; deep cuts and kills behave differently (a high kill becomes a gentle roll-off), so below 3/8 the stock EQ blends back in.
