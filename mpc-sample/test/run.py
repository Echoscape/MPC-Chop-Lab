#!/usr/bin/env python3
"""Runs Chop Lab for MPC Sample on a computer, with stand-ins for the screen, the control surface, the sound card and systemd.
Build first: sh build.sh && sh build.sh --test [aarch64].      usage: run.py play|steps|files|menu|card [x86_64|aarch64] [folder for pictures]
The parts can run side by side. aarch64 needs qemu-user and can't show that the sound keeps up."""
import os, re, shutil, signal, subprocess, sys, tempfile, time, wave
from pathlib import Path
sys.dont_write_bytecode = True
import numpy as np
from harness import Sample, PADS
HERE = Path(__file__).resolve().parent.parent; PART = sys.argv[1]; ARCH = sys.argv[2] if len(sys.argv) > 2 else 'x86_64'; SHOTS = Path(sys.argv[3]) if len(sys.argv) > 3 else None
T = Path(tempfile.mkdtemp(prefix='choplab-sample-')); fails = 0; slow = 1 if ARCH == 'x86_64' else 3; real = HERE / f'build/choplab-test-{ARCH}'; RUN = [str(real)] if ARCH != 'aarch64' else ['qemu-aarch64-static', str(real)]
def check(ok, what):
    global fails; print(('ok    ' if ok else 'FAIL  ') + what, flush=True); fails += not ok
def wait(f, s=15):
    end = time.time() + s * slow
    while time.time() < end:
        if f(): return True
        time.sleep(.05)
    return False
card = T / 'media' / 'MY CARD'; card.mkdir(parents=True); m = Sample(T / 'mpc'); P = card / 'Chop Lab/Projects'
if ARCH != 'x86_64': m.env['SAMPLE_LOOSE'] = '1'
errf = T / 'err'
def start(*a): m.asked = False; m.leds.clear(); p = subprocess.Popen(RUN + list(a or ('--run', str(card))), env=m.env, stderr=open(errf, 'a')); wait(lambda: (a or m.asked) and 82 in m.leds and (a or (T / 'mpc/pcm').exists())); time.sleep(.6 * slow); return p
def text(n=1): time.sleep(2 * slow); return (P / f'project{n}.choplab').read_text()
def proj(n=1): return dict(l.split('=', 1) for l in text(n).split('\n') if '=' in l)
def num(d, k): return float(d[k])
def loud(s=.5): n = len(m.pcm()); time.sleep(s * slow); return float(np.abs(m.pcm()[n:]).max())
def shot(n):
    if SHOTS: SHOTS.mkdir(parents=True, exist_ok=True); m.shot(SHOTS / f'{n}.png')
def bank(): return [i for i in range(8) if m.leds.get(57 + i) == 127]
def lit(n): return sum(m.pads.get(n - 1, (0, 0, 0)))                      # how bright a pad is
def note(p): return PADS[p - 1]
def loop(path, seconds=4, rate=44100, bpm=120):                           # a drum loop: a hit on every half beat, each with its own pitch
    n = int(seconds * rate); t = np.arange(n) / rate; half = 30 / bpm; k = (t / half).astype(int); u = t - k * half
    x = np.sin(2 * np.pi * (110 * 2 ** ((k * 5 % 12) / 12)) * u) * np.exp(-u * 14) * .7; w = wave.open(str(path), 'wb'); w.setparams((1, 2, rate, 0, 'NONE', '')); w.writeframes((x * 32000).astype('<i2').tobytes()); w.close()
def ended(p, code, what): check(p.wait(20 * slow) == code, what); time.sleep(.3); check(not any(m.leds.get(i) for i in range(128)) and not any(any(c) for c in m.pads.values()), 'all lights are off at the end')
def gaps():
    l = [l for l in errf.read_text().split('\n') if l.startswith('sound:') and 'gaps' in l][-1]; print('      ' + l); check(ARCH != 'x86_64' or ' 0 gaps' in l, 'the sound had no gaps')

