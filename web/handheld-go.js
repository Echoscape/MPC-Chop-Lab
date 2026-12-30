/* ===== GO BEGIN =====
   Touch + controller mode for wide Windows handhelds (built for the Lenovo Legion Go S: 8" 1920x1200 touchscreen,
   Xbox-style controller with sticks). Keeps the full Chop Lab layout, makes it touch-sized and adds the controller.
   Separate from the compact RG Rotate handheld mode (body.hh, handheld.js): this one steps aside while that is on.
   Source of truth: web/handheld-go.js; tools/inject-handheld.py copies it into index.html. */
{const st=document.createElement('style');st.textContent=`/* handheld (Legion Go S): bigger touch targets, controller focus, button glyphs on pads */
body.go{font-size:15px;-webkit-user-select:none;user-select:none;overscroll-behavior:none;padding-bottom:64px}
body.go .pill,body.go .btn,body.go .cta,body.go .inp,body.go .sel,body.go .tab{min-height:54px}
body.go .ib{width:54px;height:54px}body.go .tab{padding:12px 18px;font-size:15px}
body.go .seg button{min-height:50px;padding:0 20px;font-size:14px}
body.go .banks button{min-height:54px;font-size:16px}
body.go .pads{gap:10px}body.go .pad{border-radius:12px}
body.go .side-r{flex:1 1 460px;max-width:600px}body.go .side{max-width:360px}
body.go input[type=range]{height:40px}body.go input[type=range]::-webkit-slider-thumb{width:28px;height:28px}
body.go .cols{padding:12px 14px;gap:12px}body.go .top{padding:8px 14px}
.pad .gp{position:absolute;right:6px;bottom:6px;min-width:26px;height:22px;padding:0 6px;border-radius:11px;background:rgba(14,15,18,.82);color:#fff;font:700 11px 'Space Grotesk',sans-serif;display:grid;place-items:center;letter-spacing:.04em;pointer-events:none}
.gpf{outline:3px solid var(--cy)!important;outline-offset:3px;box-shadow:0 0 0 7px rgba(79,214,255,.22)!important}
#goHud{position:fixed;left:0;right:0;bottom:0;z-index:15;display:flex;flex-wrap:wrap;gap:6px 14px;align-items:center;padding:10px 16px;background:#0A0B0D;border-top:1px solid var(--ln);font-size:13px}
#goHud .hm{background:var(--mg);color:#0E0F12;border-radius:6px;padding:2px 8px;font:700 12px 'Space Grotesk',sans-serif;letter-spacing:.1em}#goHud .hm.nav{background:var(--cy)}
body.go #toast{bottom:76px}
body.go #hhGo{display:none!important}`;document.head.appendChild(st);
 $('#tPlay').insertAdjacentHTML('beforebegin',`<button class="ib" id="goBtn" aria-label="Handheld mode: big touch controls and game controller (Legion Go S)" title="Handheld mode"><svg width="20" height="16" viewBox="0 0 20 16" aria-hidden="true"><rect x="1" y="3" width="18" height="10" rx="5" fill="none" stroke="currentColor" stroke-width="1.6"/><path d="M5 8h3M6.5 6.5v3" stroke="currentColor" stroke-width="1.6"/><circle cx="13" cy="7" r="1" fill="currentColor"/><circle cx="15" cy="9" r="1" fill="currentColor"/></svg></button>`);
 document.body.insertAdjacentHTML('beforeend','<div id="goHud" class="hidden" aria-live="polite"></div>');}
