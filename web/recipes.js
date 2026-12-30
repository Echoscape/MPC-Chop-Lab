/* ===== RECIPES BEGIN =====
   Chop recipes: 21 packs x 100 recipes. A recipe says how to cut the sample and how to play the chops back: cut mode,
   rhythm, chop order, per-step pitch, ratchets, reversed chops, overall speed (pad Tune, so nothing is resampled and it
   all undoes), swing and key lock. Recipes are generated from a seed, so recipe "Velvet Flip" is always the same recipe.
   Source of truth: web/recipes.js, copied into index.html by tools/inject-handheld.py. */
{
const st=document.createElement('style');st.textContent=`
#rcpList{max-height:300px;overflow:auto;border-top:1px solid var(--ln)}
.rcp{display:grid;grid-template-columns:36px minmax(0,1fr) auto;gap:8px;align-items:center;padding:6px 4px;border-bottom:1px solid #22242B;cursor:pointer}
.rcp:hover,.rcp:focus-visible{background:#1A1B21}.rcp.on{background:rgba(255,79,176,.12)}
.rcp .nm{font-weight:500;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.rcp .tg{font-size:12px;color:var(--mut);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.rcp .star{background:none;border:0;color:var(--mut);font-size:18px;min-height:36px;cursor:pointer}.rcp .star.on{color:#F5C451}
#rcpNow{font-size:13px}#rcpNow b{color:var(--mg)}`;document.head.appendChild(st);

/* ---------- building blocks ---------- */
const R={ // rhythms: x = hit, . = rest (16 steps)
 all:'xxxxxxxxxxxxxxxx',eighth:'x.x.x.x.x.x.x.x.',bap:'x..x..x.x.x..x..',dilla:'x.xx..x..xx..x.x',trap:'x..x..x...x..x..',half:'x.......x...x...',
 club:'x..x..x...x.x...',garage:'x..x.x..x..x.x..',stab:'x...x...x.x.x...',offbeat:'..x...x...x...x.',footwork:'x..x..x..x..x..x',
 drumless:'x.......x.......',call:'xxx.x...xxx.x.x.',roll:'x.x.xxxxx.x.xxxx',sparse:'x.....x...x.....',pluck:'x.xx.xx.x.xx.xx.',
 hook:'x..x..x.x..x..x.',drill:'x..x...x..x.x...',bounce:'x.x..x.x..x.x.x.',stutter:'xxxx....xxxx..x.',waltz:'x..x..x..x..x...'};
const PITCH={none:[0],oct:[0,0,0,12],octdn:[0,-12],fifth:[0,7],arpMin:[0,3,7,12],arpMaj:[0,4,7,12],arpUp:[0,3,7,10,12,15],climb:[0,2,3,5,7],
 fall:[12,10,7,5,3,0],slide:[0,0,-2,-5],chip:[0,7,12,19],chipMaj:[0,4,7,12,16,19],bounce:[0,12,0,7]};
const PACKS=[
 {id:'soul',name:'Sped-up Soul',adj:['Velvet','Golden','Chipmunk','Sunday','Gospel','Satin','Motown','Honey','Vinyl','Choir'],cut:['16','trans'],speed:[12,7,5],swing:[.5,.56],rh:['all','bap','eighth','call'],ord:['time','pairs','call'],pitch:['none','none','oct'],rat:.15,rev:.1,lock:.4},
 {id:'bap',name:'Boom Bap',adj:['Dusty','Basement','Crate','Concrete','Boombox','Grimy','Cypher','Brick','Mixtape','Rugged'],cut:['time2','trans','16'],speed:[0,0,3,-2],swing:[.54,.6],rh:['bap','stab','sparse','eighth'],ord:['time','skip','pairs','hold'],pitch:['none'],rat:.1,rev:.08,lock:.2},
 {id:'dilla',name:'Dilla Drunk',adj:['Wobbly','Lazy','Donut','Tipsy','Behind','Smoky','Loose','Sleepy','Hazy','Rubber'],cut:['trans','16'],speed:[0,0,-2,3],swing:[.6,.66],rh:['dilla','bap','bounce'],ord:['shuffle','skip','pairs'],pitch:['none','none','slide'],rat:.2,rev:.1,lock:.2},
 {id:'lofi',name:'Lo-fi Tape',adj:['Warm','Faded','Cassette','Rainy','Bedroom','Mellow','Dreamy','Late','Cozy','Fuzzy'],cut:['time2','time4','16'],speed:[0,-2,-5],swing:[.55,.62],rh:['drumless','half','sparse','eighth'],ord:['time','hold','pairs'],pitch:['none','octdn'],rat:.05,rev:.2,lock:.6},
 {id:'trap',name:'Trap Bounce',adj:['Icy','Dark','Hard','Night','Chrome','Smoke','Velvet','Diamond','Mob','Neon'],cut:['16','time1','trans'],speed:[0,0,-5,7],swing:[.5,.53],rh:['trap','half','hook','bounce'],ord:['hold','pairs','call','skip'],pitch:['none','octdn','fifth'],rat:.35,rev:.15,lock:.6},
 {id:'drill',name:'Drill Slides',adj:['Cold','Gritty','Sliding','Shadow','Grey','Ruthless','Wintry','Block','Gloomy','Steel'],cut:['16','time1'],speed:[0,-2,-5],swing:[.5,.52],rh:['drill','trap','sparse'],ord:['hold','skip','pairs'],pitch:['slide','none','fall'],rat:.3,rev:.12,lock:.6},
 {id:'plugnb',name:'PlugnB',adj:['Floaty','Pastel','Sweet','Glossy','Pillow','Cloud','Lavender','Soft','Silk','Bubble'],cut:['16','time1'],speed:[0,5,7],swing:[.5,.55],rh:['hook','pluck','eighth','offbeat'],ord:['pairs','call','time'],pitch:['arpMaj','fifth','none','oct'],rat:.2,rev:.15,lock:.8},
 {id:'futurerb',name:'Future R&B',adj:['Liquid','Midnight','Glass','Lush','Slow','Orbit','Dewy','Velour','Prism','Halo'],cut:['time2','16','trans'],speed:[0,-2,3],swing:[.52,.58],rh:['half','offbeat','sparse','hook'],ord:['time','pairs','shuffle'],pitch:['none','fifth','octdn'],rat:.15,rev:.25,lock:.8},
 {id:'hyper',name:'Hyperpop Glitch',adj:['Sparkle','Laser','Digital','Candy','Hyper','Pixel','Bubblegum','Overdrive','Static','Turbo'],cut:['32','16','time0.5'],speed:[12,7,5,0],swing:[.5,.5],rh:['all','roll','stutter','call'],ord:['shuffle','skip','call','pingpong'],pitch:['oct','chip','bounce','arpUp'],rat:.5,rev:.3,lock:.7},
 {id:'slush',name:'Slushwave',adj:['Slushy','Melting','Mall','Neon','Drowned','Vapor','Underwater','Sunset','Plaza','Liquid'],cut:['time4','time2'],speed:[-5,-7,-12],swing:[.5,.56],rh:['drumless','half','sparse'],ord:['time','hold'],pitch:['none','octdn'],rat:.02,rev:.3,lock:.5},
 {id:'kpop',name:'K-pop Hooks',adj:['Shiny','Idol','Spotlight','Comet','Starry','Dazzle','Stage','Electric','Cherry','Ribbon'],cut:['16','time0.5'],speed:[0,5,7,12],swing:[.5,.52],rh:['hook','club','call','pluck'],ord:['call','pairs','pingpong'],pitch:['arpMaj','fifth','oct','none'],rat:.35,rev:.12,lock:.9},
 {id:'jersey',name:'Jersey Club',adj:['Bouncy','Hype','Block','Party','Kick','Flick','Jump','Sneaker','Turnt','Bed-squeak'],cut:['16','time0.5'],speed:[0,7,12],swing:[.5,.52],rh:['club','footwork','stutter'],ord:['hold','call','pairs'],pitch:['none','oct'],rat:.45,rev:.1,lock:.5},
 {id:'footwork',name:'Footwork Juke',adj:['Rapid','Juke','Chicago','Teklife','Spinning','Jittery','Battle','Frantic','Twitch','Zigzag'],cut:['16','32','trans'],speed:[0,7,5],swing:[.5,.5],rh:['footwork','roll','waltz'],ord:['skip','hold','shuffle'],pitch:['none','fifth','oct'],rat:.5,rev:.15,lock:.4},
 {id:'garage',name:'UK Garage',adj:['Skippy','Shuffled','Two-step','Sub','Rave','London','Pirate','Bubbly','Swingin','Deep'],cut:['16','trans','time0.5'],speed:[0,3,5],swing:[.58,.66],rh:['garage','bounce','offbeat'],ord:['pairs','skip','call'],pitch:['none','oct','fifth'],rat:.25,rev:.1,lock:.6},
 {id:'house',name:'House Stabs',adj:['Disco','Warehouse','Filtered','Jackin','Sunrise','Funky','Pumpin','Chord','Ibiza','Classic'],cut:['time1','time0.5','16'],speed:[0,0,3],swing:[.5,.56],rh:['offbeat','stab','eighth'],ord:['hold','pairs','time'],pitch:['none','fifth'],rat:.15,rev:.05,lock:.8},
 {id:'halftime',name:'Halftime',adj:['Heavy','Slow-mo','Giant','Sludge','Titan','Lumbering','Deep','Wide','Massive','Thunder'],cut:['time2','16'],speed:[-12,-5,-7,0],swing:[.5,.55],rh:['half','sparse','drumless'],ord:['time','hold'],pitch:['none','octdn'],rat:.1,rev:.15,lock:.5},
 {id:'stutter',name:'Stutter & Roll',adj:['Glitchy','Machine','Rapid','Broken','Skipping','Jammed','Looped','Buffer','Tape-stop','Scratch'],cut:['32','16','time0.25'],speed:[0,0,5,12],swing:[.5,.52],rh:['stutter','roll','call','all'],ord:['hold','pingpong','shuffle'],pitch:['none','bounce','climb'],rat:.65,rev:.25,lock:.4},
 {id:'vocal',name:'Vocal Chop Hooks',adj:['Breathy','Airy','Angelic','Choppy','Ad-lib','Falsetto','Whisper','Echo','Diva','Hook'],cut:['trans','16'],speed:[0,5,7,12],swing:[.5,.56],rh:['hook','call','pluck','offbeat'],ord:['call','pairs','skip'],pitch:['fifth','arpMaj','arpMin','oct','none'],rat:.3,rev:.2,lock:.9},
 {id:'drumless',name:'Drumless Loop',adj:['Open','Bare','Raw','Floating','Ambient','Spacious','Quiet','Naked','Pure','Still'],cut:['time4','time2','16'],speed:[0,0,-2,3],swing:[.5,.55],rh:['drumless','all','eighth'],ord:['time','time','pairs'],pitch:['none'],rat:0,rev:.08,lock:.5},
 {id:'chip',name:'Chiptune Arp',adj:['8-bit','Pixel','Cartridge','Arcade','Joystick','Bonus','Power-up','Boss','Level','Game-boy'],cut:['time0.25','32','16'],speed:[12,7,0,19],swing:[.5,.5],rh:['all','pluck','roll','eighth'],ord:['hold','pingpong','pairs'],pitch:['chip','chipMaj','arpUp','arpMin','arpMaj','climb'],rat:.4,rev:.05,lock:.9},
 {id:'reverse',name:'Reverse & Rise',adj:['Backwards','Rewind','Swelling','Mirror','Inside-out','Sucking','Ghost','Riser','Undertow','Inverted'],cut:['16','time1','trans'],speed:[0,0,5,-5],swing:[.5,.56],rh:['eighth','half','call','sparse'],ord:['time','pingpong','pairs'],pitch:['none','climb','oct'],rat:.2,rev:.7,lock:.5}
];
const NOUNS=['Flip','Chop','Loop','Bounce','Turn','Stab','Roll','Run','Cut','Swap'];
const CUTNAME={'16':'16 equal chops','32':'32 equal chops',trans:'transient chops',time4:'1-bar chops',time2:'1/2-bar chops',time1:'beat chops','time0.5':'1/8 chops','time0.25':'1/16 chops'};
const RHNAME={all:'every step',eighth:'8ths',bap:'boom bap',dilla:'drunk',trap:'trap',half:'halftime',club:'club',garage:'2-step',stab:'stabs',offbeat:'offbeats',footwork:'footwork',drumless:'long',call:'call & response',roll:'rolls',sparse:'sparse',pluck:'plucks',hook:'hook',drill:'drill',bounce:'bounce',stutter:'stutter',waltz:'3s'};
const ORDNAME={time:'in order',pairs:'pairs',call:'A-A-B-A',shuffle:'shuffled',skip:'skips',hold:'repeats',pingpong:'ping-pong'};
const PITCHNAME={none:'',oct:'octave jumps',octdn:'drops an octave',fifth:'fifths',arpMin:'minor arp',arpMaj:'major arp',arpUp:'arp up',climb:'climbs',fall:'falls',slide:'slides down',chip:'chip arp',chipMaj:'chip arp (major)',bounce:'octave bounce'};
function rng(seed){let a=seed>>>0;return()=>{a=(a+0x6D2B79F5)>>>0;let t=a;t=Math.imul(t^t>>>15,t|1);t^=t+Math.imul(t^t>>>7,t|61);return((t^t>>>14)>>>0)/4294967296;};}
function hash(s){let h=2166136261;for(const c of s){h^=c.charCodeAt(0);h=Math.imul(h,16777619);}return h>>>0;}
function recipe(pk,idx){const r=rng(hash(pk.id+':'+idx)),pick=a=>a[Math.floor(r()*a.length)];
 const rc={pack:pk.id,packName:pk.name,idx,id:pk.id+'-'+idx,name:pk.adj[idx%10]+' '+NOUNS[Math.floor(idx/10)%10],
  cut:pick(pk.cut),speed:pick(pk.speed),swing:+(pk.swing[0]+r()*(pk.swing[1]-pk.swing[0])).toFixed(2),rh:pick(pk.rh),ord:pick(pk.ord),pitch:pick(pk.pitch),
  rat:r()<pk.rat?(r()<.5?'end':'scatter'):'',ratN:pick([2,2,3,4]),rev:r()<pk.rev?(r()<.5?'one':'some'):'',lock:r()<pk.lock,seed:Math.floor(r()*1e9),
  sens:pick([45,55,65,75])};
 rc.tags=[CUTNAME[rc.cut],RHNAME[rc.rh],ORDNAME[rc.ord],PITCHNAME[rc.pitch],rc.speed?(rc.speed>0?'+':'')+rc.speed+' st':'',rc.rat?'ratchets':'',rc.rev?'reverse':'',rc.swing>.52?'swing '+Math.round(rc.swing*100)+'%':''].filter(Boolean).join(' · ');
 return rc;}
const ALL=[];for(const pk of PACKS)for(let i=0;i<100;i++)ALL.push(recipe(pk,i));
const BYID=Object.fromEntries(ALL.map(r=>[r.id,r]));

/* ---------- cooking a recipe ---------- */
function revPad(p){const sub=sliceBuf(p.buf,p.start,p.end),rv=newBuf(sub.numberOfChannels,sub.length,sub.sampleRate);
 for(let c=0;c<sub.numberOfChannels;c++)rv.copyToChannel(sub.getChannelData(c).slice().reverse(),c);return{...p,buf:rv,start:0,end:rv.duration,name:'R'+p.name,rev:true,base:p.base||p};}
function cook(rc){if(!S.cur)return toast('Load a sample first: pick one in Find, then Chop.',true);
 RC.hist.push({now:RC.now,u:pushUndo(true)});if(RC.hist.length>20)RC.hist.shift();const r=rng(rc.seed);
 useSet(); // every recipe starts from the audio set in step 1
 // 1. cut
 if(rc.cut==='16'||rc.cut==='32')S.mode=rc.cut;else if(rc.cut==='trans'){S.mode='trans';$('#sens').value=rc.sens/100;}else{S.mode='time';$('#timeDiv').value=rc.cut.slice(4);}
 computeMarkers(true);
 // 2. speed (pad Tune: non-destructive) and reversed chops
 for(const p of S.pads)if(p&&p.kind==='chop'&&!p.keep)p.user=rc.speed;
 const ids=chopIds().slice(0,16),n=ids.length;
 if(rc.rev&&n>1){const which=rc.rev==='one'?[ids[Math.floor(r()*n)]]:ids.filter(()=>r()<.3);for(const i of which)if(!S.pads[i].keep)S.pads[i]=revPad(S.pads[i]);}
 // 3. pattern: rhythm x order
 const mask=R[rc.rh],hits=[...mask].map((c,i)=>c==='x'?i:-1).filter(i=>i>=0);let order;
 const sh=ids.slice();for(let i=sh.length-1;i>0;i--){const j=Math.floor(r()*(i+1));[sh[i],sh[j]]=[sh[j],sh[i]];}
 order=hits.map((s,k)=>{switch(rc.ord){
  case 'time':return ids[Math.min(n-1,Math.floor(s*n/16))];
  case 'pairs':return ids[(Math.floor(k/2)*2+(k%2))%n];
  case 'call':{const a=ids[0],b=ids[Math.min(n-1,1+Math.floor(k/4))%n];return [a,a,b,a][k%4];}
  case 'shuffle':return sh[k%n];
  case 'skip':return ids[(k*3)%n];
  case 'hold':return ids[Math.floor(k/4)%n];
  case 'pingpong':{const per=Math.max(1,2*n-2),q=k%per;return ids[q<n?q:per-q];}
  default:return ids[k%n];}});
 const next=Array(16).fill(-1),pit=Array(16).fill(0),rat=Array(16).fill(1);
 const minor=S.cur.key&&S.cur.key.mode==='min';let pp=PITCH[rc.pitch]||[0];
 if(rc.pitch==='arpMaj'&&minor)pp=PITCH.arpMin;if(rc.pitch==='arpMin'&&!minor)pp=PITCH.arpMaj;if(rc.pitch==='chipMaj'&&minor)pp=PITCH.chip;
 hits.forEach((s,k)=>{next[s]=order[k];pit[s]=pp[k%pp.length];});
 if(rc.rat==='end'){for(let i=12;i<16;i++)if(next[i]>=0)rat[i]=rc.ratN;}else if(rc.rat==='scatter'){for(const s of hits)if(r()<.2)rat[s]=rc.ratN;}
 for(let i=0;i<16;i++){if(S.stepLock&&S.stepLock[i])continue;S.pattern[i]=next[i];S.stepPitch[i]=pit[i];S.ratchet[i]=rat[i];}
 // 4. feel
 S.drums.swing=rc.swing;const sw=$('#swing');if(sw){sw.value=Math.round(rc.swing*100);$('#swingV').textContent=sw.value+'%';}
 S.keyLock=!!rc.lock;applyKeyLock();
 RC.now=rc.id;renderAll();rcpRender();toast(rc.name+' · '+rc.packName);}

/* ---------- panel ---------- */
const RC={pack:'all',q:'',fav:false,now:null,favs:new Set(),hist:[]};
try{const sv=JSON.parse(localStorage.getItem('cl-recipes')||'{}');RC.pack=sv.pack||'all';RC.favs=new Set(sv.favs||[]);}catch(e){}
const save=()=>{try{localStorage.setItem('cl-recipes',JSON.stringify({pack:RC.pack,favs:[...RC.favs]}));}catch(e){}};
const box=document.createElement('div');box.className='panel stack';box.id='rcpPanel';
box.innerHTML=`<div class="row"><h2>Recipes</h2><span class="mut small">${ALL.length.toLocaleString()} ways to cut and flip a sample · ${PACKS.length} packs</span>
 <div class="row" style="margin-left:auto;gap:6px"><button class="cta" id="rcpGo" title="Cook a random recipe from the chosen pack">Surprise me</button><button class="btn" id="rcpBack" title="Undo the last recipe">Back</button></div></div>
 <div class="row" style="gap:6px;flex-wrap:wrap"><select id="rcpPack" class="sel" aria-label="Recipe pack"><option value="all">All packs</option>${PACKS.map(p=>`<option value="${p.id}">${esc(p.name)}</option>`).join('')}</select>
  <input id="rcpQ" class="inp" style="flex:1 1 160px" placeholder="Search: chip, sped-up, reverse, swing…" aria-label="Search recipes"><button class="btn" id="rcpFav" aria-pressed="false">★ Starred</button></div>
 <div id="rcpNow" class="mut"></div><div id="rcpList" role="list"></div>
 <span class="mut small">A recipe re-chops the sample and writes the 16-step pattern (locked steps stay). Speed uses pad Tune, so nothing is resampled. Your audio stays as you set it in step 1, and Back returns to the recipe before.</span>`;
const presetPanel=$('#presetRow')?.closest('.panel');(presetPanel?.parentElement||$('#v-edit')).insertBefore(box,presetPanel?presetPanel.nextSibling:null);
$('#rcpPack').value=RC.pack;
function matches(){const q=RC.q.toLowerCase().trim();return ALL.filter(r=>(RC.pack==='all'||r.pack===RC.pack)&&(!RC.fav||RC.favs.has(r.id))&&(!q||(r.name+' '+r.packName+' '+r.tags).toLowerCase().includes(q)));}
function rcpRender(){const m=matches(),cur=BYID[RC.now];
 $('#rcpNow').innerHTML=cur?`Now: <b>${esc(cur.name)}</b> · ${esc(cur.packName)} · ${esc(cur.tags)}`:`${m.length.toLocaleString()} recipes${RC.fav?' starred':''}${RC.pack!=='all'?' in '+esc(PACKS.find(p=>p.id===RC.pack).name):''}. Tap one to cook it.`;
 $('#rcpFav').classList.toggle('on',RC.fav);$('#rcpFav').setAttribute('aria-pressed',RC.fav);
 const show=m.slice(0,250);
 $('#rcpList').innerHTML=show.map(r=>`<div class="rcp${r.id===RC.now?' on':''}" role="listitem" tabindex="0" data-r="${r.id}"><button class="star${RC.favs.has(r.id)?' on':''}" data-star="${r.id}" aria-label="${RC.favs.has(r.id)?'Unstar':'Star'} ${esc(r.name)}">★</button>
  <span style="min-width:0"><div class="nm">${esc(r.name)}${RC.pack==='all'?` <span class="mut small">· ${esc(r.packName)}</span>`:''}</div><div class="tg">${esc(r.tags)}</div></span><span class="mut small">Cook →</span></div>`).join('')
  +(m.length>show.length?`<p class="mut small" style="padding:6px">Showing 250 of ${m.length.toLocaleString()}. Pick a pack or search to narrow it down.</p>`:'')
  +(!m.length?`<p class="mut small" style="padding:6px">${RC.fav?'No starred recipes yet. Tap ★ on a recipe you like.':'No recipes match that search.'}</p>`:'');}
$('#rcpPack').onchange=e=>{RC.pack=e.target.value;save();rcpRender();};
$('#rcpQ').addEventListener('input',e=>{RC.q=e.target.value;rcpRender();});
$('#rcpQ').addEventListener('keydown',e=>e.stopPropagation());
$('#rcpFav').onclick=()=>{RC.fav=!RC.fav;rcpRender();};
$('#rcpList').addEventListener('click',e=>{const s=e.target.closest('[data-star]');if(s){const id=s.dataset.star;RC.favs.has(id)?RC.favs.delete(id):RC.favs.add(id);save();rcpRender();return;}
 const row=e.target.closest('[data-r]');if(row)cook(BYID[row.dataset.r]);});
$('#rcpList').addEventListener('keydown',e=>{const row=e.target.closest('[data-r]');if(row&&(e.key==='Enter'||e.key===' ')){e.preventDefault();e.stopPropagation();cook(BYID[row.dataset.r]);}});
$('#rcpGo').onclick=()=>{const pool=(RC.fav&&RC.favs.size?ALL.filter(r=>RC.favs.has(r.id)):ALL).filter(r=>RC.pack==='all'||r.pack===RC.pack).filter(r=>r.id!==RC.now);
 if(!pool.length)return toast('No recipes to pick from. Choose another pack.',true);cook(pool[Math.floor(Math.random()*pool.length)]);};
$('#rcpBack').onclick=()=>{const h=RC.hist.pop();if(!h)return toast('No earlier recipe to go back to.');
 if(!S.cur||h.u.c.set!==S.cur.set){RC.hist=[];return toast('The audio changed after that recipe, so there is nothing to go back to. Your edit is kept.');}
 pushUndo(true);restoreAudio(h.u);restoreChops(h.u,true);RC.now=h.now;renderAll();rcpRender();};
rcpRender();
window.__recipes={ALL,PACKS,cook,BYID};
}
/* ===== RECIPES END ===== */