if PART == 'play':
    p = start(); check(m.asked, 'it asks the panel where the knobs are'); shot('1-pads'); check(loud() < .001, 'silent until something is played'); m.send(0x99, note(3), 110); v = loud(.4); m.send(0x89, note(3), 0); check(v > .02, f'a pad plays its chop ({v:.3f})')
    time.sleep(1); os.write(m.keys, bytes([0x90, 38, 100])); v = loud(.4); os.write(m.keys, bytes([0x80, 38, 0])); check(v > .02, f'a MIDI keyboard plays it ({v:.3f})')
    m.press('PLAY'); v = loud(2); check(v > .05 and m.leds.get(82) == 2, f'PLAY plays the flip, and its light is on ({v:.2f})'); a = loud(2); m.knob(19, 20); b = loud(2); check(b < a / 4, f'the main volume knob works ({a:.3f} to {b:.3f})'); m.knob(19, 90)
    m.press('MUTE'); time.sleep(1.5 * slow); v = loud(1); m.send(0x99, note(1), 110); w = loud(.4); m.send(0x89, note(1), 0); check(v < .002 and w > .02, f'MUTE silences the flip, the pads still play ({v:.4f}, {w:.2f})'); m.press('MUTE'); check(loud(2) > .05, 'and MUTE brings it back')
    m.press('STOP'); time.sleep(1.5 * slow); check(loud() < .001, 'STOP stops'); m.send(0xB0, 17, 60); m.at[17] = 60; m.send(0x90, 0, 127); m.send(0x80, 0, 0); m.send(0x90, 43, 127); m.send(0x80, 43, 0); time.sleep(.3); check(m.leds.get(6) == 2 and m.leds.get(43) == 1, 'made-up presses after a knob change nothing')
    was = num(proj(), 'pitch'); m.knob(16, 70); mid = num(proj(), 'pitch'); m.knob(16, 127); top = num(proj(), 'pitch'); m.knob(16, 0); low = num(proj(), 'pitch'); check(was == 0 and 0 < mid < 4 and top > 0 and low == -top, f'K1 moves its value without a jump and reaches both ends ({was} {mid} {top} {low})'); m.shift('SELECT'); m.press('B1')
    m.press('KNOBFX'); m.knob(17, 10); m.knob(16, 127); d = proj(); check(num(d, 'cutoff') < 18000 and num(d, 'filttype') > 0, f"KNOB FX: the knobs are the filter ({d['filttype']}, {d['cutoff']} Hz)"); shot('2-filter'); m.press('KNOBFX'); m.knob(16, 20); m.knob(16, 127); check(num(proj(), 'drive') > 0, 'and again: dirt'); m.knob(20, 127); check(num(proj(), 'volume') > 0, "the fader is Chop Lab's volume")
    m.press('LEVELS'); check(num(proj(), 'playmode') == 1, '16 LEVELS: how the pads play'); m.press('REPEAT'); m.press('SAMPLE'); n = len(m.pcm()); m.send(0x99, note(1), 110); time.sleep(1.2 * slow); m.send(0x89, note(1), 0); x = np.abs(m.pcm()[n:]).max(1); k = len(x) // 441; e = x[:k * 441].reshape(k, 441).max(1); hits = int(((e[1:] > e[:-1] * 1.6) & (e[1:] > .1)).sum()); check(hits >= 4, f'NOTE REPEAT plays a held pad again and again ({hits} times)'); m.press('REPEAT')
    m.press('CHOP'); m.wheel(4); m.knob(16, 20); time.sleep(.5); shot('3-chop'); d = proj(); check(len(d['edits']) > 4, 'CHOP: the knob moves the start of the picked chop'); m.press('B3'); check(len(proj()['edits']) < len(d['edits']), 'As cut takes that back'); m.press('B1'); check(num(proj(), 'chopmode') == 1, 'the left button changes the cut'); time.sleep(.3); check(lit(1) > 0, 'the pads are lit')
    m.press('BANK'); time.sleep(.3 * slow); check(bank() == [1], 'PAD BANK: chops 17 to 32'); m.down('BANK'); time.sleep(.1); m.pad(1); m.up('BANK'); time.sleep(.3 * slow); check(bank() == [0], 'PAD BANK held with a pad picks them'); m.press('PLUS'); time.sleep(.2 * slow); check(bank() == [1], '+ does it too'); m.press('MINUS')
    for _ in range(4): m.press('TAP', wait=.45)
    b = num(proj(), 'tempo'); check(110 < b < 130, f'TAP TEMPO ({b})'); check('bad' not in m.leds, 'every light message is well formed'); p.send_signal(signal.SIGUSR1); time.sleep(.6 * slow); shot('power'); p.send_signal(signal.SIGUSR1); ended(p, 42, 'POWER twice: saves and asks to be switched off'); gaps()
