#!/bin/sh
# Starts Chop Lab from the microSD card of an MPC Sample. If Luma 8 is in this folder as well, a menu asks which one.
# SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
# The order of the steps follows MAGPIE's launcher (MIT, Copyright (c) 2026 thoughtgrain and MAGPIE contributors).
#
# Akai's software runs this while it may still be starting, so this script only queues a unit of its own and returns.
# That unit waits until Akai's software (ac50.service) is up, stops it, runs the app, and starts it again however the app
# ends. Under SampleBoot Akai's software is already stopped, so the app starts at once.
#
# The card does not allow programs to run from it, so they are copied to /run, which is memory. Nothing is ever written to
# the MPC's own storage: projects, songs, samples and the logs (choplab.log, luma.log) stay on the card.
set -u
export PATH="${PATH:-/usr/sbin:/usr/bin:/sbin:/bin}"
HERE=$(cd "$(dirname -- "$0")" && pwd)
RAM=${SAMPLE_RAM:-/run/choplab}
LOG=$HERE/choplab.log
SVC=ac50.service
say() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOG" 2>/dev/null; }

# The top of the card: the longest mount point this folder is in. /proc/mounts writes a space as \040.
CARD=; best=1
while read -r _dev point _rest; do
  point=$(printf '%b' "$point")
  case "$HERE/" in "$point"/*) if [ ${#point} -gt $best ]; then CARD=$point; best=${#point}; fi ;; esac
done < "${SAMPLE_MOUNTS:-/proc/mounts}"

mkdir -p "$RAM" || exit 1
for l in "$LOG" "$HERE/luma.log"; do [ -f "$l" ] && tail -n 300 "$l" > "$RAM/log" 2>/dev/null && cp "$RAM/log" "$l" 2>/dev/null; done
say "start ($*) from $HERE, card ${CARD:-not found}, Akai's software: $(systemctl is-active $SVC 2>&1)"
if systemctl is-active --quiet choplab.service; then say "already running"; exit 0; fi
[ -n "$CARD" ] || { say "not on a card: nothing started"; exit 1; }
rm -f "$RAM/off"
cp "$HERE/choplab" "$RAM/choplab" && chmod 755 "$RAM/choplab" || { say "could not copy Chop Lab to memory"; exit 1; }

# Brings Akai's software back. Also run by systemd after the app, in case run.sh itself was killed.
cat > "$RAM/back.sh" <<'RUN'
#!/bin/sh
RAM=$1
[ -f "$RAM/off" ] && exit 0
systemctl reset-failed ac50.service 2>/dev/null
systemctl start --no-block ac50.service
RUN

cat > "$RAM/run.sh" <<'RUN'
#!/bin/sh
RAM=$1; HERE=$2; CARD=$3; WAIT=$4; SVC=ac50.service; CHILD=; code=0
say() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$HERE/choplab.log" 2>/dev/null; }
if [ "$WAIT" = wait ]; then
  n=0; while [ $n -lt 45 ] && ! systemctl is-active --quiet $SVC; do n=$((n + 1)); sleep 1; done
  say "Akai's software: $(systemctl is-active $SVC 2>&1) after $n s"
fi
back() {
  trap '' EXIT TERM INT HUP
  if [ -n "$CHILD" ] && kill -0 "$CHILD" 2>/dev/null; then kill "$CHILD"; wait "$CHILD"; fi
  say "starting Akai's software"; sync; /bin/sh "$RAM/back.sh" "$RAM"; rm -f "$RAM/choplab" "$RAM/luma"; exit 0
}
run() {                                 # run <log> <program> <arguments>: waits for it and keeps how it ended in $code
  to=$1; shift; "$@" 2>> "$to" & CHILD=$!
  wait "$CHILD"; code=$?; CHILD=; say "$(basename "$1") ${2:-} closed ($code)"
}
trap back EXIT TERM INT HUP
systemctl stop $SVC
if systemctl is-active --quiet $SVC; then say "Akai's software did not stop"; exit 1; fi
pick=11; [ -f "$HERE/luma" ] && { run "$HERE/choplab.log" "$RAM/choplab" --menu; pick=$code; }
case $pick in                           # the menu's answers: see src/menu.h
  11) run "$HERE/choplab.log" "$RAM/choplab" --run "$CARD" ;;
  12) cp "$HERE/luma" "$RAM/luma" && chmod 755 "$RAM/luma" && run "$HERE/luma.log" "$RAM/luma" --run "$CARD" ;;
esac
if [ $code = 42 ]; then                 # POWER: everything is saved, switch the unit off
  : > "$RAM/off"; trap - EXIT TERM INT HUP; sync; systemctl --no-block poweroff && exit 0
  rm -f "$RAM/off"; back
fi
RUN

state=$(systemctl is-active $SVC 2>/dev/null)
if [ "${1:-}" = --from-stock ] || [ "$state" = active ] || [ "$state" = activating ]; then
  # without the extra safety line if this systemd does not take it: run.sh brings Akai's software back as well
  systemd-run --unit=choplab --collect --no-block --property="ExecStopPost=/bin/sh $RAM/back.sh $RAM" /bin/sh "$RAM/run.sh" "$RAM" "$HERE" "$CARD" wait >> "$LOG" 2>&1 ||
  systemd-run --unit=choplab --collect --no-block /bin/sh "$RAM/run.sh" "$RAM" "$HERE" "$CARD" wait >> "$LOG" 2>&1 || { say "could not start"; exit 1; }
  exit 0
fi
exec /bin/sh "$RAM/run.sh" "$RAM" "$HERE" "$CARD" now
