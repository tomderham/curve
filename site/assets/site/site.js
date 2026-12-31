// Curve's website. Each part runs only on a page that has it, so every page can share this file.
{
const $=i=>document.getElementById(i), RM=matchMedia('(prefers-reduced-motion:reduce)'), HERE=document.currentScript.src.replace(/[^/]*$/,'');
const anim={}, still={}, ticks=[], on=(id,f)=>{if($(id))f()};
// a row of buttons that choose one thing
const pick=(el,items,show,first=0)=>{el.innerHTML=items.map((t,i)=>`<button type="button" data-i="${i}">${t}</button>`).join('');
 const set=i=>{[...el.children].forEach((b,k)=>b.setAttribute('aria-pressed',k===i));show(i)};
 el.onclick=e=>{const b=e.target.closest('button');if(b)set(+b.dataset.i)};set(first);return set};
// buttons already in the page: each shows its own item in the lists given
const choose=(el,show,first=0)=>{const b=[...el.children],set=i=>{b.forEach((x,k)=>x.setAttribute('aria-pressed',k===i));show(i,b[i])};el.onclick=e=>{const x=e.target.closest('button');if(x)set(b.indexOf(x))};set(first)};
on('preB',()=>{for(const k of['pre','mas']){const im=$(k).querySelectorAll('img'),t=$(k).querySelectorAll('.say p');choose($(k+'B'),i=>{im.forEach((m,n)=>{m.classList.toggle('on',n===i);m.setAttribute('aria-hidden',n!==i)});t.forEach((m,n)=>m.hidden=n!==i)})}});
on('grB',()=>choose($('grB'),i=>[...$('gr').children].forEach((m,n)=>m.hidden=n!==i)));
on('fxB',()=>choose($('fxB'),(i,b)=>[...$('fx').children].forEach(m=>m.hidden=!m.dataset.for.includes(b.dataset.for))));
// sound demos: dry and wet run together, and the switch crossfades
let ac,cur=null;const cache={};
const load=id=>cache[id]??=Promise.all((id.includes(':')?id.split(':'):[id+'-dry',id+'-wet']).map(k=>fetch(`${HERE}audio/${k}.flac`).then(r=>{if(!r.ok)throw Error(r.status);return r.arrayBuffer()}).then(b=>ac.decodeAudioData(b)))).catch(e=>{delete cache[id];throw e});
const player=(el,first,say=['Effect on','Effect off'])=>{let id=first,on=true,at=0,len=0,want=false,nodes=null,gain,tok=0;
 el.innerHTML='<button type="button" class="play">Play</button><button type="button" class="sw" aria-pressed="true">'+say[0]+'</button><span role="status"></span>';
 const[p,s,m]=el.children,mix=()=>gain?.forEach((g,k)=>g.gain.setTargetAtTime(on===!!k?1:0,ac.currentTime,.015));
 const stop=()=>{tok++;want=false;nodes?.forEach(n=>n.stop());nodes=null;p.textContent='Play';if(cur===me)cur=null};
 const play=async()=>{ac??=new AudioContext();ac.resume();if(cur&&cur!==me)cur.stop();stop();cur=me;want=true;const t=++tok;p.textContent='Loading';m.textContent='';
  try{const b=await load(id);if(t!==tok)return;gain=b.map((_,k)=>{const g=ac.createGain();g.gain.value=on===!!k?1:0;g.connect(ac.destination);return g});at=ac.currentTime+.05;len=b[0].duration;nodes=b.map((x,k)=>{const n=ac.createBufferSource();n.buffer=x;n.loop=true;n.connect(gain[k]);n.start(at);return n});p.textContent='Stop'}catch{if(t===tok){stop();m.textContent='The sound couldn’t be loaded. Try again.'}}};
 p.onclick=()=>want?stop():play();s.onclick=()=>{on=!on;s.setAttribute('aria-pressed',on);s.textContent=on?say[0]:say[1];mix()};
 const me={stop,now:()=>nodes?Math.max(0,ac.currentTime-(ac.outputLatency||0)-at)%len:-1,wet:()=>on,go(n){const was=want;stop();id=n;if(was)play()}};return me};
// a list of sounds with a window and a few words each: [button, picture, sound, heading, text, facts]
const show=(k,l,extra,first=0)=>{const p=player(document.querySelector(`[data-snd=${k}]`),l[first][2]);pick($(k+'B'),l.map(x=>x[0]),i=>{const x=l[i];$(k+'I').src=`${HERE}img/${x[1]}.jpg`;$(k+'I').alt=x[6]||x[0];$(k+'H').textContent=x[3];$(k+'T').textContent=x[4];if($(k+'D'))$(k+'D').innerHTML=(x[5]||[]).map(d=>`<dt>${d[0]}</dt><dd>${d[1]}</dd>`).join('');p.go(x[2]);extra?.(i)},first)};
// drawing
const fit=c=>{const r=c.getBoundingClientRect(),d=Math.min(2,devicePixelRatio||1);if(!r.width)return null;c.width=r.width*d;c.height=r.height*d;const g=c.getContext('2d');g.scale(d,d);g.font='600 14px Archivo,sans-serif';return[g,r.width,r.height]};
const wave=t=>.62*Math.sin(t)+.3*Math.sin(2.7*t+1)+.16*Math.sin(6.1*t);
let clock=0;
// Drive's circuits
on('drB',()=>{
const mo={'11': 'Ibanez TS808 Tube Screamer', '12': 'Boss SD-1 Super OverDrive', '13': 'Paul Cochrane Timmy', '14': 'Boss OD-2 Turbo OverDrive', '15': 'Klon Centaur', '21': 'ProCo RAT 2', '22': 'Boss DS-1 Distortion', '23': 'Marshall DriveMaster', '24': 'Marshall ShredMaster', '31': 'Dallas Arbiter Fuzz Face', '32': 'Shin-ei FY-2 Companion Fuzz', '41': 'Dallas Rangemaster', '42': 'MXR Micro Amp', '43': 'Xotic EP Booster', '44': 'SIB Echodrive'};
const dr=[
['11','TS-style','TS','A late-1970s op-amp overdrive. The clean note always passes, with soft clipping over the mids, so it cuts through a band.'],
['12','SD-style','SD','Its diodes don’t match, so the top of the wave clips before the bottom. Even harmonics, more gain and a tighter low end.'],
['13','Timmy-style','Transparent','Keeps the lows and the feel of your guitar. Three diode settings take it from compressed to wide open.'],
['14','OD-2-style','OD','Transistors, with no op-amp chips. One path is smooth and warm; Turbo stacks a second stage for a lead with real push.'],
['15','Klon-style','Clean Blend','Germanium diodes with your clean sound mixed back in. As the gain goes up, the clean part steps aside.'],
['21','RAT-style','Rodent','Its op-amp can’t keep up with all that gain, and the lag rounds the edges into a thick buzz.'],
['22','DS-style','DS','A transistor booster slams into silicon diodes. Set the tone knob midway and the mids drop out.'],
['23','DriveMaster-style','Guv','Two gain stages into red LEDs, which clip late and hard. It feels open, like a stack turned up.'],
['24','ShredMaster-style','Shred','The same two stages into silicon diodes, with a Contour knob that digs out the mids.'],
['31','Fuzz Face-style','Face','Two germanium transistors from the 1960s. Pick lightly and it cleans up under your fingers.'],
['32','FY-2-style','FY','A second stage starved so hard that it breaks up on the quietest note. Nasal, rude and brilliant.'],
['41','Rangemaster-style','Treble','One germanium transistor that lifts the top and pushes an amp over the edge.'],
['42','Micro Amp-style','Op-Amp','Flat, simple gain, for when the solo has to step out in front.'],
['43','EP-style','JFET','A little lift and a little fullness. Many players never turn one off.'],
['44','Tube preamp','Tube','One small tube at the front of an echo pedal, used here on its own. Up to about 12 dB of lift, and it goes from glassy to furry as you lean in.']];
show('dr',dr.map(d=>[d[1],'d-'+d[0],'dr-dry:dr-'+d[0],d[1],d[3],[['Modeled on',mo[d[0]]],['In Curve',d[2]]],'Drive window set to '+d[2]]));
});
// the bucket brigade
on('bbC',()=>{
const pd=[['Chorus','chorus','The wide one','Two outputs, one with the chorus added and one with it taken away. In stereo it opens right up; in mono the difference cancels and leaves a plain, sweet chorus.',[['Modeled on','Boss CE-3 Chorus'],['Stages','1,024'],['Delay','4.1 to 5.8 ms'],['Controls','Rate, Depth, Mode']]],['Flanger','flanger','The jet','The shortest line of the five, swept so fast at the top that the notches whistle past. Turn up Res and it rings; push it further and it sings by itself.',[['Modeled on','Boss BF-2 Flanger'],['Stages','512'],['Delay','0.5 to 6.4 ms'],['Controls','Manual, Depth, Rate, Res']]],['Analog Delay','delay','The dark echo','Four thousand buckets and a clock that crawls. At the longest setting almost nothing above 3 kHz gets through, so repeats melt into the background.',[['Modeled on','Boss DM-2 Delay'],['Stages','4,096'],['Delay','20 to 300 ms'],['Controls','Repeat Rate, Echo, Intensity']]],['Vibrato','vibrato','The wobble','Only the bent sound, with no dry signal to lean on. Rise Time brings the wobble in slowly each time you step on the switch.',[['Modeled on','Boss VB-2 Vibrato'],['Stages','1,024'],['Speed','2 to 14 a second'],['Controls','Rate, Depth, Rise Time']]],['Bass Chorus','basschorus','The one with a backbone','The higher you set the effect, the more low end it leaves alone, so the string stays solid while everything above it moves.',[['Modeled on','Boss CE-2B Bass Chorus'],['Stages','1,024'],['Keeps clear below','60 to 300 Hz'],['Controls','Rate, Depth, E.Level']]]];
const snd=k=>(k==='basschorus'?'bc':'bb')+'-dry:'+k+'-wet',pp=player(document.querySelector('[data-snd=pd]'),snd('chorus'));
pick($('pdB'),pd.map(p=>p[0]),i=>{const p=pd[i];$('pdI').src=`${HERE}img/w-${p[1]}.jpg`;$('pdI').alt=`BBD Modulation set to ${p[0]}`;$('pdH').textContent=p[2];$('pdT').textContent=p[3];$('pdD').innerHTML=p[4].map(d=>`<dt>${d[0]}</dt><dd>${d[1]}</dd>`).join('');pp.go(snd(p[1]))});
const bbd=t=>{const q=fit($('bbC'));if(!q)return;const[g,W,H]=q,v=$('bbR').value/100,N=W<560?16:32,hold=.42-.36*v,k=W/(N+.0),mid=H*.5,A=H*.36,tick=Math.floor(t/hold/.5),fr=t/hold/.5-tick;
 g.strokeStyle='#2f3037';g.lineWidth=1;g.beginPath();g.moveTo(0,mid);g.lineTo(W,mid);g.stroke();
 for(let i=0;i<N;i++){const loss=Math.exp(-i/N*(.75-.45*v)),y=wave((tick-i)*hold*2.4)*A*loss,x=i*k,on=1-i/N*.45;g.fillStyle='#24252c';g.beginPath();g.roundRect(x+2,mid-A-6,k-4,2*A+12,5);g.fill();g.fillStyle=`rgba(199,131,230,${on})`;const h=Math.abs(y);g.beginPath();g.roundRect(x+2,y>0?mid-h:mid,k-4,Math.max(3,h),4);g.fill();
  if(i===(tick%N)&&fr<.6){g.strokeStyle='#ffffff66';g.lineWidth=2;g.beginPath();g.roundRect(x+2,mid-A-6,k-4,2*A+12,5);g.stroke()}}
 g.fillStyle='#d3d4dc';g.textAlign='left';g.fillText('In',4,18);g.textAlign='right';g.fillText('Out',W-4,18)};
const bo=()=>{const f=6850*(102400/6850)**($('bbR').value/100),ms=2048/f*1000,bw=Math.min(3.4,f/2000);$('bbO').innerHTML=`<b>${(f/1000).toFixed(1)} kHz</b> clock, <b>${Math.round(ms)} ms</b> of delay. ${f<14000?'Slow and dark.':f<50000?'Clearer, and closer behind you.':'A quick slapback.'}`};
$('bbR').oninput=()=>{bo();if(RM.matches)bbd(2)};bo();
anim.bbd=['bbC',bbd];
});
// the tape and its heads
on('tpC',()=>{
player(document.querySelector('[data-snd=tape]'),'tape');player(document.querySelector('[data-snd=slide]'),'tape-dry:slide-wet');
const modes=[['1',[0]],['2',[1]],['3',[2]],['2+3',[1,2]],['1+2',[0,1]],['1+3',[0,2]],['1+2+3',[0,1,2]]],ratio=[1,1.956,2.966];let hd=[1,2];
const d1=()=>{const r=$('tpR').value/100;return 153/(1+r*(153/55-1))};
const tape=t=>{const q=fit($('tpC'));if(!q)return;const[g,W,H]=q,rx=W*.13,sp=(W*.8-rx)/2.966,d=d1()/1000,per=2.4,yt=H*.36,slow=.42,T=t*slow;
 g.fillStyle='#5a3a26';g.fillRect(0,yt-13,W,26);g.fillStyle='#6f4a32';g.fillRect(0,yt-13,W,3);
 const v=sp/d;for(let n=Math.floor(T/per)-3;n<=T/per;n++)for(let e=0;e<4;e++){const age=T-n*per-e*d*ratio[hd[hd.length-1]];if(age<0)continue;const x=rx+age*v;if(x>W+20)continue;g.fillStyle=`rgba(190,255,165,${.95*.55**e})`;g.beginPath();g.roundRect(x-5,yt-11,10,22,4);g.fill()}
 const head=(x,l,on,hit)=>{g.fillStyle=on?'#dfe3e8':'#565862';g.beginPath();g.roundRect(x-15,yt+16,30,38,[4,4,8,8]);g.fill();g.fillStyle=hit?'#eaffdf':on?'#9fce8c':'#3a3b43';g.beginPath();g.arc(x,yt+70,6,0,7);g.fill();g.fillStyle=on?'#f1f1f4':'#8c8e98';g.textAlign='center';g.fillText(l,x,yt-26)};
 head(rx,W<560?'Rec':'Record',1,(T%per)<.05);ratio.forEach((r,i)=>{const dt=(T%per)-d*r;head(rx+sp*r,W<560?''+(i+1):'Head '+(i+1),hd.includes(i),hd.includes(i)&&dt>0&&dt<.05)});
 const y=H*.93,L=1.5;g.strokeStyle='#43444c';g.lineWidth=2;g.beginPath();g.moveTo(8,y);g.lineTo(W-8,y);g.stroke();const X=s=>12+s/L*(W-24);
 g.fillStyle='#f1f1f4';g.fillRect(X(0),y-H*.26,5,H*.26);const now=T%per;let ev=[[0,1]];for(let p=0;p<5;p++){const nx=[];for(const[a,b]of ev)for(const i of hd){const s=a+d*ratio[i],m=b*.62/Math.sqrt(hd.length);if(s<L&&m>.02)nx.push([s,m])}for(const[s,m]of nx){g.fillStyle=now>s&&now<s+.09?'#fff':'#9fce8c';g.fillRect(X(s),y-H*.26*m**.7,5,H*.26*m**.7)}ev=nx.slice(0,40)}
 g.fillStyle='#b3b5bf';g.textAlign='left';g.fillText('You',X(0)+10,y-H*.2);g.textAlign='right';g.fillText('1.5 s',W-10,y-8)};
const to=()=>{$('tpO').innerHTML='Echoes at '+hd.map(i=>`<b>${Math.round(d1()*ratio[i])} ms</b>`).join(', ').replace(/, ([^,]*)$/,' and $1')+(hd.length>1?', and again after each of those.':', then again and again.')+' Shown slowed down.'};
$('tpR').oninput=()=>{to();if(RM.matches)tape(2)};pick($('tpB'),modes.map(m=>m[0]),i=>{hd=modes[i][1];to()},3);
anim['tape-echo']=['tpC',tape];
});
// how the optical cell lets go, and the six compressors
on('opC',()=>{
const og=Object.keys(DATA.optical).sort((a,b)=>a-b);
const optical=()=>{const q=fit($('opC'));if(!q)return;const[g,W,H]=q,v=DATA.optical[og[$('opR').value]],x0=W<560?60:64,y0=30,X=s=>x0+(W-x0-14)*Math.sqrt(s/6),Y=d=>y0+(H-y0-36)*d/24;
 g.textBaseline='middle';g.textAlign='right';for(const d of[0,6,12,18,24]){g.strokeStyle='#2f3037';g.lineWidth=1;g.beginPath();g.moveTo(x0,Y(d));g.lineTo(W-14,Y(d));g.stroke();g.fillStyle='#b3b5bf';g.fillText(d?'−'+d+' dB':'0',x0-8,Y(d))}
 g.textAlign='center';g.textBaseline='alphabetic';for(const s of W<560?[.06,1,3,6]:[.06,.25,1,2,3,4,5,6])g.fillText(s<1?s*1000+' ms':s+' s',Math.min(W-26,X(s)),H-8);
 const path=(v)=>{g.beginPath();v.forEach((d,i)=>g[i?'lineTo':'moveTo'](X(6*(i/120)**2.2),Y(d/10)))};
 for(const k of og){g.strokeStyle='#7fe0b02b';g.lineWidth=1.5;path(DATA.optical[k]);g.stroke()}
 path(v);g.lineTo(X(6),Y(0));g.lineTo(X(0),Y(0));g.fillStyle='#7fe0b02e';g.fill();g.strokeStyle='#7fe0b0';g.lineWidth=3.5;path(v);g.stroke()};
const oo=()=>{const h=+og[$('opR').value],v=DATA.optical[h],at=s=>v[Math.round(120*(s/6)**(1/2.2))]/10,n=x=>x<.15?'fully recovered':`<b>${x.toFixed(1)} dB</b> down`;$('opO').innerHTML=`<b>${h<1?Math.round(h*1000)+' ms':h+' s'}</b>. One second after letting go: ${n(at(1))}. After five: ${n(at(5))}.`};
$('opR').oninput=()=>{oo();optical()};oo();
show('cp',[
['Optical','w-optical','comp-dry:comp-optical','The gentle one','Notes lean into each other and nothing jumps out. You notice it most when you switch it off.',[['Modeled on','UREI LA-3A'],['Turns down with','Light']]],
['FET','w-cp-fet','comp-dry:comp-fet','The fast one','It catches the front of the note, so every pluck lands with the same snap. The one for a part that has to be heard.',[['Modeled on','UREI 1176'],['Turns down with','A transistor']]],
['Variable-Mu','w-cp-varmu','comp-dry:comp-varmu','The slow, heavy one','A wall of tubes from the 1950s that lets go in its own time. Broad, warm and a little lazy, in the best way.',[['Modeled on','Gates Sta-Level'],['Turns down with','The amplifying tube itself']]],
['Tube Opto','w-cp-tubeopto','comp-dry:comp-tubeopto','The polished one','Light again, with a tube amplifier behind it and its own controls for attack and release. Steady, with a soft shine.',[['Modeled on','Tube-Tech CL 1B'],['Turns down with','Light']]],
['OTA','w-cp-ota','comp-dry:comp-ota','The squashed one','A 1970s pedal with two knobs. The pop at the start of the note is why players love it.',[['Modeled on','MXR Dyna Comp'],['Turns down with','One small chip']]],
['VCA','w-cp-vca','comp-dry:comp-vca','The endless one','A 1980s pedal that holds a note as if you’d never let go. Turn up Tone to keep it bright.',[['Modeled on','Boss CS-3'],['Turns down with','A voltage-controlled amplifier']]]].map(x=>[...x,'Compressor window set to '+x[0]]));
still.compressors=optical;
});
// a room from above
on('rmC',()=>{
const rooms=[['Control room','w-speakeremu','room-dry:room-control','A treated control room','The room Speaker Emulation starts with. Big speakers set into the front wall, and just enough space around them to feel real.',[['Room','5.3 × 7.5 × 2.8 m'],['Rings for','0.3 s'],['Speakers','Mains']]],['Live room','w-rm-live','room-dry:room-live','A wooden live room','Slatted walls, a wooden floor and a higher ceiling. The band sounds bigger, and a little further away.',[['Room','6.5 × 9 × 3.4 m'],['Rings for','0.8 s'],['Speakers','Midfield']]],['Small and bare','w-rm-small','room-dry:room-small','A spare bedroom','Hard walls close by and small speakers on stands. If your mix survives this, it will survive anywhere.',[['Room','3 × 3.8 × 2.4 m'],['Rings for','0.5 s'],['Speakers','Nearfield']]]];
show('rm',rooms.map(r=>[...r,'The Speaker Emulation window']));
const R0=()=>DATA.room[$('rmZ').value],geo=()=>{const r=R0(),L={x:r.w/2,y:Math.max(1.75,.38*r.l)},d=Math.min(2,(L.y-.35)/.866,(r.w/2-.35)/.5),S=[-1,1].map(s=>({x:L.x+s*d*.5,y:L.y-d*.866}));return{r,L,S,d}};
const room=t=>{const q=fit($('rmC'));if(!q)return;const[g,W,H]=q,{r,L,S,d}=geo(),rot=W>H*1.15,zf=.62+.038*$('rmZ').value,K=zf*(rot?Math.min((W-56)/r.l,(H-56)/r.w):Math.min((W-56)/r.w,(H-56)/r.l)),PX=p=>rot?[W/2+(p.y-r.l/2)*K,H/2+(p.x-r.w/2)*K]:[W/2+(p.x-r.w/2)*K,H/2+(p.y-r.l/2)*K];
 const a=PX({x:0,y:0}),b=PX({x:r.w,y:r.l}),tr=$('rmA').value/10;g.fillStyle='#1a1d2a';g.fillRect(a[0],a[1],b[0]-a[0],b[1]-a[1]);
 g.lineWidth=5+9*tr;g.strokeStyle=`rgb(${90-50*tr},${94-16*tr},${110+90*tr})`;g.strokeRect(a[0]-g.lineWidth/2,a[1]-g.lineWidth/2,b[0]-a[0]+g.lineWidth,b[1]-a[1]+g.lineWidth);
 const keep=1-.8*tr,paths=[];for(const s of S){paths.push([[s,L],1]);for(const im of[{x:-s.x,y:s.y,w:p=>p.x,v:0,a:'x'},{x:2*r.w-s.x,y:s.y,v:r.w,a:'x'},{x:s.x,y:2*r.l-s.y,v:r.l,a:'y'},{x:s.x,y:-s.y,v:0,a:'y'}]){const u=(im.v-im[im.a])/(L[im.a]-im[im.a]),h={x:im.x+(L.x-im.x)*u,y:im.y+(L.y-im.y)*u};paths.push([[s,h,L],keep*.9])}}
 const len=p=>p.slice(1).reduce((m,c,i)=>m+Math.hypot(c.x-p[i].x,c.y-p[i].y),0),mx=Math.max(...paths.map(p=>len(p[0]))),run=(t*2.6)%(mx+2.4);
 for(const[p,m]of paths){const direct=p.length===2,c=direct?'255,255,255':'125,177,255';g.strokeStyle=`rgba(${c},${.1+.35*m})`;g.lineWidth=direct?2:1.5;g.beginPath();p.forEach((c,i)=>g[i?'lineTo':'moveTo'](...PX(c)));g.stroke();
  let left=run;for(let i=1;i<p.length;i++){const l=Math.hypot(p[i].x-p[i-1].x,p[i].y-p[i-1].y);if(left<=l){const u=left/l,o=PX({x:p[i-1].x+(p[i].x-p[i-1].x)*u,y:p[i-1].y+(p[i].y-p[i-1].y)*u}),e=i>1?m:1;g.fillStyle=`rgba(${c},${.25+.75*e})`;g.beginPath();g.arc(o[0],o[1],direct?7:3+4*e,0,7);g.fill();break}left-=l}}
 for(const s of S){const o=PX(s),l=PX(L);g.save();g.translate(...o);g.rotate(Math.atan2(l[1]-o[1],l[0]-o[0]));g.fillStyle='#eef0f5';g.beginPath();g.roundRect(-13,-10,20,20,4);g.fill();g.fillStyle='#2768f5';g.fillRect(5,-7,3,14);g.restore()}
 const o=PX(L);g.fillStyle='#fff';g.beginPath();g.arc(o[0],o[1],10,0,7);g.fill();g.fillStyle='#2768f5';for(const s of[-1,1]){const e=rot?[o[0],o[1]+s*11]:[o[0]+s*11,o[1]];g.beginPath();g.arc(e[0],e[1],5,0,7);g.fill()}};
const ro=()=>{const{r,L,S,d}=geo(),s=S[0],side=Math.hypot(s.x+L.x,s.y-L.y),t=$('rmA').value;$('rmO').innerHTML=`<b>${r.w.toFixed(1)} × ${r.l.toFixed(1)} m</b>, treatment ${t*10}%. The nearest side wall answers <b>${((side-d)/.343).toFixed(1)} ms</b> after the speaker, and the room rings for <b>${r.rt[t].toFixed(2)} s</b>.`};
for(const i of['rmZ','rmA'])$(i).oninput=()=>{ro();if(RM.matches)room(1)};ro();
anim.room=['rmC',room];
});
// what each reverb leaves behind
on('rvC',()=>{
let rk='modern';const rvs=[['modern','Modern','A large hall','Smooth and full, with no grain to notice. The one to leave on.',[['Rings for','3.5 s'],['Try it on','Anything']]],['plate','Plate','A 1950s steel plate','Dense from the first instant, with the highs leading. Made for voices and snares, and lovely on electric piano.',[['Rings for','1.8 s'],['Try it on','Vocals, drums, keys']]],['vintage','Vintage','A late-1980s rack','16-bit, and proud of it. The echoes stay apart a little longer, so the tail has texture you can hear.',[['Rings for','2.8 s'],['Try it on','Big snares, synth stabs']]],['lofi','Lo-Fi','A budget box from the early 1980s','10-bit converters and a noise that rides along with the tail. Small, gritty and full of attitude.',[['Rings for','1.5 s'],['Try it on','Drum machines, guitars']]],['spring','Spring','Two coils in a tank','Every pluck sets off a chirp that bounces from end to end. Turn up Dwell and it splashes like a surf record.',[['Rings for','About 3 s'],['Try it on','Guitar, snare, dub']]],['cloud','Cloud','An ambient wash','It takes a third of a second to arrive and never quite sits still.',[['Rings for','8 s, and up to 30'],['Try it on','Pads, slow swells']]],['shimmer','Shimmer','Modern, with Shimmer','Each pass comes back an octave higher, so the chord grows a halo.',[['Rings for','6 s'],['Try it on','Guitar, piano']]],['bloom','Bloom','Modern, with Bloom','The note comes first. The room opens up behind it.',[['Swells for','0.6 s'],['Try it on','Clean guitar, strings']]]];
const heat=u=>{const c=[[17,18,22],[26,34,84],[52,88,214],[142,178,255],[255,255,255]],x=Math.min(3.999,u*4),i=x|0,f=x-i;return c[i].map((v,k)=>Math.round(v+(c[i+1][k]-v)*f))};
const verb=()=>{const q=fit($('rvC'));if(!q)return;const[g,W,H]=q,v=DATA.reverb[rk],T=v.length/28,o=new OffscreenCanvas(T,28),x=o.getContext('2d'),im=x.createImageData(T,28);for(let b=0;b<28;b++)for(let t=0;t<T;t++){const c=heat(v[b*T+t]/99),i=((27-b)*T+t)*4;im.data.set([...c,255],i)}x.putImageData(im,0,0);const x0=W<560?0:74;g.imageSmoothingEnabled=true;g.imageSmoothingQuality='high';g.drawImage(o,x0,0,W-x0,H-28);
 g.fillStyle='#b3b5bf';g.textAlign='right';if(x0){g.fillText('High',x0-12,16);g.fillText('Low',x0-12,H-34)}g.textAlign='center';for(let s=1;s<4;s++){g.fillStyle='#ffffff24';g.fillRect(x0+(W-x0)*s/4,0,1,H-28);g.fillStyle='#b3b5bf';g.fillText(s+' s',x0+(W-x0)*s/4,H-6)}};
show('rv',rvs.map(r=>[r[1],'w-rv-'+r[0],r[0]==='spring'?'spring-dry:spring-wet':'rv-dry:rv-'+r[0],r[2],r[3],r[4],'Reverb window set to '+r[1]]),i=>{rk=rvs[i][0];verb()});
still.reverb=verb;
});
// granular's modes
on('grnB',()=>show('grn',[['Loops','w-gr-loops','gr-dry:gr-loops','Music Box','Short stretches of your last notes go round at four speeds at once, the fast ones chiming two octaves up.',0,'Granular window set to Loops'],
['Texture','w-gr-texture','gr-dry:gr-texture','A wash that outlives the note','Tiny grains drift into a Cloud reverb. Stop playing and it carries on for a while without you.',0,'Granular window set to Texture'],
['Slicer','w-gr-slicer','gr-dry:gr-slicer','Your phrase, rearranged','Eight slices in a new order, in time with the song. A riff turns into a groove.',0,'Granular window set to Slicer'],
['Trails','w-gr-trails','gr-dry:gr-trails','Every note brings friends','Each note you play is answered by the last few, one after another, ringing over each other.',0,'Granular window set to Trails'],
['Drone','w-gr-drone','gr-dry:gr-drone','Hold is down','It caught the opening notes and keeps them glowing. The rest of the phrase plays over them.',0,'Granular window set to Drone'],
['Stutter','w-gr-stutter','gr-dry2:gr-stutter','Broken on purpose','Bursts of repeats cut into the playing, scrambled and thrown up and down an octave, with Crush on top.',0,'Granular window set to Stutter']]));
// a wave and the harmonics it picked up
const harm=(c,d,tint,bars)=>{const q=fit(c);if(!q)return;const[g,W,H]=q,sp=W<560?W*.56:W*.58,m=H*.47,A=H*.36;g.strokeStyle='#2f3037';g.lineWidth=1;g.beginPath();g.moveTo(0,m);g.lineTo(sp-20,m);g.stroke();
 const line=(f,c,w)=>{g.strokeStyle=c;g.lineWidth=w;g.lineJoin='round';g.beginPath();for(let i=0;i<=192;i++)g[i?'lineTo':'moveTo'](i/192*(sp-20),m-A*f(i));g.stroke()};line(i=>Math.sin(i/96*2*Math.PI),'#7a7c88',2);line(i=>d.w[i%96]/99,tint,4);
 g.fillStyle='#b3b5bf';g.textAlign='left';g.fillText('In',2,H-6);g.fillStyle=tint;g.fillText('Out',26,H-6);const bw=(W-sp)/10,by=H-30;d.h.forEach((h,i)=>{const y=(by-14)*h/60;g.fillStyle=i===0?'#7a7c88':bars[i%2?0:1];g.beginPath();g.roundRect(sp+i*bw+2,by-y,bw-4,Math.max(2,y),3);g.fill();if(W>560||i%2===0){g.fillStyle='#b3b5bf';g.textAlign='center';g.fillText(i+1,sp+(i+.5)*bw,H-6)}})};
// saturation
on('stC',()=>{
let sk='tape';const sts=[['tape','Tape','Peaks lean in','Tape at 15 inches a second, pushed hard. The peaks round off, the drums thicken and the whole loop pulls together.'],['transformer','Transformer','The low end speaks up','A core on the edge of full. Listen to the kick and the bass on small speakers: they’re suddenly there.'],['tube','Tube','It starts to bark','Two triodes run cold and driven. Loud notes growl, quiet ones stay sweet.']];
const satur=()=>harm($('stC'),DATA.sat[sk][$('stR').value],'#ffb066',['#ffd9b0','#ff8f4a']);
const so=()=>{const v=+$('stR').value,h=DATA.sat[sk][v].h,db=-6+v*3.75,e=h[1],o=h[2];$('stO').innerHTML=`<b>${db>0?'+':'−'}${Math.abs(db).toFixed(0)} dB</b>. ${Math.max(e,o)<22?'Barely there.':e>o+4?'Mostly even harmonics: warm and rounded.':o>e+4?'Mostly odd harmonics: firm and dense.':'Even and odd together: rough and rich.'}`};
$('stR').oninput=()=>{so();satur()};show('st',sts.map(x=>[x[1],'w-st-'+x[0],'sat-dry:sat-'+x[0],x[2],x[3],0,'Saturation window set to '+x[1]]),i=>{sk=sts[i][0];so();satur()});
still.saturation=satur;
});
// the resonator's five strings
on('rsC',()=>{
let ri=0,hit=-9;const rss=[['minor','A minor','Minor pad','A dark chord that hangs on for five seconds. The kick picks out its root.',['A2','E3','A3','C4','E4'],5],['major7','F major 7','Major seventh','Late-night and soft. The snare sets the whole thing glowing.',['F2','C3','E3','A3','E4'],4],['sus4','E sus4','Suspended wash','Never quite settles, so it works under almost any melody.',['E2','B2','E3','A3','B3'],12],['fifths','D fifths','Open drone','Bare fifths, neither happy nor sad. Play anything over it.',['D2','A2','D3','A3','D4'],10]];
const rcol=['#7f8bff','#a57bff','#d072ff','#ff72cc','#ff9b88'];
const reso=t=>{const q=fit($('rsC'));if(!q)return;const[g,W,H]=q,r=rss[ri],x0=52,L=W-x0-16,age=RM.matches?.25:t-hit;r[4].forEach((n,i)=>{const y=H*(i+.5)/5,a=age<0?0:Math.exp(-age*6.9/r[5]*(.8+.12*i))*H*.078,lob=i+1,c=rcol[i];g.fillStyle='#f1f1f4';g.textAlign='left';g.textBaseline='middle';g.fillText(n,6,y);
  const P=(s)=>{g.beginPath();for(let k=0;k<=120;k++)g[k?'lineTo':'moveTo'](x0+L*k/120,y+s*a*Math.sin(Math.PI*lob*k/120))};if(a>.4){g.beginPath();for(let k=0;k<=120;k++)g[k?'lineTo':'moveTo'](x0+L*k/120,y+a*Math.sin(Math.PI*lob*k/120));for(let k=120;k>=0;k--)g.lineTo(x0+L*k/120,y-a*Math.sin(Math.PI*lob*k/120));g.fillStyle=c+'2e';g.fill();g.strokeStyle=c+'66';g.lineWidth=1.5;P(1);g.stroke();P(-1);g.stroke()}
  g.strokeStyle=c;g.lineWidth=3;P(RM.matches?1:Math.sin(t*(22+7*i)));g.stroke()});g.textBaseline='alphabetic'};
$('rsK').onclick=()=>{hit=clock;if(RM.matches)reso(1)};
show('rs',rss.map(x=>[x[1],'w-rs-'+x[0],'reso-dry:reso-'+x[0],x[2],x[3],0,'Resonator window tuned to '+x[1]]),i=>{ri=i;hit=clock;$('rsO').innerHTML=`Tuned to <b>${rss[i][4].join(', ')}</b>, ringing for ${rss[i][5]} seconds. Drawn slowed down.`;reso(clock)});
anim.resonator=['rsC',reso];
});
// amps
on('awC',()=>{
player(document.querySelector('[data-snd=ro]'),'ro',['Fast','Slow']);
show('ga',[
['British 100','w-ga-british100','amp-dry:amp-british100','The wall','Late-1960s British muscle. Crunch that stays open when you hit it hard, and cleans up on the volume knob.',[['Modeled on','Marshall 1959 Super Lead'],['Preset','Classic Crunch']]],
['British 30','w-ga-british30','amp30-dry:amp-british30','The chime','Four small tubes with nothing holding them back. Here its two channels are joined, the bright one for the ring and the normal one for the body.',[['Modeled on','Vox AC30'],['Preset','Both Channels']]],
['American 85','w-ga-american85','amp85-dry:amp-american85','The big clean','Deep lows, glassy highs and a little spring reverb behind the notes. The amp that every pedal likes.',[['Modeled on','Fender Twin Reverb, AB763'],['Preset','Bright Clean']]],
['American 100','w-ga-american100','amp100-dry:amp-american100','The thick one','Gain stacked on gain. Heavy, saturated and tight enough to chug.',[['Modeled on','Mesa/Boogie Tremoverb'],['Preset','Modern Rhythm']]],
['British 80','w-ga-british80','amp-dry:amp-british80','The crunch','A 1970s British head with a thick, even middle. Chords break up and still sound big. Choose the 1972 circuit for more punch, or the mid-70s one for a softer edge.',[['Modeled on','Orange OR80'],['Preset','Thick Crunch']]],
['Bass: Tube 300','w-ba-tube300','bass-dry:bass-tube300','The rock rig','Round at the bottom, with a growl that comes up as you dig in.',[['Modeled on','Ampeg SVT-CL'],['Preset','Rock Growl']]],
['Bass: Solid-State 400','w-ba-solid400','bass-dry:bass-solid400','The punch','Fast and clear, with a front edge on every note.',[['Modeled on','Gallien-Krueger 800RB'],['Preset','Punchy Boost']]]].map(x=>[...x,'The '+x[0].replace('Bass: ','')+' window']));
const aw=[['british100','British 100','Volume'],['british30','British 30','Volume'],['american85','American 85','Volume'],['american100','American 100','Gain'],['british80','British 80','Volume']];let ak='british100';
const amp=()=>harm($('awC'),DATA.amp[ak][$('awR').value],'#f0c25a',['#ffe3a0','#e8973a']);
const ao=()=>{const h=DATA.amp[ak][$('awR').value].h,e=Math.max(h[1],h[3]),o=Math.max(h[2],h[4]),m=Math.max(e,o);$('awO').innerHTML=`<b>${$('awR').value}</b>. ${m<22?'Clean, with a touch of warmth.':m<36?'On the edge: soft notes stay clean, hard ones bite.':Math.abs(e-o)<7?'Both kinds of harmonics at once: thick and rowdy.':o>e?'Mostly odd harmonics: firm, square-shouldered crunch.':'Mostly even harmonics: round and sweet.'}`};
$('awR').oninput=()=>{ao();amp()};pick($('awB'),aw.map(a=>a[1]),i=>{ak=aw[i][0];$('awL').textContent=aw[i][2];ao();amp()});
still.amps=amp;
});
// one loop, five ideas
on('hmS',()=>{
const four=[['Am',4],['F',4],['C',4],['G',4]],hm=[
['A richer color','late','Late-night voicings','The same four chords with ninths and a thirteenth folded in, and the notes kept close together.','Neo-soul, Color',[['Am9',4],['Fmaj9',4],['Cmaj9',4],['G13',4]]],
['A sliding swap','slide','Chromatic slide','It starts somewhere new, then slides down one fret at a time.','Neo-soul, Swap',[['Cmaj9',4],['Em7',2],['E♭m7',2],['Dm7',4],['D♭9♯11',4]]],
['A turnaround','turn','Soul turnaround','The kind of loop that never quite finishes, so you always want one more time around.','City pop, Swap',[['Fmaj9',4],['E7',4],['Am7',4],['Gm7',2],['C7',2]]],
['Bossa nova','bossa','Slide in from above','The same song in a warmer country, with a quick run up to the last chord.','Bossa nova, Swap',[['Am9',2],['G♭9♯11',2],['Fmaj7',4],['Cmaj7',2],['Am7',1],['D7',1],['G7',4]]],
['A new section','hero','The hero’s return','Film music for when the clouds part: each chord a step higher than the last, and a bright one to land on.','Film score, Go',[['F',4],['G',4],['A',8]]]];
let hi=0;const p=player(document.querySelector('[data-snd=hm]'),'hm-loop:hm-late',['Playing the idea','Playing your loop']),strip=(el,l)=>{el.innerHTML=l.map(c=>`<span style="flex:${c[1]}">${c[0]}</span>`).join('')};
strip($('hmL'),four);pick($('hmB'),hm.map(h=>h[0]),i=>{hi=i;const h=hm[i];strip($('hmS'),h[5]);$('hmH').textContent=h[2];$('hmT').textContent=h[3];$('hmG').textContent=h[4];p.go('hm-loop:hm-'+h[1])});
const light=(el,l,b)=>{let t=0;l.forEach((c,k)=>{const on=b>=t&&b<t+c[1];t+=c[1];el.children[k].classList.toggle('on',on)})};
ticks.push(()=>{const t=p.now(),b=t<0?-1:t*92/60%16,w=p.wet();light($('hmL'),four,w?-1:b);light($('hmS'),hm[hi][5],w?b:-1);$('hmL').classList.toggle('off',t>=0&&w);$('hmS').classList.toggle('off',t>=0&&!w)});
});
// a set, song by song
on('sgB',()=>{
const B='#3b82f6',T='#2dd4bf',V='#a78bfa';
const O='#ffb020',Gn='#4ade80',R='#ff5a4a',P='#a78bfa',set=[
 ['Opener','Guitar, 104 BPM','Straight in with a dirty rhythm and a short slap of tape.',[['Drive','#62a65a'],['Tape Echo','#9fce8c'],['Master',B]],[['Overdrive',Gn],['Tape Echo',Gn],['Solo boost',O],['Tuner',T],['Previous song',B],['Next song',B],['Tap tempo',P],['Mute',R]]],
 ['The quiet one','Guitar and loops, 76 BPM','A drum loop under clean chorus. Shimmer rises behind the last verse.',[['Loop Player',B],['BBD Modulation','#3fa3a8'],['Reverb','#5f86d9'],['Master',B]],[['Start drums',O],['Next loop',O],['Chorus',Gn],['Freeze reverb','#bfe3ff'],['Previous song',B],['Next song',B],['Tap tempo',P],['Mute',R]]],
 ['The build','Bass and Looper, 96 BPM','Lay down a bass line, stack it, then play over the top.',[['Compressor','#d8c25a'],['BBD Modulation','#285f98'],['Looper',B],['Master',B]],[['Record',R],['Play once',Gn],['Undo',O],['Stop',R],['Previous song',B],['Next song',B],['Half speed',P],['Clear',R]]],
 ['Closer','Your synth, 122 BPM','A soft synth into a deep phaser. The filter is on the expression pedal.',[['Your synth',V],['Envelope Filter','#5cc35a'],['Phaser','#6f8fa8'],['Digital Delay','#6f9fd8'],['Master',B]],[['Phaser',Gn],['Delay',Gn],['Hold delay','#bfe3ff'],['Start drums',O],['Previous song',B],['Next song',B],['Tap tempo',P],['Mute',R]]]];
pick($('sgB'),set.map(s=>`<b>${s[0]}</b><span>${s[1]}</span>`),i=>{const s=set[i];$('sgH').textContent=s[0];$('sgT').textContent=s[2];$('sgC').innerHTML=s[3].map(c=>`<li><span style="--c:${c[1]}">${c[0]}</span></li>`).join('');$('sgF').innerHTML=s[4].map(f=>`<div style="--c:${f[1]}"><i></i>${f[0]}</div>`).join('')});

});
// which page this is: a page of its own on the site, or one of several in the preview
let page=document.body.dataset.page;
const draw=t=>{anim[page]?.[1](t);still[page]?.()};
if(page==='all'){const V=[...document.querySelectorAll('main')].map(m=>m.id.slice(2));page='home';
 // back and forward return to where you were on a page, as a browser does; a link starts at its top
 const spot={};let clicked=false;addEventListener('click',e=>{if(e.target.closest('a[href^="#"]'))clicked=true},true);
 history.scrollRestoration='manual';addEventListener('scroll',()=>{spot[page]=scrollY},{passive:true});
 const route=first=>{const h=decodeURIComponent(location.hash.slice(1)),to=V.includes(h)?h:'home',y=clicked?0:spot[to]||0;clicked=false;if(to!==page&&cur)cur.stop();page=to;
  for(const p of V)$('v-'+p).hidden=p!==to;document.querySelectorAll('nav [data-part]').forEach(a=>a.dataset.part===$('v-'+to).dataset.part?a.setAttribute('aria-current','true'):a.removeAttribute('aria-current'));
  scrollTo({top:first?0:y,behavior:'instant'});draw(2)};
 addEventListener('hashchange',()=>route());route(true)}else draw(2);
const seen=c=>{const r=c.getBoundingClientRect();return r.bottom>0&&r.top<innerHeight};
const loop=ms=>{clock=ms/1000;const a=anim[page];if(!RM.matches&&a&&seen($(a[0])))a[1](clock);ticks.forEach(f=>f());requestAnimationFrame(loop)};
document.fonts?.ready.then(()=>still[page]?.());
addEventListener('resize',()=>draw(2));requestAnimationFrame(loop);
}