elif PART == 'steps':
    p = start(); m.press('SEQ'); shot('4-flip'); m.press('B1'); time.sleep(.2); check(num(proj(), 'flip') == 2, 'SEQ: the left button goes to the next flip style'); m.down('SHIFT'); time.sleep(.1); m.pad(4); m.up('SHIFT'); check(num(proj(), 'flip') == 4, 'SHIFT and a pad picks a style'); m.down('SHIFT'); time.sleep(.1); m.pad(1); m.up('SHIFT'); base = proj()
    m.pad(2); e1 = proj()['edits']; check(e1 != base['edits'] and lit(2) < lit(3), 'a tap on a full step clears it'); m.pad(2); e2 = proj()['edits']; check(e2 != e1 and lit(2) > 60, 'a hit on an empty step puts the picked chop there')
    m.send(0x99, note(5), 100); time.sleep(.5); m.at[16] = 64; m.knob(16, 80); m.knob(17, 110); m.knob(18, 127); m.wheel(2); time.sleep(.3); shot('5-hold'); m.send(0x89, note(5), 0); e3 = proj()['edits']; h = bytes.fromhex(e3); h = h[h.index(b'H') + 2 + 4 * 3:][:3]; check(h[0] == 1 | 2 | 3 << 2 and 4 <= h[2] <= 10 and lit(5) > 60, f'a held step: pitch, repeats, direction, and it stays in ({h.hex()})'); check(h[1] == 6, 'and the dial gives it another chop'); shot('6-steps')
    m.press('ERASE'); time.sleep(.3 * slow); check(all(lit(i) < 90 for i in range(1, 17)), 'ERASE empties all steps'); m.press('PLAY'); time.sleep(.5); v = loud(2); check(v < .002, f'and then nothing plays ({v:.4f})'); m.shift('MINUS'); time.sleep(.3 * slow); check(proj()['edits'] == e3, 'SHIFT and - brings them back')
    m.press('ERASE'); m.press('REC'); time.sleep(.3 * slow); m.pad(1, .1); m.pad(4, .1); time.sleep(.8 * slow); m.pad(7, .1); m.press('STOP'); time.sleep(.4 * slow); n = sum(lit(i) > 90 for i in range(1, 17)); check(2 <= n <= 3, f'SEQ RECORD keeps what the pads played ({n} steps)')
    m.press('B2'); time.sleep(.3); m.wheel(3); d = proj(); check(num(d, 'recipe') == 4 and loud(1.5) > .03, 'Recipes: the dial plays them'); shot('7-recipes'); m.press('B2'); m.wheel(1); m.press('PUSH'); d = proj(); check(num(d, 'recipepack') == 1, 'Next pack, and a push chooses'); shot('8-recipe'); m.press('B3'); time.sleep(.5); check(proj()['recipe'] + proj()['recipepack'] != d['recipe'] + d['recipepack'] or proj()['edits'] != d['edits'], 'Surprise finds another'); time.sleep(6)
    p.terminate(); ended(p, 0, 'stopped from outside: ends well'); gaps()