// Standard Gamepad mapping: 0 A,1 B,2 X,3 Y,4 LB,5 RB,6 LT,7 RT,8 View,9 Menu,10 L3,11 R3,12 Up,13 Down,14 Left,15 Right
const GO={on:false,mode:'pad',half:0,pad:null,prev:[],trig:{},rep:{},raf:0,rumble:true};
const PADBTN=[0,1,2,3,4,5,6,7];                       // A B X Y LB RB LT RT -> pads 1-8 (or 9-16)
const GLYPH=['A','B','X','Y','LB','RB','LT','RT'];
try{const sv=JSON.parse(localStorage.getItem('cl-go')||'{}');GO.on=!!sv.on;GO.rumble=sv.rumble!==false;}catch(e){}
if(new URLSearchParams(location.search).get('handheld')==='1'||window.chopLabDesktop?.handheld)GO.on=true;
function goSave(){try{localStorage.setItem('cl-go',JSON.stringify({on:GO.on,rumble:GO.rumble}));}catch(e){}}
function goSet(on){GO.on=on;document.body.classList.toggle('go',on);$('#goBtn').classList.toggle('on',on);goSave();goBadges();goHud();if(curTab==='edit')drawMain();}
$('#goBtn').onclick=()=>goSet(!GO.on);
function goRumble(m){if(!GO.rumble||GO.pad==null)return;const g=navigator.getGamepads()[GO.pad];try{g?.vibrationActuator?.playEffect('dual-rumble',{duration:22,strongMagnitude:0,weakMagnitude:m||.35});}catch(e){}}
function goPadNo(k){return GO.half*8+k+1;}               // controller key k (0-7) -> pad number 1-16
function goBadges(){$$('.pad .gp').forEach(x=>x.remove());if(!GO.on||GO.mode!=='pad')return;
 for(let k=0;k<8;k++){const gi=S.bank*16+goPadNo(k)-1;$$(`.pad[data-i="${gi}"]`).forEach(p=>{const s=document.createElement('span');s.className='gp';s.textContent=GLYPH[k];p.appendChild(s);});}}
for(const id of ['#padsEdit','#padsSeq'])new MutationObserver(()=>{if(GO.on&&!$(id).querySelector('.gp'))goBadges();}).observe($(id),{childList:true});
function goHud(){const h=$('#goHud');if(!GO.on||document.body.classList.contains('hh')){h.classList.add('hidden');return;}h.classList.remove('hidden');
 if(GO.pad==null){h.innerHTML=`<b>Handheld</b><span class="mut">Press any controller button to use the Legion Go S controls. Touch works as normal.</span>`;return;}
 const lo=GO.half*8+1;
 h.innerHTML=GO.mode==='pad'
  ?`<b class="hm">PAD</b><span>Bank <b>${BANKS[S.bank]}</b> · pads <b>${lo}–${lo+7}</b></span><span class="mut">A B X Y LB RB LT RT play · ◀▶ bank · ▲▼ pads ${GO.half?'1–8':'9–16'} · ☰ play/stop · L3 next page · R3 record · ⧉ View: menu mode</span>`
  :`<b class="hm nav">MENU</b><span class="mut">D-pad / left stick move · A press · B back · LB RB page · LT RT change value · right stick scroll · ☰ play/stop · ⧉ View: pad mode</span>`;}
