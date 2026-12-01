/* Offline reader for Waveshare ZD8REC and its Z8C1 packets.
   Wire validation follows tools/capture_usb.py. Signal masks and validity follow gen2_decoder.h in the firmware folders. */
'use strict';
const CanReplay = (() => {
  const G = 9.80665;
  const car = {length:4265, width:1775, height:1310, wheelbase:2575, frontTrack:1520, rearTrack:1550,
    frontOverhang:861, tireWidth:215, tireDiameter:629.2, steeringRatio:13.5, cg:456, frontStatic:.56, frontRoll:.55};
  const groups = {}, fields = {};
  function group(id, ttl, definitions, decode) {
    const keys = [];
    for (const [key, label, unit = '', kind = 'line'] of definitions) {
      fields[key] = {key, label, unit, kind, id, col:keys.length, ttl};
      keys.push(key);
    }
    groups[id] = {keys, decode};
  }
  const bit = (v, mask) => Number(Boolean(v & mask));
  const u16 = (b,i) => b[i] | (b[i+1]<<8);
  const s16 = (b,i) => (u16(b,i)<<16)>>16;
  const s8 = v => (v<<24)>>24;
  const round = (v, digits=3) => +v.toFixed(digits);
  group('040',200,[['rpm','Engine speed','rpm'],['pedal','Accelerator','%'],['neutral','Neutral','','bit']], b =>
    [u16(b,2)&16383,round(b[4]/2.55,2),bit(b[3],128)]);
  group('041',500,[['acClutch','A/C compressor clutch','','bit']], b=>[bit(b[7],2)]);
  group('138',200,[['steer','Steering wheel','°'],['yaw','Yaw rate','°/s']], b=>[round(-.1*s16(b,2)),round(-.2725*s16(b,4),4)]);
  group('139',200,[['speed','Vehicle speed','km/h'],['brake','Brake pressure estimate','bar'],['brakeOn','Brake switch','','bit']], b=>
    [round((u16(b,2)&8191)*.015694*3.6,4),round(b[5]*1.28,2),bit(b[4],4)]);
  group('13b',200,[['ax','Longitudinal acceleration','g'],['ay','Lateral acceleration · left +','g']], b=>[round(-s8(b[7])*.1/G,5),round(s8(b[6])*.2/G,5)]);
  group('143',200,[['speed2','Alternate vehicle speed','km/h']],b=>[round((u16(b,3)&16383)*.015694*3.6,4)]);
  group('228',500,[['rev','Reverse','','bit']], b=>[bit(b[2],1)]);
  group('241',500,[['gear','Reported forward gear','','step'],['clutch','Clutch switch','','bit']], b=>{
    const g=(b[4]>>3)&7; return [g>=1&&g<=6?g:null,bit(b[5],128)];
  });
  group('345',2000,[['oil','Oil temperature','°C'],['water','Coolant','°C']],b=>[b[3]-40,b[4]-40]);
  group('390',500,[['air','Ambient temperature','°C'],['left','Left indicator lamp','','bit'],['right','Right indicator lamp','','bit']],b=>[b[4]/2-40,bit(b[6],4),bit(b[6],8)]);
  fields.air.ttl=2000;
  group('393',2000,[['fuel','Fuel estimate','%'],['fuelRaw','Fuel sensor code','raw']],b=>{const r=u16(b,4)&1023;return [r<1022?round(100-r/10.23,2):null,r];});
  group('3ae',500,[['indicator','Indicator mode code','raw','step']],b=>{const v=(b[3]>>4)&7;return [[0,1,3,5].includes(v)?v:null];});
  group('3ac',500,[['doorL','Driver door','','bit'],['doorR','Passenger door','','bit'],['park','Parking brake','','bit'],
    ['high','High beams','','bit'],['rev2','Reverse duplicate','','bit'],['brake2','Brake duplicate','','bit']],b=>
    [bit(b[4],1),bit(b[4],2),bit(b[6],32),bit(b[7],4),bit(b[6],16),bit(b[6],64)]);
  group('652',3000,[['unlock','Unlock bits','raw','step'],['doorL2','Driver door duplicate','','bit'],['doorR2','Passenger door duplicate','','bit']],b=>[b[2]&3,bit(b[3],1),bit(b[3],2)]);
  group('651',3000,[['high2','High beams duplicate','','bit']],b=>[bit(b[3],1)]);
  group('2d2',500,[['fan','Cooling fan candidate','','bit'],['acReq','A/C request candidate','','bit']],b=>[bit(b[4],32),bit(b[2],8)]);
  group('6b1',2500,[['clock','Vehicle clock','h:m:s','step']],b=>{
    const h=(b[2]>>1)&31,m=b[3],s=b[4];return [h<24&&m<60&&s<60?h*3600+m*60+s:null];
  });
  group('6e2',3000,['FL','FR','RL','RR'].map(w=>['tp'+w,'TPMS '+w+' code','raw','step']),b=>[3,4,5,6].map(i=>(b[i]>>1)>=126?null:b[i]));
  group('imu',150,[['imx','Board acceleration X','m/s²'],['imy','Board acceleration Y','m/s²'],['imz','Board acceleration Z','m/s²'],
    ['gx','Board gyro X','°/s'],['gy','Board gyro Y','°/s'],['gz','Board gyro Z','°/s']]);
  group('health',3500,[['qDrop','Radio queue drops'],['seqGap','Radio sequence gaps'],['bad','Bad radio packets'],['sdDrop','SD packet drops'],['imuDrop','SD IMU drops'],['flagDrop','SD flag drops'],['flags','Accepted flags']].map(([k,n])=>[k,n,'count','step']));
  group('gateway',1200,[...[
    ['rx','Received CAN frames'],['reject','Rejected CAN frames'],['missed','Driver missed'],['overrun','Driver overruns'],
    ['busErr','Bus errors'],['capDrop','Gateway capture drops'],['sendFail','Radio enqueue failures'],['sendCb','Radio callback failures']
  ].map(([k,n])=>[k,n,'count','step']),['lastSource','Last CAN source timestamp','ms','step'],['driverState','CAN driver state','raw','step'],
    ['canReady','Gateway CAN ready','','bit'],['sourceSeen','Gateway source seen','','bit'],['sequence','Radio packet sequence','count','step'],['uptime','Gateway uptime','ms','step']]);
  group('loads',100,[['fl','Front left load','%'],['fr','Front right load','%'],['rl','Rear left load','%'],['rr','Rear right load','%'],
    ['demand','Combined acceleration demand','g'],['longMean','Longitudinal · 250 ms','g'],['latMean','Lateral · 250 ms','g'],['front','Front axle load','%']]);
  group('ratio',110,[['target','Incoming gear target','rpm'],['gap','Engine minus target','rpm'],['dest','Target gear','','step']]);
  group('shiftRefs',100,[['shiftTarget','Shift destination target','rpm'],['viaTarget','Driver-reported fourth target','rpm'],['shiftGap','Engine minus shift target','rpm']]);
  group('mounted',150,[['fore','IMU forward','m/s²'],['rightward','IMU right','m/s²'],['vertical','IMU vertical','m/s²']]);
  // Optional notes for your own recordings, keyed by the file's SHA-256:
  // {label, fitted, initial, bump, events:[[ms, 'text', 'shift'|'start'|'bump'|'turn'], ...], condition}
  const recordingProfiles = {};
  const catalog=(hash,name)=>recordingProfiles[hash]||{label:name};
  function columns(count){return {t:[],v:Array.from({length:count},()=>[])};}
  function append(p,t,vals){p.t.push(t);for(let j=0;j<vals.length;j++)p.v[j].push(vals[j]);}
  function lower(a,v){let l=0,h=a.length;while(l<h){const m=(l+h)>>>1;if(a[m]<v)l=m+1;else h=m;}return l;}
  function upper(a,v){let l=0,h=a.length;while(l<h){const m=(l+h)>>>1;if(a[m]<=v)l=m+1;else h=m;}return l;}
  function quantile(a,q){if(!a.length)return null;const b=a.slice().sort((x,y)=>x-y),x=(b.length-1)*q,i=Math.floor(x);return b[i]+(b[Math.ceil(x)]-b[i])*(x-i);}
  function sortGroup(g){if(g.t.some((t,i)=>i>0&&t<g.t[i-1])){const idx=g.t.map((_,i)=>i).sort((a,b)=>g.t[a]-g.t[b]);g.t=idx.map(i=>g.t[i]);g.v=g.v.map(c=>idx.map(i=>c[i]));}}
  const crcTable=Array.from({length:256},(_,i)=>{let c=i;for(let j=0;j<8;j++)c=c&1?0xedb88320^(c>>>1):c>>>1;return c>>>0;});
  function crc(b,n){let x=-1;for(let i=0;i<n;i++)x=crcTable[(x^b[i])&255]^(x>>>8);return (x^-1)>>>0;}
  const hexTable=new Int16Array(128).fill(-1);
  '0123456789abcdef'.split('').forEach((c,i)=>{hexTable[c.charCodeAt(0)]=i;hexTable[c.toUpperCase().charCodeAt(0)]=i;});
  function packet(hex) {
    if(hex.length<136||hex.length>496||hex.length%2)return null;
    const b=new Uint8Array(hex.length/2);
    for(let i=0;i<b.length;i++){const h=hex.charCodeAt(2*i),l=hex.charCodeAt(2*i+1);if(h>=128||l>=128||hexTable[h]<0||hexTable[l]<0)return null;b[i]=hexTable[h]*16+hexTable[l];}
    const d=new DataView(b.buffer),u=(i)=>d.getUint32(i,true),n=b[6];
    if(u(0)!==0x3143385a||b[4]!==1||(b[5]&~3)||b[7]||n>9||b.length!==68+20*n||u(b.length-4)!==crc(b,b.length-4))return null;
    for(let i=0;i<n;i++){
      const k=64+i*20,id=u(k+4),dlc=b[k+8],fmt=b[k+9];
      if(dlc>8||(fmt&~3)||id>((fmt&1)?0x1fffffff:2047)||u16(b,k+18))return null;
      for(let j=fmt&2?0:dlc;j<8;j++)if(b[k+10+j])return null;
    }
    return {b,u,n,up:u(20),sequence:u(16),session:u(8)+'/'+u(12)};
  }
  function validNumbers(a,n){return a.length===n&&a.every(x=>x.trim()!==''&&Number.isFinite(Number(x)));}
  function freshRecord(name,hash){return {name,hash,groups:{},raw:{},ids:{},breaks:[],flags:[],duration:0,stop:false,source:'',stats:{packets:0,frames:0,errors:0,duplicates:0,sequenceGaps:0,sessions:0,imuSamples:0}};}
  async function parse(text,name,{hash='',raw=true,progress}={}){
    const r=freshRecord(name,hash), segs=[];let start=null,seg=null,header=null,pos=0,lines=0,stopped=false;
    const put=(o,k,t,a)=>append(o[k]||(o[k]=columns(a.length)),t,a);
    while(pos<text.length){
      let end=text.indexOf('\n',pos);if(end<0){r.stats.errors++;break;}
      let line=text.slice(pos,end).replace(/\r$/,'');pos=end+1;
      if(!header){const h=line.split(',');if(h.length!==3||h[0]!=='ZD8REC'||!['1','2'].includes(h[1]))throw Error('This file has no supported ZD8REC header.');header=h[1];r.firmware=h[2].slice(0,18);continue;}
      if(progress&&++lines%6000===0){progress(pos/text.length);await new Promise(resolve=>setTimeout(resolve,0));}
      if(line.length>550||stopped){r.stats.errors++;continue;}
      const [kind,stamp,...v]=line.split(',');const us=Number(stamp);
      if(!/^\d+$/.test(stamp)||!Number.isSafeInteger(us)){r.stats.errors++;continue;}
      if(kind==='START'){
        if(start!==null||v.length!==(header==='2'?10:6)||!['simulator','vehicle'].includes(v[0])||!validNumbers(v.slice(1),v.length-1)||
          !['0','1'].includes(v[1])||!['0','1'].includes(v[2])||(header==='2'&&!['0','1'].includes(v[6]))){r.stats.errors++;continue;}
        const gravity=header==='2'&&v[6]==='1'?v.slice(7).map(Number):null;
        if(gravity&&(Math.hypot(...gravity)<.799||Math.hypot(...gravity)>1.201)){r.stats.errors++;continue;}
        start=us;r.source=v[0];r.header={format:Number(header),imu:v[1]==='1',bias:v[2]==='1'?v.slice(3,6).map(Number):null,gravity};continue;
      }
      if(start===null||us<start){r.stats.errors++;continue;}
      const t=Math.round((us-start)/1000);
      if(kind==='I'&&validNumbers(v,6)){put(r.groups,'imu',t,v.map(Number));r.stats.imuSamples++;}
      else if(kind==='E'&&v.length===1&&/^\d+$/.test(v[0])&&+v[0]<=0xffffffff&&+v[0]>(r.flags.at(-1)?.[1]||0)){r.flags.push([t,+v[0]]);}
      else if((kind==='H'||kind==='STOP')&&v.length===7&&v.every(s=>/^\d+$/.test(s)&&+s<=0xffffffff)&&(kind!=='STOP'||t>=r.duration)){put(r.groups,'health',t,v.map(Number));if(kind==='STOP'){r.stop=true;stopped=true;}}
      else if(kind==='P'&&v.length===1){
        const p=packet(v[0]);if(!p){r.stats.errors++;continue;}
        if(!seg||seg.session!==p.session){seg={session:p.session,start:t,offsets:[],groups:{},raw:{},lastSeq:null,lastUp:null,up:p.up,valid:null,resets:[]};segs.push(seg);r.stats.sessions++;}
        if(seg.lastSeq!==null){const delta=(p.sequence-seg.lastSeq)>>>0;if(!delta||delta>=0x80000000){r.stats.duplicates++;continue;}r.stats.sequenceGaps+=delta-1;}
        if(seg.lastUp!==null)seg.up+=(p.up-seg.lastUp)>>>0;
        seg.lastUp=p.up;seg.lastSeq=p.sequence;seg.offsets.push(t-seg.up);
        const valid=(p.b[5]&3)===3;
        if(seg.valid!==null&&seg.valid!==valid)seg.resets.push(seg.up);
        seg.valid=valid;r.stats.packets++;r.stats.frames+=p.n;
        put(seg.groups,'gateway',seg.up,[...Array.from({length:10},(_,i)=>p.u(24+4*i)),bit(p.b[5],1),bit(p.b[5],2),p.sequence,p.up]);
        for(let j=0;j<p.n;j++){
          const k=64+j*20,id=p.u(k+4),len=p.b[k+8],fmt=p.b[k+9],age=(p.up-p.u(k))>>>0;
          const key=(fmt&1?'X':'')+id.toString(16).padStart(fmt&1?8:3,'0')+(fmt&2?'R':'');
          r.ids[key]=(r.ids[key]||0)+1;
          if(!valid||age>=0x80000000||fmt&2)continue;
          const ft=seg.up-age,bytes=p.b.subarray(k+10,k+18);
          if(raw)put(seg.raw,key,ft,[p.u(k+10),p.u(k+14),len]);
          if(!fmt&&len===8&&groups[key]?.decode)put(seg.groups,key,ft,groups[key].decode(bytes));
        }
      }else {r.stats.errors++;continue;}
      r.duration=Math.max(r.duration,t);
    }
    if(start===null)throw Error('The recording has no valid START record.');
    for(const [i,part] of segs.entries()){
      const offset=quantile(part.offsets,.01),floor=i?part.start:0,ceiling=segs[i+1]?.start??(r.duration+1);
      if(i)r.breaks.push(floor);
      r.breaks.push(...part.resets.map(q=>Math.max(floor,Math.round(q+offset))));
      for(const [src,dest] of [[part.groups,r.groups],[part.raw,r.raw]]){
        for(const [id,g] of Object.entries(src)){
          const acc=dest[id]||(dest[id]=columns(g.v.length));
          for(let j=0;j<g.t.length;j++){const t=Math.round(g.t[j]+offset);if(t<floor||t>=ceiling)continue;acc.t.push(t);for(let c=0;c<g.v.length;c++)acc.v[c].push(g.v[c][j]);}
        }
      }
    }
    r.breaks.sort((a,b)=>a-b);for(const g of [...Object.values(r.groups),...Object.values(r.raw)])sortGroup(g);
    if(!r.stats.packets&&!r.stats.imuSamples)throw Error('No usable CAN packets or IMU samples were found.');
    return r;
  }
  function local(id){return ['imu','health','mounted'].includes(id);}
  function crosses(r,a,b){return upper(r.breaks,a)!==upper(r.breaks,b);}
  function obs(r,key,t){
    const f=fields[key],s=f&&r.groups[f.id];if(!s||!s.t.length)return {v:null,age:null,state:'missing'};
    const i=upper(s.t,t)-1;if(i<0)return {v:null,age:null,state:'missing'};
    const age=t-s.t[i],v=s.v[f.col][i];
    if(age>f.ttl||(!local(f.id)&&crosses(r,s.t[i],t)))return {v:null,age,state:'stale'};
    return {v,age,state:v===null?'unavailable':'fresh'};
  }
  const val=(r,k,t)=>obs(r,k,t).v;
  function linear(r,key,t,maxGap=100){
    const f=fields[key],s=r.groups[f.id];if(!s)return null;
    const j=lower(s.t,t);if(s.t[j]===t)return s.v[f.col][j];
    if(j===0||j===s.t.length||s.t[j]-s.t[j-1]>maxGap||crosses(r,s.t[j-1],s.t[j]))return null;
    const a=s.v[f.col][j-1],b=s.v[f.col][j];return a==null||b==null?null:a+(b-a)*(t-s.t[j-1])/(s.t[j]-s.t[j-1]);
  }
  function cornerLoads(ax,ay){
    const front=car.frontStatic-ax*car.cg/car.wheelbase,sideF=car.frontRoll*ay*car.cg/car.frontTrack,sideR=(1-car.frontRoll)*ay*car.cg/car.rearTrack;
    const shares=[front/2-sideF,front/2+sideF,(1-front)/2-sideR,(1-front)/2+sideR];
    return shares.every(v=>v>=0&&v<=1)?shares.map(x=>x*100):null;
  }
  // Median observed change from clutch-switch press at 0/50/100/150/200 ms.
  // Recent-lift cohorts split at 25% prior pedal when both bins have >=4 examples.
  const recentLiftCurves={
    1:[[0,-4,-14,-35,-58],[0,6,18,-6,-29]],
    2:[[0,5,8,14,6],[0,26,83,124,144]],
    3:[[0,12,43,61,70],[0,52,142,209,246]],
    4:[[0,7,48,76,95]]
  };
  function earlyRpmCurve(oldGear,rpm,liftMs,priorPeak){
    if(!Number.isFinite(rpm)||!Number.isFinite(liftMs)||liftMs<0)return null;
    if(liftMs<500&&Number.isFinite(priorPeak)){
      const bins=recentLiftCurves[oldGear];
      return bins?.[priorPeak>=25&&bins.length>1?1:0]??null;
    }
    if(liftMs>=1800){
      if(oldGear===3&&rpm>=1700&&rpm<=2500)return [0,-30,-99,-162,-229];
      if(oldGear===2&&rpm>=950&&rpm<=1200)return [0,-5,-7,-6,-5];
    }
    return null;
  }
  function rpmOffset(curve,ms){
    const step=Math.max(0,Math.min(4,ms/50)),i=Math.floor(step);
    return curve[i]+(curve[Math.min(4,i+1)]-curve[i])*(step-i);
  }
  // Only the uninterrupted, off-pedal part of a clutch-down interval is comparable.
  function offPedalChange(r,start,ms){
    const stop=start+ms,engine=r.groups['040'],clutch=r.groups['241'];
    if(!engine||!clutch||crosses(r,start,stop))return {reason:'gap',delta:null};
    for(const [key,g,col] of [['pedal',engine,1],['clutch',clutch,1]]){
      const first=upper(g.t,start)-1,last=upper(g.t,stop)-1;
      if(first<0||start-g.t[first]>100||stop-g.t[last]>100||crosses(r,g.t[first],stop))return {reason:'gap',delta:null};
      for(let i=first;i<=last;i++){
        const v=g.v[col][i];
        if(v==null||(i>first&&g.t[i]-g.t[i-1]>100))return {reason:'gap',delta:null};
        // At a fractional press time use interpolated pedal at the boundary below.
        if(key==='pedal'&&g.t[i]>=start&&v>2)return {reason:'pedal',delta:null};
        if(key==='clutch'&&v!==1)return {reason:'released',delta:null};
      }
    }
    const pedals=[linear(r,'pedal',start),linear(r,'pedal',stop)];
    const a=linear(r,'rpm',start),b=linear(r,'rpm',stop);
    if(pedals.includes(null)||a===null||b===null)return {reason:'gap',delta:null};
    if(pedals.some(v=>v>2))return {reason:'pedal',delta:null};
    return {reason:'measured',delta:Math.round(b-a)};
  }
  function approachAtPress(r,s){
    const at=s.press,engine=r.groups['040'],times=engine.t,pedals=engine.v[1];
    const rpm=linear(r,'rpm',at),pedal=linear(r,'pedal',at);
    const early=offPedalChange(r,at,200);
    let liftMs=null,priorPeak=null,kind='Unknown approach';
    if(pedal!==null&&pedal>2)kind='On accelerator at press';
    else if(pedal!==null){
      const index=upper(times,at)-1;
      let i=index;
      while(i>=0&&pedals[i]!=null&&pedals[i]<=2){
        if(i===0||times[i]-times[i-1]>100||crosses(r,times[i-1],times[i]))break;
        i--;
      }
      if(i>=0&&pedals[i]>2){
        const firstLow=i===index?at:times[i+1];
        liftMs=at-firstLow;
        kind=liftMs<500?'Recent lift':'Sustained lift';
        const begin=lower(times,firstLow-350);
        if(begin<=i&&times[begin]-(firstLow-350)<=100&&!crosses(r,times[begin],at)){
          let peak=0;
          for(let k=begin;k<=i;k++){
            if(pedals[k]==null||(k>begin&&times[k]-times[k-1]>100)){peak=null;break;}
            peak=Math.max(peak,pedals[k]);
          }
          priorPeak=peak;
        }
      }
    }
    const curve=earlyRpmCurve(s.old,rpm,liftMs,priorPeak);
    return {kind,liftMs,priorPeak,early,reference200:curve?.[4]??null};
  }
  const signedRpm=n=>(n>0?'+':'')+n+' rpm';
  function describeApproach(a){
    if(!a)return '';
    const label=a.kind+(a.liftMs===null?'':' '+(a.liftMs/1000).toFixed(2)+' s');
    if(a.early.reason==='pedal')return a.kind==='On accelerator at press'?label:label+' · Accelerator reapplied within 200 ms';
    if(a.early.delta===null)return label+' · Off-pedal 200 ms unavailable';
    return label+' · First 200 ms '+signedRpm(a.early.delta)+
      (a.reference200===null?'':' (reference '+signedRpm(a.reference200)+')');
  }
  function pickupCue(r,s){
    // Compare 160 ms of engine and vehicle response after the final neutral exit.
    if(!s.neutral.length)return null;
    const points=[];
    for(let t=Math.ceil(s.neutral.at(-1)[1]/10)*10-150;t<=s.off;t+=10){
      const rpm=linear(r,'rpm',t),speed=linear(r,'speed',t),aligned=linear(r,'speed',t+120);
      const goal=aligned===null?null:aligned*r.ratios[s.next];
      const fresh=(key,expected)=>{const o=obs(r,key,t);return o.v===expected&&o.age<=100;};
      points.push({t,rpm,speed,goal,pedal:linear(r,'pedal',t),brake:linear(r,'brake',t),ax:linear(r,'ax',t),
        valid:fresh('clutch',1)&&fresh('neutral',0)&&fresh('rev',0)});
    }
    for(let i=15;i+16<points.length;i++){
      const a=points[i],b=points[i+16];
      if(crosses(r,points[i-15].t,b.t+120))continue;
      const window=points.slice(i,i+17),history=points.slice(i-15,i+17);
      if(history.some(p=>p.ax===null||p.pedal===null)||
         window.some(p=>!p.valid||p.brake===null||p.brake>2||p.goal===null||p.rpm===null||p.speed===null))continue;
      const error=a.rpm-a.goal;
      if(Math.abs(error)-Math.abs(b.rpm-b.goal)<120)continue;
      const pedals=history.map(p=>p.pedal);
      const meanAx=segment=>G*segment.reduce((total,p)=>total+p.ax,0)/segment.length;
      const tail=meanAx(window.slice(-6)),change=tail-meanAx(points.slice(i-12,i));
      const slow=error< -120&&b.rpm-a.rpm>=100&&b.speed-a.speed<=-.2&&Math.max(...pedals)<=2&&tail<-.65&&change<-.25;
      const fast=error>160&&a.rpm-b.rpm>=160&&b.speed-a.speed>=.2&&Math.min(...pedals)>=8&&
        Math.max(...pedals)-Math.min(...pedals)<=6&&tail>.65&&change>.25;
      if(slow||fast)return {t:a.t,end:b.t,rpm:Math.round(a.rpm),goal:Math.round(a.goal),error:Math.round(error)};
    }
    return null;
  }
  function prepare(r){
    if(r.ready)return r;
    r.profile=catalog(r.hash,r.name);r.shifts=[];r.events=[];r.ratios={};r.mount=null;
    makeShifts(r);makeLoads(r);makeMount(r);
    const highlights=(r.profile.events||[]).map(([t,label,type])=>({t,label,type,notable:true}));
    const shifts=r.shifts.map(s=>({t:s.on,label:s.launch?'Launch in first':s.old+' → '+s.next,type:s.launch?'start':'shift'}));
    r.events=[...highlights,...r.flags.map(([t,n])=>({t,label:'Recorder flag '+n,type:'flag'})),
      ...shifts.filter(e=>!highlights.some(h=>h.type===e.type&&Math.abs(h.t-e.t)<25))].sort((a,b)=>a.t-b.t);
    r.ready=true;return r;
  }
  function makeShifts(r){
    const clutch=r.groups['241'],engine=r.groups['040'];if(!clutch||!engine)return;
    const ct=clutch.t,gs=clutch.v[0],cl=clutch.v[1],edges=[];
    for(let i=1;i<ct.length;i++)if(cl[i]!==cl[i-1]&&ct[i]-ct[i-1]<=105&&!crosses(r,ct[i-1],ct[i]))edges.push({t:ct[i],in:cl[i]});
    const edgeTimes=edges.map(x=>x.t),fit=Array.from({length:7},()=>[]);
    for(let i=0;i<ct.length;i++){
      const t=ct[i],g=gs[i],e=lower(edgeTimes,t);if(!g||cl[i]||Math.abs(t-edgeTimes[e])<=750||Math.abs(t-edgeTimes[e-1])<=750)continue;
      const speed=linear(r,'speed',t+120),rpm=linear(r,'rpm',t);
      if(speed>12&&rpm>1000&&val(r,'neutral',t)===0&&val(r,'rev',t)===0)fit[g].push(rpm/speed);
    }
    for(let g=1;g<=6;g++)if(fit[g].length>=10)r.ratios[g]=quantile(fit[g],.5);
    function identify(lo,hi){
      const votes={};let n=0;
      for(let t=Math.ceil(lo/10)*10;t<hi;t+=10){
        if(val(r,'clutch',t)!==0||val(r,'neutral',t)!==0||val(r,'rev',t)!==0)continue;
        const v=linear(r,'speed',t),rpm=linear(r,'rpm',t);if(v===null||v<8||rpm===null||rpm<=800)continue;n++;
        let best=0,error=Infinity;
        for(const [g,ratio] of Object.entries(r.ratios)){const e=Math.abs(rpm/(v*ratio)-1);if(e<error){best=+g;error=e;}}
        if(best&&error<=.065)votes[best]=(votes[best]||0)+1;
      }
      for(const [g,k] of Object.entries(votes))if(k>=15&&k>=.7*n)return +g;
      return null;
    }
    for(let i=0;i<edges.length-1;i++){
      const on=edges[i].t,off=edges[i+1].t;if(!edges[i].in||edges[i+1].in||off-on<100||crosses(r,on,off))continue;
      const nextPress=edges[i+2]?.t??r.duration;
      const dest=identify(off+250,Math.min(off+1200,nextPress-20));
      let stand=false,moving=true,allForward=true,firstRoll=null;
      for(let t=on;t<off;t+=50){
        const v=val(r,'speed',t),rev=val(r,'rev',t);
        if(v===null||v<3)moving=false;
        if(v!==null&&v<=.2){stand=true;firstRoll=null;}
        if(stand&&v!==null&&v>=1&&rev===0)firstRoll??=t;
        if(rev!==0)allForward=false;
      }
      const old=identify(Math.max((edges[i-1]?.t??0)+100,on-1000),on-30);
      const next=dest||((firstRoll!==null&&val(r,'gear',Math.min(off+800,nextPress-50))===1)?1:null);
      if(!next||!r.ratios[next])continue;
      const launch=next===1&&firstRoll!==null&&val(r,'rev',off)===0;
      if(!launch&&(!allForward||!moving||!old||old===next||off-on>4000))continue;
      const pulses=[],neutral=[];
      let prev=null,hi=0,lowSince=null,nt=null;
      const begin=launch?firstRoll:on;
      for(let j=lower(engine.t,begin);j<engine.t.length&&engine.t[j]<off;j++){
        const tm=engine.t[j],p=engine.v[1][j],nn=engine.v[2][j];
        if(p>=15&&prev===null){prev=tm;hi=p;lowSince=null;}
        if(prev!==null){hi=Math.max(hi,p);if(p<5){lowSince??=tm;if(tm-lowSince>=40){if(lowSince-prev>=30)pulses.push({t:prev,peak:hi});prev=null;}}else lowSince=null;}
        if(nn&&nt===null)nt=tm;
        if(!nn&&nt!==null){if(tm-nt>=40)neutral.push([nt,tm]);nt=null;}
      }
      if(nt!==null&&off-nt>=40)neutral.push([nt,off]);
      if(prev!==null&&off-prev>=30)pulses.push({t:prev,peak:hi});
      const reportedAt=ct.findIndex((t,j)=>t>=off&&t<Math.min(off+1200,nextPress)&&gs[j]===next);
      r.shifts.push({on:begin,press:on,off,old,next,launch,pulses,neutral,end:Math.min(nextPress,reportedAt>=0?ct[reportedAt]+1:off+800)});
    }
    makeShiftReferences(r,engine);
    const p=r.groups.ratio=columns(3);let si=0;
    for(let i=0;i<engine.t.length;i++){
      const t=engine.t[i];while(si<r.shifts.length&&r.shifts[si].end<t)si++;
      const s=r.shifts[si],v=linear(r,'speed',t+120);
      let g=null;
      if(val(r,'rev',t)===0){
        if(s&&s.on<=t&&t<=s.end){if(!s.launch||!val(r,'neutral',t))g=s.next;}
        else if(val(r,'clutch',t)===0&&val(r,'neutral',t)===0)g=val(r,'gear',t);
      }
      const target=g&&r.ratios[g]&&v!==null?Math.round(v*r.ratios[g]):null;
      append(p,t,[target,target===null?null:Math.round(engine.v[0][i]-target),target===null?null:g]);
    }
  }
  function makeShiftReferences(r,engine){
    const refs=r.groups.shiftRefs=columns(3);
    r.shifts.forEach((s,index)=>{
      const previous=r.shifts[index-1],next=r.shifts[index+1];
      // Split the context between close shifts so a sample has just one destination.
      s.left=Math.max(0,s.on-(s.launch?1000:250),previous?(previous.off+s.on)/2:0);
      s.right=Math.min(r.duration,s.off+650,next?(s.off+next.on)/2:r.duration);
      s.via=r.profile.via&&Math.abs(s.on-r.profile.via.at)<5?r.profile.via.gear:null;
      s.ratioAt=null;
      let run=null,lastInside=null,previousTime=null,pulse=-1;
      for(let i=lower(engine.t,s.left);i<engine.t.length&&engine.t[i]<s.right;i++){
        const t=engine.t[i],rpm=engine.v[0][i],pedal=engine.v[1][i],neutral=engine.v[2][i];
        const speed=linear(r,'speed',t+120);
        const valid=speed!==null&&!crosses(r,t,t+120)&&val(r,'rev',t)===0;
        const target=valid?speed*r.ratios[s.next]:null;
        const via=valid&&s.via&&r.ratios[s.via]?Math.round(speed*r.ratios[s.via]):null;
        append(refs,t,[target===null?null:Math.round(target),via,target===null?null:Math.round(rpm-target)]);
        if(t>=s.on&&t<s.off){
          if(s.pulses[pulse+1]?.t===t)pulse++;
          if(pulse>=0){
            const p=s.pulses[pulse];
            if(pedal===p.peak&&p.peakAt==null)p.peakAt=t;
            if(p.rpm==null||rpm>p.rpm){p.rpm=rpm;p.rpmAt=t;}
          }
        }
        // A neutral sample, a missing speed or a sampling gap breaks ratio evidence.
        if(target===null||neutral!==0||t<s.on||(s.launch&&speed<5)||
           (previousTime!==null&&(t-previousTime>100||crosses(r,previousTime,t)))){run=null;lastInside=null;}
        previousTime=t;
        if(target===null||neutral!==0||t<s.on||(s.launch&&speed<5))continue;
        if(Math.abs(rpm-target)>Math.max(75,.04*target)){
          if(s.launch||lastInside===null||t-lastInside>40){run=null;lastInside=null;}
          continue;
        }
        run??=t;lastInside=t;
        if(s.ratioAt===null&&t-run>=(s.launch?200:180)&&
           (s.launch||t>=s.off+250&&run<=s.off+400))s.ratioAt=run;
      }
      // A null sample explicitly ends the short reference trace, including its readout.
      append(refs,s.right,[null,null,null]);
      s.approach=s.launch?null:approachAtPress(r,s);
      s.pickup=s.launch?null:pickupCue(r,s);
      const released=linear(r,'rpm',s.off),speed=linear(r,'speed',s.off+120);
      s.releaseError=released===null||speed===null||crosses(r,s.off,s.off+120)?null:Math.round(released-speed*r.ratios[s.next]);
      if(!s.launch&&s.next<s.old)s.pulses.forEach((p,i)=>{
        const limit=s.pulses[i+1]?.t??s.off;
        for(let j=lower(engine.t,p.peakAt??limit);j<engine.t.length&&engine.t[j]+100<limit;j++){
          if(engine.v[1][j]>2)continue;
          const after=offPedalChange(r,engine.t[j],100);
          if(after.delta!==null)p.afterLift={t:engine.t[j],delta:after.delta};
          break;
        }
      });
    });
  }
  function makeLoads(r){
    const base=r.groups['13b'];if(!base)return;
    const dst=r.groups.loads=columns(8);
    for(const t of base.t){
      if(crosses(r,t-120,t+120)){append(dst,t,Array(8).fill(null));continue;}
      let x=0,y=0,n=0;
      for(let ms=t-120;ms<=t+120;ms+=10){
        const a=linear(r,'ax',ms),b=linear(r,'ay',ms);if(a===null||b===null)break;x+=a;y+=b;n++;
      }
      if(n!==25){append(dst,t,Array(8).fill(null));continue;}
      x/=n;y/=n;const demand=Math.hypot(x,y),v=val(r,'speed',t),rev=val(r,'rev',t);
      const impact=Number.isFinite(r.profile.bump)&&Math.abs(t-r.profile.bump)<=2000;
      let load=null;
      if(!impact&&rev===0&&v!==null){
        if(v>5)load=cornerLoads(x,y);
        else if(v<.2&&demand<.08)load=cornerLoads(0,0);
      }
      append(dst,t,[...(load?load.map(q=>round(q,3)):Array(4).fill(null)),round(demand,4),round(x,4),round(y,4),load?round(load[0]+load[1],3):null]);
    }
  }
  const dot=(a,b)=>a.reduce((s,x,i)=>s+x*b[i],0);
  function makeMount(r){
    const p=r.groups.imu;if(!p)return;
    const t=p.t,idx=[],pt=i=>p.v.slice(0,3).map(c=>c[i]);let begin=null;
    function end(i){
      if(begin!==null&&i>begin&&t[i-1]-t[begin]>=3000)for(let j=begin;j<i;j++)if(t[j]>t[begin]+1000&&t[j]<t[i-1]-500)idx.push(j);
      begin=null;
    }
    for(let i=0;i<t.length;i++){
      const v=val(r,'speed',t[i]),rpm=val(r,'rpm',t[i]),yaw=val(r,'yaw',t[i]);
      if(i&&t[i]-t[i-1]>450)end(i);
      if(v!==null&&v<.2&&rpm>500&&rpm<1400&&yaw!==null&&Math.abs(yaw)<2)begin??=i;else end(i);
    }
    end(t.length);if(idx.length<20)return;
    const ref=p.v.slice(0,3).map(c=>quantile(idx.map(i=>c[i]),.5)),norm=Math.hypot(...ref);
    if(norm<7.8||norm>11.8)return;
    const up=ref.map(x=>x/norm),diff=i=>pt(i).map((x,j)=>x-ref[j]);let sum=[0,0,0],sa=0,n=0,cov=[0,0,0],saa=0;
    for(let i=0;i<t.length;i++){
      const v=val(r,'speed',t[i]),a=val(r,'ax',t[i]),b=val(r,'ay',t[i]),yaw=val(r,'yaw',t[i]);
      if(v===null||v<=8||a===null||b===null||yaw===null||Math.abs(yaw)>=3||Math.abs(b*G)>=1||Math.abs(a*G)<=.8)continue;
      const h=diff(i),z=dot(h,up);
      for(let k=0;k<3;k++){const x=h[k]-up[k]*z;sum[k]+=x;cov[k]+=x*a;}
      n++;sa+=a;saa+=a*a;
    }
    if(n<25||saa-sa*sa/n<.1)return;
    cov=cov.map((c,k)=>c-sum[k]*sa/n);const mag=Math.hypot(...cov);if(mag<.1)return;
    const f=cov.map(c=>c/mag),right=[f[1]*up[2]-f[2]*up[1],f[2]*up[0]-f[0]*up[2],f[0]*up[1]-f[1]*up[0]];
    const g=r.groups.mounted=columns(3);for(let i=0;i<t.length;i++){const v=diff(i);append(g,t,[round(dot(v,f)),round(dot(v,right)),round(dot(v,up))]);}
    r.mount={idle:idx.length,moving:n};
  }
  function shiftAt(r,t){const i=upper(r.shiftTimes||(r.shiftTimes=r.shifts.map(s=>s.on)),t)-1,s=r.shifts[i];return s&&t<=s.end?s:null;}
  function rawChannel(r,id,byte){
    const g=r.raw?.[id];if(!g)return null;
    return {t:g.t,v:g.t.map((_,i)=>g.v[2][i]>byte?(g.v[byte>>2][i]>>>(8*(byte%4)))&255:null)};
  }
  return {G,car,fields,groups,parse,prepare,obs,val,linear,lower,upper,crosses,cornerLoads,catalog,columns,append,quantile,packet,shiftAt,rawChannel,earlyRpmCurve,rpmOffset,describeApproach,signedRpm};
})();
if(typeof module!=='undefined'&&module.exports)module.exports=CanReplay;
