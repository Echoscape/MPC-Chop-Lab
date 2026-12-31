// Every picture on Chop Lab's pages. bg(): a page's background with its fixed words. put(): one picture placed on a page.
// strip(): a picture with several frames, one under the other. Sizes and places go to layout.json for build_skin.py.
const FRAMES=41,out=[];
function put(name,x,y,w,h,draw){out.push({name,x,y,w,h,draw})}
function strip(name,x,y,w,h,n,draw){out.push({name,x,y,w,h,frames:n,draw:c=>{for(let i=0;i<n;i++){c.save();c.translate(0,i*h);c.beginPath();c.rect(0,0,w,h);c.clip();draw(c,i,i/(n-1));c.restore()}}})}
const bg=(name,draw)=>put(name,0,0,1280,628,draw);
// One of several, or a switch: filled when on (as the app's pills), outlined when off.
function choice(name,x,y,w,h,text,size,k=PINK){for(const on of[0,1])put(name+(on?'_on':'_off'),x,y,w,h,c=>{card(c,0,0,w,h,on?{fill:k,edge:k,r:10}:{fill:P2,edge:EDGE,r:10});T(c,text,w/2,h/2+1,F.b(size),on?DARK:INK,'center',w-14)})}
// A button that does one thing per tap. k = its fill (none: a plain dark one).
function button(name,x,y,w,h,text,size,k,icon){for(const on of[0,1])put(name+(on?'_on':'_off'),x,y,w,h,c=>{card(c,0,0,w,h,{fill:on?'#fff':k||P2,edge:on?'#fff':k||EDGE,r:10});
 if(icon){c.fillStyle=on||k?DARK:INK;tri(c,w/2,h/2,size/2,icon)}else T(c,text,w/2,h/2+1,F.b(size),on||k?DARK:INK,'center',w-16)})}
// The lit look of a tile, laid over its button; a see-through button for things the plugin draws.
const lit=(name,w,h,text,size,k=PINK)=>put(name,0,0,w,h,c=>{card(c,0,0,w,h,{fill:k,edge:k,r:10});if(text)T(c,text,w/2,h/2+1,F.b(size),DARK,'center',w-14)});
const glass=(name,w,h,r=8)=>{for(const on of[0,1])put(name+(on?'_on':'_off'),0,0,w,h,c=>{if(on){box(c,0,0,w,h,r);c.fillStyle='rgba(255,255,255,.35)';c.fill()}else{c.fillStyle='rgba(0,0,0,.004)';c.fillRect(0,0,w,h)}})};

// ---- on every page: name, sample, tempo, key and Play
function head(c){c.fillStyle=BG;c.fillRect(0,0,1280,628);c.fillStyle='#0A0B0D';c.fillRect(0,0,1280,58);c.fillStyle=LN;c.fillRect(0,57,1280,1);
 T(c,'ECHOSCAPE',18,31,F.h(25),INK,'left',0,'2px');T(c,'CHOP LAB',186,32,F.b(16),CY,'left',0,'3px');
 for(const [t,x,w] of[['TEMPO',716,152],['KEY',876,140]]){card(c,x,7,w,44,{fill:P2,r:9});T(c,t,x+12,30,F.s(15),MUT,'left',0,'1px')}}
const PX=1026,PW=238;
for(const on of[0,1])put('play'+(on?'_on':'_off'),PX,5,PW,48,c=>{card(c,0,0,PW,48,{fill:on?P2:PINK,edge:PINK,r:10,width:3});c.fillStyle=on?PINK:DARK;
 if(on)c.fillRect(26,15,18,18);else tri(c,34,24,11,'r');T(c,on?'STOP':'PLAY FLIP',on?PW/2+12:PW/2+16,25,F.b(24),on?INK:DARK)});

// ---- the loop: 64 columns. tint = the chop's colour behind (lit = the picked chop), bar = two bars of loudness, num = the chop's number
function tint(c,i,w,h){const edge=i%5,col=(i/5|0)%6,lit=i/30|0,L=(a,b,k,on)=>{c.fillStyle=BG;c.fillRect(a,0,b-a,h);c.fillStyle=alpha(CHOP[k],on?.42:.15);c.fillRect(a,0,b-a,h);if(on){c.fillStyle=CHOP[k];c.fillRect(a,0,b-a,4);c.fillRect(a,h-4,b-a,4)}};
 if(!edge)return L(0,w,col,lit==1);const x=Math.round((edge-1)*w/4);if(x)L(0,x,(col+5)%6,lit==2);L(x,w,col,lit==1);c.fillStyle=CHOP[col];c.fillRect(x,0,2.5,h)}