function goMode(m){GO.mode=m;$$('.gpf').forEach(x=>x.classList.remove('gpf'));if(m==='nav'){const f=goFocusables()[0];if(document.activeElement===document.body||!goVisible(document.activeElement))goFocus(f);}else document.activeElement?.blur?.();goBadges();goHud();goRumble(.2);}
function goVisible(el){if(!el||el===document.body)return false;const r=el.getBoundingClientRect();return r.width>0&&r.height>0&&!el.closest('.hidden')&&getComputedStyle(el).visibility!=='hidden';}
function goFocusables(){return [...document.querySelectorAll('button:not(:disabled),a[href],input:not([type=hidden]):not(:disabled),select:not(:disabled),[tabindex]:not([tabindex="-1"])')].filter(goVisible);}
function goFocus(el){if(!el)return;$$('.gpf').forEach(x=>x.classList.remove('gpf'));el.classList.add('gpf');el.focus({preventScroll:true});el.scrollIntoView({block:'nearest',inline:'nearest'});}
function goMove(dx,dy){const cur=document.querySelector('.gpf')||document.activeElement;const all=goFocusables();if(!goVisible(cur))return goFocus(all[0]);
 const a=cur.getBoundingClientRect(),ax=a.left+a.width/2,ay=a.top+a.height/2;let best=null,bs=1e9;
 for(const el of all){if(el===cur)continue;const r=el.getBoundingClientRect(),x=r.left+r.width/2,y=r.top+r.height/2,ddx=x-ax,ddy=y-ay;
  const along=dx?ddx*dx:ddy*dy,across=dx?Math.abs(ddy):Math.abs(ddx);if(along<=4)continue;
  const gap=dx?Math.max(0,dx>0?r.left-a.right:a.left-r.right):Math.max(0,dy>0?r.top-a.bottom:a.top-r.bottom);
  const overlap=dx?(r.bottom>a.top&&r.top<a.bottom):(r.right>a.left&&r.left<a.right);const sc=gap+along*.25+across*(overlap?.5:2.5);if(sc<bs){bs=sc;best=el;}}
 if(best){goFocus(best);goRumble(.12);}}
function goAdjust(dir){const el=document.querySelector('.gpf');if(!el)return;
 if(el.tagName==='SELECT'){const n=el.options.length;if(!n)return;el.selectedIndex=(el.selectedIndex+dir+n)%n;el.dispatchEvent(new Event('input',{bubbles:true}));el.dispatchEvent(new Event('change',{bubbles:true}));}
 else if(el.tagName==='INPUT'&&(el.type==='range'||el.type==='number')){const st=+el.step||1,span=(+el.max||100)-(+el.min||0);const step=el.type==='range'?Math.max(st,span/50):st*(el.id==='tempo'?100:1);
  el.value=Math.min(+el.max||1e9,Math.max(+el.min||-1e9,+el.value+dir*step));el.dispatchEvent(new Event('input',{bubbles:true}));el.dispatchEvent(new Event('change',{bubbles:true}));}
 else return;goRumble(.1);}
function goTab(d){const t=TABS;showTab(t[(t.indexOf(curTab)+d+t.length)%t.length]);goHud();if(GO.mode==='nav')goFocus(goFocusables()[0]);}
function goBank(d){if(curTab==='breaks'){window.__brk?.page(d);return goRumble(.2);}S.bank=(S.bank+d+8)%8;renderBanks();renderPads();goHud();goRumble(.2);}
function goPadDown(k,vel){const gi=S.bank*16+goPadNo(k)-1;held.add(gi);hitPad(gi,curTab==='sequencer',vel);goRumble(.15+.35*(vel??.8));}
function goPadUp(k){const gi=S.bank*16+goPadNo(k)-1;held.delete(gi);releasePad(gi);}
function goPress(b){                                     // button b went down
 if(b===8)return goMode(GO.mode==='pad'?'nav':'pad');
 if(b===9){togglePlay();return goRumble(.3);}
 if(GO.mode==='pad'){
  if(b<6)return goPadDown(b,.85);
  if(b===14)return goBank(-1);if(b===15)return goBank(1);
  if(b===12||b===13){GO.half=b===12?1:0;goBadges();goHud();return goRumble(.2);}
  if(b===10)return goTab(1);if(b===11){$('#tRec').click();return goRumble(.3);}
 }else{
  if(b===0){const el=document.querySelector('.gpf');if(el){if(el.tagName==='SELECT'||(el.tagName==='INPUT'&&/range|number/.test(el.type)))goAdjust(1);else el.click();goRumble(.25);}return;}
  if(b===1){if(document.activeElement?.tagName==='INPUT'&&document.activeElement.type==='text')document.activeElement.blur();else goMode('pad');return;}
  if(b===4)return goTab(-1);if(b===5)return goTab(1);
  if(b===2||b===3){const el=document.querySelector('.gpf');if(el?.classList.contains('pad'))goPadDownGi(+el.dataset.i);return;}
  if(b===12)return goMove(0,-1);if(b===13)return goMove(0,1);if(b===14)return goMove(-1,0);if(b===15)return goMove(1,0);
 }}
