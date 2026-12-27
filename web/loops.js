/* ===== LOOPS BEGIN =====
   Loop sources: the desktop app's built-in loop browser (Looperman, Freesound: sign in, download as usual, the loop lands
   in the library) and Freesound search through its official API with the user's own key. Every loop keeps its credit
   (title, maker, page, licence); the export writes CREDITS.txt. Source of truth: web/loops.js, copied into index.html
   by tools/inject-handheld.py. */
{
const DESK=window.chopLabDesktop||null, HAS_BROWSER=!!(DESK&&DESK.openLoops);
const st=document.createElement('style');st.textContent=`
.lsrc{display:flex;flex-direction:column;gap:10px}
.fsrow{display:grid;grid-template-columns:40px minmax(0,1fr) auto auto;gap:8px;align-items:center;padding:6px 4px;border-bottom:1px solid #22242B}
.fsrow .nm{white-space:nowrap;overflow:hidden;text-overflow:ellipsis;font-weight:500}.fsrow .sub{font-size:12px;color:var(--mut);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.lic{font:700 10px 'JetBrains Mono',monospace;padding:2px 6px;border-radius:6px;background:#2A3A30;color:var(--gr);margin-left:6px}.lic.nc{background:#3A3420;color:#F5C451}
#fsList{max-height:420px;overflow:auto}
.credit{font-size:12px;color:var(--mut);margin:0}`;document.head.appendChild(st);

/* ---------- credits ---------- */
function licName(l){l=String(l||'');if(!l)return '';if(/zero|cc0|creative commons 0/i.test(l))return 'CC0';if(/sampling/i.test(l))return 'Sampling+';
 const nc=/by-nc|noncommercial|non-commercial/i.test(l);if(/\/by|attribution/i.test(l))return nc?'CC BY-NC':'CC BY';return l.replace(/^https?:\/\//,'');}
function creditLine(c){if(!c)return '';const lic=licName(c.license);
 return `"${c.title||'Untitled'}"${c.author?' by '+c.author:''} · ${c.site}${c.url?' · '+c.url:''}${lic?' · '+lic:''}`;}
function creditText(){const c=S.cur&&S.cur.credit;if(!c)return '';const lic=licName(c.license);
 let t=`Credits for ${S.cur.name}\n\n${creditLine(c)}\n`;
 if(c.site==='Looperman')t+=`\nLooperman: you can use the loop in your tracks, but you can't claim copyright on the loop itself.\nWhen you post a track that uses it (YouTube, SoundCloud and so on), say in the description that it uses content from looperman.com.\n`;
 if(lic==='CC BY')t+=`\nLicence CC BY: credit the maker as above wherever you publish the track.\n`;
 if(lic==='CC BY-NC')t+=`\nLicence CC BY-NC: credit the maker, and no commercial use (no selling or monetising the track) without the maker's permission.\n`;
 if(lic==='CC0')t+=`\nLicence CC0: no credit required (it's still kind to give one).\n`;
 return t;}
window.__loops={licName,creditLine,creditText};

/* ---------- panel on the Find page ---------- */
const box=document.createElement('div');box.className='panel lsrc';box.id='loopSrc';
box.innerHTML=`<span class="lbl">Loop sources</span>
 ${HAS_BROWSER?`<div class="row"><button class="cta" data-lb="https://www.looperman.com/loops">Browse Looperman</button><button class="btn" data-lb="https://freesound.org/search/?q=loop">Browse Freesound</button></div>
 <p class="mut small" style="margin:0">Opens the site in Chop Lab's own browser. Sign in and download as usual: each loop lands in your library, credit included.</p>`
 :`<p class="mut small" style="margin:0">In the desktop app, Looperman and Freesound open in a built-in browser and downloads land in your library. Here, download on the site and import the file.</p>`}
 </div>`;
const sitesLbl=[...document.querySelectorAll('#v-find .lbl')].find(e=>/Sample sites/i.test(e.textContent));
(sitesLbl?sitesLbl.parentElement:document.querySelector('#v-find')).insertBefore(box,sitesLbl||null);
const fsBox=document.createElement('div');fsBox.className='panel stack';fsBox.id='fsPanel';fsBox.innerHTML=`<div class="row"><h2>Search Freesound</h2><span class="mut small">Free sounds with clear licences · search by words and BPM</span></div>
  <div id="fsKeyRow" class="stack" style="gap:6px"><p class="mut small" style="margin:0">Free key: sign in to Freesound, <a href="https://freesound.org/apiv2/apply" target="_blank" rel="noopener">apply for an API key</a>, and paste the "Client secret/Api key" here.</p>
   <div class="row"><input id="fsKey" class="inp" style="flex:1" placeholder="Freesound API key" aria-label="Freesound API key" autocomplete="off"><button class="btn" id="fsKeySave">Save</button></div></div>
  <div id="fsSearch" class="stack hidden" style="gap:6px">
   <div class="row"><input id="fsQ" class="inp" style="flex:1 1 160px" placeholder="e.g. rhodes, vocal chop, trap hats" aria-label="Search Freesound"><button class="cta" id="fsGo">Search</button></div>
   <div class="row small"><label class="row" style="gap:4px">BPM <input id="fsBpm1" class="inp mono" type="number" min="40" max="300" style="width:76px" placeholder="min"> – <input id="fsBpm2" class="inp mono" type="number" min="40" max="300" style="width:76px" placeholder="max"></label>
    <button class="btn on" id="fsLoops" aria-pressed="true"><span class="sw"><i></i></span>Loops only</button><button class="btn" id="fsKeyEdit" style="margin-left:auto">Key</button></div>
   <div id="fsList"></div>
   <p class="mut small" style="margin:0">Add brings in Freesound's preview (MP3). For the original file, open the page${HAS_BROWSER?' in the loop browser':''} and download it.</p>`;
const libPanel=$('#libList').closest('.panel');libPanel.parentElement.insertBefore(fsBox,libPanel);
box.addEventListener('click',e=>{const b=e.target.closest('[data-lb]');if(b)DESK.openLoops(b.dataset.lb);});
// the Looperman / Freesound links in "Sample sites" open in the loop browser too
document.addEventListener('click',e=>{if(!HAS_BROWSER)return;const a=e.target.closest('a[href]');if(!a)return;
 if(/^https:\/\/(www\.)?(looperman\.com|freesound\.org)\//.test(a.href)&&!/apiv2\/apply/.test(a.href)){e.preventDefault();DESK.openLoops(a.href);}},true);

/* ---------- loops arriving from the loop browser ---------- */
async function addLoop(name,bytes,credit,src){const u8=bytes instanceof Uint8Array?bytes:new Uint8Array(bytes);
 const buf=await ac().decodeAudioData(u8.buffer.slice(u8.byteOffset,u8.byteOffset+u8.byteLength));
 const it=await addToLib(name.replace(/\.[^.]+$/,''),buf,src||credit?.site||'Web');it.credit=credit||null;renderLib();return it;}
if(DESK&&DESK.onLoop)DESK.onLoop(async f=>{try{await addLoop(f.name,f.bytes,f.credit,f.credit?.site);}catch(e){toast("Couldn't read "+f.name+'. Try WAV or MP3.',true);}});
window.__addLoop=addLoop;

/* ---------- Freesound search (official API, user's key) ---------- */
let fsKey='';try{fsKey=localStorage.getItem('cl-fskey')||'';}catch(e){}
function fsShow(){$('#fsKeyRow').classList.toggle('hidden',!!fsKey);$('#fsSearch').classList.toggle('hidden',!fsKey);$('#fsKey').value=fsKey;}
$('#fsKeySave').onclick=()=>{fsKey=$('#fsKey').value.trim();try{localStorage.setItem('cl-fskey',fsKey);}catch(e){}fsShow();if(fsKey)$('#fsQ').focus();};
$('#fsKeyEdit').onclick=()=>{$('#fsKeyRow').classList.remove('hidden');};
$('#fsLoops').onclick=e=>{const b=e.currentTarget;b.classList.toggle('on');b.setAttribute('aria-pressed',b.classList.contains('on'));};
async function fsGet(apiPath,params){
 if(DESK&&DESK.freesound){const r=await DESK.freesound(apiPath,params,fsKey);return r;}
 const u=new URL('https://freesound.org'+apiPath);for(const[k,v]of Object.entries(params))u.searchParams.set(k,v);u.searchParams.set('token',fsKey);
 const r=await fetch(u);let json=null;try{json=await r.json();}catch(e){}return{status:r.status,json};}
async function fsBytes(url){if(DESK&&DESK.freesoundBytes)return await DESK.freesoundBytes(url);const r=await fetch(url);if(!r.ok)throw new Error('HTTP '+r.status);return new Uint8Array(await r.arrayBuffer());}
let fsRes=[],fsAudio=null,fsPlaying=null;
async function fsSearch(){const q=$('#fsQ').value.trim();const f=[];if($('#fsLoops').classList.contains('on'))f.push('tag:loop');
 const b1=+$('#fsBpm1').value||0,b2=+$('#fsBpm2').value||0;if(b1||b2)f.push(`bpm:[${b1||40} TO ${b2||300}]`);
 $('#fsList').innerHTML='<p class="mut small">Searching…</p>';
 try{const r=await fsGet('/apiv2/search/',{query:q,filter:f.join(' '),fields:'id,name,username,license,previews,duration,bpm,url',page_size:30});
  if(r.status===401){$('#fsList').innerHTML='<p class="small" style="color:var(--rd)">Freesound didn\'t accept the API key. Check it under Key.</p>';return;}
  if(r.status!==200||!r.json){$('#fsList').innerHTML='<p class="small" style="color:var(--rd)">Freesound search failed (HTTP '+r.status+'). Try again in a moment.</p>';return;}
  fsRes=r.json.results||[];fsRender();}
 catch(e){$('#fsList').innerHTML='<p class="small" style="color:var(--rd)">Couldn\'t reach Freesound. Check your connection.</p>';}}
function fsRender(){if(!fsRes.length){$('#fsList').innerHTML='<p class="mut small">No sounds found. Try other words, or turn off Loops only.</p>';return;}
 $('#fsList').innerHTML=fsRes.map((s,i)=>{const lic=licName(s.license);return `<div class="fsrow" data-i="${i}"><button class="ib" data-fs="play" aria-label="Preview ${esc(s.name)}" style="width:40px;height:40px">${fsPlaying===i?'■':'▶'}</button>
  <span style="min-width:0"><div class="nm">${esc(s.name)}<span class="lic${/NC/.test(lic)?' nc':''}">${esc(lic)}</span></div><div class="sub">${esc(s.username)} · ${fmtT(s.duration||0)}${s.bpm?' · '+Math.round(s.bpm)+' BPM':''}</div></span>
  <button class="btn" data-fs="page" aria-label="Open the page for ${esc(s.name)}">Page ↗</button><button class="btn" data-fs="add" style="color:var(--cy)">Add</button></div>`;}).join('');}
$('#fsGo').onclick=fsSearch;$('#fsQ').addEventListener('keydown',e=>{if(e.key==='Enter'){e.preventDefault();e.stopPropagation();fsSearch();}});
$('#fsList').addEventListener('click',async e=>{const b=e.target.closest('[data-fs]');if(!b)return;const i=+b.closest('.fsrow').dataset.i,s=fsRes[i];if(!s)return;
 const page=s.url||`https://freesound.org/people/${encodeURIComponent(s.username)}/sounds/${s.id}/`;
 if(b.dataset.fs==='play'){if(fsAudio){fsAudio.pause();fsAudio=null;}if(fsPlaying===i){fsPlaying=null;fsRender();return;}
  fsAudio=new Audio(s.previews?.['preview-lq-mp3']||s.previews?.['preview-hq-mp3']);fsAudio.play().catch(()=>{});fsPlaying=i;fsAudio.onended=()=>{fsPlaying=null;fsRender();};fsRender();}
 else if(b.dataset.fs==='page'){if(HAS_BROWSER)DESK.openLoops(page);else window.open(page,'_blank','noopener');}
 else{b.disabled=true;b.textContent='Adding…';
  try{const bytes=await fsBytes(s.previews['preview-hq-mp3']);await addLoop(s.name,bytes,{site:'Freesound',title:s.name,author:s.username,url:page,license:s.license},'Freesound');b.textContent='Added';}
  catch(err){b.disabled=false;b.textContent='Add';toast(HAS_BROWSER?'Couldn\'t download that preview. Open the page and download it instead.':'Your browser blocked the download. Open the page, download the sound and import it, or use the desktop app.',true);}}});
fsShow();

/* ---------- credit on the Export page ---------- */
const expBtn=$('#expBtn');
if(expBtn){expBtn.insertAdjacentHTML('beforebegin',`<div id="credRow" class="stack hidden" style="gap:6px;background:var(--bg);border-radius:10px;padding:12px"><div class="row"><span class="lbl">Loop credit</span><button class="btn" id="credCopy" style="margin-left:auto">Copy credit</button></div><p class="credit" id="credLine"></p><span class="mut small">CREDITS.txt goes into the export with this line and what the licence asks of you.</span></div>`);
 $('#credCopy').onclick=()=>{navigator.clipboard?.writeText(creditLine(S.cur?.credit)).then(()=>toast('Credit copied. Paste it into your upload description.'),()=>toast('Copy failed. Select the line and copy it.',true));};}
function credShow(){const c=S.cur&&S.cur.credit;const r=$('#credRow');if(!r)return;r.classList.toggle('hidden',!c);if(c)$('#credLine').textContent=creditLine(c);}
$('#tabs').addEventListener('click',()=>setTimeout(credShow,0));window.addEventListener('hashchange',()=>setTimeout(credShow,0));
}
/* ===== LOOPS END ===== */