function bars(c,i,w,h){[i/10|0,i%10].forEach((v,k)=>{const H=Math.max(2,(h-14)*v/9),bw=w/2-1.5;box(c,k*w/2+1,(h-H)/2,bw,H,bw/2);c.fillStyle='#F4F4F8';c.fill()})}
const num=(c,i,h,s)=>{if(i)T(c,String(i),2,h/2+1,F.m(s),CHOP[(i-1)%6],'left')};
const WAVES=[['a',32,98,19,110],['b',34,134,13,126]];   // FLIP's, CHOP's
for(const [n,x,y,w,h] of WAVES){strip('tint_'+n,x,y,w,h,90,(c,i)=>tint(c,i,w,h));strip('bar_'+n,x,y,w,h,100,(c,i)=>bars(c,i,w,h));strip('num_'+n,x,y+h+13,34,20,129,(c,i)=>num(c,i,20,17));
 strip('spot_'+n,x,y+h+1,64*w,10,65,(c,i)=>{c.fillStyle=LN;c.fillRect(0,3,64*w,3);if(i){c.fillStyle='#fff';box(c,(i-1)*w,0,w,9,4);c.fill()}});glass('wave_'+n,w,h,0)}

// ---- FLIP: the loop above, the 16 steps it is rearranged into below
const SX=i=>32+i*76,SW=74,SY=296;
const TOOLS=['PLACE','REPEAT','PITCH','BACKWARDS'],FLIPS=['STRAIGHT','REVERSE','SHUFFLE','STUTTER','HALF-TIME','SKIP','RANDOM'];
bg('bg_flip',c=>{head(c);card(c,16,66,1248,178);cap(c,'The loop',34,84,INK);card(c,16,250,1248,190,{edge:'#4a3345'});cap(c,'Your flip',34,269,PINK);
 T(c,'tap a chop to pick it',1246,84,F.s(18),MUT,'right');
 card(c,16,446,1248,80);cap(c,'Tap a step to',34,466);
 card(c,16,532,1248,88);cap(c,'Flip style',34,550)});
strip('chop',0,SY,SW,97,129,(c,i)=>{if(!i){card(c,0,0,SW,97,{fill:'#22242C',edge:LN,r:9});c.fillStyle='#4a4e5c';c.beginPath();c.arc(SW/2,48,4,0,7);c.fill();return}
 box(c,0,0,SW,97,9);c.fillStyle=CHOP[(i-1)%6];c.fill();T(c,String(i),9,20,F.m(27),DARK,'left')});
strip('sbar',0,SY+38,16,54,64,(c,i)=>{if(i)[i>>3,i&7].forEach((v,k)=>{const H=Math.max(3,52*v/7);box(c,k*8+1,(54-H)/2,6,H,3);c.fillStyle='rgba(14,15,18,.82)';c.fill()})});
strip('pitch',0,SY+100,42,28,49,(c,i)=>{if(i!=24){const v=i-24;c.fillStyle=v>0?CY:YEL;box(c,0,1,42,26,6);c.fill();T(c,(v>0?'+':'−')+Math.abs(v),21,15,F.m(19),DARK)}});
strip('mark',0,SY,SW,130,16,(c,i)=>{const reps=(i&3)+1,back=i&4,hand=i&8;if(back){c.fillStyle=DARK;tri(c,SW-15,20,9,'l')}
 if(reps>1){c.fillStyle='#fff';box(c,45,101,29,26,6);c.fill();T(c,'×'+reps,59.5,115,F.m(18),DARK)}if(hand){c.fillStyle='#fff';box(c,SW/2-13,91,26,5,2.5);c.fill()}});
