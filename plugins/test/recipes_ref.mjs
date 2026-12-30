// Runs the app's own cook() (web/recipes.js) with a stub page and prints every recipe's result, for recipes_test.cpp.
import fs from 'node:fs'; import path from 'node:path'; import { fileURLToPath } from 'node:url';
const src = fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), '../../web/recipes.js'), 'utf8');
const a = src.indexOf('const R={'), b = src.indexOf('/* ---------- panel');
let n = 16; const S = { cur: { key: { mode: 'min' } }, pads: [], pattern: [], stepPitch: [], ratchet: [], drums: {}, mode: '' };
const el = {}; const $ = () => el;
const computeMarkers = () => { S.pads = Array.from({ length: n }, (_, i) => ({ kind: 'chop', i, user: 0, name: '' })); };
const env = { S, $, computeMarkers, chopIds: () => S.pads.map((_, i) => i), useSet() {}, pushUndo() {}, toast() {}, applyKeyLock() {}, renderAll() {}, rcpRender() {}, RC: { hist: [] },
  sliceBuf: () => ({ numberOfChannels: 0, length: 0, sampleRate: 1 }), newBuf: () => ({ duration: 0 }) };
const { ALL, cook } = new Function(...Object.keys(env), src.slice(a, b) + ';return {ALL,cook};')(...Object.values(env));
const out = [];
for (n of [1, 2, 5, 8, 16, 32]) for (const mode of ['min', 'maj']) for (const [i, r] of ALL.entries()) {
  S.cur.key.mode = mode; S.stepPitch = Array(16).fill(0); S.ratchet = Array(16).fill(1); S.pattern = Array(16).fill(-1); cook(r);
  out.push([n, mode === 'min' ? 1 : 0, i, r.name.replace(/ /g, '_'), r.cut, r.speed, Math.round(S.drums.swing * 100), r.lock ? 1 : 0, ...S.pattern, ...S.stepPitch, ...S.ratchet, S.pads.map(p => p.rev ? 1 : 0).join('')].join(' '));
}
console.log(out.join('\n'));
