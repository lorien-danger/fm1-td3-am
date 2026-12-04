# TD-3-AM for M-VAVE FM-1

**Yellow Acid Analog Bass Line Synthesizer** — a custom open-source firmware (`v{{VERSION}}`) turning the M-VAVE FM-1 into a pocket acid bassline machine inspired by the yellow TD-3-AM.

- **[Play in Browser (WebAssembly Emulator)](emu/)** — try the full DSP, 16-step sequencer, live scope, and Acid Yellow UI right in your browser (WebAudio + Web MIDI)
- **[Install on Your FM-1 (Web MIDI Flasher)](install/)** — flash `{{PKG}}` over USB in Chrome or Edge
- **[Live Screen Mirror](mirror/)** · **[Companion Patch/Pattern Manager](companion/)**

## What's Inside

- **VCO:** PolyBLEP Sawtooth and authentic drooping asymmetric Square wave + Master Tune
- **Diode Ladder VCF:** 2× oversampled (88.2 kHz) 4-pole coupled TB-303 diode ladder with 265 Hz feedback HPF for fat bass at max resonance
- **Accent & Slide:** True 60 ms RC exponential slide, Q25 accent decay snap, and C13 capacitor buildup across consecutive accents
- **Onboard DS-1 Distortion:** 2× oversampled asymmetric silicon diode clipper, 2-pole passive LP/HP mid-scoop Tone stack, Level, and live oscilloscope
- **16-Step Sequencer:** 64 patterns across Groups I–IV (16 factory acid lines included), 7 tracks, Step Grid, classic Pitch & Time write modes, RAND acid generator, and USB/TRS/BLE MIDI
- **Living Acid Smiley & Easter Eggs:** Sound-reactive Smiley that tracks your knobs & fingers, expressive key aftertouch, 3-tier LED choreography (white-key comet chase + black-key VCF VU meter), **Acid Rave Mode** (`SEL+HOME`), **Acid Simon 303** playable light-up key game (`SEL+GLO`), live **Acid Drop** riser (`SEL+PLAY`), and **1988 Acid Shades** (5× rapid `HOME` tap)
