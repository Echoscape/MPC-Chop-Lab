ECHOSCAPE CHOP LAB 2.0 - CLAP plugin
====================================

Install
  Linux:   copy "Linux/Chop Lab.clap" to ~/.clap/
  Windows: copy "Windows/Chop Lab.clap" to C:\Program Files\Common Files\CLAP\
  macOS (Apple silicon): copy "macOS/Chop Lab.clap" to ~/Library/Audio/Plug-Ins/CLAP/
           then run: xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/"Chop Lab.clap"
  Rescan plugins in your DAW (Bitwig: Settings > Locations > rescan).

Samples
  Put WAV files in a folder named "Chop Lab Samples" in your Documents folder
  (Linux also: ~/Chop Lab Samples), or point the CHOPLAB_SAMPLES environment
  variable at a folder. Pick one with the Sample parameter (0 = demo loop).

Playing it
  Notes from C1 (MIDI 36) play slices 1-16 of the current Bank.
  Hold C0 (MIDI 24) to play the Flip pattern in time with the DAW.
  Every control is in the DAW's own parameter panel (no custom GUI).

https://github.com/Echoscape/MPC-Chop-Lab
