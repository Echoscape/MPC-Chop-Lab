"""A stand-in MPC Sample: the screen is a file, the control surface is a pseudo terminal that answers like the real panel."""
import os, pty, threading, time, tty
from pathlib import Path
from PIL import Image
PADS = [37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53]
B = dict(KNOBFX=0, PADFX=1, SAMPLE=6, SEQ=7, ERASE=9, REPEAT=11, B1=12, B2=13, B3=14, BANK=35, SELECT=36, LEVELS=40, MUTE=43, SHIFT=49, TAP=53, PLUS=54, MINUS=55, SREC=73, LOOP=74, CHOP=75, REC=80, STOP=81, PLAY=82, PUSH=111)
class Sample:
    def __init__(self, folder, answers=True):
        self.t = Path(folder); self.t.mkdir(parents=True, exist_ok=True); self.fb = self.t / 'fb'; self.fb.write_bytes(bytes(320 * 240 * 4)); self.midi, s = pty.openpty(); tty.setraw(self.midi); tty.setraw(s); self.slave = s; self.keys, k = pty.openpty(); tty.setraw(self.keys); tty.setraw(k); self.kslave = k
        self.leds = {}; self.pads = {}; self.asked = False; self.answers = answers; self.at = {19: 90, 16: 64, 17: 64, 18: 64, 20: 100}; self.on = True; threading.Thread(target=self.panel, daemon=True).start()
        self.env = dict(os.environ, SAMPLE_FB=str(self.fb), SAMPLE_SURFACE=os.ttyname(s), SAMPLE_KEYS=os.ttyname(k), SAMPLE_PCM=str(self.t / 'pcm'))
    def panel(self):                                                       # reads what the app sends: lights, pad colours and the question where the knobs are
        buf = b''
        while self.on:
            buf += os.read(self.midi, 4096)
            while buf:
                if buf[0] == 0xF0:
                    e = buf.find(b'\xf7')
                    if e < 0: break
                    m, buf = buf[:e + 1], buf[e + 1:]
                    if m == bytes.fromhex('F0477F5C420000F7'):
                        self.asked = True
                        if self.answers: self.send(*[b for c, v in self.at.items() for b in (0xB0, c, v)])
                    elif m[:7] == bytes.fromhex('F0477F5C650004') and len(m) == 12: self.pads[m[7]] = tuple(m[8:11])
                    else: self.leds['bad'] = m
                elif len(buf) < 3: break
                else:
                    if buf[0] == 0xB0: self.leds[buf[1]] = buf[2]
                    else: self.leds['bad'] = buf[:3]
                    buf = buf[3:]
    def send(self, *b): os.write(self.midi, bytes(b))
    def down(self, n): self.send(0x90, B[n], 127)
    def up(self, n): self.send(0x80, B[n], 0)
    def press(self, n, hold=.05, wait=.15): self.down(n); time.sleep(hold); self.up(n); time.sleep(wait)
    def shift(self, n): self.down('SHIFT'); time.sleep(.06); self.press(n); self.up('SHIFT'); time.sleep(.05)
    def pad(self, p, hold=.1, vel=100): self.send(0x99, PADS[p - 1], vel); time.sleep(hold); self.send(0x89, PADS[p - 1], 0); time.sleep(.12)
    def wheel(self, n):
        for _ in range(abs(n)): self.send(0xB0, 100, 1 if n > 0 else 127); time.sleep(.012)
        time.sleep(.1)
    def knob(self, cc, to):                                                # as a hand does: through every position on the way
        a = self.at[cc]; self.at[cc] = to
        for v in range(a, to, 1 if to > a else -1): self.send(0xB0, cc, v + (1 if to > a else -1)); time.sleep(.002)
        time.sleep(.2)
    def shot(self, name, wait=.2): time.sleep(wait); im = Image.frombytes('RGB', (320, 240), self.fb.read_bytes(), 'raw', 'BGRX'); im.resize((960, 720), Image.NEAREST).save(name) if name else None; return im
    def pcm(self): import numpy as np; d = (self.t / 'pcm').read_bytes(); return np.frombuffer(d[:len(d) // 8 * 8], '<i4').reshape(-1, 2) / 2147483648
