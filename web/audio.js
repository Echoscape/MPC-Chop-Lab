/* ===== AUDIO BEGIN =====
   Edit page, step 1: set the audio (crop, cut, silence, trim, fades, normalize, stems, print) before it is chopped.
   Every change goes through audioOp(), so recipes, presets and stem switches keep it. The source of truth is web/audio.js;
   tools/inject-handheld.py copies it into index.html. */
{
const A={sel:null,view:null,loop:true,t0:0,from:0,to:0,lp:false,of:null,drag:null};
const box=$('#audBox'),dur=()=>S.cur?.buf.duration||0,view=()=>A.view||[0,dur()],fmt=t=>t.toFixed(3),MIN=.02;
const open=()=>curTab==='edit'&&!$('#sub-audio').classList.contains('hidden')&&!document.body.classList.contains('hh');
const beat=()=>60/S.cur.bpm;
function halt(){if(selPlaySrc){killSrc(selPlaySrc);selPlaySrc=null;}ui();}
function play(from){if(!S.cur)return toast('Load a sample first: pick one in Find.',true);if(T.playing)stop();stopPreview();stopFx();if(selPlaySrc)killSrc(selPlaySrc);
 const c=ac(),s=c.createBufferSource(),r=A.sel||[0,dur()],a=from??r[0],lp=A.loop&&(from==null||a>=r[0]&&a<r[1]),end=a<r[1]&&a>=r[0]?r[1]:dur();s.buffer=S.cur.buf;s.connect(sampleBus);
 if(lp){s.loop=true;s.loopStart=r[0];s.loopEnd=r[1];s.start(0,a);}else s.start(0,a,end-a);
 selPlaySrc=s;Object.assign(A,{t0:c.currentTime,from:a,lp,r0:r[0],to:lp?r[1]:end});s.onended=()=>{if(selPlaySrc===s){selPlaySrc=null;ui();}};ui();}
function ui(){$('#audPlay').textContent=selPlaySrc?'Stop':A.sel?'Play selection':'Play';if(!T.playing){$('#tPlay').classList.toggle('on',!!selPlaySrc&&open());$('#tPlayIcon').setAttribute('d',selPlaySrc&&open()?'M3 3h10v10H3z':'M4 2l10 6-10 6z');}}
(function head(){requestAnimationFrame(head);if(!open())return;let x=null;if(selPlaySrc&&S.cur&&ctx){let p=A.from+ctx.currentTime-A.t0;if(A.lp&&p>=A.to)p=A.r0+(p-A.r0)%(A.to-A.r0);const v=view();if(p>=v[0]&&p<=v[1])x=(p-v[0])/(v[1]-v[0])*100;}$('#audHead').style.left=x==null?'-4px':x+'%';})();

function place(){const v=view(),s=S.cur&&A.sel,at=t=>(t-v[0])/(v[1]-v[0])*100;for(const id of ['#audS0','#audS1','#audH0','#audH1'])$(id).style.display=s?'':'none';
 if(s){const a=at(s[0]),b=at(s[1]);$('#audS0').style.cssText=`left:0;width:${Math.max(0,Math.min(100,a))}%`;$('#audS1').style.cssText=`right:0;width:${Math.max(0,Math.min(100,100-b))}%`;$('#audH0').style.left=a+'%';$('#audH1').style.left=b+'%';}
 const A0=$('#audA'),B0=$('#audB'),r=S.cur?(s||[0,dur()]):null;if(document.activeElement!==A0)A0.value=r?fmt(r[0]):'';if(document.activeElement!==B0)B0.value=r?fmt(r[1]):'';
 $('#audSel').textContent=r?(r[1]-r[0]).toFixed(2)+' s · '+((r[1]-r[0])/beat()/4).toFixed(2)+' bars':'';
 for(const id of ['#audCrop','#audCut','#audMute'])$(id).disabled=!s;ui();}
function render(){const c=S.cur;if(A.of!==c?.buf){A.of=c?.buf;if(selPlaySrc)halt();A.sel=null;A.view=null;}
 $('#audInfo').textContent=c?c.buf.duration.toFixed(2)+' s · '+c.bpm.toFixed(2)+' BPM · '+keyName(c.key):'';
 drawWave($('#audWave'),c?.buf,{view:c&&A.view,empty:'Import, capture or make a demo loop in Find, then press Edit →'});
 const h=c?.hist||[],l=h[h.length-1],r=c?.redo||[],n=r[r.length-1];$('#audUndo').disabled=!l;$('#audUndo').textContent=l?'Undo '+l.label:'Undo';$('#audRedo').disabled=!n;$('#audRedo').textContent=n?'Redo '+n.label:'Redo';
 $('#audOrig').disabled=!c||c.buf===c.first;$('#audHist').textContent=h.length?'Edits: '+h.slice(-6).map(x=>x.label).join(' → '):'';
 for(const id of ['#audPlay','#audTrim','#audFadeIn','#audFadeOut','#audNorm','#audPrint','#audNext','#audIn','#audOut','#audFit'])$(id).disabled=!c;
 $('#audPan').classList.toggle('hidden',!A.view);if(A.view){const w=A.view[1]-A.view[0];$('#audPan').value=Math.round(A.view[0]/Math.max(1e-6,dur()-w)*1000);}place();}

/* selection: free, or a whole number of beats or bars from its start */
function setSel(a,b,edge){const D=dur(),k=+$('#audSnap').value*beat();if(a>b){[a,b]=[b,a];edge=edge==='a'?'b':'a';}a=Math.max(0,a);b=Math.min(D,b);
 if(k){const n=Math.max(1,Math.round((b-a)/k));if(edge==='a')a=b-n*k;else b=a+n*k;const over=1e-3+D*2e-4;if(b>D+over||a<-over){const m=Math.floor((edge==='a'?b:D-a)/k+1e-3);if(m<1){a=0;b=D;}else if(edge==='a')a=b-m*k;else b=a+m*k;}a=Math.max(0,a);b=Math.min(D,b);}
 A.sel=b-a<MIN?null:[a,b];place();}
const tOf=e=>{const r=box.getBoundingClientRect(),v=view();return v[0]+Math.max(0,Math.min(1,(e.clientX-r.left)/r.width))*(v[1]-v[0]);};
box.addEventListener('pointerdown',e=>{if(!S.cur)return;box.setPointerCapture(e.pointerId);const t=tOf(e),v=view(),px=(v[1]-v[0])/box.clientWidth,s=A.sel,near=s&&[0,1].map(i=>Math.abs(s[i]-t)/px),i=near&&(near[0]<near[1]?0:1);
 A.drag=s&&near[i]<18?{x:e.clientX,t,fix:s[1-i],edge:i?'b':'a',moved:false}:{x:e.clientX,t,fix:t,edge:null,moved:false};});
box.addEventListener('pointermove',e=>{const d=A.drag;if(!d)return;if(!d.moved&&Math.abs(e.clientX-d.x)<5)return;d.moved=true;const t=tOf(e);if(d.edge)d.edge==='a'?setSel(Math.min(t,d.fix),Math.max(t,d.fix),t>d.fix?'b':'a'):setSel(Math.min(t,d.fix),Math.max(t,d.fix),t<d.fix?'a':'b');else setSel(Math.min(t,d.fix),Math.max(t,d.fix),t<d.fix?'a':'b');});
box.addEventListener('pointerup',()=>{const d=A.drag;A.drag=null;if(!d)return;if(d.moved){if(selPlaySrc&&A.lp)play();return;}if(d.edge)return;if(A.sel&&(d.t<A.sel[0]||d.t>A.sel[1])){A.sel=null;place();}play(d.t);});
box.addEventListener('pointercancel',()=>{A.drag=null;});
for(const[id,k]of[['#audA',0],['#audB',1]]){const el=$(id);el.addEventListener('keydown',e=>{e.stopPropagation();if(e.key==='Enter')el.blur();});
 el.addEventListener('change',()=>{if(!S.cur)return;const t=parseStart(el.value),r=(A.sel||[0,dur()]).slice();if(!isFinite(t)){el.blur();place();return toast('Type a time in seconds (12.345) or minutes:seconds (0:12.345).',true);}r[k]=Math.max(0,Math.min(dur(),t));if(r[1]-r[0]<MIN)toast('The end has to come after the start.',true);else setSel(r[0],r[1],k?'b':'a');el.blur();place();});}
$('#audSnap').onchange=()=>{if(S.cur&&A.sel)setSel(A.sel[0],A.sel[1],'b');};
function zoom(f){const D=dur(),v=view(),w=Math.min(D,Math.max(.05,(v[1]-v[0])*f)),m=A.sel&&f<1?(A.sel[0]+A.sel[1])/2:(v[0]+v[1])/2,a=Math.max(0,Math.min(D-w,m-w/2));A.view=w>=D*.999?null:[a,a+w];render();}
$('#audIn').onclick=()=>zoom(.5);$('#audOut').onclick=()=>zoom(2);$('#audFit').onclick=()=>{A.view=null;render();};
$('#audPan').oninput=e=>{if(!A.view)return;const w=A.view[1]-A.view[0],a=e.target.value/1000*(dur()-w);A.view=[a,a+w];drawWave($('#audWave'),S.cur.buf,{view:A.view});place();};
$('#audPlay').onclick=()=>selPlaySrc?halt():play();
$('#audLoop').onclick=()=>{A.loop=!A.loop;$('#audLoop').classList.toggle('on',A.loop);$('#audLoop').setAttribute('aria-pressed',A.loop);if(selPlaySrc)play();};

/* edits */
const copy=b=>sliceBuf(b,0,b.duration+1),chans=b=>Array.from({length:b.numberOfChannels},(_,c)=>b.getChannelData(c));
// gain g(i, samples) over a..b of a copy
const shaped=(b,a,z,g)=>{const o=copy(b),i0=Math.floor(a*b.sampleRate),i1=Math.min(b.length,Math.floor(z*b.sampleRate));for(const d of chans(o))for(let i=i0;i<i1;i++)d[i]*=g(i-i0,i1-i0);return o;};
const edit=(label,f,o={})=>audioOp(mapAudio(f),{label,...o});
const E2=.003; // 3 ms ramps where audio is removed, so joins don't click
function crop(a,b,label){edit(label,x=>sliceBuf(x,a,b),{mk:m=>m.map(t=>t-a)});}
$('#audCrop').onclick=()=>{if(!A.sel)return;crop(...A.sel,'crop');toast('Cropped. Recipes and presets now start from this.');};
$('#audCut').onclick=()=>{if(!A.sel)return;const[a,b]=A.sel,D=dur();if(D-(b-a)<.05)return toast('That would remove the whole sample.',true);
 edit('cut',x=>{const y=shaped(shaped(x,Math.max(0,a-E2),a,(i,n)=>1-i/n),b,Math.min(D,b+E2),(i,n)=>i/n);return splice(y,a,b,null);},{mk:m=>m.filter(t=>t<=a||t>=b).map(t=>t<=a?t:t-(b-a))});};
$('#audMute').onclick=()=>{if(!A.sel)return;const s=A.sel;edit('silence',x=>shaped(x,...s,(i,n)=>{const r=Math.min(n/2,E2*x.sampleRate);return i<r?1-i/r:i>n-r?(i-n+r)/r:0;}),{mk:m=>m});};
$('#audTrim').onclick=()=>{const b=S.cur.buf,cs=chans(b);let pk=0;for(const d of cs)for(const v of d)pk=Math.max(pk,Math.abs(v));if(!pk)return toast('This sample is silent.',true);const th=pk*.01;let a=0,z=b.length-1;while(!cs.some(d=>Math.abs(d[a])>th))a++;while(!cs.some(d=>Math.abs(d[z])>th))z--;
 a=Math.max(0,a/b.sampleRate-.002);z=Math.min(b.duration,z/b.sampleRate+.03);if(a<.003&&b.duration-z<.003)return toast('No silence at the start or end.');if(z-a<MIN)return toast('Too little sound to keep.',true);crop(a,z,'trim');toast('Trimmed '+(b.duration-S.cur.buf.duration).toFixed(2)+' s of silence');};
const fade=out=>{const D=dur(),w=Math.min(D,beat()),s=A.sel||(out?[D-w,D]:[0,w]);edit(out?'fade out':'fade in',x=>{let y=shaped(x,...s,(i,n)=>out?1-i/n:i/n);if(A.sel){if(out&&D-s[1]<.01)y=shaped(y,s[1],D,()=>0);}return y;},{mk:m=>m});};
$('#audFadeIn').onclick=()=>fade(false);$('#audFadeOut').onclick=()=>fade(true);
$('#audNorm').onclick=()=>{let pk=0;for(const d of chans(S.cur.buf))for(const v of d)pk=Math.max(pk,Math.abs(v));if(!pk)return toast('This sample is silent.',true);if(Math.abs(pk-.98)<.002)return toast('Already at full level.');edit('normalize',x=>shaped(x,0,x.duration+1,()=>.98/pk),{mk:m=>m});};
$('#audOrig').onclick=()=>{const c=S.cur,o=c.first;if(c.buf===o)return;audioOp({buf:o,orig:o,stems:null,stem:'full'},{label:'back to original',detect:true});};
$('#audUndo').onclick=()=>{const h=S.cur&&stepAudio(S.cur.hist,S.cur.redo);if(h)toast('Undid '+h.label);};
$('#audRedo').onclick=()=>{const h=S.cur&&stepAudio(S.cur.redo,S.cur.hist);if(h)toast('Redid '+h.label);};
$('#audNext').onclick=()=>showSub('chop');
// print: the edited audio becomes a sample of its own in the Library, and a .wav file
$('#audPrint').onclick=async()=>{const c=S.cur;if(!c)return;const root=c.name.replace(/ \(print( \d+)?\)$/,'');let k=1,name;do{name=root+' (print'+(k>1?' '+k:'')+')';k++;}while(S.lib.some(i=>i.name===name));
 const it={id:Date.now()+Math.random(),name,buf:c.buf,src:'Print',bpm:c.bpm,key:c.key,an:c.an,credit:c.credit};S.lib.unshift(it);renderLib();audioOp({buf:c.buf,orig:c.buf,stems:null,stem:'full',name,src:it},{label:'print',lib:it});
 const file=name.replace(/[^\w .()-]+/g,'_')+'.wav';await saveFile(file,new Blob([wav(c.buf,+$('#bits').value||24)],{type:'audio/wav'}),'audio/wav');};
window.addEventListener('resize',()=>{if(open())render();});
window.__aud={A,render,play:()=>play(),halt,open};
render();
}
/* ===== AUDIO END ===== */
