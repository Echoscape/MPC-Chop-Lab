/* ===== HANDHELD BEGIN =====
   Handheld mode: a 1:1, button-driven layout for Android gaming handhelds (built for the ANBERNIC RG Rotate:
   720x720 screen, D-pad, A/B/X/Y, L1/R1/L2/R2, Start/Select, no sticks). The source of truth is web/handheld.js;
   tools/inject-handheld.py copies it into index.html (it has to live inside the app's script block).
   Input: the Android app forwards controller keys as Android keycodes to __hhKey(code, down, repeat).
   In a browser, ?hh=1 turns it on; a keyboard (arrows, Z X A S, Q W, 1 2, Enter, Backspace) or a gamepad works too. */
(()=>{
const K={UP:19,DOWN:20,LEFT:21,RIGHT:22,A:96,B:97,X:99,Y:100,L1:102,R1:103,L2:104,R2:105,START:108,SELECT:109,BACK:4};
const KB={ArrowUp:K.UP,ArrowDown:K.DOWN,ArrowLeft:K.LEFT,ArrowRight:K.RIGHT,z:K.A,x:K.B,a:K.X,s:K.Y,q:K.L1,w:K.R1,'1':K.L2,'2':K.R2,Enter:K.START,Backspace:K.SELECT};
const SCREENS=[['load','LOAD'],['chop','CHOP'],['drum','DRUM'],['song','SONG'],['save','SAVE']];
const H={on:false,scr:1,held:new Set(),help:false,swap:false,rec:false,used:false,
  lib:0,dr:0,dc:0,sb:0,sl:0,sv:0,flip:0,padKeys:new Map(),wave:null,waveKey:''};
try{H.swap=localStorage.getItem('hhSwap')==='1';}catch(e){}
// face buttons by position: n e s w. Android standard: A bottom, B right, X left, Y top. "Swap" = Nintendo layout.
const facePos=c=>H.swap?({[K.A]:'e',[K.B]:'s',[K.X]:'n',[K.Y]:'w'})[c]:({[K.A]:'s',[K.B]:'e',[K.X]:'w',[K.Y]:'n'})[c];
const posLabel=p=>{const m=H.swap?{e:'A',s:'B',n:'X',w:'Y'}:{s:'A',e:'B',w:'X',n:'Y'};return m[p];};
// 8 pads per half: left diamond = D-pad, right diamond = face buttons. Numbered bottom-first like MPC rows.
const PADPOS={[K.DOWN]:0,[K.LEFT]:1,[K.RIGHT]:2,[K.UP]:3,s:4,w:5,e:6,n:7};
const shift=()=>H.held.has(K.L1), sel=()=>H.held.has(K.SELECT), r1=()=>H.held.has(K.R1);

const css=`
body.hh>header.top,body.hh>main{display:none!important}
#hh{position:fixed;inset:0;display:none;align-items:center;justify-content:center;background:#08090B;z-index:10;user-select:none;-webkit-user-select:none}
body.hh #hh{display:flex}
#hhBox{width:100vmin;height:100vmin;display:flex;flex-direction:column;background:var(--bg);font-size:3.1vmin;overflow:hidden}
#hhTop{display:flex;align-items:center;gap:1vmin;padding:1.2vmin 1.6vmin;background:#0A0B0D;border-bottom:.3vmin solid var(--ln)}
#hhTop .t{font:700 2.9vmin 'Space Grotesk',sans-serif;letter-spacing:.06em;color:var(--mut);padding:.6vmin 1.1vmin;border-radius:1vmin}
#hhTop .t.on{background:var(--p2);color:#fff;box-shadow:inset 0 -.5vmin 0 var(--mg)}
#hhTop .st{margin-left:auto;font:500 2.9vmin 'JetBrains Mono',monospace;display:flex;gap:1.4vmin;align-items:center}
#hhTop .pl{color:var(--gr)}#hhTop .rc{color:var(--rd)}
#hhMain{flex:1;padding:1.6vmin;display:flex;flex-direction:column;gap:1.4vmin;min-height:0}
#hhHint{padding:1vmin 1.6vmin;font:500 2.5vmin Inter,sans-serif;color:var(--mut);border-top:.3vmin solid var(--ln);background:#0A0B0D;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#hhHint b{color:var(--ink);font-weight:600}
.hhInfo{display:flex;gap:1.4vmin;align-items:baseline;font:500 2.8vmin 'JetBrains Mono',monospace;color:var(--mut);white-space:nowrap;overflow:hidden}
.hhInfo .nm{color:#fff;font:600 3.2vmin 'Space Grotesk',sans-serif;overflow:hidden;text-overflow:ellipsis;flex:1}
.hhInfo .on{color:var(--mg)}
.hhWave{position:relative;height:17vmin;background:#0A0B0D;border-radius:1.2vmin;overflow:hidden}
.hhWave canvas{position:absolute;inset:0;width:100%;height:100%}
.hhWave i{position:absolute;top:0;bottom:0;width:.4vmin;background:#fff;left:-1vmin}
.hhPads{flex:1;display:flex;justify-content:space-around;align-items:center;min-height:0}
.hhDia{position:relative;width:40vmin;height:36vmin}
.hhPad{position:absolute;width:15vmin;height:15vmin;border-radius:2vmin;border:.3vmin solid #33353F;background:var(--p2);color:#E9E9EE;display:flex;flex-direction:column;justify-content:space-between;padding:1vmin;overflow:hidden}
.hhPad .k{font:700 2.3vmin 'JetBrains Mono',monospace;opacity:.75}.hhPad .n{font:700 3vmin 'Space Grotesk',sans-serif;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.hhPad.hit{filter:brightness(1.7);transform:scale(.95)}.hhPad.mute{filter:saturate(.2) brightness(.5)}
.hhPad[data-p="0"],.hhPad[data-p="4"]{left:12.5vmin;top:21vmin}.hhPad[data-p="1"],.hhPad[data-p="5"]{left:0;top:10.5vmin}
.hhPad[data-p="2"],.hhPad[data-p="6"]{left:25vmin;top:10.5vmin}.hhPad[data-p="3"],.hhPad[data-p="7"]{left:12.5vmin;top:0}
.hhMid{display:flex;flex-direction:column;align-items:center;gap:.8vmin;font:700 2.6vmin 'JetBrains Mono',monospace;color:var(--mut)}
.hhMid .bk{font:700 7vmin 'Space Grotesk',sans-serif;color:var(--cy);line-height:1}
.hhSteps{display:grid;grid-template-columns:repeat(16,1fr);gap:.5vmin}
.hhSteps span{height:5.5vmin;border-radius:.6vmin;background:#2A2C35;border:.3vmin solid transparent}
.hhSteps span.now{border-color:#fff}
.hhDg{display:grid;grid-template-columns:12vmin repeat(16,1fr);gap:.45vmin;align-items:center}
.hhDg .lb{font:600 2.3vmin Inter,sans-serif;color:var(--mut);white-space:nowrap;overflow:hidden}
.hhDg .lb.m{text-decoration:line-through;opacity:.5}
.hhDg .c{height:4.6vmin;border-radius:.5vmin;background:#1C1D23;font:700 2vmin Inter,sans-serif;color:#0E0F12;display:grid;place-items:center}
.hhDg .c.q{background:#25262E}.hhDg .c.now{outline:.3vmin solid #fff}.hhDg .c.cur{box-shadow:0 0 0 .45vmin var(--mg)}
.hhSong{display:grid;grid-template-columns:11vmin repeat(8,1fr);gap:.7vmin;align-items:center}
.hhSong .lb{font:600 2.4vmin Inter,sans-serif;color:var(--mut)}
.hhSong .bar{font:600 2.2vmin 'JetBrains Mono',monospace;color:var(--mut);text-align:center}
.hhSong .c{height:7vmin;border-radius:1vmin;background:#1C1D23;font:700 2.7vmin 'Space Grotesk',sans-serif;display:grid;place-items:center;color:var(--mut)}
.hhSong .c.ch{background:#3A2033;color:#FFB8DD}.hhSong .c.dr{background:#1C3340;color:#B8EEFF}
.hhSong .c.cur{box-shadow:0 0 0 .5vmin #fff}.hhSong .c.now{outline:.45vmin solid var(--gr)}
.hhList{flex:1;display:flex;flex-direction:column;gap:.7vmin;overflow:hidden}
.hhRow{display:flex;align-items:center;gap:1.4vmin;min-height:7.4vmin;padding:0 1.6vmin;border-radius:1.2vmin;background:var(--p);border:.3vmin solid transparent;font-size:3vmin}
.hhRow.cur{border-color:var(--mg);background:#26202A}
.hhRow .nm{flex:1;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.hhRow .v{font:500 2.6vmin 'JetBrains Mono',monospace;color:var(--mut)}
.hhRow .v.on{color:var(--gr)}.hhRow.act{background:var(--mg);color:#0E0F12;font-weight:700}.hhRow.act.cur{border-color:#fff}
#hhHelp{position:absolute;inset:4vmin;background:rgba(14,15,18,.97);border:.3vmin solid var(--ln);border-radius:2vmin;padding:2.4vmin;display:none;flex-direction:column;gap:1vmin;font-size:2.7vmin;overflow:hidden}
#hhHelp.show{display:flex}#hhHelp h3{font-size:3.6vmin;margin:0 0 .6vmin}
#hhHelp div{display:grid;grid-template-columns:22vmin 1fr;gap:.4vmin 1.6vmin}#hhHelp b{font:700 2.6vmin 'JetBrains Mono',monospace;color:var(--cy)}
body.hh #toast{top:10vmin;bottom:auto;font-size:3vmin;padding:1.4vmin 2vmin;max-width:86vmin;border-radius:1.4vmin}
#hhGo{position:fixed;right:12px;bottom:12px;z-index:6;display:none}
body.hhAvail:not(.hh) #hhGo{display:block}
`;
const st=document.createElement('style');st.textContent=css;document.head.appendChild(st);
const root=document.createElement('div');root.id='hh';
root.innerHTML='<div id="hhBox"><div id="hhTop"></div><div id="hhMain"></div><div id="hhHint"></div></div><div id="hhHelp"></div>';
document.body.appendChild(root);
const go=document.createElement('button');go.id='hhGo';go.className='cta';go.textContent='🎮 Handheld layout';go.onclick=()=>setOn(true);document.body.appendChild(go);

/* ---------- helpers ---------- */
const AND=window.ChopLabAndroid;
const nowStep=()=>{if(!T.playing||!ctx)return -1;const ahead=Math.max(0,Math.ceil((T.next-ctx.currentTime)/sd()));return ((T.step-ahead)%T.len+T.len)%T.len;};
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
const wrap=(v,n)=>((v%n)+n)%n;
const padOf=gi=>S.pads[gi];
function setOn(v){H.on=v;document.body.classList.toggle('hh',v);try{localStorage.setItem('hhMode',v?'on':'off');}catch(e){}
  if(AND&&AND.setHandheld)try{AND.setHandheld(v);}catch(e){}
  if(v){ac();draw();}else{H.held.clear();showTab(curTab);}}
function screen(){return SCREENS[H.scr][0];}
function goScreen(i){H.scr=wrap(i,SCREENS.length);H.help=false;
  // keep the touch layout's tab in step, so its transport rules (and renders) follow
  const map={load:'find',chop:'edit',drum:'drums',song:'sequencer',save:'export'};const t=map[screen()];
  if(curTab!==t){const keep=T.playing&&((t==='edit'&&(T.kind==='pattern'||T.kind==='master'))||(t==='drums'&&(T.kind==='drums'||T.kind==='master'))||(t==='sequencer'&&T.kind==='song'));
    if(T.playing&&!keep)stop();curTab=t;if(t==='drums')renderDrums();if(t==='sequencer')renderSong();if(t==='export')renderTree();}
  draw();}
function playToggle(){const s=screen();if(T.playing)return stop();
  if(s==='song')start('song');else if(s==='drum')start(S.cur?'master':'drums');else if(S.cur)start(S.pads.some(Boolean)?'master':'pattern');
  else toast('Load a sample first: L2 for LOAD.');}
function hitHH(gi){if(!padOf(gi))return;hitPad(gi,false);
  if(H.rec&&T.playing&&(T.kind==='pattern'||T.kind==='master')){
    let s=nowStep();if(s>=0&&ctx){const ahead=(T.next-ctx.currentTime)/sd();if(ahead%1<.5)s=(s+1)%16;}   // nearest 16th
    S.pattern[s%16]=gi;renderSteps();}}
function cycleMode(d){if(!S.cur)return;const ms=MODES.map(m=>m[0]).filter(m=>m!=='manual');const i=ms.indexOf(S.mode);pushUndo();S.mode=ms[wrap((i<0?0:i)+d,ms.length)];computeMarkers(true);defaultPattern();renderAll();toast('Chop by '+MODES.find(m=>m[0]===S.mode)[1]);}
function chopSlot(d){syncChop();S.chopSlot=wrap(S.chopSlot+d,8);S.pattern=(S.chopBank[S.chopSlot]||Array(16).fill(-1)).slice();renderSteps();toast('Chop pattern P'+(S.chopSlot+1));}
function drumSlot(d){syncDrum();S.drumSlot=wrap(S.drumSlot+d,8);loadDrumSlot(S.drumBank[S.drumSlot]);if(!S.drumBank[S.drumSlot])syncDrum();renderDrums();toast('Drum pattern P'+(S.drumSlot+1));}
function setTempo(v){S.tempo=clamp(Math.round(v),40,300);$('#tempo').value=S.tempo.toFixed(2);if(T.playing&&S.drums.against==='loop'&&(T.kind==='drums'||T.kind==='master'))start(T.kind);}
const FLIPS=[['roll','Roll'],['drift','Drift'],['space','Space'],['bounce','Bounce']];
function flipPattern(){if(!S.cur||!chopIds().length)return;const [p,l]=FLIPS[H.flip++%FLIPS.length];rememberFlip();writeFlip(makeFlip(p));toast('New '+l+' flip');}
function libPreview(it){stopPreview();if(!it)return;if(T.playing)stop();const c=ac();prevSrc=c.createBufferSource();prevSrc.buffer=it.buf;prevSrc.connect(master);prevSrc.start();prevId=it.id;prevSrc.onended=()=>{if(prevId===it.id)prevId=null;draw();};}

/* ---------- export rows (they drive the touch layout's own controls) ---------- */
const SAVEROWS=[
 {n:'Export for',sel:'#dev'},{n:'WAV bit depth',sel:'#bits'},
 {n:'WAV chops',cb:'#xWav'},{n:'Bake key-lock tuning',cb:'#xBake'},{n:'Normalize chops',cb:'#xNorm'},
 {n:'Chop program .xpm',cb:'#xProg'},{n:'Drum kit + program',cb:'#xDm'},{n:'Sequences + song .mid',cb:'#xMidi'},
 {n:'Expansion pack .xpn',cb:'#xXpn'},{n:'Project name',inp:'#projName'},{n:'Export .zip',act:'#expBtn'}];
function saveRowVal(r){if(r.sel){const s=$(r.sel);return s.options[s.selectedIndex].text;}if(r.cb)return $(r.cb).checked?'On':'Off';if(r.inp)return $(r.inp).value;return '';}
function saveRowDo(r,d){if(r.sel){const s=$(r.sel);s.selectedIndex=wrap(s.selectedIndex+(d||1),s.options.length);s.dispatchEvent(new Event('change',{bubbles:true}));}
 else if(r.cb){const c=$(r.cb);c.checked=!c.checked;c.dispatchEvent(new Event('change',{bubbles:true}));}
 else if(r.inp){const i=$(r.inp);setOn(false);showTab('export');setTimeout(()=>{i.focus();i.select();},50);toast('Type the name, then tap 🎮 Handheld layout to come back.');}
 else if(r.act){if(!S.cur&&!S.pads.some(Boolean)){toast('Nothing to export yet: load and chop a sample first.',true);return;}$(r.act).click();}}

/* ---------- library rows ---------- */
function libRows(){return [{a:'imp',n:'Import audio file…'},{a:'mic',n:rec?'■ Stop recording and keep':'● Record mic / line in'},{a:'demo',n:'Make a demo loop'}].concat(S.lib.map(it=>({a:'lib',it,n:it.name})));}

/* ---------- input ---------- */
function key(code,down,repeat){
  if(!H.on)return false;
  if(code===K.BACK)code=K.B;              // some firmwares send Back for B
  if(code===K.SELECT&&down&&!repeat){H.selUsed=false;}
  if(down)H.held.add(code);else H.held.delete(code);
  if(!down){
    if(code===K.SELECT&&!H.selUsed){H.help=!H.help;draw();}
    const gi=H.padKeys.get(code);if(gi!=null){H.padKeys.delete(code);releasePad(gi);draw();}
    return true;}
  if(H.help&&code!==K.SELECT){H.help=false;draw();return true;}
  if(sel()&&code!==K.SELECT)H.selUsed=true;
  // global
  if(code===K.START&&sel()){setOn(false);return true;}
  if(code===K.L2&&!repeat){goScreen(H.scr-1);return true;}
  if(code===K.R2&&!repeat){goScreen(H.scr+1);return true;}
  if(code===K.START&&!repeat){playToggle();draw();return true;}
  if(code===K.L1||code===K.R1||code===K.SELECT){draw();return true;}
  const s=screen(),dir={[K.UP]:'u',[K.DOWN]:'d',[K.LEFT]:'l',[K.RIGHT]:'r'}[code],face=facePos(code);
  if(s==='chop')keyChop(code,dir,face,repeat);
  else if(s==='drum')keyDrum(code,dir,repeat);
  else if(s==='song')keySong(code,dir,repeat);
  else if(s==='load')keyLoad(code,dir,repeat);
  else if(s==='save')keySave(code,dir,repeat);
  draw();return true;}

function keyChop(code,dir,face,repeat){
  if(sel()){if(dir==='l')chopSlot(-1);if(dir==='r')chopSlot(1);return;}
  if(shift()){
    if(repeat)return;
    if(dir==='l')cycleMode(-1);else if(dir==='r')cycleMode(1);
    else if(dir==='u'){S.bank=wrap(S.bank+1,8);renderBanks();renderPads();}
    else if(dir==='d'){S.bank=wrap(S.bank-1,8);renderBanks();renderPads();}
    else if(code===K.A){if(!S.cur)return;S.keyLock=!S.keyLock;applyKeyLock();renderAll();toast(S.keyLock?'Chops locked to '+keyName(S.songKey):'Key lock off');}
    else if(code===K.B){$('#undo').click();}
    else if(code===K.X){flipPattern();}
    else if(code===K.Y){H.rec=!H.rec;toast(H.rec?'Record on: pads write into the pattern while it plays':'Record off');}
    return;}
  if(repeat)return;
  const p=dir?PADPOS[code]:(face?PADPOS[face]:null);if(p==null)return;
  const gi=S.bank*16+p+(r1()?8:0);H.padKeys.set(code,gi);hitHH(gi);}

function keyDrum(code,dir,repeat){
  const g=S.drums.grid;
  if(sel()){if(!repeat){if(dir==='l')drumSlot(-1);if(dir==='r')drumSlot(1);}return;}
  if(shift()){
    if(repeat)return;
    const gi=GEN.findIndex(x=>x[0]===S.drums.genre);
    if(dir==='l'||dir==='r'){S.drums.genre=GEN[wrap(gi+(dir==='r'?1:-1),GEN.length)][0];S.drums.pat=0;loadDrumPat();syncDrum();renderDrums();if(!S.drums.follow)setTempo(drumTempo());toast(S.drums.genre);}
    else if(dir==='u'||dir==='d'){const n=GEN[gi][3].length;S.drums.pat=wrap(S.drums.pat+(dir==='u'?1:-1),n);loadDrumPat();syncDrum();renderDrums();toast(GEN[gi][3][S.drums.pat]);}
    else if(code===K.A){$('#dRand').click();}
    else if(code===K.B){$('#dClear').click();}
    else if(code===K.X){S.drumMute=S.drumMute||[];S.drumMute[H.dr]=!S.drumMute[H.dr];renderDrums();}
    else if(code===K.Y){$('#dSend').click();}
    return;}
  if(r1()){
    if(dir==='l'||dir==='r'){S.drums.follow=false;setTempo(S.tempo+(dir==='r'?1:-1));renderDrums();}
    if(dir==='u'||dir==='d'){S.drums.swing=clamp(S.drums.swing+(dir==='u'?.01:-.01),.5,.75);$('#swing').value=Math.round(S.drums.swing*100);$('#swingV').textContent=Math.round(S.drums.swing*100)+'%';}
    if(!repeat&&code===K.A)pickDrums(H.dr);
    if(!repeat&&code===K.B){S.drums.snd[H.dr]=wrap(S.drums.snd[H.dr]+1,3+S.drums.own[H.dr].length);if(S.drums.own[H.dr].length)saveOwn(H.dr);renderDrums();drumVoice(H.dr,ac().currentTime,ctx,drumBus);}
    return;}
  if(dir==='u')H.dr=wrap(H.dr-1,g.length);else if(dir==='d')H.dr=wrap(H.dr+1,g.length);
  else if(dir==='l')H.dc=wrap(H.dc-1,16);else if(dir==='r')H.dc=wrap(H.dc+1,16);
  else if(repeat)return;
  else if(code===K.A){g[H.dr][H.dc]=!g[H.dr][H.dc];if(!g[H.dr][H.dc])S.drums.ratch[H.dr][H.dc]=1;else drumVoice(H.dr,ac().currentTime,ctx,drumBus);syncDrum();renderDrums();}
  else if(code===K.B){drumVoice(H.dr,ac().currentTime,ctx,drumBus);}
  else if(code===K.X){if(!g[H.dr][H.dc])return;const r=S.drums.ratch[H.dr];r[H.dc]=r[H.dc]===1?2:r[H.dc]===2?4:1;syncDrum();renderDrums();}
  else if(code===K.Y){g[H.dr]=g[H.dr].map(()=>false);S.drums.ratch[H.dr]=Array(16).fill(1);syncDrum();renderDrums();}}

function keySong(code,dir,repeat){
  const cell=S.arr[H.sb],lane=H.sl?'drum':'chop';
  if(dir==='l')H.sb=wrap(H.sb-1,S.arr.length);else if(dir==='r')H.sb=wrap(H.sb+1,S.arr.length);
  else if(dir==='u'||dir==='d'){if(H.sl===(dir==='u'?1:0))H.sl^=1;else if(dir==='u'&&H.sl===0&&H.sb>=8){H.sb-=8;H.sl=1;}else if(dir==='d'&&H.sl===1&&H.sb<8){H.sb+=8;H.sl=0;}}
  else if(repeat&&code!==K.A&&code!==K.B)return;
  else if(code===K.A)cell[lane]=cell[lane]>=7?-1:cell[lane]+1;
  else if(code===K.B)cell[lane]=cell[lane]<=-1?7:cell[lane]-1;
  else if(code===K.X){if(H.sb>0){cell.chop=S.arr[H.sb-1].chop;cell.drum=S.arr[H.sb-1].drum;}}
  else if(code===K.Y)cell[lane]=-1;
  renderSong();}

function keyLoad(code,dir,repeat){
  const rows=libRows();
  if(dir==='u')H.lib=wrap(H.lib-1,rows.length);else if(dir==='d')H.lib=wrap(H.lib+1,rows.length);
  else if(repeat)return;
  else if(code===K.A){const r=rows[clamp(H.lib,0,rows.length-1)];
    if(r.a==='imp')$('#file').click();
    else if(r.a==='mic'){if(rec)$('#capStop').click();else startRec('mic');}
    else if(r.a==='demo')$('#demoBtn').click();
    else if(r.a==='lib'){stopPreview();loadSample(r.it);goScreen(1);toast(r.it.name+' · '+S.markers.length+' chops');}}
  else if(code===K.X){const r=rows[H.lib];if(r&&r.a==='lib'){if(prevId===r.it.id)stopPreview();else libPreview(r.it);}}
  else if(code===K.B){stopPreview();goScreen(1);}}

function keySave(code,dir,repeat){
  if(dir==='u')H.sv=wrap(H.sv-1,SAVEROWS.length);else if(dir==='d')H.sv=wrap(H.sv+1,SAVEROWS.length);
  else if(repeat)return;
  else if(dir==='l'||dir==='r'){const r=SAVEROWS[H.sv];if(r.sel)saveRowDo(r,dir==='r'?1:-1);else if(r.cb)saveRowDo(r);}
  else if(code===K.A)saveRowDo(SAVEROWS[H.sv]);
  else if(code===K.B)goScreen(1);}

/* ---------- drawing ---------- */
const HINT={
 load:'<b>↕</b> pick · <b>A</b> open / load · <b>X</b> preview · <b>B</b> back · <b>L2/R2</b> screens',
 chop:'<b>D-pad + face</b> pads 1–8 · <b>hold R1</b> pads 9–16 · <b>hold L1</b> shift · <b>Start</b> play',
 drum:'<b>D-pad</b> move · <b>A</b> step · <b>B</b> hear · <b>X</b> ratchet · <b>Y</b> clear row · <b>hold L1</b> shift',
 song:'<b>D-pad</b> move · <b>A/B</b> pattern +/− · <b>X</b> copy bar · <b>Y</b> clear · <b>Start</b> play song',
 save:'<b>↕</b> pick · <b>A</b> toggle / run · <b>←→</b> change · <b>L2/R2</b> screens'};
const HELP={
 all:[['L2 / R2','previous / next screen'],['Start','play / stop'],['Select','this help'],['Select + Start','touch layout']],
 chop:[['D-pad, face','play pads 1–8 (positions match the screen)'],['hold R1','pads 9–16'],['L1 + ↑ ↓','bank A–H'],['L1 + ← →','chop mode'],['L1 + A','key lock'],['L1 + B','undo'],['L1 + X','flip the pattern'],['L1 + Y','record pads into the pattern'],['Select + ← →','pattern P1–P8']],
 drum:[['D-pad','move'],['A','step on / off'],['B','hear the row'],['X','ratchet ×1 ×2 ×4'],['Y','clear the row'],['L1 + ← → / ↑ ↓','genre / pattern'],['L1 + A / B','randomize / clear'],['L1 + X / Y','mute row / place on song'],['R1 + ← → / ↑ ↓','tempo / swing'],['R1 + A','import your own sound for the row'],['R1 + B','next sound for the row'],['Select + ← →','pattern P1–P8']],
 song:[['D-pad','move (bars 1–8, 9–16)'],['A / B','next / previous pattern'],['X','copy the bar before'],['Y','clear'],['Start','play the song']],
 load:[['↑ ↓','pick'],['A','import, record, demo, or load'],['X','preview a sample'],['B','back to CHOP']],
 save:[['↑ ↓','pick'],['A','toggle or export'],['← →','change a choice']]};

function waveCanvas(cv){if(!S.cur)return;const b=S.cur.buf,k=b.length+':'+S.markers.length+':'+S.markers[1]+':'+cv.width;
  const w=cv.width=cv.clientWidth*devicePixelRatio,h=cv.height=cv.clientHeight*devicePixelRatio;const g=cv.getContext('2d');
  if(H.waveKey!==b.length+':'+w){const d=b.getChannelData(0),n=w,pk=new Float32Array(n);const step=Math.max(1,Math.floor(d.length/n));
    for(let x=0;x<n;x++){let m=0;const o=x*step;for(let i=0;i<step;i+=4){const v=Math.abs(d[o+i]||0);if(v>m)m=v;}pk[x]=m;}H.wave=pk;H.waveKey=b.length+':'+w;}
  g.clearRect(0,0,w,h);const D=b.duration;
  S.markers.forEach((t,i)=>{const x0=t/D*w,x1=(i+1<S.markers.length?S.markers[i+1]:D)/D*w;g.fillStyle=COLORS[i%6]+'26';g.fillRect(x0,0,x1-x0,h);g.fillStyle=COLORS[i%6];g.fillRect(x0,0,Math.max(1,devicePixelRatio),h);});
  g.fillStyle='#E9E9EE';for(let x=0;x<w;x++){const a=H.wave[x]*h*.46;g.fillRect(x,h/2-a,1,a*2||1);}}

function padCell(p,gi,lab){const pd=padOf(gi);const hit=[...H.padKeys.values()].includes(gi);
  const style=pd?(pd.kind==='kit'?'background:#2B3A30':`background:${pd.color};color:#0E0F12;border-color:${pd.color}`):'';
  return `<div class="hhPad${hit?' hit':''}${pd&&!padAudible(gi)?' mute':''}" data-p="${p}" style="${style}"><span class="k">${lab}</span><span class="n">${pd?esc(pd.name):'—'}</span></div>`;}

function draw(){if(!H.on)return;const s=screen();
  $('#hhTop').innerHTML=SCREENS.map(([id,l],i)=>`<span class="t${i===H.scr?' on':''}">${l}</span>`).join('')+
    `<span class="st">${H.rec?'<span class="rc">● REC</span>':''}<span class="${T.playing?'pl':''}">${T.playing?'▶':'■'}</span><span>${S.tempo.toFixed(0)}</span></span>`;
  $('#hhHint').innerHTML=HINT[s];
  const M=$('#hhMain');
  if(s==='chop'){
    const half=r1()?8:0,base=S.bank*16+half;
    const info=S.cur?`<span class="nm">${esc(S.cur.name)}</span><span>${S.cur.bpm.toFixed(1)}</span><span>${keyName(S.cur.key)}</span><span class="${S.keyLock?'on':''}">${S.keyLock?'LOCK '+keyName(S.songKey):MODES.find(m=>m[0]===S.mode)[1]}</span>`:'<span class="nm">No sample loaded: press L2 for LOAD</span>';
    const dl=[0,1,2,3].map(i=>padCell(i,base+i,['▼','◀','▶','▲'][i]));
    const fl=['s','w','e','n'].map((p,i)=>padCell(4+i,base+4+i,posLabel(p)));
    const ns=nowStep();
    const steps=S.pattern.map((pi,i)=>{const pd=pi>=0?S.pads[pi]:null;return `<span class="${(ns%16)===i&&(T.kind==='pattern'||T.kind==='master')?'now':''}" style="${pd?'background:'+(pd.kind==='kit'?'#2B3A30':pd.color):''}"></span>`;}).join('');
    M.innerHTML=`<div class="hhInfo">${info}</div><div class="hhWave"><canvas></canvas><i></i></div>
      <div class="hhPads"><div class="hhDia">${dl.join('')}</div><div class="hhMid"><span>BANK</span><span class="bk">${BANKS[S.bank]}</span><span>${half?'9–16':'1–8'}</span><span>P${S.chopSlot+1}</span></div><div class="hhDia">${fl.join('')}</div></div>
      <div class="hhSteps">${steps}</div>`;
    const cv=M.querySelector('canvas');if(S.cur)waveCanvas(cv);
  }
  else if(s==='drum'){
    const ns=nowStep(),play=T.playing&&(T.kind==='drums'||T.kind==='master'),g=GEN.find(x=>x[0]===S.drums.genre);
    let h=`<div class="hhInfo"><span class="nm">${esc(S.drums.genre)} · ${esc(g[3][S.drums.pat]||'')}</span><span style="overflow:hidden;text-overflow:ellipsis;max-width:30vmin">${esc(drumSoundName(H.dr))}</span><span>P${S.drumSlot+1}</span><span>SW ${Math.round(S.drums.swing*100)}%</span></div><div class="hhDg">`;
    S.drums.grid.forEach((row,r)=>{h+=`<span class="lb${drumAudible(r)?'':' m'}" style="color:${r===H.dr?'#fff':''}">${DNAMES[r].replace('Hihat ','HH ').replace('Sub / 808','808')}</span>`;
      row.forEach((on,c)=>{const n=(S.drums.ratch[r]&&S.drums.ratch[r][c])||1;h+=`<span class="c${c%4===0?' q':''}${play&&ns%16===c?' now':''}${r===H.dr&&c===H.dc?' cur':''}" style="${on?'background:'+DCOL[r]:''}">${on&&n>1?n:''}</span>`;});});
    M.innerHTML=h+'</div>';
  }
  else if(s==='song'){
    const bar=T.playing&&T.kind==='song'?Math.floor(((T.abs-Math.ceil((T.next-ctx.currentTime)/sd()))/16))%S.arr.length:-1;
    let h=`<div class="hhInfo"><span class="nm">Song · ${S.arr.filter(c=>c.chop>=0||c.drum>=0).length} / ${S.arr.length} bars</span><span>chops P1–P8 · drums P1–P8</span></div>`;
    for(const half of [0,8]){h+=`<div class="hhSong"><span></span>${S.arr.slice(half,half+8).map((_,i)=>`<span class="bar">${half+i+1}</span>`).join('')}`;
      for(const lane of ['chop','drum']){h+=`<span class="lb">${lane==='chop'?'Chops':'Drums'}</span>`+S.arr.slice(half,half+8).map((c,i)=>{const b=half+i,v=c[lane];return `<span class="c ${v>=0?(lane==='chop'?'ch':'dr'):''}${b===H.sb&&(lane==='drum')===!!H.sl?' cur':''}${b===bar?' now':''}">${v>=0?'P'+(v+1):'—'}</span>`;}).join('');}
      h+='</div>';}
    M.innerHTML=h;
  }
  else if(s==='load'){
    const rows=libRows();if(S.lib.length>(H.libN||0))H.lib=3;H.libN=S.lib.length;   // something new arrived: put the cursor on it
    H.lib=clamp(H.lib,0,rows.length-1);const from=clamp(H.lib-4,0,Math.max(0,rows.length-8));
    M.innerHTML=`<div class="hhInfo"><span class="nm">Load a sample</span><span>${S.lib.length} in library</span></div><div class="hhList">`+rows.slice(from,from+8).map((r,k)=>{const i=from+k;
      const v=r.a==='lib'?`${prevId===r.it.id?'▶ ':''}${r.it.bpm} · ${keyName(r.it.key)}`:'';return `<div class="hhRow${i===H.lib?' cur':''}${r.a!=='lib'?'':''}"><span class="nm">${esc(r.n)}</span><span class="v">${v}</span></div>`;}).join('')+'</div>';
  }
  else if(s==='save'){
    const from=clamp(H.sv-4,0,SAVEROWS.length-8);
    M.innerHTML=`<div class="hhInfo"><span class="nm">Export for MPC</span><span>${S.cur?esc(S.cur.name):'nothing loaded'}</span></div><div class="hhList">`+SAVEROWS.slice(from,from+8).map((r,k)=>{const i=from+k,v=saveRowVal(r);
      return `<div class="hhRow${i===H.sv?' cur':''}${r.act?' act':''}"><span class="nm">${r.n}</span><span class="v${v==='On'?' on':''}">${esc(v)}</span></div>`;}).join('')+'</div>';
  }
  const hp=$('#hhHelp');hp.classList.toggle('show',H.help);
  if(H.help)hp.innerHTML=`<h3>${SCREENS[H.scr][1]} buttons</h3><div>${HELP[s].map(([a,b])=>`<b>${a}</b><span>${b}</span>`).join('')}</div><h3 style="margin-top:1.4vmin">Everywhere</h3><div>${HELP.all.map(([a,b])=>`<b>${a}</b><span>${b}</span>`).join('')}</div><span class="mut" style="margin-top:auto">Face layout: ${H.swap?'Nintendo (A right)':'Android (A bottom)'} · L1 + Select switches it · any button closes</span>`;}

// playhead + live steps while playing
function frame(){if(H.on&&T.playing){draw();const ph=$('#hhMain .hhWave i');if(ph&&S.cur&&loopSrc&&ctx){const D=(loopSrc.loopEnd||S.cur.buf.duration)-(loopSrc.loopStart||0);const t=Math.max(0,ctx.currentTime-T.t0)%D;ph.style.left=(t/S.cur.buf.duration*100)+'%';}}setTimeout(frame,80);}
frame();
// the library, recording and export change outside our keys: redraw now and then
setInterval(()=>{if(H.on&&!T.playing&&(screen()==='load'||screen()==='save'))draw();},500);

// L1 + Select toggles the face layout (Android / Nintendo)
const _key=key;
window.__hhKey=(code,down,repeat)=>{if(down&&code===K.SELECT&&H.held.has(K.L1)&&H.on){H.swap=!H.swap;H.selUsed=true;try{localStorage.setItem('hhSwap',H.swap?'1':'0');}catch(e){}toast('Face layout: '+(H.swap?'Nintendo (A right)':'Android (A bottom)'));H.held.add(code);draw();return true;}return _key(code,down,!!repeat);};

// keyboard (browser testing, or a USB keyboard) when handheld mode is on
const kb=(e,down)=>{if(!H.on)return;const c=KB[e.key];if(c==null)return;e.preventDefault();e.stopImmediatePropagation();window.__hhKey(c,down,e.repeat);};
window.addEventListener('keydown',e=>kb(e,true),true);window.addEventListener('keyup',e=>kb(e,false),true);

// a gamepad through the browser's Gamepad API (only when the Android app isn't forwarding keys)
const GP=[K.A,K.B,K.X,K.Y,K.L1,K.R1,K.L2,K.R2,K.SELECT,K.START,null,null,K.UP,K.DOWN,K.LEFT,K.RIGHT];let gpPrev=[];
function gpPoll(){if(!AND&&H.on&&navigator.getGamepads){const p=[...navigator.getGamepads()].find(Boolean);if(p){p.buttons.forEach((b,i)=>{const c=GP[i];if(c==null)return;const v=b.pressed;if(v!==!!gpPrev[i])window.__hhKey(c,v,false);gpPrev[i]=v;});}}requestAnimationFrame(gpPoll);}
requestAnimationFrame(gpPoll);
window.addEventListener('gamepadconnected',()=>document.body.classList.add('hhAvail'));

// start: ?hh=1, the Android app found a built-in controller, or the last choice
let want=null;try{want=localStorage.getItem('hhMode');}catch(e){}
const q=new URLSearchParams(location.search);
const hasPad=!!(AND&&AND.hasGamepad&&AND.hasGamepad());
if(hasPad)document.body.classList.add('hhAvail');
if(q.get('hh')==='1')document.body.classList.add('hhAvail');
if(q.get('hh')==='1'||(hasPad&&want!=='off')||want==='on'&&hasPad)setOn(true);
})();
/* ===== HANDHELD END ===== */
