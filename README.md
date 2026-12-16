# ECHOSCAPE MPC Chop Lab

> Sample chopper and sequencer

A sample finder, analyzer, chopper and sequencer built around the **Akai MPC Live 3, MPC One gen2 and MPC Sample**.

- **Find:** import audio, record internal (tab/system) audio on desktop, record mic/line in, quick links to Tracklib, Splice, Loopcloud, Looperman and YouTube
- **Chop:** BPM + key detection that re-runs after every edit, chop by time / 16 / 32 / transients / manual, 8 banks × 16 pads
- **Key lock:** retunes every chop to your song key
- **Stems:** drum solo, drum removal, melodic, bass, plus **Kit to pads** (builds a drum kit on Bank H)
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

Grab the latest build from **[Releases](../../releases)**:

| Platform | File |
|---|---|
| Windows | `ChopLab-Setup-x.y.z.exe` (system-audio capture included) |
| Android | `ChopLab-x.y.apk` (Android 6+, targets Android 14) |
| Any browser | `web/index.html` (open in Chrome or Edge) |

## Repo layout

- `web/index.html` — the whole app, one file
- `android/` — WebView wrapper (`buildapk.sh`, set `ANDROID_JAR` to an API 34 `android.jar` and `KEYSTORE` to your key)
- `desktop/` — Electron shell (`npm install && npx electron-builder --win dir`, then `makensis installer.nsi`)

## Support & links

- 🌐 Website: [thumpermusic.us](https://www.thumpermusic.us/)
- 🎵 Bandcamp: [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- ☕ Ko-fi: [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)

Made by **ECHOSCAPE**.
