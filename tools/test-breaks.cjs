// Browser test for the Breaks page. Needs Playwright with Chromium: node tools/test-breaks.cjs
const {chromium}=require('playwright'),path=require('path'),fs=require('fs'),os=require('os'),cp=require('child_process');
const url='file://'+path.resolve(__dirname,'../web/index.html');let bad=0;
const ok=(c,m,x='')=>{console.log((c?'ok   ':'FAIL ')+m,c?'':x);if(!c)bad++;};
(async()=>{const b=await chromium.launch({args:['--autoplay-policy=no-user-gesture-required']});const p=await b.newPage({viewport:{width:1400,height:1000},acceptDownloads:true});
const errs=[];p.on('pageerror',e=>errs.push(e.message));
// count what reaches the speakers' sources: every buffer source start
await p.addInitScript(()=>{window.__n={src:0,osc:0};for(const[C,k]of[[AudioBufferSourceNode,'src'],[OscillatorNode,'osc']]){const o=C.prototype.start;C.prototype.start=function(...a){if(!(this.context instanceof OfflineAudioContext))window.__n[k]++;return o.apply(this,a);};}});
await p.goto(url+'#breaks');const ev=(f,a)=>p.evaluate(f,a),B=()=>ev(()=>{const b=__brk.B,q=b.bank[b.slot];return{name:b.name,bpm:b.bpm,n:b.slices.length,a:b.a,b:b.b,len:q?.len,pre:q?.pre,steps:q?.steps,sel:b.sel,starts:b.slices.map(s=>s.start),slot:b.slot,range:b.range};});
const counts=async ms=>{await ev(()=>{__n.src=__n.osc=0;});await p.waitForTimeout(ms);return ev(()=>({...__n}));};
const built=async k=>{const n=await p.$eval(`#brkBuilt [data-k="${k}"]`,e=>e.firstChild.textContent.trim());await p.click(`#brkBuilt [data-k="${k}"]`);await p.waitForFunction(n=>document.querySelector('#brkName').textContent===n,n);};
await p.click('#tPlay');ok(/Load a break/.test(await p.textContent('#toast')),'play with nothing loaded says what to do');
await built(0);let s=await B();ok(s.n>=20&&s.len===32,'built-in break loads as 2 bars',JSON.stringify(s));ok(await p.inputValue('#tempo')==='102.00','with no sample loaded the song takes the break tempo');
// as played at its own tempo = the original audio
const cor=await ev(async()=>{const o=await __brk.renderPat(__brk.B.bank[0]),x=o.getChannelData(0),y=__brk.B.buf.getChannelData(0);let a=0,b=0,c=0;for(let i=0;i<Math.min(x.length,y.length);i++){a+=x[i]*y[i];b+=x[i]**2;c+=y[i]**2;}return a/Math.sqrt(b*c);});ok(cor>.97,'As played gives back the original break',cor);
// layering
await p.click('#brkDrums');await p.click('#brkPlay');let c1=await counts(1500);await p.click('#brkDrums');let c2=await counts(1500);ok(c1.src>4&&c1.osc===0&&c2.osc>3,'plays alone, and together with the drum machine',JSON.stringify([c1,c2]));
await p.click('[data-tab=drums]');let c3=await counts(400);ok(c3.src+c3.osc===0,'leaving the page stops the break',JSON.stringify(c3));
await p.click('#dPlay');c3=await counts(1500);const lv=await ev(()=>!!__brk.B.buf);ok(lv&&c3.src>6,'the Drum Machine page plays the break too');await p.click('#dPlay');await p.click('[data-tab=breaks]');
// every preset, both tempo modes, slower and faster songs
const pr=await ev(async()=>{const r=[],ids=[...document.querySelectorAll('#brkPresets button')].map(b=>b.dataset.p),T=document.querySelector('#tempo'),B=__brk.B;for(const t of [70,102,150]){T.value=t;T.onchange({target:T});for(const f of ['tape','keep'])for(const run of [false,true]){B.fit=f;B.run=run;for(const id of ids){const q=__brk.build(id),o=await __brk.renderPat(q),d=o.getChannelData(0);let e=0,k=0;for(const v of d){e+=v*v;k=Math.max(k,Math.abs(v));}const w=q.len*60/t/4;if(!(e/d.length>1e-4)||k>1||Math.abs(o.duration-w)>.001||q.steps.some(s=>s.p>=B.slices.length||s.e<s.p&&s.p>=0))r.push([id,t,f,run,e/d.length,k,o.duration]);}}}B.fit='tape';B.run=false;T.value=102;T.onchange({target:T});return r;});ok(!pr.length,'18 presets × 3 tempos × 4 modes make clean, exact-length loops',JSON.stringify(pr.slice(0,4)));
// editing
await p.click('#brkPresets [data-p=bap]');const v0=JSON.stringify((await B()).steps);await p.click('#brkPresets [data-p=bap]');ok(JSON.stringify((await B()).steps)!==v0,'tapping a preset again gives a variation');await p.click('#brkBack');ok(JSON.stringify((await B()).steps)===v0,'Back returns the last one');
await p.click('#brkPads [data-b="2"]');await p.click('#brkSteps [data-s="1"]');ok((await B()).steps[1].p===2,'place a slice on a step');
for(const[t,k,v]of[['roll','r',2],['rev','rv',true],['pitch','s',5],['soft','v',.45],['erase','p',-1]]){await p.click(`#brkTools [data-t=${t}]`);await p.click('#brkSteps [data-s="1"]');const q=(await B()).steps[1][k];ok(q===v,'step tool: '+t,q);}await p.click('#brkTools [data-t=place]');
await p.keyboard.press('x');ok((await B()).sel===1,'keyboard plays slices');
await p.click('#brkFlip');await p.click('#brkFill');ok((await B()).steps.slice(-4).every(x=>x.p>=0),'new flip and new fill');
for(const m of ['4','2','1','e16','e32','hits']){await p.click(`#brkModes [data-m="${m}"]`);const q=await B();ok({4:8,2:16,1:32,e16:16,e32:32}[m]===q.n||m==='hits'&&q.n>=20,'cut by '+m,q.n);}
// drag a cut, then add and remove one
const box=async()=>p.locator('#brkBox').boundingBox();let r=await box(),D=(await B()).b,q=await B();const x1=r.x+q.starts[2]/D*r.width;await p.mouse.move(x1,r.y+60);await p.mouse.down();await p.mouse.move(x1+12,r.y+60,{steps:4});await p.mouse.up();let q2=await B();ok(q2.n===q.n&&q2.starts[2]>q.starts[2]+.03,'drag a cut line');
r=await box();const xm=r.x+(q2.starts[8]+q2.starts[9])/2/D*r.width;await p.mouse.click(xm,r.y+80);ok((await B()).n===q.n+1,'manual: tap adds a cut');await p.waitForTimeout(500);await p.mouse.dblclick(xm,r.y+80);ok((await B()).n===q.n,'manual: double-tap removes it',(await B()).n);
await p.click('#brkModes [data-m=hits]');
// song: a 2-bar pattern takes two bars and carries on in the second
await p.click('#brkPresets [data-p=jungle]');await p.click('#brkSend');await p.click('[data-tab=sequencer]');const lane=await p.$$eval('#arrGrid select[data-lane=brk]',a=>a.map(x=>+x.value));ok(lane.join()===[0,0,...Array(14).fill(-1)].join(),'placed on two song bars',lane.join());
await p.click('#songPlay');let c4=await counts(1200);ok(c4.src>4,'song plays');await p.click('#songPlay');
// solo / mute
await ev(()=>document.querySelector('[data-grp=breaks][data-gms=s]').click());ok(await ev(()=>[...document.querySelectorAll('.grpms')][0].querySelectorAll('.off').length)===2,'solo breaks silences the other two');await ev(()=>document.querySelector('[data-grp=breaks][data-gms=s]').click());
// export
await p.click('[data-tab=export]');ok(/_Break\.xpm/.test(await p.textContent('#tree')),'export preview lists the break');const[dl]=await Promise.all([p.waitForEvent('download'),p.click('#expBtn')]);const dir=fs.mkdtempSync(path.join(os.tmpdir(),'brk-')),z=path.join(dir,'x.zip');await dl.saveAs(z);
const py=`import zipfile,sys,wave,io,struct,xml.dom.minidom as m
z=zipfile.ZipFile(sys.argv[1]);assert z.testzip() is None;n=z.namelist();b=[x for x in n if '_BRK_' in x];x=[x for x in n if x.endswith('_Break.xpm')][0];t=z.read(x).decode();m.parseString(t)
for w in b: assert '<SampleName>'+w.split('/')[-1][:-4]+'<' in t
assert t.count('<MuteGroup>1<')==len(b)
l=[x for x in n if 'Break_Loops/' in x];w=wave.open(io.BytesIO(z.read(l[0])));d=w.getnframes()/w.getframerate()
mids=[x for x in n if x.endswith('.mid') and 'Break_S' in x];assert all(z.read(q)[:4]==b'MThd' and len(z.read(q))>120 for q in mids)
print(len(b),len(l),round(d,3),len(mids))`;const out=cp.execFileSync('python3',['-I','-c',py,z]).toString().trim();ok(/^2\d 1 4\.706 2$/.test(out),'zip: slices, program, loop at the song tempo, 2 MIDI files',out);
// library sound → break, long file, tempo folding against a loaded sample
await p.click('[data-tab=find]');await p.click('#demoBtn');await p.waitForSelector('[data-act=break]');await p.click('[data-act=chop]');await p.waitForTimeout(300);await p.click('[data-tab=breaks]');const tp=+(await p.inputValue('#tempo'));await built(3);s=await B();ok(Math.abs(s.bpm-84)<.1&&+(await p.inputValue('#tempo'))===tp,'a 168 BPM break counts as 84 over a '+tp+' BPM song',s.bpm);
await p.click('#brkChops');await p.click('#brkPlay');const c5=await counts(1200);ok(c5.src>8,'layers with the chops');await p.click('#brkPlay');
await p.click('#brkStem');await p.waitForFunction(()=>/ drums$/.test(document.querySelector('#brkName').textContent),null,{timeout:20000});ok((await B()).n>4,'takes the drums from the loaded sample');
await ev(async()=>{const s=__brk.B.src,L=s.length,n=new AudioBuffer({numberOfChannels:1,length:L*4,sampleRate:s.sampleRate});for(let i=0;i<4;i++)n.copyToChannel(s.getChannelData(0),0,i*L);__brk.load({name:'Long',buf:n,bpm:92});__brk.render();});s=await B();ok(s.range&&s.b-s.a<6,'a long file starts on two bars and offers the picker',s.b-s.a);
r=await box();const tot=await ev(()=>__brk.B.src.duration);await p.mouse.move(r.x+r.width*.5,r.y+50);await p.mouse.down();await p.mouse.move(r.x+r.width*(.5+2.61/tot),r.y+50,{steps:5});await p.mouse.up();s=await B();ok(Math.abs(s.a-tot/2)<.3&&s.n>1,'drag picks another part',JSON.stringify([s.a,s.b,tot]));
// phone width, controller page order
await p.setViewportSize({width:390,height:844});ok(await ev(()=>document.documentElement.scrollWidth)<=390,'no sideways scroll on a phone');
for(const t of ['find','edit','drums','breaks','sequencer','export']){await p.click(`[data-tab=${t}]`);const w=await ev(()=>document.documentElement.scrollWidth);ok(w<=390,'phone: '+t+' fits',w);}
await p.goto(url+'?hh=1');await p.waitForTimeout(300);ok(await ev(()=>document.body.classList.contains('hh')),'compact handheld layout still starts');
ok(!errs.length,'no script errors',errs.join(' | '));await b.close();console.log(bad?bad+' failed':'all passed');process.exit(bad?1:0);})().catch(e=>{console.error(e);process.exit(1);});