function goPadDownGi(gi){hitPad(gi,curTab==='sequencer');goRumble(.3);}
function goRelease(b){if(GO.mode==='pad'&&b<6)goPadUp(b);}
const REP_DELAY=380,REP_RATE=110;
function goPoll(ts){GO.raf=requestAnimationFrame(goPoll);if(!GO.on||GO.pad==null||document.body.classList.contains('hh'))return;const g=navigator.getGamepads()[GO.pad];if(!g)return;
 const B=g.buttons.map(x=>x.pressed),V=g.buttons.map(x=>x.value);
 for(let b=0;b<B.length;b++){if(b===6||b===7)continue;if(B[b]&&!GO.prev[b]){goPress(b);GO.rep[b]=ts+REP_DELAY;}else if(!B[b]&&GO.prev[b])goRelease(b);
  else if(B[b]&&GO.mode==='nav'&&b>=12&&b<=15&&ts>=GO.rep[b]){goPress(b);GO.rep[b]=ts+REP_RATE;}}
 for(const b of [6,7]){const v=V[b]||0,t=GO.trig[b]||(GO.trig[b]={state:0,peak:0,at:0});            // triggers: velocity from how hard they're pulled
  if(GO.mode==='pad'){
   if(t.state===0&&v>.08){t.state=1;t.peak=v;t.at=ts;}
   else if(t.state===1){t.peak=Math.max(t.peak,v);if(ts-t.at>=24||v>.95){t.state=2;goPadDown(b,Math.min(1,.3+.75*t.peak));}}
   else if(t.state===2&&v<.05){t.state=0;goPadUp(b);}
   if(t.state===1&&v<.05)t.state=0;
  }else{const on=v>.5;if(on&&!t.navOn){goAdjust(b===7?1:-1);t.rep=ts+REP_DELAY;}else if(on&&ts>=t.rep){goAdjust(b===7?1:-1);t.rep=ts+REP_RATE;}t.navOn=on;}}
 const ax=g.axes,dz=v=>Math.abs(v)<.22?0:v;
 const sy=dz(ax[3]||0)+(GO.mode==='pad'?dz(ax[1]||0):0);if(sy)window.scrollBy(0,sy*22);
 if(GO.mode==='nav'){const lx=dz(ax[0]||0),ly=dz(ax[1]||0);const dir=Math.abs(lx)>Math.abs(ly)?(lx?[Math.sign(lx),0]:null):(ly?[0,Math.sign(ly)]:null);
  if(dir){const key=dir.join();if(GO.stick!==key||ts>=GO.stickAt){goMove(dir[0],dir[1]);GO.stickAt=ts+(GO.stick===key?REP_RATE+40:REP_DELAY);GO.stick=key;}}else GO.stick=null;}
 GO.prev=B;}
window.addEventListener('gamepadconnected',e=>{if(GO.pad==null)GO.pad=e.gamepad.index;if(!GO.on&&innerWidth>=1000&&!document.body.classList.contains('hh')){goSet(true);toast('Controller connected: handheld mode on. View button switches pad / menu mode.');}goHud();});
window.addEventListener('gamepaddisconnected',e=>{if(GO.pad===e.gamepad.index){GO.pad=null;for(let k=0;k<8;k++)goPadUp(k);goHud();}});
document.addEventListener('pointerdown',()=>$$('.gpf').forEach(x=>x.classList.remove('gpf')),true);
goSet(GO.on);GO.raf=requestAnimationFrame(goPoll);
for(const g of navigator.getGamepads?.()||[])if(g){GO.pad=g.index;goHud();break;}
window.__go=GO;
/* ===== GO END ===== */
