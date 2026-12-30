/* ===== BREAKS BEGIN =====
   Breaks: the third channel. Load a drum break, cut it into slices, and play them back from a 1, 2 or 4 bar step pattern
   that runs with the drum machine and the chops. Each slice is heard as a kick, snare, hat or other, so the presets work
   on any break. The page markup and the transport, song and export hooks are in index.html (window.__brk).
   Source of truth: web/breaks.js, copied into index.html by tools/inject-handheld.py. */
{
const ROLE={K:['Kick','#FF4FB0'],S:['Snare','#4FD6FF'],H:['Hat','#F5C451'],X:['Other','#7BE495']},MAXS=64,LONG=20;
const BMODES=[['hits','Hits'],['4','Beats'],['2','1/8'],['1','1/16'],['e16','16 equal'],['e32','32 equal'],['manual','Manual']];
const B={src:null,name:'',credit:null,a:0,b:0,buf:null,flux:null,bpm:0,fileBpm:0,mode:'hits',sens:.7,markers:[],slices:[],sel:0,page:0,
 bank:Array(8).fill(null),slot:0,hist:[],tool:'place',range:false,withDrums:true,withChops:false,
 fit:'tape',run:false,pitch:0,gate:1,groove:1,lo:20,hi:20000,drive:0,vol:.9};
const need=()=>{if(B.buf)return true;toast('Load a break first: import one, pick one from your library, or tap a built-in break.',true);return false;};
const stepDur=()=>60/B.bpm/4, curPat=()=>B.bank[B.slot], rest=()=>({p:-1,e:-1,r:1,rv:false,s:0,v:1,o:0});
const clampN=(v,a,b)=>Math.max(a,Math.min(b,v));

/* ---------- presets: one token per step ----------
   K S H X = kick, snare, hat, other (small letter: quiet) · o = whatever the break plays there · . = let the last one ring
   then, in this order: 2-4 = roll, r = reversed, +7 / -5 = pitch */
const BPRE=[
 ['played','As played','The break the way it was recorded'],
 ['bap','Boom bap','K . H . S . H K . K H . S . H .'],
 ['dusty','Dusty shuffle','K . h s S . h K s K . h S . h s'],
 ['funk','Funk pocket','K . K h S . h s . s K . S . h s'],
 ['jungle','Jungle roll','K . K . S . s S . s K . S . s K  K . K . S . s S . s K2 . S s S2 S2'],
 ['dnb','Two-step D&B','K . H . S . H . . h K . S . H h'],
 ['garage','UK garage','K . H . S . . H . h K . S . H h'],
 ['jersey','Jersey club','K . h . S . h . K . h K S . K .'],
 ['foot','Footwork','K . K2 . K . S . K . K2 . S . K4 .'],
 ['trap','Trap halftime','K . H H2 H . H . S . H2 . K . H3 .'],
 ['drill','Drill','K . H . . H S . . H . K . . S2 H'],
 ['plug','PlugnB bounce','K . H . S . H2 K . K H . S . H s'],
 ['slush','Slushwave','K-5 . . . . . H-5 . S-5 . . . . . Hr-5 .'],
 ['hyper','Hyperpop stutter','K2 . S+7 . K4 . S . H+12 H+12 K . S2 . S4+12 .'],
 ['kpop','K-pop drive','K . H . S . H . K K H . S . S2 K'],
 ['pull','Reverse pull','K . Hr . S . Kr K . K Sr . S . Sr .'],
 ['fill','Break + fill','o o o o o o o o o o o o S2 S2 S4 S4'],
 ['drop','Break, then dropout','o o o o o o o o o o o o o o o o  o o o o o o o o K . . . . . Sr .']];

/* ---------- built-in breaks: played by the app's own drum synth, digits are loudness ---------- */
const BI=[
 {n:'Porch Funk',bpm:102,p:[-2,-1,-2],r:{0:'9.7...4..79.....9.7....4.7.9..3.',1:'....9..3.2..9..2....9..3.2..9.35',3:'7.5.7.5.7.5.7...7.5.7.5.7.5.7.5.',2:'..............6.................'}},
 {n:'Basement Shuffle',bpm:90,p:[-4,-3,-4],r:{0:'9..5...6..8.....9..5...6..8..5..',1:'....9..2....9..3....9..2.2..9..3',3:'6.426.426.426.4.6.426.426.426.42'}},
 {n:'Alley Cat',bpm:112,p:[0,-2,-1],r:{0:'9..7..9...7..7..9..7..9...7.....',1:'....9.2..2..9.......9.2..2..9.45',6:'7...5...7...5...7...5...7...5...',8:'..3...3...3...3...3...3...3...3.'}},
 {n:'Rolling Smoke',bpm:168,p:[1,2,0],r:{0:'9.8.......87....9.8.......8.....',1:'....9..3.3..9..3.3..9..3.3....9.',6:'7.5.7.5.7.5.7.5.7.5.7.5.7.5.7.5.'}},
 {n:'Cold Corner',bpm:142,p:[-3,-1,2],r:{0:'9.....7....7....9.....7.....7...',1:'......9.......9.......9.......94',3:'7..5..7.5..5..7.7..5..7.5..5.755'}},
 {n:'Neon Rush',bpm:160,p:[3,5,4],r:{0:'9...9...9...9.7.9...9...9..79.7.',4:'....9.......9.......9.......9.6.',3:'..7.557...7.557...7.557...7.5575',2:'..............7...............7.'}},
 {n:'Plaza Haze',bpm:76,p:[-6,-6,-5],r:{0:'9.........7.....9......5..7.....',1:'........9...............9......3',3:'5...4...5...4...5...4...5...4.3.',2:'....4...........4...........4...'}},
 {n:'Rink Bounce',bpm:124,p:[0,1,1],r:{0:'9...9...9...9...9...9...9..79...',4:'....8.......8.......8.......8..5',3:'5.5.5.5.5.5.5.5.5.5.5.5.5.5.5555',2:'..7...7...7...7...7...7...7...7.'}}];
async function builtIn(k){const d=BI[k],sr=44100,st=60/d.bpm/4,oc=new OfflineAudioContext(2,Math.round(32*st*sr),sr),bus=oc.createGain(),glue=oc.createWaveShaper(),out=oc.createGain(),room=oc.createConvolver(),wet=oc.createGain();
 const ir=newBuf(2,Math.floor(sr*.28),sr);for(let c=0;c<2;c++){const x=ir.getChannelData(c);for(let i=0;i<x.length;i++)x[i]=(Math.random()*2-1)*Math.pow(1-i/x.length,5);}
 room.buffer=ir;room.normalize=true;wet.gain.value=.35;bus.gain.value=.62;glue.curve=satCurve('tape',1.8);out.gain.value=.8;bus.connect(glue);bus.connect(room).connect(wet).connect(glue);glue.connect(out).connect(oc.destination);
 // the synth reads the user's kit from S.drums: lend it a plain one while the notes are laid down
 const kit=S.drums,hats=hatNodes.splice(0);S.drums={...kit,snd:[0,0,1,0,2,0,0,0,0],pitch:[d.p[0],d.p[1],d.p[2],d.p[2],d.p[1],0,d.p[2],0,0],lvl:Array(9).fill(1),own:Array.from({length:9},()=>[]),fx:Array.from({length:9},()=>[])};
 try{for(const [row,s] of Object.entries(d.r))[...s].forEach((ch,i)=>{if(ch==='.')return;const late=i%2?.1*st:0,hum=i%4?(((i*7+row*3)%5)-2)*.0012:0;drumVoice(+row,Math.max(0,i*st+late+hum),oc,bus,(+ch/9)**1.6*(row==='6'?.25:row==='3'?.7:1));});}
 finally{S.drums=kit;hatNodes.length=0;hatNodes.push(...hats);}
 const buf=await oc.startRendering();setBreak({name:d.n,buf,bpm:d.bpm,src:'Built in'});}

/* ---------- loading and choosing the part to use ---------- */
function firstHit(buf){const x=mono(buf),n=Math.floor(buf.sampleRate*.002);let pk=0;for(const v of x)pk=Math.max(pk,Math.abs(v));for(let i=0;i<x.length;i++)if(Math.abs(x[i])>pk*.06)return Math.max(0,i-n)/buf.sampleRate;return 0;}
// count the break in the octave nearest the song: a 170 BPM break over a 92 BPM song counts as 85
function foldBpm(b){while(S.tempo/b>1.43)b*=2;while(S.tempo/b<.7)b/=2;return b;}
function setBreak(it){B.src=it.buf;B.name=it.name;B.credit=it.credit||null;B.fileBpm=it.bpm;
 if(!S.cur){S.tempo=it.bpm;$('#tempo').value=S.tempo.toFixed(2);}
 B.bpm=foldBpm(it.bpm);const t0=firstHit(it.buf),long=it.buf.duration>LONG,bar=240/it.bpm;
 B.a=t0>.03?t0:0;B.b=it.buf.duration;
 if(long)B.b=Math.min(B.b,B.a+2*bar);
 B.range=long;B.sel=0;B.page=0;B.hist=[];cutRegion(true);
 toast(B.name+' · '+(Math.round(it.bpm*10)/10)+' BPM · '+B.slices.length+' slices'+(long?' from the first two bars. Drag on the waveform to pick another part.':''));}
function cutRegion(fresh){const w=B.b-B.a<B.src.duration-.001;B.buf=w?sliceBuf(B.src,B.a,B.b):B.src;B.flux=spectralFlux(B.buf);cacheB.clear();stopBrk();
 if(B.mode==='manual')B.markers=[0];recut(fresh);}
// a dragged range is usually whole bars: let its length set the tempo when it is close to that
function snapBpm(){const d=B.b-B.a;for(const bars of [.5,1,2,4,8]){const c=240*bars/d;if(Math.abs(c-B.bpm)/B.bpm<.06){B.bpm=c;return;}}}
async function loadFiles(files){let last=null;for(const f of files){try{last=await addToLib(f.name.replace(/\.[^.]+$/,''),await decodeFile(f),'Break');}catch(e){toast("Couldn't read "+f.name+'. Try WAV or MP3.',true);}}if(last){setBreak(last);renderBrk();}}

/* ---------- cutting ---------- */
// the detector works in 12 ms frames; move each cut to just before the hit really starts
function tighten(t,x,sr){const n=Math.floor(sr*.001),a=Math.max(0,Math.floor((t-.012)*sr)),env=[];for(let i=a;i+n<x.length&&env.length<52;i+=n){let m=0;for(let j=i;j<i+n;j++)m=Math.max(m,Math.abs(x[j]));env.push(m);}
 if(!env.length)return t;let rise=0,at=-1;for(let i=1;i<env.length;i++){const lo=Math.min(env[i-1],env[Math.max(0,i-3)]),d=env[i]-lo;if(d>rise){rise=d;at=i;}}
 if(at<0)return t;while(at>1&&env[at-1]>env[Math.max(0,at-4)]+rise*.25)at--;return Math.max(0,(a+(at-1)*n)/sr);}
function hitTimes(sens){const x=mono(B.buf),sr=B.buf.sampleRate,out=[0];for(const t of onsets(B.flux.flux,B.flux.fps,sens)){const q=tighten(t,x,sr);if(q-out[out.length-1]>.045&&q<B.buf.duration-.03)out.push(q);}return out;}
function recut(fresh){const D=B.buf.duration;let m=[];
 if(B.mode==='hits')m=hitTimes(B.sens);
 else if(B.mode==='manual')m=B.markers.filter(t=>t<D-.01);
 else if(B.mode[0]==='e'){const n=+B.mode.slice(1);for(let i=0;i<n;i++)m.push(D*i/n);}
 else{const st=stepDur()*+B.mode,hits=hitTimes(.7);for(let t=0;t<D-.02;t+=st){const near=hits.find(h=>Math.abs(h-t)<.028);m.push(t===0?0:near??t);}}
 if(!m.length||m[0]>0)m.unshift(0);setSlices(m.slice(0,MAXS),false,fresh);}
function setSlices(m,keep,fresh){const old=B.slices,D=B.buf.duration,x=mono(B.buf),sr=B.buf.sampleRate;keep=keep&&old.length===m.length;B.markers=m;
 B.slices=m.map((t,i)=>{const end=m[i+1]??D,o=keep?old[i]:null;return{start:t,end,pitch:o?.pitch||0,gain:o?.gain??1,rev:!!o?.rev,mute:!!o?.mute,set:o?.set||null,f:feat(x,sr,t,end)};});
 roles();cacheB.clear();B.sel=Math.min(B.sel,m.length-1);B.page=Math.min(B.page,(m.length-1)>>4);
 B.bank.forEach((pt,k)=>{if(!pt)return;if(pt.pre)B.bank[k]=build(pt.pre,pt.len,pt.vary,!fresh);
  else for(const s of pt.steps){if(s.p<0)continue;if(fresh||!old[s.p]){s.p%=m.length;}else{const t=old[s.p].start;let b=0;m.forEach((v,i)=>{if(Math.abs(v-t)<Math.abs(m[b]-t))b=i;});s.p=b;}s.e=s.p;}});
 if(!curPat())B.bank[B.slot]=build('played');}
function feat(x,sr,t,end){const N=4096,re=new Float32Array(N),im=new Float32Array(N),a=Math.floor(t*sr),e=Math.min(x.length,Math.floor(end*sr));let pk=0;for(let i=a;i<Math.min(e,a+sr*.12);i++)pk=Math.max(pk,Math.abs(x[i]));
 for(let j=0;j<N&&a+j<e;j++)re[j]=x[a+j]*(.5+.5*Math.cos(Math.PI*j/N));fft(re,im);let lo=0,mid=0,hi=0,sn=0;for(let k=1;k<N/2;k++){const p=re[k]*re[k]+im[k]*im[k],f=k*sr/N;if(f>700&&f<4500)sn+=p;if(f<150)lo+=p;else if(f<4500)mid+=p;else hi+=p;}const s=lo+mid+hi||1;return{lo:lo/s,mid:mid/s,hi:hi/s,pk,low:Math.sqrt(lo),sn:Math.sqrt(sn)};}
function roles(){const sl=B.slices,top=Math.max(...sl.map(s=>s.f.pk),1e-6),low=Math.max(...sl.map(s=>s.f.low),1e-6),snap=Math.max(...sl.map(s=>s.f.sn),1e-6);
 for(const s of sl){const{lo,mid,hi,pk,sn}=s.f,q=pk/top,n=sn/snap,w=s.f.low/low;
  s.role=s.set||(q<.05?'X':n>.78||(n>.35&&sn>s.f.low*.5)?'S':w>.28&&lo>.12&&q>.35?'K':hi>.3||q<.35?'H':lo>.4?'K':'X');}
 // a preset needs a kick, a snare and a hat: if one is missing, the closest slice that isn't the only one of its kind steps in
 const best=(r,score)=>{if(sl.some(s=>s.role===r)||sl.length<3)return;const c=sl.filter(s=>!s.set&&sl.filter(o=>o.role===s.role).length>1).sort((a,b)=>score(b)-score(a))[0];if(c)c.role=r;};
 best('K',s=>s.f.lo*s.f.pk);best('S',s=>(s.f.mid+s.f.hi*.5)*s.f.pk);best('H',s=>s.f.hi-s.f.pk*.3);}

/* ---------- patterns ---------- */
const barsOf=()=>{const n=B.buf.duration/stepDur()/16;return n>=3.5?4:n>=1.5?2:1;};
// the slice that starts nearest each step, with how early or late it is; it runs until the next one that is used
function playedMap(len){const m=Array.from({length:len},rest),st=stepDur(),used=[];B.slices.forEach((s,i)=>{const pos=s.start/st,k=Math.round(pos);if(k>=len||m[k].p>=0)return;m[k]={...rest(),p:i,o:clampN(pos-k,-.45,.45)};used.push(k);});
 const last=B.slices.filter(s=>s.start<(len-.3)*st).length-1;used.forEach((k,j)=>{const nx=used[j+1];m[k].e=Math.max(m[k].p,nx!=null?m[nx].p-1:last);});return m;}
function pickRole(r,k){const all=B.slices.map((s,i)=>({s,i})).filter(o=>!o.s.mute);let c=all.filter(o=>o.s.role===r);if(!c.length)c=r==='X'?all.filter(o=>o.s.role==='S'):all;if(!c.length)return 0;
 c=c.sort((a,b)=>b.s.f.pk-a.s.f.pk).slice(0,4);return c[k%c.length].i;}
function build(id,len,vary=0){const pr=BPRE.find(p=>p[0]===id),bars=barsOf();if(id==='played'){len=len||bars*16;const m=playedMap(len),own=bars*16;for(let i=own;i<len;i++)m[i]={...m[i-own]};return{len,steps:m,pre:id,vary:0};}
 const tk=pr[2].trim().split(/\s+/),L=Math.max(len||0,tk.length),orig=playedMap(L),n={K:vary,S:vary,H:vary,X:vary},steps=[];
 for(let i=0;i<L;i++){const m=/^([KSHXkshxo.])(\d)?(r)?([+-]\d+)?$/.exec(tk[i%tk.length]),c=m[1];
  if(c==='.'){steps.push(rest());continue;}
  if(c==='o'){steps.push({...orig[i%(bars*16)]});continue;}
  const R=c.toUpperCase(),soft=c!==R,strong=i%8===0,p=pickRole(R,strong&&R==='K'?vary:n[R]);if(!(strong&&R==='K'))n[R]++;
  steps.push({...rest(),p,e:p,r:+(m[2]||1),rv:!!m[3],s:+(m[4]||0),v:soft?.45:1});}
 return{len:L,steps,pre:id,vary};}
const copyPat=p=>p&&{...p,steps:p.steps.map(s=>({...s}))};
function remember(){B.hist.push({slot:B.slot,pat:copyPat(curPat())});if(B.hist.length>24)B.hist.shift();}
function edited(){const p=curPat();p.pre=null;}
// keeps a backbeat (kick on 1, snares on 2 and 4) and deals the rest out again
function newFlip(){remember();const len=curPat().len,steps=Array.from({length:len},rest),R=Math.random,put=(i,r,o={})=>{const p=pickRole(r,Math.floor(R()*4));steps[i]={...rest(),p,e:p,...o};};
 for(let i=0;i<len;i++){const s=i%16;if(s===0)put(i,'K');else if(s===4||s===12)put(i,'S');
  else if(s%2===0){if(R()<.72)put(i,R()<.34?'K':'H',R()<.14?{r:2}:{});}
  else if(R()<.24)put(i,R()<.6?'S':'K',{v:.45});}
 if(R()<.5)put(len-1,'S',{r:R()<.5?2:3});if(R()<.3)put(len-2,'S',{rv:true});
 B.bank[B.slot]={len,steps,pre:null,vary:0};}
function newFill(){remember();const p=curPat(),L=p.len,kind=Math.floor(Math.random()*4);for(let k=0;k<4;k++){const i=L-4+k,r=kind===1?(k%2?'S':'K'):'S',q=pickRole(r,kind===3?k:0);p.steps[i]={...rest(),p:q,e:q,r:kind===0?[1,2,2,4][k]:kind===1?2:1,rv:kind===2&&k===3,s:kind===3?[0,2,4,7][k]:0,v:.7+.1*k};}edited();}

/* ---------- playing ---------- */
const cacheB=new Map();let chain=null,live=null,headB=null;
// a slice longer than its audio (slower tempo, or pitched up) rings on: its tail is folded back and forth, fading out
function cutBuf(a,b,rv,sec){const key=[a.toFixed(4),b.toFixed(4),rv?1:0,Math.ceil(sec*50)].join();let o=cacheB.get(key);if(o)return o;const sr=B.buf.sampleRate,s=sliceBuf(B.buf,a,b),n=s.length,L=rv?n:Math.max(n,Math.min(n*4,Math.ceil(sec*sr)));o=newBuf(s.numberOfChannels,L,sr);
 const w=Math.max(8,Math.min(Math.floor(n*.5),Math.floor(sr*.07)));for(let c=0;c<s.numberOfChannels;c++){const x=s.getChannelData(c),y=o.getChannelData(c);if(rv)for(let i=0;i<n;i++)y[i]=x[n-1-i];else{y.set(x);for(let i=n;i<L;i++){const q=(i-n)%(2*w),k=q<w?n-1-q:n-2*w+q;y[i]=x[Math.max(0,k)]*Math.pow(1-(i-n)/(L-n),1.5);}}}
 if(cacheB.size>300)cacheB.clear();cacheB.set(key,o);return o;}
function makeChain(c,out){const i=c.createGain(),hp=c.createBiquadFilter(),lp=c.createBiquadFilter(),ws=c.createWaveShaper(),g=c.createGain();hp.type='highpass';lp.type='lowpass';hp.Q.value=lp.Q.value=.6;ws.oversample='2x';i.connect(hp).connect(lp).connect(ws).connect(g).connect(out);const ch={in:i,hp,lp,ws,g};toneTo(ch);return ch;}
function toneTo(ch){const nyq=ch.hp.context.sampleRate/2-100;ch.hp.frequency.value=B.lo;ch.lp.frequency.value=Math.min(nyq,B.hi);ch.ws.curve=B.drive>0?satCurve('tape',1+B.drive*7):null;ch.in.gain.value=1;}
function liveChain(){if(!chain){ac();chain=makeChain(ctx,master);chain.g.gain.value=B.vol*(grpOn('breaks')?1:0);}return chain;}
function choke(v,t){if(!v||t>=v.end-.004)return;const g=v.g.gain;try{g.cancelScheduledValues(t);g.setValueAtTime(v.lv,t);g.linearRampToValueAtTime(0,t+.004);v.s.stop(t+.006);}catch(_){}v.end=t;}
function stopBrk(){if(live){for(const v of live)killSrc(v.s);live=null;}headB=null;}
function fire(c,ch,st,t,vs,sub){const sl=B.slices[st.p];if(!sl||sl.mute)return;const rv=st.rv!==sl.rev,run=B.run&&!rv,a=sl.start,b=run?B.buf.duration:(B.slices[Math.max(st.p,st.e)]||sl).end;
 const rate=(B.fit==='tape'?S.tempo/B.bpm:1)*Math.pow(2,(B.pitch+sl.pitch+st.s)/12);let len=(b-a)*B.bpm/S.tempo*B.gate;if(sub)len=Math.min(len,sub);if(run)len=Math.min(len,(b-a)/rate);len=Math.max(.012,len);
 const s=c.createBufferSource(),g=c.createGain(),lv=st.v*sl.gain;s.playbackRate.value=rate;let off=a,have=b-a;
 if(rv||len*rate>have+.001){s.buffer=cutBuf(a,b,rv,len*rate);off=0;have=s.buffer.duration;}else s.buffer=B.buf;
 len=Math.min(len,have/rate);const end=t+len;g.gain.setValueAtTime(0,t);g.gain.linearRampToValueAtTime(lv,t+.0008);g.gain.setValueAtTime(lv,Math.max(t+.001,end-.004));g.gain.linearRampToValueAtTime(0,end);
 if(vs.length)choke(vs[vs.length-1],t);s.connect(g).connect(ch.in);s.start(t,off);s.stop(end+.01);vs.push({s,g,lv,end,t,a,b,rate,rv,p:st.p});if(vs.length>12)vs.shift();}
function playStep(c,ch,pt,i,t,sw,vs,now=0){const st=pt.steps[i];if(!st||st.p<0)return;let at=t;if(st.o&&B.groove>0)at=t-sw+st.o*B.groove*sd();at=Math.max(now,at);const sub=st.r>1?sd()/st.r:0;for(let k=0;k<Math.max(1,st.r);k++)fire(c,ch,st,at+k*sub,vs,sub);}
function brkStep(abs,t,sw,pt){pt=pt||curPat();if(!B.buf||!pt)return;const ch=liveChain();live=live||[];playStep(ctx,ch,pt,abs%pt.len,t,sw,live,ctx.currentTime);}
// song: a pattern longer than a bar goes on over the following bars that use the same slot
function songStep(bar,s16,t,sw){const k=S.arr[bar].brk;if(!(k>=0)||!B.bank[k]){if(s16===0&&live?.length)choke(live[live.length-1],t);return;}let run=0;while(bar-run-1>=0&&S.arr[bar-run-1].brk===k)run++;brkStep(run*16+s16,t,sw,B.bank[k]);}
function audition(i,vel){if(!need()||i>=B.slices.length)return;ac();B.sel=i;const mu=B.slices[i].mute;B.slices[i].mute=false;live=live||[];fire(ctx,liveChain(),{...rest(),p:i,e:i,v:vel??1},ctx.currentTime+.003,live);B.slices[i].mute=mu;renderSel();}
async function renderPat(pt){const sr=44100,L=pt.len*sd(),oc=new OfflineAudioContext(2,Math.round(L*sr),sr),ch=makeChain(oc,oc.destination),vs=[];for(let i=0;i<pt.len;i++){const sw=i%2?(S.drums.swing-.5)*2*sd():0;playStep(oc,ch,pt,i,i*sd()+sw,sw,vs);}
 const o=await oc.startRendering();let pk=0;for(let c=0;c<2;c++)for(const v of o.getChannelData(c))pk=Math.max(pk,Math.abs(v));if(pk>.99)for(let c=0;c<2;c++){const d=o.getChannelData(c);for(let i=0;i<d.length;i++)d[i]*=.99/pk;}return o;}

/* ---------- drawing ---------- */
const wv=$('#brkWave');
function drawBrk(){if(!B.src){drawWave(wv,null,{empty:'Load a break to start chopping'});return;}
 if(B.range){drawWave(wv,B.src,{sel:[B.a,B.b],color:'#7A4A66'});return;}
 const s=B.slices[B.sel];drawWave(wv,B.buf,{markers:B.markers,sel:s?[s.start,s.end]:null});
 const g=wv.getContext('2d'),W=wv.clientWidth,H=wv.clientHeight,D=B.buf.duration;for(const q of B.slices){g.fillStyle=ROLE[q.role][1];g.globalAlpha=q.mute?.25:1;g.fillRect(q.start/D*W+1,H-7,Math.max(1,(q.end-q.start)/D*W-2),7);}g.globalAlpha=1;}
function renderPats(){const pt=curPat();$('#brkSteps').innerHTML=pt&&B.buf?pt.steps.map((s,i)=>{const q=s.p>=0?B.slices[s.p]:null,ex=q?(s.r>1?'×'+s.r:'')+(s.rv?'↺':'')+(s.s?(s.s>0?'+':'')+s.s:''):'';
  return `<button data-s="${i}" class="${i%4===0?'q':''}${s.p>=0&&s.v<.7?' soft':''}" style="${q?`background:${ROLE[q.role][1]};color:#0E0F12`:''}" aria-label="Step ${i+1}: ${q?ROLE[q.role][0]+' slice '+(s.p+1)+(ex?' '+ex:''):'rest'}">${q?`<b>${s.p+1}</b><i>${ex}</i>`:''}</button>`;}).join(''):'';
 $('#brkSlots').innerHTML=B.bank.map((p,i)=>`<button class="pslot ${i===B.slot?'on':''} ${p&&p.steps.some(s=>s.p>=0)?'has':''}" data-i="${i}">P${i+1}</button>`).join('');
 $('#brkPresets').innerHTML=BPRE.map(p=>`<button class="pill ${pt?.pre===p[0]?'on':''}" data-p="${p[0]}">${p[1]}</button>`).join('');
 $('#brkLen').value=pt?pt.len:16;}
function renderSel(){drawBrk();
 $('#brkPads').innerHTML=ORDER.map(n=>{const i=B.page*16+n-1,s=B.slices[i];return s?`<button class="pad ${i===B.sel?'sel':''} ${s.mute?'muted':''}" data-b="${i}" style="background:${ROLE[s.role][1]};color:#0E0F12;border-color:transparent"><span class="pid">${i+1}</span><span class="pnm">${ROLE[s.role][0]}</span></button>`:`<button class="pad" data-b="${i}" disabled aria-label="Empty pad"><span class="pid">${i+1}</span></button>`;}).join('');
 const pages=Math.max(1,Math.ceil(B.slices.length/16));$('#brkPages').innerHTML=pages>1?Array.from({length:pages},(_,i)=>`<button class="pill cy ${i===B.page?'on':''}" data-pg="${i}">${i*16+1}–${Math.min(B.slices.length,i*16+16)}</button>`).join(''):'';
 const s=B.slices[B.sel];$('#brkSlice').classList.toggle('hidden',!s);if(!s)return;
 $('#brkSliceT').textContent='Slice '+(B.sel+1);$('#brkSliceL').textContent=Math.round((s.end-s.start)*1000)+' ms';$('#brkRole').value=s.role;$('#brkSP').value=s.pitch;$('#brkSPV').textContent=(s.pitch>0?'+':'')+s.pitch+' st';$('#brkSG').value=Math.round(s.gain*100);$('#brkSGV').textContent=Math.round(s.gain*100)+'%';$('#brkSR').classList.toggle('on',s.rev);$('#brkSM').classList.toggle('on',s.mute);}
const hz=v=>v>=1000?(v/1000).toFixed(v<9950?1:0)+' kHz':Math.round(v)+' Hz';
const LOF=v=>20*Math.pow(30,v/100),HIF=v=>1000*Math.pow(20,v/100);
function renderVals(){$('#brkPitch').value=B.pitch;$('#brkPitchV').textContent=(B.pitch>0?'+':'')+B.pitch+' st';$('#brkGateV').textContent=Math.round(B.gate*100)+'%';$('#brkGrooveV').textContent=Math.round(B.groove*100)+'%';$('#brkLoV').textContent=B.lo<=20?'Off':hz(B.lo);$('#brkHiV').textContent=B.hi>=19999?'Off':hz(B.hi);$('#brkDriveV').textContent=Math.round(B.drive*100)+'%';
 $('#brkFit').value=B.fit;$('#brkRun').classList.toggle('on',B.run);syncVol();}
function syncVol(){const v=Math.round(B.vol*100),d=Math.round(S.drumVol*100);for(const id of ['#brkVol','#brkVol2'])$(id).value=v;$('#brkVolV').textContent=$('#brkVol2V').textContent=v+'%';$('#brkDrV').textContent=d+'%';$('#brkDr').value=d;}
function renderBrk(){const has=!!B.buf;$('#brkName').textContent=has?B.name:'No break loaded';$('#brkInfo').textContent=has?B.slices.length+' slices · '+B.buf.duration.toFixed(2)+' s':'';
 $('#brkBpm').value=has?B.bpm.toFixed(2):'';$('#brkModes').innerHTML=BMODES.map(([m,l])=>`<button class="pill ${B.mode===m?'on':''}" data-m="${m}">${l}</button>`).join('');$('#brkSensW').classList.toggle('hidden',B.mode!=='hits');
 $('#brkRange').classList.toggle('on',B.range);$('#brkHint').textContent=!has?'':B.range?'Whole file shown. Drag across the part you want, then tap Pick a part again to go back to the slices.':B.mode==='manual'?'Tap to add a cut, drag a cut to move it, double-tap a cut to remove it.':'Tap a slice to hear it. Drag a cut line to move it.';
 $('#brkLib').innerHTML='<option value="">'+(S.lib.length?'Choose from your library…':'Your library is empty')+'</option>'+S.lib.map(i=>`<option value="${i.id}">${esc(i.name)} · ${i.bpm}</option>`).join('');
 $('#brkStem').disabled=!S.cur;$('#brkDrums').classList.toggle('on',B.withDrums);$('#brkChops').classList.toggle('on',B.withChops);
 $$('#brkTools button').forEach(b=>b.classList.toggle('on',b.dataset.t===B.tool));
 $$('#v-breaks [data-need]').forEach(el=>el.classList.toggle('brkoff',!has));
 renderPats();renderSel();renderVals();}

/* ---------- controls ---------- */
$('#brkFile').addEventListener('change',e=>{loadFiles([...e.target.files]);e.target.value='';});
$('#brkImp').onclick=()=>$('#brkFile').click();
$('#brkLib').onchange=e=>{const it=S.lib.find(i=>i.id===+e.target.value);if(it){stopIfOwn();setBreak(it);renderBrk();}};
$('#brkBuilt').innerHTML=BI.map((d,i)=>`<button class="btn" data-k="${i}" style="text-align:left">${d.n} <span class="mut small">${d.bpm} BPM</span></button>`).join('');
$('#brkBuilt').addEventListener('click',async e=>{const b=e.target.closest('button');if(!b)return;const was=T.playing&&T.kind==='break';stopIfOwn();await builtIn(+b.dataset.k);renderBrk();if(was)start('break');});
$('#brkStem').onclick=async()=>{if(!S.cur)return;if(S.cur.orig.duration>75&&!S.stems)return toast('Crop the sample to 75 seconds or less first (Edit page, step 1 · Audio).',true);stopIfOwn();$('#brkStem').disabled=true;$('#brkStem').textContent='Separating…';
 try{const c=S.cur;if(!S.stems)await separate(c.orig);if(S.cur!==c)return;const it=await addToLib(c.name.slice(0,34)+' drums',S.stems.perc,'Drum solo');it.credit=c.credit||null;setBreak({...it,bpm:c.bpm});}catch(_){}finally{$('#brkStem').textContent='Take the drums from the loaded sample';renderBrk();}};
function stopIfOwn(){if(T.playing&&T.kind==='break')stop();}
$('#brkPlay').onclick=()=>{if(T.playing&&(T.kind==='break'||T.kind==='master'))return stop();if(need())start('break');};
$('#brkDrums').onclick=()=>{B.withDrums=!B.withDrums;renderBrk();};
$('#brkChops').onclick=()=>{B.withChops=!B.withChops;if(B.withChops&&!S.cur)toast('No sample is chopped yet, so there are no chops to hear.');renderBrk();};
$('#brkModes').addEventListener('click',e=>{const b=e.target.closest('button');if(!b||!need())return;B.mode=b.dataset.m;B.range=false;recut();renderBrk();});
$('#brkSens').oninput=e=>{B.sens=+e.target.value;if(B.buf&&B.mode==='hits'){recut();renderBrk();}};
function setBpm(v){if(!need())return;B.bpm=clampN(v,30,400);cacheB.clear();if(/^[124]$/.test(B.mode))recut();else setSlices(B.markers,true);renderBrk();}
$('#brkBpm').onchange=e=>{const v=+e.target.value;if(v)setBpm(v);else renderBrk();};
$('#brkHalf').onclick=()=>setBpm(B.bpm/2);$('#brkDbl').onclick=()=>setBpm(B.bpm*2);
$('#brkUse').onclick=()=>{if(!need())return;S.tempo=clampN(B.bpm,40,300);$('#tempo').value=S.tempo.toFixed(2);toast('Song tempo set to '+S.tempo.toFixed(2)+' BPM');};
$('#brkRange').onclick=()=>{if(!need())return;B.range=!B.range;renderBrk();};
$('#brkWhole').onclick=()=>{if(!need())return;stopIfOwn();B.a=0;B.b=B.src.duration;B.bpm=foldBpm(B.fileBpm);B.range=false;cutRegion();renderBrk();};
let dg=null;const box=$('#brkBox'),tAt=e=>{const r=box.getBoundingClientRect(),D=(B.range?B.src:B.buf).duration;return clampN((e.clientX-r.left)/r.width,0,1)*D;};
const nearCut=(e,px)=>{const r=box.getBoundingClientRect(),t=tAt(e),tol=px/r.width*B.buf.duration;let k=-1,d=tol;B.markers.forEach((m,i)=>{const q=Math.abs(m-t);if(i&&q<d){d=q;k=i;}});return k;};
box.addEventListener('pointerdown',e=>{if(!B.buf)return;e.preventDefault();try{box.setPointerCapture(e.pointerId);}catch(_){}const t=tAt(e);
 if(B.range){dg={k:'r',t};return;}const m=nearCut(e,e.pointerType==='touch'?14:7);if(m>0){dg={k:'m',m,moved:false,x:e.clientX};return;}
 if(B.mode==='manual'){if(B.markers.length>=MAXS)return toast('That is the most slices a break can have ('+MAXS+').');const ms=[...B.markers,t].sort((a,b)=>a-b);if(ms.some((v,i)=>i&&v-ms[i-1]<.012))return;setSlices(ms);audition(ms.indexOf(t));renderBrk();return;}
 let i=0;B.markers.forEach((v,k)=>{if(t>=v)i=k;});B.page=i>>4;audition(i);});
box.addEventListener('pointermove',e=>{if(!dg)return;const t=tAt(e);
 if(dg.k==='r'){const a=Math.min(dg.t,t),b=Math.max(dg.t,t);if(b-a>.02)drawWave(wv,B.src,{sel:[a,b],color:'#7A4A66'});dg.to=t;return;}
 if(!dg.moved&&Math.abs(e.clientX-dg.x)<3)return;dg.moved=true;const lo=B.markers[dg.m-1]+.012,hi=(B.markers[dg.m+1]??B.buf.duration)-.012;B.markers[dg.m]=clampN(t,lo,hi);drawBrk();});
const dgEnd=()=>{const d=dg;dg=null;if(!d)return;
 if(d.k==='r'){if(d.to==null||Math.abs(d.to-d.t)<.15)return renderBrk();stopIfOwn();B.a=Math.min(d.t,d.to);B.b=Math.max(d.t,d.to);const h=firstHit(sliceBuf(B.src,B.a,B.b));if(h>.02&&h<.25)B.a+=h;snapBpm();cutRegion();renderBrk();toast('Using '+(B.b-B.a).toFixed(2)+' s of '+B.name+' · '+B.slices.length+' slices');return;}
 if(d.moved){B.mode='manual';setSlices(B.markers.slice(),true);audition(d.m);renderBrk();}};
box.addEventListener('pointerup',dgEnd);box.addEventListener('pointercancel',()=>{dg=null;if(B.buf)renderBrk();});
box.addEventListener('dblclick',e=>{if(!B.buf||B.range||B.mode!=='manual')return;const m=nearCut(e,10);if(m>0){const ms=B.markers.slice();ms.splice(m,1);setSlices(ms);renderBrk();}});
$('#brkPresets').addEventListener('click',e=>{const b=e.target.closest('button');if(!b||!need())return;remember();const id=b.dataset.p,p=curPat(),again=p.pre===id;B.bank[B.slot]=build(id,again?p.len:0,again?p.vary+1:0);renderPats();});
$('#brkSteps').addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;const i=+b.dataset.s,p=curPat(),s=p.steps[i];if(s.p<0&&B.tool!=='place')return toast('That step is empty. Use Place to put a slice on it.');remember();
 if(B.tool==='place')p.steps[i]=s.p===B.sel?rest():{...rest(),p:B.sel,e:B.sel};
 else if(B.tool==='roll')s.r=s.r>=4?1:s.r+1;else if(B.tool==='rev')s.rv=!s.rv;else if(B.tool==='soft')s.v=s.v<.7?1:.45;
 else if(B.tool==='pitch'){const c=[0,5,7,12,-12,-5];s.s=c[(c.indexOf(s.s)+1)%c.length];}else p.steps[i]=rest();
 if(s.rv)s.e=s.p;edited();renderPats();if(!T.playing&&p.steps[i].p>=0){ac();live=live||[];playStep(ctx,liveChain(),{steps:[{...p.steps[i],o:0}]},0,ctx.currentTime+.005,0,live);}});
$('#brkTools').addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;B.tool=b.dataset.t;$$('#brkTools button').forEach(x=>x.classList.toggle('on',x===b));});
$('#brkFlip').onclick=()=>{if(need()){newFlip();renderPats();}};$('#brkFill').onclick=()=>{if(need()){newFill();renderPats();}};
$('#brkBack').onclick=()=>{const h=B.hist.pop();if(!h)return toast('Nothing to go back to.');B.slot=h.slot;B.bank[h.slot]=h.pat;renderPats();};
$('#brkClear').onclick=()=>{if(!need())return;remember();const p=curPat();p.steps=Array.from({length:p.len},rest);edited();renderPats();};
$('#brkLen').onchange=e=>{if(!need())return;const n=+e.target.value,p=curPat();remember();const s=Array.from({length:n},(_,i)=>({...p.steps[i%p.len]}));B.bank[B.slot]={...p,len:n,steps:s,pre:n>=p.len?p.pre:null};renderPats();};
$('#brkSlots').addEventListener('click',e=>{const b=e.target.closest('button');if(!b||!need())return;B.slot=+b.dataset.i;if(!curPat())B.bank[B.slot]=build('played');renderPats();});
$('#brkSend').onclick=()=>{if(!need())return;const n=curPat().len/16;let at=S.arr.findIndex((_,i)=>i+n<=S.arr.length&&S.arr.slice(i,i+n).every(c=>!(c.brk>=0)));if(at<0)return toast('Every bar already has a break pattern. Clear some on the Song page.',true);for(let k=0;k<n;k++)S.arr[at+k].brk=B.slot;toast('Break pattern '+(B.slot+1)+' placed on bar '+(at+1)+(n>1?'–'+(at+n):''));};
$('#brkRes').onclick=async()=>{if(!need())return;const it=await addToLib(B.name.slice(0,34)+' flip',await renderPat(curPat()),'Break');it.credit=B.credit;it.bpm=S.tempo;renderLib();renderBrk();toast('Added “'+it.name+'” to your library');};
$('#brkPads').addEventListener('pointerdown',e=>{const b=e.target.closest('.pad');if(!b||b.disabled)return;e.preventDefault();audition(+b.dataset.b);});
$('#brkPads').addEventListener('keydown',e=>{const b=e.target.closest('.pad');if(b&&e.key==='Enter'&&!b.disabled){e.preventDefault();const i=b.dataset.b;audition(+i);$(`#brkPads [data-b="${i}"]`)?.focus();}});
$('#brkPages').addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;B.page=+b.dataset.pg;renderSel();});
const selS=()=>B.slices[B.sel],reb=()=>{B.bank.forEach((p,k)=>{if(p?.pre)B.bank[k]=build(p.pre,p.len,p.vary);});renderPats();renderSel();};
$('#brkRole').innerHTML=Object.entries(ROLE).map(([k,v])=>`<option value="${k}">${v[0]}</option>`).join('');
$('#brkRole').onchange=e=>{selS().set=selS().role=e.target.value;reb();};
$('#brkSP').oninput=e=>{selS().pitch=+e.target.value;renderSel();};$('#brkSG').oninput=e=>{selS().gain=e.target.value/100;renderSel();};
for(const id of ['#brkSP','#brkSG'])$(id).onchange=()=>{if(!T.playing)audition(B.sel);};
$('#brkSR').onclick=()=>{selS().rev=!selS().rev;audition(B.sel);};$('#brkSM').onclick=()=>{selS().mute=!selS().mute;reb();};
const bind=(id,f)=>$(id).oninput=e=>{f(+e.target.value);renderVals();if(chain)toneTo(chain);};
bind('#brkPitch',v=>B.pitch=v);bind('#brkGate',v=>B.gate=v/100);bind('#brkGroove',v=>B.groove=v/100);bind('#brkLo',v=>B.lo=LOF(v));bind('#brkHi',v=>B.hi=HIF(v));bind('#brkDrive',v=>B.drive=v/100);
$('#brkFit').onchange=e=>{B.fit=e.target.value;};$('#brkRun').onclick=()=>{B.run=!B.run;renderVals();};
for(const id of ['#brkVol','#brkVol2'])$(id).oninput=e=>{B.vol=e.target.value/100;syncVol();setMix();};
$('#brkDr').oninput=e=>{S.drumVol=e.target.value/100;$('#drumVol').value=e.target.value;$('#drumVolV').textContent=e.target.value+'%';syncVol();setMix();};
window.addEventListener('resize',()=>{if(curTab==='breaks')drawBrk();});
(function headLoop(){requestAnimationFrame(headLoop);if(curTab!=='breaks')return;const h=$('#brkHead');let x=null;if(ctx&&live&&B.buf&&!B.range){const n=ctx.currentTime,v=live.filter(q=>n>=q.t&&n<q.end).pop();if(v){const el=(n-v.t)*v.rate;x=v.rv?v.b-el:Math.min(v.b,v.a+el);}}h.style.left=x==null?'-4px':x/B.buf.duration*100+'%';})();

