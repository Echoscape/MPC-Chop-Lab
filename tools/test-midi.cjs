// Browser test: the export's MIDI holds what the Chop, Drum Machine, Breaks and Song pages play. Needs Playwright with Chromium: node tools/test-midi.cjs
const {chromium}=require('playwright'),path=require('path'),fs=require('fs'),os=require('os'),cp=require('child_process');
const url='file://'+path.resolve(__dirname,'../web/index.html');let bad=0;
const ok=(c,m,x='')=>{console.log((c?'ok   ':'FAIL ')+m,c?'':x);if(!c)bad++;};
// a small reader of its own, so the app's writer is not checked against itself
function readMidi(u){let p=0;const u32=()=>{const v=u.readUInt32BE(p);p+=4;return v;},vl=()=>{let v=0,b;do{b=u[p++];v=v<<7|b&127;}while(b&128);return v;};
 if(u.toString('latin1',0,4)!=='MThd')throw Error('not MIDI');p=8;const fmt=u.readUInt16BE(8),n=u.readUInt16BE(10),ppq=u.readUInt16BE(12);p=14;const tracks=[];let tempo=0;
 for(let i=0;i<n;i++){if(u.toString('latin1',p,p+4)!=='MTrk')throw Error('no MTrk');p+=4;const size=u32(),stop=p+size,tr={name:'',notes:[],end:-1};const on={};let t=0;
  while(p<stop){t+=vl();const s=u[p++];if(s===255){const k=u[p++],l=vl();if(k===3)tr.name=u.toString('latin1',p,p+l);if(k===0x51)tempo=6e7/u.readUIntBE(p,3);if(k===0x2F)tr.end=t;p+=l;}
   else{const k=u[p++],v=u[p++];if(s===0x90&&v){if(on[k])throw Error('note '+k+' starts twice at '+t);on[k]={t,n:k,v};tr.notes.push(on[k]);}else if(s===0x80||s===0x90){if(!on[k])throw Error('stray note-off');on[k].d=t-on[k].t;delete on[k];}else throw Error('event '+s);}}
  if(Object.keys(on).length)throw Error('hanging note');if(p!==stop)throw Error('track length');if(i)tracks.push(tr);}
 return{fmt,ppq,tempo,tracks};}
const key=a=>a.map(x=>x.t+':'+x.n).sort().join(' ');
(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1400,height:1000},acceptDownloads:true});p.setDefaultTimeout(6000);const errs=[];p.on('pageerror',e=>errs.push(e.message));
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'mid-'));let nz=0;
async function exp(){await p.click('[data-tab=export]');const tree=await p.textContent('#tree'),sum=await p.textContent('#expSummary');const[dl]=await Promise.all([p.waitForEvent('download'),p.click('#expBtn')]);const z=path.join(dir,'x'+nz+'.zip'),d=path.join(dir,'x'+nz++);await dl.saveAs(z);
 cp.execFileSync('python3',['-I','-c','import zipfile,sys;zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])',z,d]);const m={},all=fs.readdirSync(d,{recursive:true}).map(String);for(const f of all)if(f.endsWith('.mid'))m[path.basename(f,'.mid')]=readMidi(fs.readFileSync(path.join(d,f)));
 const xp=s=>{const f=all.find(x=>x.endsWith(s));return f?fs.readFileSync(path.join(d,f),'utf8'):'';};return{m,tree,sum,xp};}