elif PART == 'files':
    d = card / 'Loops'; d.mkdir(); loop(d / 'My Loop.wav'); loop(d / 'Song.wav', 80, 22050); (d / 'notes.txt').write_text('x'); (d / 'broken.wav').write_bytes(b'RIFFxxxxWAVE')
    p = start(); m.press('SELECT'); time.sleep(.5 * slow); shot('9-card'); m.wheel(9); m.press('PUSH'); time.sleep(.4 * slow); shot('10-folder'); m.wheel(-9); m.wheel(1); m.press('PUSH'); time.sleep(1 * slow); x = proj(); check(x['path'] == '@/Loops/My Loop.wav' and x['name'] == 'My Loop', f"a loop loads from the card ({x['path']})"); shot('11-loaded'); m.press('PLAY'); check(loud(2) > .05, 'and plays')
    m.press('LOOP'); shot('12-project'); m.press('B2'); m.wheel(-5); m.press('PUSH'); ok = wait(lambda: list((card / 'Chop Lab').glob('*.wav')), 20); time.sleep(.5 * slow); got = [f.name for f in (card / 'Chop Lab').glob('*.wav')]; check(ok, f'Save WAV: {got}'); w = wave.open(str(card / 'Chop Lab' / got[0])); sec = w.getnframes() / w.getframerate(); q = float(re.search(r'([\d.]+) BPM', got[0]).group(1)); check(abs(sec - 240 / q) < .002, f'the WAV is exactly one bar long ({sec:.4f} s at {q})'); w.close()
    m.shift('SELECT'); m.wheel(5); m.press('PUSH'); ok = wait(lambda: len(list((card / 'Chop Lab').glob('*/*.wav'))) >= 16, 20); check(ok, f"and every chop: {len(list((card / 'Chop Lab').glob('*/*.wav')))} files"); m.press('STOP')
    m.pad(10); check(wait(lambda: (P / 'project2.choplab').exists()), 'pad 10 opens project 2'); check(proj(2)['name'] == 'Demo Loop 92', 'a new project starts with the demo'); m.press('SAMPLE'); m.press('B3'); time.sleep(.3 * slow); m.wheel(9); m.press('PUSH'); time.sleep(1.5 * slow); x = proj(2); check(x['name'] == 'Song' and num(x, 'from') == 0, f"a long file loads ({x['name']})"); m.shift('B3'); time.sleep(1.5 * slow); x = proj(2); check(num(x, 'from') > 10, f"Later goes on in it ({x['from']} s)"); shot('13-long')
    m.press('LOOP'); m.pad(9); time.sleep(1 * slow); check(proj(1)['name'] == 'My Loop', 'pad 9 goes back to project 1'); m.pad(10); time.sleep(1.5 * slow); check(proj(2)['from'] == x['from'], 'project 2 kept its place in the long file'); m.press('SAMPLE'); m.press('SELECT'); time.sleep(.3); m.wheel(-9); m.press('PUSH'); time.sleep(.8 * slow); shot('14-broken'); check(p.poll() is None and proj(2)['name'] == 'Song', 'a broken file is refused and the old one stays')
    m.down('SHIFT'); m.down('STOP'); check(p.wait(20 * slow) == 0, 'SHIFT and STOP held: leaves Chop Lab'); m.up('STOP'); m.up('SHIFT')
    one = (P / 'project2.choplab').read_text(); p = start(); time.sleep(1); check(text(2) == one, 'started again: the same project, unchanged'); p.terminate(); p.wait(20 * slow); c2 = card.parent / 'OTHER'; card.rename(c2); p = start('--run', str(c2)); time.sleep(2 * slow); now = (c2 / 'Chop Lab/Projects/project2.choplab').read_text(); [print('      ', a, '|', b) for a, b in zip(one.split('\n'), now.split('\n')) if a != b]; check((c2 / 'Chop Lab/Projects/project2.choplab').read_text() == one and 'Can\'t' not in errf.read_text().split('--run')[-1], 'a card with another name still finds its files'); p.terminate(); p.wait(20 * slow); c2.rename(card)
    (card / 'Loops/Song.wav').rename(card / 'Loops/Moved.wav'); p = start(); time.sleep(1); shot('15-missing'); check(text(2) == one and p.poll() is None, 'the file is gone: the project is kept as it was'); p.terminate(); p.wait(20 * slow)
    (P / 'project2.choplab').write_text('CHOP LAB 1\npitch=3\n'); p = start(); check((P / 'project2.choplab.damaged').exists() and p.poll() is None, 'a damaged project is kept aside and Chop Lab still opens'); p.terminate(); p.wait(20 * slow); gaps()
    others = sorted(x.name for x in card.iterdir()); check(others == ['Chop Lab', 'Loops'], f'it only adds the folder Chop Lab to the card ({others})')
