# Capture provenance

Small protocol captures from our own JamJum JP-1 investigation using KuSuite
5.2 and direct MIDI monitoring. They contain controller settings and MIDI
events, not music, audio or proprietary MIDI libraries.

- `preset.syx`: one 952-byte configuration reply. Decoded 822-byte settings
  matched an independently exported KuSuite configuration.
- `bank1-39.syx`, `bank2-592.syx`, `bank3-724.syx`: independent 47-byte bank
  selection messages with otherwise matching status, including knob bank 3.
- `color-*.syx`: six independent 73-byte color messages, selector 0.
- `absolute-knobs.json`: 726 primary-input CC events, including rising/falling
  sweeps of the first two knob banks.
- `buttons.json`: the initial seven primary-input button messages. Labels were
  inferred from the user's press order; separate follow-up tests established
  the long-press observations documented in the article.

Numeric filename suffixes identify capture positions, not protocol values.
The raw event fixtures should be distinguished from reconstructed synthetic
test peers. None of the automated tests opens a physical MIDI/audio device.