/* ---------- export ---------- */
const pads2=n=>String(n).padStart(2,'0'),sName=(base,i)=>`${base}_BRK_${pads2(i+1)}_${ROLE[B.slices[i].role][0].toUpperCase()}`;
const usedSlots=()=>B.bank.map((p,i)=>p&&p.steps.some(s=>s.p>=0)?i:-1).filter(i=>i>=0);
function notesOf(pt,off,from=0,to=pt.len){const out=[];for(let i=from;i<to;i++){const s=pt.steps[i];if(s.p<0||B.slices[s.p].mute)continue;const t=Math.max(0,Math.round((off+i-from+(s.o&&B.groove>0?s.o*B.groove:i%2?(S.drums.swing-.5)*2:0))*24)),d=24/s.r;for(let k=0;k<s.r;k++)out.push({t:Math.round(t+k*d),n:padNote(s.p),v:Math.round(clampN(s.v,.1,1)*110),d:Math.max(2,Math.round(d)-2)});
  if(s.r===1&&!s.rv)for(let q=s.p+1;q<=s.e;q++)if(!B.slices[q].mute)out.push({t:t+Math.round((B.slices[q].start-B.slices[s.p].start)/stepDur()*24),n:padNote(q),v:100,d:20});}return out;}
function treeOf(base,o){const L=['├─ '+base+'_Break.xpm','├─ '+sName(base,0)+'.wav'];if(B.slices.length>1)L.push('├─ … '+(B.slices.length-1)+' more break slices');L.push('├─ Break_Loops/ ('+usedSlots().length+' WAV)');if(o.midi)L.push('├─ Break_Sequences/ (.mid)');return L;}
async function exportTo(base,o,add,xpnFiles){const list=Array(128).fill(null);
 for(let i=0;i<B.slices.length;i++){const s=B.slices[i],tn=o.bake?s.pitch+B.pitch:0,b=await padAudio({buf:s.rev?cutBuf(s.start,s.end,true,0):B.buf,start:s.rev?0:s.start,end:s.rev?s.end-s.start:s.end,user:tn,lock:0},o.bake,o.norm),n=sName(base,i),w=wav(b,o.bits);add(n+'.wav',w);xpnFiles.push({name:n+'.wav',data:w});list[i]={sample:n,tune:o.bake?0:s.pitch+B.pitch,gain:s.gain,oneShot:true,mute:1,frames:b.length};}
 const x=xpm(base+' Break',list);add(base+'_Break.xpm',x);xpnFiles.push({name:base+'_Break.xpm',data:new TextEncoder().encode(x)});
 for(const k of usedSlots()){add(`Break_Loops/${base}_Break_P${k+1}_${Math.round(S.tempo)}bpm.wav`,wav(await renderPat(B.bank[k]),o.bits));if(o.midi)add(`Break_Sequences/Break_P${k+1}.mid`,midiFile([{name:'Break',notes:notesOf(B.bank[k],0)}],S.tempo,B.bank[k].len*24));}
 if(o.midi&&S.arr.some(c=>c.brk>=0)){let all=[];S.arr.forEach((c,bar)=>{const pt=B.bank[c.brk];if(!pt)return;let run=0;while(bar-run-1>=0&&S.arr[bar-run-1].brk===c.brk)run++;const f=run*16%pt.len;all=all.concat(notesOf(pt,bar*16,f,f+16));});add('Break_Sequences/Break_Song.mid',midiFile([{name:'Break',notes:all}],S.tempo,songBars()*384));}
 if(B.credit&&window.__loops)add('CREDITS_BREAK.txt',window.__loops.creditText({name:B.name,credit:B.credit}));}

window.__brk={B,step:brkStep,songStep,stop:stopBrk,render:renderBrk,loadFiles,exportTo,treeOf,renderPat,need,build,
 load(it){setBreak(it);},loaded:()=>!!B.buf,hit(i,vel){audition(B.page*16+i,vel);},
 page(d){const n=Math.max(1,Math.ceil(B.slices.length/16));B.page=(B.page+d+n)%n;renderSel();},
 mix(t){if(chain)chain.g.gain.setTargetAtTime(B.vol*(grpOn('breaks')?1:0),t,.008);},
 show(abs){const p=curPat();if(p)$$('#brkSteps button').forEach((b,i)=>b.classList.toggle('now',i===abs%p.len));}};
renderVals();if(curTab==='breaks')renderBrk();
}
/* ===== BREAKS END ===== */
