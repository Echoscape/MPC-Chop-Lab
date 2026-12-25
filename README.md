<p align="center"><img src="docs/images/logo-banner.png" alt="ECHOSCAPE Chop Lab" width="100%"></p>

# ECHOSCAPE MPC Chop Lab

> Sample chopper and sequencer

A sample finder, analyzer, chopper and sequencer built around the **Akai MPC Live 3, MPC One gen2 and MPC Sample**.

- **Find:** import audio, record internal (tab/system) audio on desktop, record mic/line in, quick links to Tracklib, Splice, Loopcloud, Looperman and YouTube
- **Chop:** BPM + key detection that re-runs after every edit, chop by time / 16 / 32 / transients / manual, 8 banks × 16 pads
- **Key lock:** retunes every chop to your song key
- **Stems:** drum solo, drum removal, melodic, bass, plus **Kit to pads** (builds a drum kit on Bank H)
- **Mute / Solo:** M and S on every chop pad (Chop page) and every drum row (Drum machine). Solo wins over mute; tapping a muted pad still plays it so you can audition
- **Channel Mute / Solo:** CHOPS and DRUMS M/S buttons on the Chop, Drum machine and Sequencer pages mute or solo every chop sound (pads and the looped sample) or every drum sound at once. They're shared, so a mute set on one page shows on the others
- **Rearrange:** chop sequencer with randomize and resample-as-new-loop
- **Chop presets · sampling recipes:** one-tap chop setups for common flips
- **Sample process:** chipmunk / pitch + speed, texture, select / scrub / play selection, extract selection to a pad, delete outside
- **Granular** (grain size, density, spray, pitch; preview and print) and **Spectral** FX (preview and print)
- **Kit:** kit presets (Stock, 808, Tight, Dusty), per-sound choice, pitch and level, plus two insert FX per drum (drive, crush, filter, delay, reverb, chorus)
- **Arrangement** grid for song mode
- **FX:** stutter, glitch, bitcrush, reverse, saturation/distortion, delay, reverb
- **Drum machine:** 10 genres · **Sequencer + song mode**. Shares tempo with the chop page; “Play against” uses a single phase-locked loop source (no stacking)
- **Export:** WAV chops, MPC drum programs (.xpm), MIDI sequences, expansion pack (.xpn, experimental)

### Audio engine (recent fixes)
- Library preview, pad voices and the “against = loop” sample are all tracked and stopped together.
- Switching tabs stops the transport that belonged to the previous page so samples never keep playing under other tabs.
- “Play against → The loaded sample” uses **one** looping `AudioBufferSourceNode` aligned to whole bars at the current tempo, instead of spawning a new overlapping source every cycle.
- Tempo is a single shared clock (`S.tempo`); drums “Follow sample tempo” pulls from the loaded sample’s BPM.
- Drum insert FX now route into whatever output renders them, so the demo loop, Kit to pads and offline renders work with inserts on.

## Download

### Chop Lab 2.0.0: one zip per platform

| File | For |
|---|---|
| [Chop-Lab-2.0.0-MPC-Gen1.zip](releases/Chop-Lab-2.0.0-MPC-Gen1.zip) | MPC standalone, 32-bit models (Live, Live II, One, X, Key 61, Force) |
| [Chop-Lab-2.0.0-MPC-Gen2.zip](releases/Chop-Lab-2.0.0-MPC-Gen2.zip) | MPC standalone, 64-bit models (Live 3, One gen2 and newer) |
| [Chop-Lab-2.0.0-Windows-VST3.zip](releases/Chop-Lab-2.0.0-Windows-VST3.zip) | Windows 64-bit DAWs, VST3 |
| [Chop-Lab-2.0.0-Windows-CLAP.zip](releases/Chop-Lab-2.0.0-Windows-CLAP.zip) | Windows 64-bit DAWs, CLAP |

Each zip has an INSTALL.txt. Not sure which MPC zip you need? Install from the ECHOSCAPE Plugin Store, which works on every model.
The Windows versions use your DAW's standard parameter controls (no custom screen).

## Screenshots

| Find | Chop |
|---|---|
| ![Find: import, record and browse samples](docs/images/find.png) | ![Chop: 16 chops across the pads, with mute and solo](docs/images/chop.png) |
| **Drum Machine** | **Song** |
| ![Drum machine with genre kits and row mute / solo](docs/images/drums.png) | ![Song arrangement and audition pads](docs/images/sequencer.png) |

## Chop Lab plugin (MPC + CLAP)

A native sample-chopper instrument built on the same ideas as the app, sharing one C++ engine (`plugins/engine/chop_engine.h`):

- Loads a WAV (or a built-in 92 BPM demo loop), detects **tempo, key and transients**
- **Chop modes:** 16 / 32 / 8 equal, transient (with sensitivity), 1/4 beat, 1/8 beat, bars
- **8 banks × 16 pads**, base note, pitch, **key lock**, one-shot / gate / loop, reverse, choke, attack / release, velocity
- **Flip:** hold C0 and the chops replay in a new order in time with the sequencer: Straight, Reverse, Shuffle, Stutter, Half-time, Skip, Random (seeded), with swing
- **FX:** low/high/band-pass filter, drive, bit crush, lo-fi sample rate

**Akai MPC** (MPC OS 3.10.1+, built with the [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) framework): copy `ECHOSCAPE - VST - Chop Lab` into `VST2 Plugins` on your drive, enable *Preferences → Enhancements (Beta) → Enable Enhancements* and *External Plugin Support*, and put WAVs in a `Chop Lab Samples` folder next to `VST2 Plugins`. Works on the 32-bit and 64-bit MPCs and the MPC desktop software (3.10.2+). It is an instrument, so it does not load on the MPC Sample. Full steps: [`plugins/mpc/INSTALL.txt`](plugins/mpc/INSTALL.txt).

**CLAP:** copy `Chop Lab.clap` to your CLAP folder (`~/.clap`, `C:\Program Files\Common Files\CLAP`, `~/Library/Audio/Plug-Ins/CLAP`) and put WAVs in `Documents/Chop Lab Samples`. See [`plugins/clap/README.txt`](plugins/clap/README.txt).

Build from source: `plugins/mpc/build.sh` and `plugins/clap/build.sh` (zig + MinGW-w64). Tests: `plugins/test/` (engine test, a VST2 test host and a CLAP test host).

## Repo layout

- `web/index.html` — the whole app, one file
- `android/` — WebView wrapper (`buildapk.sh`, set `ANDROID_JAR` to an API 34 `android.jar` and `KEYSTORE` to your key)
- `desktop/` — Electron shell (`npm install && npx electron-builder --win dir`, then `makensis installer.nsi`)
- `plugins/engine/` — the shared chop engine (C++17, header-only)
- `plugins/mpc/` — Akai MPC plugin (VST2 ABI via the MPC Plugin SDK framework, MIT)
- `plugins/clap/` — CLAP plugin
- `plugins/test/` — tests

## Support & links

- 🌐 Website: [thumpermusic.us](https://www.thumpermusic.us/)
- 🎵 Bandcamp: [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- ☕ Ko-fi: [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)

Made by **ECHOSCAPE**.
