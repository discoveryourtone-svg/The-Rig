# The Rig: notes for Claude Code

The Rig is Discover Your Tone's all-in-one guitar plugin (JUCE 8.0.4, C++17, CMake; VST3, AU, Standalone).
Signal order: The Sculptor, The Engine, The Powerhouse, The Cabinet, The Hypnotist, The Alchemist, plus a tuner.
The owner is Kyle. He is not a developer: explain in plain English and say what to click.

## Where things are
- `Source/blocks/<name>/`: each pedal's sound and original editor. Each compiles in its own namespace `rig_<name>` through `Source/wrap/Wrap*.cpp`.
- `Source/pages/<Name>Page.cpp`: that pedal's page in The Rig. Included by its wrap file, inside its namespace.
- `Source/rig/Gear.h/.cpp`: shared page framework (stage, knobs, lights, side panels). Pedal positions are in face units, 368 x 701.
- `Source/rig/RigUI.h`: colours, fonts, and `AmpStack`, the one set of real-world sizes for the amp and cabs. Every screen must draw the amp and cab through `AmpStack`, so their proportions always match.
- `Source/rig/RigEditor.*`: the shell and home page. `RigProcessor.*`: the audio chain.
- `Resources/rig/gear/`: baked 2.5x art. `Resources/rig/pedal_*.png`: home-page pedals, made from the live pedals by RigRender.

## Build and check
```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DRIG_BUILD_TESTS=ON
cmake --build build --target RigRender -j4
<path to RigRender> some_folder
```
RigRender saves a picture of every page and clicks or drags nearly every control. It must end with ALL PASS. Look at the pictures too.
Not covered: TAP, the drop-down menus, loading an IR file.

RigChecks (same option, `--target RigChecks`, no screen needed) checks the sound. It must also end with ALL PASS. `RigChecks speed` prints processor use. Run both after any change to `Source/blocks` or `Source/rig/RigProcessor.*`.

## State of this work
- The new pedal, Cabinet and amp screens are finished but NOT committed or pushed. The branch base is `29741ff` on `main`.
- Passed on Linux: RigRender, pluginval strictness 5, the standalone app opening. Not yet run on a Mac or in Logic.

## Known open points
- Pedal knobs can't be automated from the DAW, there are no whole-rig presets, and the Mac build is unsigned.
- The Rig's output limiter (JUCE's) adds about 4.25 dB all the time and squeezes above -10 dB, so it is part of the sound. Kyle hasn't decided whether to keep that.
- The fixes to the Engine, Powerhouse, Cabinet and Alchemist sound code are only in this repo, not yet in each pedal's own repo.
- The Alchemist can get very loud at extreme settings; The Rig's limiter catches it.
- On the Powerhouse page the 4x12's wave is below the bottom of the screen.
- The amp's shadow on top of the cab is a little hard-edged.
- Cab and speaker sizes follow published real-world dimensions. The amp head is deliberately compact: 74% of the 2x12's width, as Kyle's original render. See `AmpStack`. Kyle has approved the cabs; don't resize them.
- The page art's source files (HTML/CSS and Blender scripts) are not in this repo, only the finished images.

## The `limiter-test` branch
A listening test, not for release: a LIMITER button at the top compares the current limiter with `Source/rig/CleanLimiter.h` at the same volume and turned down 4.5 dB. It adds 1 ms of delay. The button isn't saved with the project. When Kyle picks one, keep that one and remove the button and the other two. Don't merge the branch as it is.

## Rules
- Ask Kyle before pushing, publishing, or changing anything outside this folder.
- Don't add Futura font files (licence). Live text uses Jost.
- On-screen copy is plain English for beginners. No brand or model names.
