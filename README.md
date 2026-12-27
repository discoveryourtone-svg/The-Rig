# The Rig

**Discover Your Tone's whole guitar rig in one plugin.** Six pieces of gear, wired in the order a real rig runs, with a tuner built in.

```
GUITAR → The Sculptor → The Engine → The Powerhouse → The Cabinet → The Hypnotist → The Alchemist → OUTPUT
          SHAPE          DRIVE        AMP              SPEAKERS      MOVEMENT        SPACE
```

Runs as a **VST3** and as a **standalone app** on Mac and Windows (plus **AU** on Mac).

![The whole rig](docs/1-rig.jpg)

More pages: [The Powerhouse on its cab](docs/4-powerhouse.jpg) · [The Cabinet](docs/5-cabinet.jpg) · [Tuner](docs/8-tuner.jpg) · [The Engine](docs/3-engine.jpg)

## What you see

- **Chain strip** across the top: one tile per piece of gear, in signal order. A blue dot means it's on. Click a tile to open that piece.
- **RIG page**: the whole rig on one stage. Pedals that go before the amp sit on the left, pedals that go after it sit on the right, and the amp head sits on its cab in the middle. Click any piece to open it.
- **Each pedal's page**: the pedal itself, lit on a dark stage, with every knob, switch and screen live. Starter tones sit on the left. On the right, a panel says in plain English what you're touching.
- **The Cabinet page**: pick the 2x12, the 4x12 or your own IR, pick a mic, then drag it across the speaker.
- **The Powerhouse page**: the amp head sits on whichever cab The Cabinet is set to, the 2x12 or the 4x12.
- **Tuner**: the TUNER button opens a full tuner with the six strings, the note, and a row of lights from −50 to +50 cents. It mutes the output while you tune (you can switch that off), and you can set A anywhere from 430 to 450 Hz. A small tuner also sits in the footer the whole time.
- **Footer**: input level and meter, noise gate, a plain-English tip for whichever page is open, the mini tuner, and output level and meter.
- The window resizes and keeps its shape.

## How the sound is wired

- Every piece is the real code from its own repo, built into The Rig unchanged apart from the small changes listed below.
- **The amp's CABINET switch controls the cab.** The Powerhouse's own built-in speaker sim is switched off inside The Rig, so The Cabinet does that job and there's only ever one cab in the chain.
- A **safety limiter** sits on the output, so nothing leaves The Rig above full scale, even with the delay feeding back hard. It also shapes the sound: it adds about 4 dB of level all the time and gently squeezes anything louder than about −10 dB.
- The **noise gate** sits before everything. It's off by default.

### Changes made to each piece inside The Rig

| Piece | Change |
|---|---|
| All | Pictures and fonts sit in each piece's own section, so nothing clashes. Their own licence prompts and demo pauses are switched off: The Rig is one product. |
| The Engine | The face reads **THE ENGINE.** DRIVE changes level smoothly, with no small steps. |
| The Powerhouse | Its built-in speaker sim is off; The Cabinet does that job. VOLUME turns without steps, and the low end is the same at every sample rate. |
| The Cabinet | Shows only the **2x12**, the **4x12** and **Your own IR**. Changing cab never makes the audio wait for memory, and switching it on starts clean. |
| The Alchemist | The reverb no longer ticks every 3 seconds or so. Switching it off leaves no click in the echoes. A tapped tempo saves and loads properly. |

## What was checked

Each piece was tested on its own first:

| Piece | Result |
|---|---|
| The Sculptor | 11 of 11 checks pass |
| The Engine | 17 of 17 |
| The Powerhouse | 12 of 12 |
| The Cabinet | 11 of 12 (the 1x10 is still in its own repo's list; The Rig hides it) |
| The Hypnotist | 18 of 18 |
| The Alchemist | 15 of 16 (full feedback with full reverb on loud noise peaks at about 4× full scale; The Rig's limiter catches it) |

Then the whole rig was tested together (`Tests/RenderMain.cpp`):

- a riff runs through all six pieces and stays clean and finite
- the output never goes past full scale
- the tuner reads an A string 7 cents sharp as **A2, +7 cents**
- the rig saves and reloads its settings
- the output goes silent while the tuner is open
- every page renders
- the VST3 passes **pluginval at strictness level 5** (the standard plugin stress test)

To run those checks yourself, add `-DRIG_BUILD_TESTS=ON` when you configure, build the `RigRender` target, and run it with a folder name. It saves a picture of every page into that folder.

A second tool, `RigChecks` (`Tests/ChecksMain.cpp`), checks the sound: clicks, ticks, memory use while playing, oversized audio blocks, bad input, sample rates from 44.1 to 192 kHz, saving, and the DAW's bypass. It needs no screen. Run it with no arguments.

## Build it

You need CMake 3.22 or newer and a C++17 compiler (Xcode on Mac, Visual Studio 2022 on Windows). JUCE 8.0.4 downloads by itself.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target TheRig_VST3 TheRig_Standalone
```

The plugin and app end up in `build/TheRig_artefacts/Release/`.

**On GitHub, you don't need to build anything.** Every push to `main` builds Mac and Windows versions, runs them through pluginval (the standard plugin stress test), and puts zips under the **Actions** tab. Push a tag like `v0.1.0` and it makes a draft Release with the zips attached.

## Before you sell it

- **Licence:** The Rig has no licence check of its own yet. Each pedal's licence code is built in but switched off. One Rig key needs adding before it goes on sale.
- **Automation:** your DAW can automate The Rig's own input, gate, output and tuner settings, but not the knobs on each piece yet.
- **Presets:** none yet.
- **Signing:** the Mac build isn't signed or notarised, so macOS will warn on first open. The Engine Room's signing steps can be copied across when you're ready.
- **Name:** check "The Engine" is clear to use before launch.

## Credits

- Cab captures: see `Resources/blocks/cabinet/IRs/CREDITS.md`.
- Jost font: SIL Open Font Licence, see `Resources/rig/OFL.txt`.
- Monocypher (used by the licence code): BSD 2-Clause or CC0, your choice, see `Source/blocks/ThirdParty/monocypher/LICENCE.md`.
- Built with [JUCE](https://juce.com).