strip('nowstep',28,284,1224,10,17,(c,i)=>{for(let s=0;s<16;s++){box(c,4+s*76,3,SW,4,2);c.fillStyle=s%4?LN:'#555966';c.fill()}if(i){box(c,4+(i-1)*76,0,SW,10,5);c.fillStyle='#fff';c.fill()}});
put('nowbox',0,SY-1,SW+4,99,c=>{box(c,2.5,2.5,SW-1,94,10);c.lineWidth=5;c.strokeStyle='#fff';c.stroke()});
glass('step',SW,97,9);
TOOLS.forEach((t,i)=>choice('tool'+i,[34,276,430,584][i],478,[234,146,146,186][i],42,i?t:'PLACE PICKED CHOP',22,CY));
button('newflip',800,456,232,62,'NEW FLIP',28,PINK);button('back',1040,456,100,62,'BACK',23);button('clear',1148,456,100,62,'CLEAR',23);
const FX=i=>34+i*136;
FLIPS.forEach((t,i)=>{button('flip'+i,FX(i),564,130,48,t,21);lit('flip_lit'+i,130,48,t,21)});
choice('withmpc',1000,546,248,62,'PLAY WITH THE MPC',21,CY);

// ---- CHOP: cut it, pick a chop, move its start; the pads on the right
const CUTS=['16','32','8','HITS','1/4 BEAT','1/8 BEAT','BARS'],CX=i=>150+i*102;
bg('bg_chop',c=>{head(c);card(c,16,66,868,234);cap(c,'Chop by',34,96,INK);card(c,16,306,868,146);cap(c,'Picked chop',34,328,INK);cap(c,'starts at',330,328);T(c,'you hear each move',866,328,F.s(18),MUT,'right');
 card(c,16,458,868,162);SL.forEach(([t],i)=>cap(c,t,SLX(i),SLY(i)+14));
 card(c,892,66,372,554);cap(c,'Pads',910,88,INK);T(c,'as on your MPC',1246,88,F.s(18),MUT,'right')});
const SL=[['Pitch',1],['Sensitivity',0],['Volume',0],['Key lock',0],['Tempo',0],['Swing',0]],SLX=i=>34+(i%3)*284,SLY=i=>464+(i/3|0)*78;
CUTS.forEach((t,i)=>{button('cut'+i,CX(i),74,97,46,t,20);lit('cut_lit'+i,97,46,t,20)});
['−1/16','−50 ms','−10 ms','−1 ms','+1 ms','+10 ms','+50 ms','+1/16'].forEach((t,i)=>button('nudge'+i,34+i*105+(i>3?4:0),352,99,88,t,23));
SL.forEach(([t,mid],i)=>{const w=i==4?160:272;strip('sl'+i,SLX(i)-4,SLY(i)+32,w,40,FRAMES,(c,_,v)=>bar(c,8,11,w-16,18,v,i%3==1?CY:PINK,mid))});
['÷2','×2'].forEach((t,i)=>button('bpm'+i,SLX(4)+160+i*54,SLY(4)+30,50,44,t,21));
'ABCDEFGH'.split('').forEach((t,i)=>choice('bank'+i,908+i*43,106,40,46,t,22,CY));
const PDX=i=>908+(i%4)*86,PDY=i=>162+(3-(i>>2))*91;
strip('pad',0,0,82,87,129,(c,i)=>{if(!i){card(c,0,0,82,87,{fill:P2,r:9});return}box(c,0,0,82,87,9);c.fillStyle=CHOP[(i-1)%6];c.fill();T(c,'C'+i,11,60,F.h(28),DARK,'left')});
put('padpick',0,0,82,87,c=>{box(c,2.5,2.5,77,82,8);c.lineWidth=5;c.strokeStyle='#fff';c.stroke()});
put('padlit',0,0,82,87,c=>{box(c,0,0,82,87,9);c.fillStyle='rgba(255,255,255,.55)';c.fill()});
glass('padtap',82,87,9);
['ONE-SHOT','GATE','LOOP'].forEach((t,i)=>choice('mode'+i,908+i*115,536,110,72,t,20));

// ---- RECIPES: packs on the left, their recipes on the right, each with its 16 steps
const PACKS=['Sped-up Soul','Boom Bap','Dilla Drunk','Lo-fi Tape','Trap Bounce','Drill Slides','PlugnB','Future R&B','Hyperpop Glitch','Slushwave','K-pop Hooks','Jersey Club','Footwork Juke','UK Garage','House Stabs','Halftime','Stutter','Vocal Chops','Drumless','Chiptune','Reverse'];
const KX=i=>16+(i%3)*162,KY=i=>66+(i/3|0)*80,RY=i=>66+i*88;
PACKS.forEach((t,i)=>{button('pack'+i,KX(i),KY(i),156,74,t,21);lit('pack_lit'+i,156,74,t,21,CY)});
bg('bg_recipes',c=>{head(c);for(let r=0;r<5;r++)card(c,508,RY(r),680,82)});
put('row_lit',508,0,680,82,c=>card(c,0,0,680,82,{fill:'rgba(255,79,176,.16)',edge:PINK,width:4}));
strip('cell',0,0,42,40,49,(c,i)=>{[i/7|0,i%7].forEach((v,k)=>{box(c,k*21,0,18,40,4);c.fillStyle=v?CHOP[v-1]:LN;c.fill()})});
glass('row',680,82,12);
button('rows_up',1196,66,68,170,'',34,'','u');button('rows_down',1196,330,68,170,'',34,'','d');
button('surprise',508,512,236,106,'SURPRISE ME',29,PINK);button('surprise_all',752,512,212,106,'ANY PACK',26,CY);button('back2',972,512,140,106,'BACK',26);button('off',1120,512,144,106,'NO RECIPE',21);