const swing=async v=>{await p.click('[data-tab=drums]');await p.fill('#swing',String(v));};
// what the pages show: chop steps by pad name and roll, drum steps by lit button and roll
const chops=()=>p.$$eval('#steps button',a=>a.map(x=>{const m=/^C(\d+)(?: ×(\d))?/.exec(x.textContent);return m?{n:35+ +m[1],r:+(m[2]||1)}:null;}));
const drums=()=>p.$$eval('#dgrid button[data-c]',a=>a.filter(x=>x.style.background).map(x=>({c:+x.dataset.c,n:36+ +x.dataset.r,r:+((/(\d)/.exec(x.textContent)||[])[1]||1)})));
const at=(c,sw)=>c*24+(c%2?Math.round((sw/100-.5)*48):0);
const cExp=(s,sw,off=0)=>s.flatMap((x,c)=>x?Array.from({length:x.r},(_,k)=>({t:off+at(c,sw)+k*24/x.r,n:x.n})):[]).filter(x=>x.t<off+384);
const dExp=(s,sw,off=0)=>s.flatMap(x=>Array.from({length:x.r},(_,k)=>({t:off+at(x.c,sw)+k*24/x.r,n:x.n})));
await p.goto(url+'#find');await p.waitForTimeout(200);
// drums only
await swing(50);await p.click('#dgrid button[data-r="0"][data-c="5"]');const d0=await drums();let x=await exp();
ok(x.m.Song&&x.m.Drums_P1,'drum patterns are written with no sample loaded',Object.keys(x.m).join());
if(!x.m.Song){console.log(x.tree,x.sum);await b.close();process.exit(1);}
ok(key(x.m.Drums_P1.tracks[0].notes)===key(dExp(d0,50)),'Drums_P1 = the lit steps',key(x.m.Drums_P1.tracks[0].notes));
ok(!Object.keys(x.m).some(k=>/^Chops/.test(k)),'no empty chop files');
// chops, second pattern slots, a drum roll, swing
await p.click('[data-tab=find]');await p.click('#demoBtn');await p.click('[data-act=chop]');await p.click('#audNext');await p.waitForTimeout(300);
if(!(await chops()).some(Boolean)){for(const i of [0,3,6,9,15])await p.click(`#steps [data-s="${i}"]`);}
await p.click('[data-feel=ratchet]');const c1=await chops();
await swing(62);await p.click('#dgrid button[data-r="0"][data-c="0"]',{modifiers:(await drums()).some(q=>q.c===0&&q.n===36)?['Shift']:[]});const d1=await drums();
await p.click('#drumSlots [data-i="2"]');for(const[r,c]of[[1,4],[1,12],[8,15]])await p.click(`#dgrid button[data-r="${r}"][data-c="${c}"]`);const d3=await drums();
x=await exp();const m=x.m,tr=(f,i=0)=>m[f].tracks[i];
ok(c1.some(q=>q&&q.r>1)&&c1.filter(Boolean).length>=4,'test has chop steps and a roll',JSON.stringify(c1));
ok(key(tr('Chops_P1').notes)===key(cExp(c1,62)),'Chops_P1 = the chop steps, rolls and swing',key(tr('Chops_P1').notes)+' / '+key(cExp(c1,62)));
ok(d1.some(q=>q.r>1)&&key(tr('Drums_P1').notes)===key(dExp(d1,62)),'Drums_P1 with a roll and swing',key(tr('Drums_P1').notes)+' / '+key(dExp(d1,62)));
ok(m.Drums_P3&&key(tr('Drums_P3').notes)===key(dExp(d3,62))&&!m.Drums_P2,'only patterns with notes get a file',Object.keys(m).join());
ok(['Chops_P1','Drums_P1','Drums_P3'].every(f=>tr(f).end===384),'a pattern is exactly one bar long');
const used=new Set(tr('Chops_P1').notes.map(n=>n.n)),xp=x.xp('_Chops.xpm');ok([...used].every(n=>new RegExp(`<Instrument number="${n-35}">[\\s\\S]*?<Active>(True|False)`).exec(xp)[1]==='True'),'every chop note has a filled pad in the program');
ok(/<MuteGroup>1</.test(xp),'Mono chops cut each other off in the program too');
// song: default is chops on bars 1-4, drums on 1-8; put drum pattern 3 on bar 6
await p.click('[data-tab=sequencer]');await p.selectOption('#arrGrid select[data-bar="5"][data-lane=drum]','2');x=await exp();const s=x.m.Song;
const cs=[0,1,2,3].flatMap(k=>cExp(c1,62,k*384)),ds=[0,1,2,3,4,5,6,7].flatMap(k=>dExp(k===5?d3:d1,62,k*384));
ok(s.fmt===1&&s.ppq===96&&s.tracks.map(t=>t.name).join()==='Chops,Drum Machine','Song.mid: track 1 chops, track 2 drums');
ok(key(s.tracks[0].notes)===key(cs),'song chops follow the bars, rolls included',key(s.tracks[0].notes));ok(key(s.tracks[1].notes)===key(ds),'song drums follow the bars');
ok(s.tracks.every(t=>t.end===8*384),'song ends after the last filled bar',s.tracks.map(t=>t.end).join());
const bpm=+(await p.inputValue('#tempo'));ok(Math.abs(s.tempo-bpm)<.01,'tempo is written',s.tempo);
ok(/Chops_P1\.mid/.test(x.tree)&&/Drums_P3\.mid/.test(x.tree)&&/Song\.mid/.test(x.tree),'preview lists the files',x.tree);ok(/3 patterns/.test(x.sum),'summary counts the patterns',x.sum);
// poly, and breaks in time with the swung drums
await p.click('[data-tab=edit]');await p.click('[data-sub=chop]');await p.click('[data-poly="4"]');await p.click('[data-tab=breaks]');await p.click('#brkBuilt [data-k="0"]');await p.waitForFunction(()=>window.__brk.B.slices.length>4);
await p.evaluate(()=>{const q=__brk.B.bank[0];q.steps.forEach((t,i)=>{Object.assign(t,{p:i%4===1?1:-1,e:i%4===1?1:-1,o:0,r:1});});});await p.click('#brkSend');x=await exp();
ok(!/<MuteGroup>1</.test(x.xp('_Chops.xpm')),'4 voices: chops ring over each other in the program');
const bk=x.m.Break_P1.tracks[0];ok(bk.notes.length===8&&bk.notes.every(n=>n.t%96===24+6)&&bk.end===768,'breaks swing with the drums',JSON.stringify(bk.notes.map(n=>n.t))+bk.end);
ok(x.m.Break_Song.tracks[0].end===x.m.Song.tracks[0].end,'break song and song are the same length',x.m.Break_Song.tracks[0].end+' '+x.m.Song.tracks[0].end);
await p.click('#xMidi');x=await exp();ok(!Object.keys(x.m).length,'MIDI switched off writes none');
ok(!errs.length,'no script errors',errs.join(' | '));await b.close();console.log(bad?bad+' failed':'all passed');process.exit(bad?1:0);})().catch(e=>{console.error(e);process.exit(1);});