elif PART == 'menu':
    for what, do, code in (('pad 1: Chop Lab', lambda: m.pad(1), 11), ('pad 2: Luma 8', lambda: m.pad(2), 12), ("pad 3: Akai's software", lambda: m.pad(3), 0), ('the middle button: Luma 8', lambda: m.press('B2'), 12), ('the dial and a push: Luma 8', lambda: (m.wheel(1), shot('menu'), m.press('PUSH')), 12), ('PLAY: the first one', lambda: m.press('PLAY'), 11)):
        p = start('--menu'); do(); check(p.wait(10 * slow) == code, what)
    p = start('--menu'); m.send(0xB0, 17, 60); m.send(0x90, 82, 127); m.send(0x80, 82, 0); m.send(0x90, 50, 127); m.pad(9); time.sleep(.5 * slow); check(p.poll() is None, 'made-up presses and other pads open nothing'); p.send_signal(signal.SIGUSR1); time.sleep(.5 * slow); p.send_signal(signal.SIGUSR1); ended(p, 42, 'POWER twice switches off')
    p = start('--menu'); p.terminate(); check(p.wait(10 * slow) == 0, "stopped from outside: Akai's software")
else:                                                                     # the scripts on the card, with a pretend systemd
    for f in (HERE / 'dist/card').iterdir(): (shutil.copytree if f.is_dir() else shutil.copy)(f, card / f.name)
    fake = T / 'bin'; fake.mkdir(); calls = T / 'calls'; state = T / 'state'; mounts = T / 'mounts'; answer = T / 'answer'; mounts.write_text(f'/dev/root / ext4 ro 0 0\n/dev/mmcblk1p1 {str(card).replace(" ", chr(92) + "040")} vfat rw,noexec 0 0\n')
    def script(n, s): (fake / n).write_text('#!/bin/sh\n' + s); (fake / n).chmod(0o755)
    script('systemctl', f'echo "systemctl $*" >> "{calls}"; a=$1; for x; do u=$x; done; case "$a" in is-active) case "$u" in ac50*) grep -q ^active "{state}";; *) exit 3;; esac;; stop) [ -f "{T}/stuck" ] || echo inactive > "{state}";; start) echo active > "{state}";; esac')
    script('systemd-run', f'echo "systemd-run $*" >> "{calls}"; post=; while :; do case "$1" in --property=ExecStopPost=*) [ -f "{T}/old" ] && exit 1; post=${{1#--property=ExecStopPost=}}; shift;; --*) shift;; *) break;; esac; done; ( "$@"; $post ) > /dev/null 2>&1 &')
    def app(name, body): (card / 'autorun' / name).write_text(f'#!/bin/sh\necho "{name} $*" >> "{calls}"\ngrep -q ^active "{state}" && echo "DREW OVER AKAI" >> "{calls}"\n[ "$1" = --menu ] && exit $(cat "{answer}")\n{body}\n')
    def go(top=True, st='active'): calls.write_text(''); state.write_text(st + '\n'); subprocess.run(['dash', str(card / ('autorun.sh' if top else 'autorun/autorun.sh'))], env=dict(PATH=f'{fake}:/usr/bin:/bin', SAMPLE_RAM=str(T / 'ram'), SAMPLE_MOUNTS=str(mounts)), timeout=30)
    def said(): return calls.read_text()
    def back(): return wait(lambda: 'start --no-block ac50' in said() and state.read_text().startswith('active'), 8)
    app('choplab', 'sleep .5; exit 0'); go(); ok = back(); c = said(); check(ok and c.index('stop ac50') < c.index('choplab --run') < c.index('start --no-block ac50') and 'DREW' not in c and '--menu' not in c, "Chop Lab alone: Akai's software stops, Chop Lab runs without a menu, Akai's software comes back"); check(f'choplab --run {card}\n' in c, 'it gets the top of the card, also with a space in its name'); time.sleep(.3); check(not (T / 'ram/choplab').exists(), 'nothing big is left in memory')
    app('luma', 'sleep .3; exit 0'); answer.write_text('11'); go(); ok = back(); c = said(); check(ok and c.index('stop ac50') < c.index('choplab --menu') < c.index('choplab --run') < c.index('start --no-block') and 'luma' not in c, 'both on the card: the menu, then Chop Lab')
    answer.write_text('12'); go(); ok = back(); c = said(); check(ok and c.index('choplab --menu') < c.index(f'luma --run {card}\n') < c.index('start --no-block') and 'choplab --run' not in c and 'DREW' not in c, 'the menu, then Luma'); time.sleep(.3); check(not (T / 'ram/luma').exists() and not (T / 'ram/choplab').exists(), 'nothing big is left in memory')
    answer.write_text('0'); go(); check(back() and '--run /' not in said().replace('systemd-run', ''), "the menu: back to Akai's software"); answer.write_text('42'); go(); time.sleep(.7); check('poweroff' in said() and 'start --no-block' not in said(), 'POWER in the menu switches off'); answer.write_text('139'); go(); check(back(), "the menu crashes: Akai's software comes back")
    answer.write_text('12'); app('luma', 'exit 42'); go(); time.sleep(.7); check('poweroff' in said() and 'start --no-block' not in said(), 'POWER in Luma switches off'); app('luma', 'kill -9 $$'); go(); check(back(), "Luma crashes: Akai's software comes back"); answer.write_text('11'); app('choplab', 'kill -9 $$'); go(); check(back(), "Chop Lab crashes: Akai's software comes back")
    app('choplab', 'sleep 30'); go(); wait(lambda: 'choplab --run' in said()); subprocess.run(['pkill', '-9', '-o', '-f', f'^/bin/sh {T}/ram/run.sh']); check(back(), "even when the script itself is killed: Akai's software comes back"); subprocess.run(['pkill', '-f', f'{T}/ram/choplab'])
    (T / 'old').touch(); app('choplab', 'exit 0'); go(); check(back(), 'also with a systemd that refuses the safety line'); (T / 'old').unlink()
    go(top=False, st='inactive'); check('systemd-run' not in said() and 'choplab --run' in said() and back(), 'SampleBoot: it runs at once'); (T / 'stuck').touch(); go(); time.sleep(.7); check('choplab --run' not in said() and 'choplab --menu' not in said(), "Akai's software will not stop: the apps stay away"); (T / 'stuck').unlink()
    print((card / 'autorun/choplab.log').read_text()[-700:])
if fails and errf.exists(): print(errf.read_text()[-2500:])
m.on = False; shutil.rmtree(T, ignore_errors=True); print(f'{PART} {ARCH}: {fails} failed'); os._exit(bool(fails))