// ---- FIND: the samples
const FLX=i=>16+(i/6|0)*592,FLY=i=>66+(i%6)*78;
bg('bg_find',c=>{head(c);for(let i=0;i<12;i++)card(c,FLX(i),FLY(i),584,72);card(c,16,540,584,80)});
strip('kind',0,0,44,44,4,(c,i)=>{if(i==1){[10,22,34,16,26].forEach((h,k)=>{box(c,3+k*8,22-h/2,5,h,2.5);c.fillStyle=CY;c.fill()})}
 if(i==2){c.fillStyle=YEL;box(c,3,8,17,12,4);c.fill();box(c,3,12,38,25,4);c.fill()}
 if(i==3){box(c,8,3,28,38,5);c.fillStyle=PINK;c.fill();c.fillStyle=DARK;[14,20,26].forEach(x=>c.fillRect(x,8,3,8));box(c,13,24,18,11,2);c.fill()}});
put('file_lit',0,0,584,72,c=>card(c,0,0,584,72,{fill:'rgba(255,79,176,.18)',edge:PINK,width:4}));glass('file',584,72,12);
button('files_up',1200,66,64,190,'',34,'','u');button('files_down',1200,342,64,190,'',34,'','d');[['part_back','EARLIER'],['part_next','LATER'],['folder_up','FOLDER UP'],['drives','DRIVES',CY],['refresh','REFRESH'],['save_chops','SAVE CHOPS',PINK]].forEach(([n,t,k],i)=>button(n,608+[0,94,188,312,406,510][i],540,[90,90,120,90,100,146][i],80,t,20,k));

// ---- SOUND
const FX2=[['Cutoff',0],['Resonance',0],['Drive',0],['Attack',0],['Release',0],['Velocity',0],['Pad 1 note',0],['Flip note',0],['Flip seed',0]],QX=i=>34+(i%3)*414,QY=i=>74+(i/3|0)*92;
const G=[['Filter',['OFF','LOW','HIGH','BAND'],16,362,616],['Bit crush',['OFF','12','10','8','6','4'],16,494,616],['Lo-fi rate',['OFF','26k','22k','16k','11k','8k'],640,494,624],['New pad cuts the last',['NO','YES'],640,362,340]];
bg('bg_sound',c=>{head(c);card(c,16,66,1248,288);FX2.forEach(([t],i)=>cap(c,t,QX(i),QY(i)+16));G.forEach(([t,,x,y,w])=>{card(c,x,y,w,126);cap(c,t,x+18,y+24,INK)});card(c,988,362,276,126);cap(c,'All chops',1006,386,INK)});
FX2.forEach((_,i)=>strip('fx'+i,QX(i)-4,QY(i)+36,404,44,FRAMES,(c,_,v)=>bar(c,10,12,384,20,v,i%2?CY:PINK,0)));
G.forEach(([,o,x,y,w],g)=>o.forEach((t,i)=>{const k=(w-30)/o.length;choice(`g${g}_${i}`,Math.round(x+15+i*k),y+44,Math.round(k-6),70,t,23)}));
choice('reverse',1003,406,246,70,'BACKWARDS',23,CY);

async function names(){await Promise.all(['700 20px SG','600 20px Int','700 20px Int','700 20px JB'].map(f=>document.fonts.load(f)));return out.map(({name,x,y,w,h,frames})=>({name,x,y,w,h,frames:frames||1}))}
function render(name){const o=out.find(o=>o.name==name),k=document.createElement('canvas');k.width=o.w;k.height=o.h*(o.frames||1);o.draw(k.getContext('2d'));return k.toDataURL('image/png').split(',')[1]}
