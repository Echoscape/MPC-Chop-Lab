<p align="center"><img src="docs/images/logo-banner.png" alt="ECHOSCAPE Chop Lab" width="100%"></p>

# ECHOSCAPE MPC Chop Lab

> Sample chopper and sequencer

A sample finder, analyzer, chopper and sequencer built around the **Akai MPC Live 3, MPC One gen2 and MPC Sample**.

- **Find:** import audio, record internal (tab/system) audio on desktop, record mic/line in, quick links to Tracklib, Splice, Loopcloud, Looperman and YouTube
- **Audio step:** crop, cut, silence, trim, fade, normalize and print the sample before you chop it (see [Set the audio first](#set-the-audio-first-29))
- **Chop:** BPM + key detection that re-runs after every edit, chop by time / 16 / 32 / transients / manual, 8 banks × 16 pads
- **Key lock:** retunes every chop to your song key
- **Stems:** drum solo, drum removal, melodic, bass, plus **Kit to pads** (builds a drum kit on Bank H)
- **Mute / Solo:** M and S on every chop pad (Chop page) and every drum row (Drum machine). Solo wins over mute; tapping a muted pad still plays it so you can audition
- **Channel Mute / Solo:** CHOPS and DRUMS M/S buttons on the Chop, Drum machine and Sequencer pages mute or solo every chop sound (pads and the looped sample) or every drum sound at once. They're shared, so a mute set on one page shows on the others
- **Rearrange:** chop sequencer with randomize and resample-as-new-loop
- **Chop presets · sampling recipes:** one-tap chop setups for common flips
- **Pitch & speed:** chipmunk, tape slow, halftime, octaves, custom pitch; select / scrub / play selection, extract selection to a pad
- **Kit:** kit presets (Stock, 808, Tight, Dusty), per-sound choice, pitch and level, plus two insert FX per drum (drive, crush, filter, delay, reverb, chorus)
- **Arrangement** grid for song mode
- **FX tab:** every effect in one place, on the selected pad, a whole bank, the selection or the whole sample, with preview, print and undo. **Spectral** (tilt, gate, wash, freeze), **Granular** (grain size, density, spray, pitch), quick reverse / fade / gate, and the chain: stutter, glitch, bitcrush, reverse, saturation/distortion, delay, reverb
- **Your own drum sounds:** import a sound for any drum row (＋ on the row, or drop a file on it) or a whole kit sorted by file name. They take pitch, level and inserts, export with the drum program, and are kept for next time. Up to 10 seconds each
- **Breaks:** a third channel for drum breaks. Load one, chop it, and layer it with the drum machine and the chops (see [Drum breaks](#drum-breaks-28))
- **Drum machine:** 10 genres · **Sequencer + song mode**. Shares tempo with the chop page; “Play against” uses a single phase-locked loop source (no stacking)
- **Export:** WAV chops, MPC drum programs (.xpm), MIDI of every chop and drum pattern and of the song, expansion pack (.xpn, experimental)

### Audio engine (recent fixes)
- Library preview, pad voices and the “against = loop” sample are all tracked and stopped together.
- Switching tabs stops the transport that belonged to the previous page so samples never keep playing under other tabs.
- “Play against → The loaded sample” uses **one** looping `AudioBufferSourceNode` aligned to whole bars at the current tempo, instead of spawning a new overlapping source every cycle.
- Tempo is a single shared clock (`S.tempo`); drums “Follow sample tempo” pulls from the loaded sample’s BPM.
- Drum insert FX now route into whatever output renders them, so the demo loop, Kit to pads and offline renders work with inserts on.

## Download

### The app: 2.9.0

| File | For |
|---|---|
| [Chop-Lab-2.9.0-Windows.zip](https://github.com/Echoscape/Echoscape-MPC-plugin-manager/raw/main/downloads/chop-lab/2.9.0/Chop-Lab-2.9.0-Windows.zip) | Windows 10/11 (installer inside) |
| [Chop-Lab-Handheld-2.9.0-Windows-LegionGoS.zip](https://github.com/Echoscape/Echoscape-MPC-plugin-manager/raw/main/downloads/chop-lab/2.9.0/Chop-Lab-Handheld-2.9.0-Windows-LegionGoS.zip) | Lenovo Legion Go S and other Windows handhelds |
| [Chop-Lab-2.9.0-Android.apk](https://github.com/Echoscape/Echoscape-MPC-plugin-manager/raw/main/downloads/chop-lab/2.9.0/Chop-Lab-2.9.0-Android.apk) | Android 6.0 or later |
| [Chop-Lab-2.9.0-Web.zip](https://github.com/Echoscape/Echoscape-MPC-plugin-manager/raw/main/downloads/chop-lab/2.9.0/Chop-Lab-2.9.0-Web.zip) | Runs in a browser: open index.html (Chrome or Edge) |

### The plugin: 2.9.0 for MPC, 2.7.0 for Windows DAWs

| File | For |
|---|---|
| [Chop-Lab-2.9.0-MPC.zip](releases/Chop-Lab-2.9.0-MPC.zip) | Every standalone MPC that runs instrument plugins (32-bit and 64-bit), and the MPC desktop software |
| [Chop-Lab-2.7.0-Windows-VST3.zip](releases/Chop-Lab-2.7.0-Windows-VST3.zip) | Windows 64-bit DAWs, VST3 |
| [Chop-Lab-2.7.0-Windows-CLAP.zip](releases/Chop-Lab-2.7.0-Windows-CLAP.zip) | Windows 64-bit DAWs, CLAP |
| [Chop-Lab-2.7.0-Windows-VST2.zip](releases/Chop-Lab-2.7.0-Windows-VST2.zip) | Windows 64-bit DAWs, VST2 |

Each plugin zip has an INSTALL.txt. You can also install the MPC plugin from the ECHOSCAPE Plugin Store.
The Windows plugins use your DAW's standard parameter controls (no custom screen).

### MPC Sample: test version 0.1.0

![Chop Lab on the MPC Sample's screen](docs/images/mpc/mpc-sample.png)

Chop Lab as its own app on Akai's MPC Sample (firmware 1.4, Developer Mode), run from the microSD card. **Never tried on a real unit yet**, and it can't record from the inputs. Source and tests are in [mpc-sample/](mpc-sample).

| File | For |
|---|---|
| [Chop-Lab-and-Luma-MPC-Sample-0.1.0-test.zip](releases/Chop-Lab-and-Luma-MPC-Sample-0.1.0-test.zip) | Chop Lab and Luma 8 on one card, with a menu at the start |
| [Chop-Lab-MPC-Sample-0.1.0-test.zip](releases/Chop-Lab-MPC-Sample-0.1.0-test.zip) | Chop Lab only |

## Handheld mode (Android 2.3): ANBERNIC RG Rotate

On Android handhelds with built-in controls, Chop Lab switches to a square, button-driven layout made for the **ANBERNIC RG Rotate** (720×720 screen, D-pad, A/B/X/Y, L1/R1/L2/R2, Start/Select, no sticks). It works on other handhelds too, and on any device with a controller via the **🎮 Handheld layout** button. **Select + Start** goes back to the touch layout. Touch still works in handheld mode.

Five screens; **L2 / R2** move between them, **Start** plays and stops, and tapping **Select** shows the buttons for the screen you're on.

| Screen | What you do there |
|---|---|
| **LOAD** | Import a file, record the mic or line in, make the demo loop, then pick a sample from the library. **X** previews, **A** loads it and jumps to CHOP |
| **CHOP** | Waveform with the chops, and 16 pads you play from the buttons: the D-pad plays the left diamond (pads 1–4) and the face buttons the right diamond (5–8), in the same positions as on screen. Hold **R1** for pads 9–16. Hold **L1** for: bank A–H (↑↓), chop mode (←→), key lock (A), undo (B), a new flip (X) and record (Y: pads you play write into the 16-step pattern while it plays). **Select + ←→** picks pattern P1–P8 |
| **DRUM** | The step grid. D-pad moves, **A** toggles a step, **B** plays the row's sound, **X** ratchets ×2 / ×4, **Y** clears the row. **L1 + ←→ / ↑↓** genre and pattern, **L1 + A / B** randomize and clear, **L1 + X** mutes the row, **L1 + Y** places the pattern on the song. **R1 + ←→ / ↑↓** tempo and swing. **R1 + A** imports your own sound for the row, **R1 + B** steps through the row's sounds. **Select + ←→** pattern P1–P8 |
| **SONG** | The 16-bar arrangement (bars 1–8 and 9–16, chops and drums). **A / B** step through P1–P8 and "—", **X** copies the bar before, **Y** clears, **Start** plays the song |
| **SAVE** | The export options (device, bit depth, WAVs, programs, MIDI, expansion) and **Export .zip** |

- **Face buttons:** positions follow Android's layout (A bottom, B right, X left, Y top). If your handheld uses the Nintendo layout, **L1 + Select** switches it, and the screen labels follow.
- The RG Rotate has no headphone jack: use its speakers, a USB-C audio adapter, or wired USB-C headphones. Bluetooth headphones add a lot of delay when you play pads.
- In a browser, add `?hh=1` to the address to try it: arrow keys, Z X A S (A B X Y), Q W (L1 R1), 1 2 (L2 R2), Enter (Start) and Backspace (Select).
- The handheld code is in `web/handheld.js`; `python3 tools/inject-handheld.py` copies it into `web/index.html`.

### Building the APK

GitHub builds it: every push to `android/` or `web/index.html` runs the **Android APK** workflow, and the APK is attached to the run (Actions tab → the run → Artifacts). The build script is `android/build-ci.sh` (Android SDK build tools, no Gradle). To sign with the release key, add the repository secrets `KEYSTORE_B64`, `KEYSTORE_PASS` and `KEY_ALIAS`; without them the APK is signed with a throwaway test key.

## Handheld mode (Windows 2.5): Lenovo Legion Go S

**Chop Lab Handheld** is a Windows build for the Legion Go S that opens full screen in touch + controller mode: the full Chop Lab layout with touch-sized controls, and the built-in controller playing the pads. Each pad shows the button that plays it. **Download:** [Chop-Lab-Handheld-2.8.0-Windows-LegionGoS.zip](https://github.com/Echoscape/Echoscape-MPC-plugin-manager/raw/main/downloads/chop-lab/2.8.0/Chop-Lab-Handheld-2.8.0-Windows-LegionGoS.zip) (unzip and run the installer; Windows may show "Windows protected your PC": choose More info → Run anyway). Build it with `desktop/build_handheld.sh` (makes `ChopLab-Handheld-LegionGoS-Setup-<version>.exe`). The mode is in the web app too: the controller button in the top bar, `?handheld=1`, or it switches on when a controller connects on a wide screen. It steps aside while the compact RG Rotate mode is on. Source: `web/handheld-go.js`, copied into `web/index.html` by `tools/inject-handheld.py`.

| Pad mode (default) | |
|---|---|
| A B X Y LB RB LT RT | play 8 pads; the triggers play softer or harder with how far you pull |
| D-pad left / right | previous / next bank (A–H) |
| D-pad up / down | pads 9–16 / pads 1–8 |
| Menu ☰ | play / stop |
| L3 / R3 | next page / record arm |
| Sticks | scroll |
| View ⧉ | switch to menu mode |

| Menu mode | |
|---|---|
| D-pad / left stick | move between controls (cyan ring) |
| A / B | press / back to pad mode |
| LB / RB | previous / next page |
| LT / RT | change the selected value, list or slider |
| Right stick | scroll |

F11 leaves or re-enters full screen. Pads give a short rumble; touch works everywhere as normal.

## Loop sources (2.6): Looperman and Freesound

- **Loop browser (Windows and Legion Go S apps).** *Browse Looperman* or *Browse Freesound* on the Find page opens the site in Chop Lab's own browser window, with its own sign-in that stays signed in. Download as you normally would: each loop (or every loop in a zip pack) goes straight into the library, analysed for BPM and key. Files are also kept in Music › Chop Lab › Loops.
- **Freesound search (every version).** Search Freesound by words and BPM range right on the Find page, preview, and add a sound's preview (MP3) to the library. It needs a free API key from [freesound.org/apiv2/apply](https://freesound.org/apiv2/apply); for the original file, open the sound's page and download it.
- **Credits.** Each loop keeps its title, maker, page link and licence (© in the library). The Export page shows the credit with a Copy button, and the export .zip includes CREDITS.txt with what the licence asks of you (Looperman: say in your upload descriptions that the track uses content from looperman.com; CC BY: credit the maker; CC BY-NC: no commercial use).

Chop Lab doesn't scrape or bulk-download either site: you browse and download yourself, and Freesound is used through its official API.

## Chop editing and recipes (2.7)

- **Edit a chop's start.** Select a pad: its start time is now editable. Type seconds (`12.345`) or minutes:seconds (`0:12.345`), or nudge it with **−1s / +1s** and the fine **‹ ›** buttons. The fine step can be 1 ms, 10 ms, 50 ms or a 1/16 note at the current tempo. Hold a nudge button to repeat; each nudge plays the chop. The chop before it ends where this one now starts, and a start can't pass the chops either side. Arrow keys in the start box nudge too (Shift for 1 s).
- **Recipes: 2,100 ways to flip a sample** in 21 packs (Sped-up Soul, Boom Bap, Dilla Drunk, Lo-fi Tape, Trap Bounce, Drill Slides, PlugnB, Future R&B, Hyperpop Glitch, Slushwave, K-pop Hooks, Jersey Club, Footwork Juke, UK Garage, House Stabs, Halftime, Stutter & Roll, Vocal Chop Hooks, Drumless Loop, Chiptune Arp, Reverse & Rise). A recipe sets the cut, rhythm, chop order, per-step pitch (arps follow the sample's major or minor key), ratchets, reversed chops, speed, swing and key lock. **Surprise me** cooks a random recipe from the chosen pack; star the ones you like. Speed uses pad Tune, so nothing is resampled and **Back** undoes a recipe completely. Locked steps are left alone.
- **2.7.1 fix:** recipes that cut on transients now use their own sensitivity. In 2.7 they always cut at maximum, so those recipes sound different now.

## Set the audio first (2.9)

The **Edit** page now has steps: **1 · Audio**, then **2 · Chop**, then **FX**. A sample opens on step 1.

![Audio step: a selected part of the waveform with crop, cut, fade and print buttons](docs/images/audio.png)

- **Edit:** drag to select (free, whole beats or whole bars), then crop, cut out, silence, fade, trim silence or normalize. Stem separation is here too.
- **It sticks.** Recipes and presets start from this audio and can't change it. Undo on the Chop step stops at your edit; Undo and Redo on step 1 go through the edits themselves, and **Back to original** starts over.
- **Print to WAV** saves a .wav file and keeps the edited version as its own sample in the Library.
- **Pads stay:** extracted pads survive a recipe, and so do a pad's level and printed FX when the new cut covers the same stretch.
- **One source at a time:** the loop no longer plays under the chops. *Play against* on the Drum Machine page picks the loop or the chop pattern.
- **Patterns keep their rolls and step pitches**, and the Song page plays them. `Song.mid` has the rolls; a drum program can't be pitched by MIDI.

The code is `web/audio.js` (copied in by `tools/inject-handheld.py`); `node tools/test-audio.cjs` tests it.

## Drum breaks (2.8)

The **Breaks** page is a third channel next to the chops and the drum machine, with its own level, mute and solo.

![Breaks: a break cut into slices, with presets and a step sequencer](docs/images/breaks.png)

- **Load:** import a file, drop one on the page, press **Break →** on any library sound, take the drums out of the loaded sample, or start from one of 8 built-in breaks (made by the app's own drum synth). Long files open on two bars; **Pick a part** lets you drag across the part you want.
- **Cut** by hits, beats, 1/8, 1/16, 16 or 32 equal slices, or by hand (up to 64). Drag a cut line to move it. Each slice is labelled kick, snare, hat or other; change the label under *Sounds like* if it guessed wrong.
- **18 presets** that work from those labels, so they fit any break: As played, Boom bap, Dusty shuffle, Funk pocket, Jungle roll, Two-step D&B, UK garage, Jersey club, Footwork, Trap halftime, Drill, PlugnB bounce, Slushwave, Hyperpop stutter, K-pop drive, Reverse pull, and two with fills. Tap a preset again for a variation.
- **Sequence:** 1, 2 or 4 bars in 8 saved patterns. Place, roll, reverse, pitch, soften or erase steps; **New flip** and **New fill** deal new ones, **Back** undoes. **Place on song** puts the pattern on the Breaks row of the arrangement.
- **Sound:** match the tempo by speed or by spacing the slices (pitch kept), pitch, slice length, original groove, low cut (to leave room for the drum machine's kick), high cut, drive.
- **Export:** a drum program of the slices (one mute group), each pattern as a finished loop, and MIDI.

The code is `web/breaks.js`; `python3 tools/inject-handheld.py` copies it into `web/index.html`, and `node tools/test-breaks.cjs` tests it (needs Playwright). The compact RG Rotate layout has no Breaks page, but plays a break loaded in the touch layout.

## Screenshots

| Find | Chop |
|---|---|
| ![Find: import, record and browse samples](docs/images/find.png) | ![Chop: 16 chops across the pads, with mute and solo](docs/images/chop.png) |
| **FX** | **Drum Machine** |
| ![FX: spectral, granular, quick FX and the effect chain](docs/images/fx.png) | ![Drum machine with imported sounds, genre kits and row mute / solo](docs/images/drums.png) |
| **Song** | |
| ![Song arrangement and audition pads](docs/images/sequencer.png) | |

## Chop Lab plugin (MPC + CLAP)

![The FLIP page on the MPC: the loop as coloured chops, and the 16 steps they are rearranged into](docs/images/mpc/1-flip.png)

A native sample-chopper instrument built on the same ideas as the app, sharing one C++ engine (`plugins/engine/chop_engine.h`):

- Loads a WAV or, on the MPC, an MP3 (or a built-in 92 BPM demo loop), detects **tempo, key and transients**
- **Chop modes:** 16 / 32 / 8 equal, transient (with sensitivity), 1/4 beat, 1/8 beat, bars
- **8 banks × 16 pads**, base note, pitch, **key lock**, one-shot / gate / loop, reverse, choke, attack / release, velocity
- **Flip:** hold C0 and the chops replay in a new order in time with the sequencer: Straight, Reverse, Shuffle, Stutter, Half-time, Skip, Random (seeded), with swing
- **FX:** low/high/band-pass filter, drive, bit crush, lo-fi sample rate
- **Edit a chop's start (2.7):** with the transport stopped, hit a pad and turn *Chop Start* / *Start Fine*. Edits are saved with the project
- **Recipes (2.7):** the app's 2,100 recipes in 21 packs. Pick one and hold the Flip note; *Off* brings your own settings back. *Surprise Me* / *Surprise All* pick one for you. Stars, search and locked steps are app-only
- **MPC touch pages (2.8):** the loop as coloured, numbered chops, and under it the 16 steps they are rearranged into. FLIP: tap a chop, tap a step to put it there; repeat, pitch or reverse a step; *New flip*, *Back*. CHOP: how it is cut, a chop's start, and the 16 pads. RECIPES: what each recipe does to your loop, before you pick it. FIND: your samples. SOUND: filter, drive and the rest. *Play flip* plays without holding a note; *Play with the MPC* follows its transport
- **Your drives (MPC, 2.9):** FIND opens any folder on the SSD, SD card, USB drive or internal drive and loads WAVs and MP3s from it. Longer songs load 32 seconds at a time; *Earlier* and *Later* move through them. *Save Chops* writes every chop as its own WAV into a new folder inside the open one

**Akai MPC** (MPC OS 3.10.1+, built with the [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) framework): copy `ECHOSCAPE - VST - Chop Lab` into `VST2 Plugins` on your drive, enable *Preferences → Enhancements (Beta) → Enable Enhancements* and *External Plugin Support*, and pick your samples on the FIND page, or put them in a `Chop Lab Samples` folder next to `VST2 Plugins`. Works on the 32-bit and 64-bit MPCs and the MPC desktop software (3.10.2+). It is an instrument, so it does not load on the MPC Sample. Full steps: [`plugins/mpc/INSTALL.txt`](plugins/mpc/INSTALL.txt).

**CLAP:** copy `Chop Lab.clap` to your CLAP folder (`~/.clap`, `C:\Program Files\Common Files\CLAP`, `~/Library/Audio/Plug-Ins/CLAP`) and put WAVs in `Documents/Chop Lab Samples`. See [`plugins/clap/README.txt`](plugins/clap/README.txt).

Build from source: `plugins/mpc/build.sh` and `plugins/clap/build.sh` (zig + MinGW-w64). Tests: `plugins/test/` (engine, chop edit and recipe tests, a VST2 test host and a CLAP test host).

**Windows VST3 and CLAP downloads** are not built from `plugins/clap/`: they wrap the MPC plugin with `tools/desktop-port` in the [plugin manager repo](https://github.com/Echoscape/Echoscape-MPC-plugin-manager) (id `com.echoscape.chop-lab`). Keep building them that way, or DAW projects made with an earlier version won't find the plugin. They read samples from `Documents/Chop Lab Samples` and `Documents/ECHOSCAPE/Chop Lab/Content/Samples`.

**Recipes and touch pages are generated.** After changing `web/recipes.js`, run `node tools/gen-plugin-recipes.mjs` and check with `plugins/test/recipes_ref.mjs` + `recipes_test.cpp`. The touch pages come from `plugins/mpc/skin/`: `node skin/art/render.js` draws the pictures, `skin/build_skin.py params.json` writes `skins/`, `skin/preview.py` shows the pages, and `plugins/test/pages_test.cpp` taps them like an MPC.

## Repo layout

- `web/index.html` — the whole app, one file
- `android/` — WebView wrapper (`buildapk.sh`, set `ANDROID_JAR` to an API 34 `android.jar` and `KEYSTORE` to your key)
- `desktop/` — Electron shell (`build_windows.sh` for the regular Windows installer, `build_handheld.sh` for the Legion Go S)
- `plugins/engine/` — the shared chop engine (C++17, header-only)
- `plugins/mpc/` — Akai MPC plugin (VST2 ABI via the MPC Plugin SDK framework, MIT)
- `plugins/clap/` — CLAP plugin
- `plugins/test/` — tests

## Support & links

- 🌐 Website: [thumpermusic.us](https://www.thumpermusic.us/)
- 🎵 Bandcamp: [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- ☕ Ko-fi: [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)

Made by **ECHOSCAPE**.
