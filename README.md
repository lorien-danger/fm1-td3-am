# TD-3-AM Custom Firmware for M-VAVE FM-1

A custom **Yellow Acid Behringer TD-3-AM** Analog Bass Line Synthesizer firmware for the **M-VAVE FM-1**, built on [fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp) (Felucca's open hardware layer).

## Highlights

- **Authentic Analog-Modeled TD-3-AM / TB-303 Signal Path (`app/dsp/td3_dsp.c`, `-O2`):**
  - **VCO:** PolyBLEP anti-aliased **Sawtooth** and authentic transistor-shaped asymmetric drooping **Square** wave, ±1200c Master Tune, plus optional `-1 oct` Sub-Oscillator mod.
  - **Slide Circuit:** True exponential RC pitch glide (τ ≈ 60 ms) with legato gate hold (no envelope retrigger).
  - **VCF:** 2× oversampled (88.2 kHz) exact Zero-Delay Feedback (TPT) **4-pole coupled TB-303 Diode Ladder Filter** (`C1 = C/2`, authentic 18→24 dB/oct slope, 265 Hz feedback HPF so bass never thins out at max resonance, nonlinear diode saturation).
  - **Envelope & Accent Circuit:** Main Envelope Generator (200 ms–2000 ms), authentic Q25 decay snap (~195 ms on Accent), **C13 "Gimmick" accumulator capacitor** that builds extra filter sweep across consecutive accented steps, and VCA accent punch.
  - **Built-In Behringer TD-3 Distortion (Boss DS-1 Topology):** 2× oversampled pre-clip HPF + mid-push, asymmetric silicon diode clipper, 2-pole passive LP / HP mid-scoop **Tone** stack, **Distortion** (drive), **Level**, and click-free **OFF / ON** switch.
- **Full 16-Step Acid Sequencer (`app/seq/td3_seq.c`):**
  - Sample-accurate 44.1 kHz timing (< 0.02 ms jitter).
  - **64 Patterns** organized into **Groups I–IV × Patterns 1–8 × Sections A/B** + **7 Tracks** for multi-bar chaining.
  - **16 Factory Acid Patterns** ready to play out of the box (Group I `1A..8B`, including 12-step Triplet `3/4` acid on `4B`!).
  - **3 Editing Workflows:** Fast visual **Step Grid**, classic TD-3 **Pitch Mode** write, classic TD-3 **Time Mode** write, plus **Live Overdub Recording**.
  - **TD-3 `RAND`** scale-aware acid bassline generator, **A+B** section chaining, **Swing**, **Triplet `3/4`**, **Transpose**, **Copy/Paste/Clear**, and full **USB / TRS / Bluetooth MIDI** (Notes, Velocity Accent, Legato Slide, Clock Sync `INT/MIDI/USB/BLE/AUTO`, and CC71–CC81 knob automation).
- **Signature Yellow Acid TD-3-AM UI (`app/ui/td3_ui.c`):**
  - Custom **Acid Yellow + Iconic Acid Smiley** boot splash screen.
  - **4 Dedicated Views** on the 240×240 color TFT LCD:
    1. **Main Faceplate (`HOME`):** Geometric `TD-3 [AM]` logo, 4 brushed-silver radial-ticked VCF/ENV knobs, `WAVEFORM` & `DIST` slide switches, `ACCENT` knob, pulsing tempo LED above the **Acid Smiley**, and 16 silver tactile step buttons with red LEDs.
    2. **Distortion & Scope (`FX`):** Giant `DISTORTION`, `TONE`, `LEVEL` metallic knobs, `OFF / ON` switch, **live post-distortion analog oscilloscope**, and toggleable Acid Circuit Mods.
    3. **Step Sequencer (`SEQ`):** `STEP GRID` / `PITCH WR` / `TIME WR` step inspector, 1-octave keyboard strip, piano-roll pitch timeline, and 16-step buttons.
    4. **Global & Track (`GLO`):** Pattern Group I–IV selector, Track chaining, Length, Triplet, Swing, Clock Sync, MIDI Channel/Out, Random Scale, Bluetooth MIDI, and live CPU load.
  - **Living Acid Smiley & Micro-Interactions:** The iconic Acid Smiley on the faceplate blinks naturally, tracks your fingers across the 27 keys and glances toward whichever knob you twist, opens its mouth dynamically with the live 303 filter envelope, smirks on legato slides, spins hypnotic spiral eyes at extreme resonance, turns into an Acid Demon with glowing red eyes when the DS-1 clips, winks on waveform flips, gets dizzy on `RAND`, beams `^ ^` on `SAVE`, and falls asleep (`z`) if left idle!
  - **Expressive Silicone Key Aftertouch:** Pressing deeper into held silicone keys opens the 303 VCF cutoff smoothly in real time and stretches the Smiley's grin!
  - **3-Tier Hardware LED Choreography:** The 16 white keys run a comet-tail 16-step sequence chase, while the 11 black keys double as a live VCF filter/accent VU meter (and a tactile 11-segment gauge while turning knobs), plus sparkle/wave celebrations on `RAND`, `SAVE`, and `DIST`!
  - **Animated 303 Power-On Wake-Up:** Bouncy Acid Smiley wake-up with a 3-note analog 303 squelch chime, cheeky wink, and 27-key comet LED sweep (press any key to skip, or `SEL + SAVE` to replay anytime).

## Fun Modes & Hidden Easter Eggs

| Combo | What It Does |
|---|---|
| `SEL + HOME` | **Acid Rave Mode:** Full-screen giant living Acid Smiley visualizer with pulsing sunburst rings, live scope ribbon, and full live knob/key control! |
| `SEL + GLO` | **Acid Simon 303:** Playable light-up 8-key acid bassline memory game played through the real analog VCO/VCF engine — press `SAVE` inside the game to copy your winning acid melody straight into your current sequencer pattern! |
| Hold `SEL + PLAY` *(playing)* | **Acid Drop Riser:** Smoothly ramps VCF cutoff & resonance upward with a 27-key accelerating LED sweep; release to slam straight into an accented acid drop! |
| Tap `HOME` 5× quickly | **1988 Acid Rave Shades (`B-)`):** Toggles cool retro sunglasses on the Acid Smiley with animated specular glints on every accent hit! |
| `SEL + SAVE` | Replay the animated TD-3-AM Acid Wake-Up boot splash! |
| Crank Cutoff + Reso + Dist | **303 Meltdown:** Fiery red rim aura, laser Demon eyes, bass rumble, and flying acid sparks! |

<p align="center">
  <img src="docs/img/screen-main.png" width="180" alt="Main TD-3-AM Faceplate" />
  <img src="docs/img/screen-rave.png" width="180" alt="Acid Rave Mode" />
  <img src="docs/img/screen-rave-shades.png" width="180" alt="1988 Acid Shades Easter Egg" />
  <img src="docs/img/screen-simon.png" width="180" alt="Acid Simon 303 Light-Up Game" />
</p>

## FM-1 Controls Map

| FM-1 Control | Main (`HOME`) | Distortion (`FX`) | Sequencer (`SEQ`) | Global (`GLO`) |
|---|---|---|---|---|
| `MASTER` | Master Volume | Master Volume | Master Volume | Master Volume |
| `KNOB 1` | **CUTOFF** | **DISTORTION** (Drive) | Step Pitch | Change Setting |
| `KNOB 2` | **RESONANCE** | **TONE** | Step Octave | Change Setting |
| `KNOB 3` | **ENV MOD** | **LEVEL** | Gate / Tie / Rest | Change Setting |
| `KNOB 4` | **DECAY** | Sub-Osc Mod (0–3) | Accent / Slide | Change Setting |
| `ALGORITHM` | **ACCENT** | **ACCENT** | Select Step 1–16 | — |
| `PRESETS` | **TEMPO** (`SEL`+turn = **TUNE**) | **TEMPO** (`SEL`+turn = **TUNE**) | **TEMPO** | **TEMPO** |
| `SELECT` | Browse Pattern (64) | Browse Pattern (64) | Select Step 1–16 | Scroll Menu |
| `PLAY` | Start / Stop | Start / Stop | Start / Stop | Start / Stop |
| `EDIT` | **WAVEFORM** (Saw ↔ Sqr) | Toggle Pre-VCF OD | **TIME MODE** Write | — |
| `ENV` | Toggle **DISTORTION** | Toggle **DISTORTION** | Toggle Step **ACCENT** | Toggle **DISTORTION** |
| `LFO` | Toggle **A+B** Chain | Toggle Accent Sweep | Toggle Step **SLIDE** | Toggle **A+B** Chain |
| `ARP` | **RAND** Acid Pattern (`SEL`+`ARP`=Copy) | **RAND** Acid Pattern | **RAND** Acid Pattern | **RAND** |
| `REC` | Arm Live Overdub (`SEL`+`REC`=Clear) | Arm Live Overdub | **PITCH MODE** Write | — |
| `SAVE` | Save Patch + 64 Patterns to Flash | Save to Flash | Save to Flash | Save to Flash |
| `OCT-` / `OCT+` | Keyboard Octave (`SEL`+Oct = Transpose) | Keyboard Octave | Step Octave Up/Down | Keyboard Octave |
| 27 Piano Keys | Live Acid Synth (hard velocity = Accent, legato = Slide) | Live Synth | Enter Step Notes / Time | Live Synth |

## MIDI CC Map

| CC | Parameter |
|---|---|
| `CC 74` | Cutoff |
| `CC 71` | Resonance |
| `CC 75` | Env Mod |
| `CC 72` | Decay |
| `CC 76` | Accent |
| `CC 77` | Distortion Drive |
| `CC 78` | Distortion Tone |
| `CC 79` | Distortion Level |
| `CC 80` | Distortion Switch (0–63 OFF, 64–127 ON) |
| `CC 81` | Waveform Switch (0–63 SAW, 64–127 SQR) |

## Building, Simulating, Testing & Flashing

```bash
chmod +x build.sh

# Build real flashable hardware package (app/build/td3am.fwsc)
./build.sh fw

# Build versioned release package (.fwsc + .rfm1)
./build.sh release 1.0.0

# Run complete verification suite (DSP unit tests + host simulator + FM1_STRICT pi32v2)
./build.sh test

# Play live on desktop with CoreAudio & MIDI using the real pi32v2 .fwsc emulator!
./build.sh emu

# Build & serve the Acid Yellow WebAssembly browser simulator (http://127.0.0.1:8080/emu/)
./build.sh serve

# Flash onto a USB-connected M-VAVE FM-1
./build.sh flash
```
