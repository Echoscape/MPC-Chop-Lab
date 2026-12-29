ECHOSCAPE CHOP LAB 2.7 - CLAP plugin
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

New in 2.7
  Edit a chop's start (Edit Chop, Chop Start, Start Fine): stop the DAW, play a chop, then turn Chop
  Start (as far as the chops either side) and Start Fine (up to 50 ms either
  way). Each move plays the chop. Edit Chop at its lowest setting follows the
  last pad you hit; turn it up to stay on one chop. The chop before ends where
  this one now starts. Edits are saved with the project, per sample and cut.
  Recipes (Recipe Pack, Recipe): 2,100 ready-made flips in 21 packs, the same ones as
  in the app. Pick a Recipe Pack and a Recipe, then hold the Flip note (C0).
  A recipe sets the cut, speed, swing, reversed chops, key correction, order
  and pitches while it is on. Set Recipe to Off to get your own settings back.
  Surprise Me picks from the current pack, Surprise All from every pack.

https://github.com/Echoscape/MPC-Chop-Lab
