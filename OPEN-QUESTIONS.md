# Open questions

Where things stand, from the latest device tests (5–11 December 2026).

## OTT Send

- **Clicks on drum attacks at high Wet.** Drum hits start with a tiny step on their first sample; the send's high band, lifted by OTT's band balance, turns that into a one-sample click. Turning High down to −12 dB removes it on the device, but High is needed as a tone control. A fix that repairs only the first sample of each block before the send is in this version: it removes the clicks in a host model of a recorded mix (143 → 0 per 30 s) but hasn't been confirmed on the device yet, because the clicks didn't show up at the levels in the later test. A listening check at the original levels is still to do.
- **The 88 Hz low split.** The split between the low and mid bands is first-order (6 dB/octave) at 88 Hz, Xfer's default. Kick and bass fundamentals sit in both bands at once, so the low end's level and phase move a little with the compression (up to about 2 dB and 19° around the corner). To try: the same loop at 60, 88, 110 and 150 Hz, matched for level.
- **Two levels are still estimates.** Drive's 0 dB raises the send bus 12 dB and Match Loud anchors at −30 dB on the bus. Neither has been checked by listening on hardware yet; a project whose send bus runs hotter or quieter needs its own Wet, and very hot sends at high Drive clip before OTT.
- **CPU.** The host estimate is about 21,000–35,000 Blackfin instructions a block at the heaviest setting (stereo Drum or Pad), against a 30,000 aim. It hasn't been profiled on the device on its own. Running it alongside the Mix OTT insert gives occasional audio dropouts (about 8–11 in 20–30 s on a busy project).
- **Fixed settings.** Crossover and Low Protect have no control slots left and stay at their defaults.

## Master FX and Track OTT

- **This packaging hasn't run on a device yet.** The same code runs on the author's OP–XY, built alongside other machines and with a timing probe in it. Here it's switched on by the `ott-insert` extension, with the probe removed. It builds from clean with OTT Send, and the SDK's full test suite gives the same results with and without the patch.
- **CPU of the current version isn't measured.** The earlier Press was about 4–5% of the audio budget on the device. Wide, Clean, Calm and Tape each add to that and cost nothing at zero.
- **With the send.** In earlier tests on a heavy project, the Press and OTT Send together added dropouts (about 29 in 30 s, against 11 with the send off and 5 with both off). Most of the load was the project plus the send.
- **Mix EQ.** While the Press is on, the MIX page's EQ knobs drive the Press's band gains instead of the stock EQ. It's within about 1 dB at normal settings, but with the EQ off-centre there may be a small change in tone as the first Press knob leaves zero. Below 3/8 the stock EQ blends back in, so kills still kill.
- **Output level.** The final cap is meant to peak near −1.5 dBFS, but that hasn't been checked on hardware.
- **Switching modes** goes dry for about 0.2 s while the new mode's level is measured. The match follows perceived loudness: total energy is mostly bass, which OTT turns down while lifting the highs, so matching that left the OTT modes much too loud. On a host test signal, OTT and OTT Drum now land within about 0.6 dB of the dry mix with Match on, by an A-weighted measure, the Press 1.5–2 dB above it and OTT Pad 2–4 dB above it. With Match Off they're set once at each switch. This hasn't been confirmed by ear yet.
- **Screen motion.** It redraws about 25 times a second while music plays, with up to 24 sparks at once. The timing looked right on the device before the sparks were added; how smoothly the sparks run hasn't been reported yet. The OTT modes' Low and High have no visual.
