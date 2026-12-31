#!/bin/sh
# Makes the pretend drives that files_test and pages_test read (needs ffmpeg):  make_media.sh /tmp/cl_media
set -e
M=$1; rm -rf "$M"; mkdir -p "$M/SSD/Beats/Old Loops" "$M/SSD/System Volume Information" "$M/SD CARD/Chop Lab Samples" "$M/NOT IN" "$M/acvs-content/x" "$M/az01-internal-sd/MPC Documents" "$M/SSD/My Song_[ProjectData]"
L="$M/SSD/Beats/Old Loops"; F="ffmpeg -hide_banner -loglevel error -y"
# 150 seconds that say where they are: the pitch rises 10 Hz every second
$F -f lavfi -i "aevalsrc=0.5*sin(2*PI*(200+10*floor(t))*t)|0.3*sin(2*PI*(200+10*floor(t))*t):s=44100:d=150" -c:a pcm_s16le "$L/Long Take.wav"
$F -i "$L/Long Take.wav" -b:a 192k "$L/Long Song.mp3"
$F -i "$L/Long Take.wav" -q:a 4 -id3v2_version 3 -metadata title=Test "$L/Long VBR.mp3"
$F -i "$L/Long Take.wav" -b:a 128k -write_xing 0 "$L/No Header.MP3"
$F -t 6 -i "$L/Long Take.wav" -ac 1 -ar 22050 -b:a 64k "$L/Björk mono.mp3"
$F -t 6 -i "$L/Long Take.wav" -c:a pcm_s24le "$M/SSD/My Song_[ProjectData]/Pool Kick.wav"
cp "$L/Björk mono.mp3" "$M/SD CARD/Chop Lab Samples/Card Loop.mp3"; cp "$L/Björk mono.mp3" "$L/.hidden.mp3"
head -c 60000 /dev/urandom > "$L/Broken.mp3"; : > "$L/Empty.mp3"; printf 'RIFF\001\001\001\001WAVEjunk' > "$L/Broken.wav"; echo hi > "$L/notes.txt"
i=1; while [ $i -le 30 ]; do mkdir -p "$M/SSD/Packs/Pack $(printf %02d $i)"; i=$((i+1)); done
