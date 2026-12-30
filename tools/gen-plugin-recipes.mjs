// Writes plugins/engine/chop_recipes.h from web/recipes.js, so the plugins cook exactly the recipes the app has.
// Run after changing web/recipes.js:  node tools/gen-plugin-recipes.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const src = fs.readFileSync(path.join(root, 'web/recipes.js'), 'utf8');
const a = src.indexOf('const R={'), b = src.indexOf('/* ---------- cooking a recipe');
if (a < 0 || b < 0) throw new Error('recipes.js layout changed');
const { R, PITCH, PACKS, ALL } = new Function(src.slice(a, b) + ';return {R,PITCH,PACKS,ALL};')();
const RH = Object.keys(R), PT = Object.keys(PITCH);
const CUT = ['16', '32', 'trans', 'time4', 'time2', 'time1', 'time0.5', 'time0.25'];
const ORD = ['time', 'pairs', 'call', 'shuffle', 'skip', 'hold', 'pingpong'];
const ix = (l, v) => { const i = l.indexOf(v); if (i < 0) throw new Error('unknown value ' + v); return i; };
const s = v => JSON.stringify(v);
const rows = ALL.map(r => `{${[ix(CUT, r.cut), r.speed, Math.round(r.swing * 100), ix(RH, r.rh), ix(ORD, r.ord), ix(PT, r.pitch),
  r.rat === 'end' ? 1 : r.rat ? 2 : 0, r.ratN, r.rev === 'one' ? 1 : r.rev ? 2 : 0, r.lock ? 1 : 0, r.sens].join(',')},${r.seed}u}`);
let o = `// chop_recipes.h - GENERATED from web/recipes.js by tools/gen-plugin-recipes.mjs. Do not edit.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
#ifndef CHOP_RECIPES_H
#define CHOP_RECIPES_H
#include <cstdint>
namespace chop { namespace recipes {
enum Cut { ${CUT.map(c => 'kCut_' + c.replace('.', '_')).join(', ')} };
enum Order { ${ORD.map(c => 'kOrd_' + c).join(', ')} };
enum Pitch { ${PT.map(c => 'kPit_' + c).join(', ')} };
struct Recipe { uint8_t cut; int8_t speed; uint8_t swing, rhythm, order, pitch, ratchet /*0 off, 1 end, 2 scatter*/, ratN, rev /*0 off, 1 one, 2 some*/, lock, sens; uint32_t seed; };
static const int kNumPacks = ${PACKS.length}, kPerPack = 100;
static const char* const kPacks[] = {${PACKS.map(p => s(p.name)).join(',')}};
static const char* const kAdj[][10] = {\n${PACKS.map(p => '  {' + p.adj.map(s).join(',') + '}').join(',\n')}};
static const char* const kNouns[10] = {${ALL.filter((_, i) => i < 100 && i % 10 === 0).map(r => s(r.name.split(' ').pop())).join(',')}};
static const char* const kRhythms[] = {${RH.map(k => s(R[k])).join(',')}};
struct PitchList { int n; int8_t v[8]; };
static const PitchList kPitches[] = {${PT.map(k => `{${PITCH[k].length},{${PITCH[k].join(',')}}}`).join(',')}};
static const Recipe kAll[] = {\n${rows.map((r, i) => r + (i % 6 === 5 ? ',\n' : ',')).join('')}};
}} // namespace chop::recipes
#endif
`;
fs.writeFileSync(path.join(root, 'plugins/engine/chop_recipes.h'), o);
console.log(`${ALL.length} recipes in ${PACKS.length} packs`);
