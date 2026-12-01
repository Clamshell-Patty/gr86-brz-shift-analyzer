/* One elapsed-time cursor drives every instrument and plot. */
'use strict';
(() => {
  const R=CanReplay,$=id=>document.getElementById(id),C=R.car;
  const palette=['#72e5bc','#ffbd73','#88bcfc','#dc9add','#bcd677','#9baab7','#ff8e8c','#baafea'];
  const known=JSON.parse($('recordings').textContent), recordings=known.map(k=>({name:k.name,hash:k.hash,packed:k.data,packedRaw:k.raw,label:R.catalog(k.hash,k.name).label}));
  $('recordings').textContent='';
  let rec=null,time=0,playing=false,frame=0,lastFrame=0,selection=0,section='Overview',left=0,right=1,gutter=135,rawMemo=null,rawMemoKey='',scrub=false,importing=false;
  const fmt=(v,n=0)=>Number.isFinite(v)?v.toFixed(n):'—';
  const pct=v=>Number.isFinite(v)?v.toFixed(1)+'%':'—';
  const tp=(ms,prec=2)=>{const scale=10**prec,q=Math.floor(Math.max(0,ms)*scale/1000+.000001);return Math.floor(q/(60*scale))+':'+((q%(60*scale))/scale).toFixed(prec).padStart(prec?prec+3:2,'0');};
  const clockTime=s=>Number.isFinite(s)?[Math.floor(s/3600),Math.floor(s/60)%60,s%60].map(v=>String(v).padStart(2,'0')).join(':'):'—';
  const put=(id,value)=>{const e=$(id);if(e.textContent!==value)e.textContent=value;};
  function svgInit(){
    const tx=185,ty=23,scale=.062,w=C.width*scale,len=C.length*scale;
    const cx=[tx-C.frontTrack*scale/2,tx+C.frontTrack*scale/2,tx-C.rearTrack*scale/2,tx+C.rearTrack*scale/2];
    const cy=[0,0,1,1].map(rear=>ty+(C.frontOverhang+rear*C.wheelbase)*scale);
    const pw=C.tireWidth*scale,diam=C.tireDiameter*scale;
    const patches=['FL','FR','RL','RR'].map((k,i)=>{
      const isLeft=i%2===0,lx=isLeft?32:338,anchor=isLeft?'start':'end',tip=isLeft?-1:1;
      return `<path d="M${cx[i]+tip*8} ${cy[i]}h${tip*20}l${tip*8} -7h${tip*19}" fill="none" stroke="#56676d" stroke-width="1"/>
        <text x="${lx}" y="${cy[i]-10}" text-anchor="${anchor}" font-size="10" fill="#acbac0">${k}</text>
        <text id="n${k}" x="${lx}" y="${cy[i]+10}" text-anchor="${anchor}" font-size="16" fill="#ffd297">—</text>
        <g transform="translate(${cx[i]} ${cy[i]})"><g id="t${k}"><rect x="${-pw/2}" y="${-diam/2}" width="${pw}" height="${diam}" rx="3" fill="#273036" stroke="#829293"/>
        <rect id="p${k}" x="${-pw/2+1}" y="-10" width="${pw-2}" height="20" rx="2" fill="#485456"/>
        <path d="M-4 -6h8m-8 6h8m-8 6h8" stroke="#162226" opacity=".45"/></g></g>`;
    }).join('');
    $('topview').innerHTML=`<defs><pattern id="dots" width="11" height="11" patternUnits="userSpaceOnUse"><circle cx="1" cy="1" r=".65" fill="#405056"/></pattern></defs>
      <rect x="10" y="12" width="350" height="294" rx="9" fill="url(#dots)"/>
      <g stroke="#516068" stroke-width=".7" stroke-dasharray="3 5"><path d="M185 13v287M87 ${cy[0]}h196M87 ${cy[2]}h196"/></g>
      <svg x="${tx-w/2}" y="${ty}" width="${w}" height="${len}" viewBox="0 0 100 240" preserveAspectRatio="none">
      <path d="M50 1Q19 1 10 12 5 21 4 45L2 75 5 108 5 157 1 184 3 212Q4 227 13 233 50 244 87 233 97 228 97 212L99 184 95 157 95 108 98 75 96 45Q95 17 85 10 73 1 50 1Z" fill="#34434a" stroke="#aebdc0" stroke-width="1.35"/>
      <path d="M12 48Q12 21 29 13Q50 7 71 13Q88 22 88 48L81 64Q50 55 19 64Z" fill="#384950" stroke="#617078"/>
      <path d="M12 82Q50 61 88 82L76 108Q50 99 24 108Z" fill="#15292f" stroke="#83989d"/>
      <path d="M17 88L23 115 22 157 12 173 11 111ZM83 88L77 115 78 157 88 173 89 111Z" fill="#14272d" stroke="#6a8189"/>
      <path d="M24 158Q50 164 76 158L85 177Q50 196 15 177Z" fill="#14292e" stroke="#81949a"/>
      <path d="M12 201Q50 212 88 201M12 221Q50 232 88 221M13 18l14 -5m46 0 14 5" fill="none" stroke="#9cadae" stroke-width="2"/>
      <path d="M7 216l12 3m62 0 12 -3" stroke="#c58678" stroke-width="2.5"/></svg>
      <g font-family="Consolas,monospace">${patches}<text x="185" y="310" text-anchor="middle" font-size="10" fill="#9aadb2">↑ FRONT</text></g>`;
    const ground=C.height,rx=C.length-C.frontOverhang-C.wheelbase,fx=C.length-C.frontOverhang,rad=C.tireDiameter/2;
    const wheel=(x,idx)=>`<g transform="translate(${x} ${ground-rad})"><circle r="${rad}" fill="#11191d" stroke="#95a3a7" stroke-width="16"/><circle r="${rad*.7}" fill="#2b393e" stroke="#687d82" stroke-width="13"/><g id="spoke${idx}" stroke="#a0afb1" stroke-width="14"><path d="M0 -187v374m-162 -280 324 187m-324 0 324 -187"/></g><circle r="38" fill="#708186"/></g>`;
    $('sideview').innerHTML=`<path d="M10 119h420" stroke="#48585e" stroke-dasharray="4 4"/>
      <svg x="27" y="1" width="386" height="118.6" viewBox="0 0 ${C.length} ${ground}" preserveAspectRatio="xMidYMax meet" overflow="visible">
      <g id="sideBody"><path d="M0 960Q0 750 135 690L550 587 1070 330Q1460 27 1780 9Q2150 -5 2460 130L2960 480 3760 594Q4080 640 4230 790L4265 989 4150 1060 3830 1090Q3800 632 3410 632Q3040 632 3010 1122L1230 1122Q1190 637 820 637Q450 637 424 1107L98 1065Z" fill="#37484f" stroke="#a4b4b7" stroke-width="17"/>
      <path d="M926 545L1300 286Q1530 95 1760 85L1703 507ZM1830 83Q2145 67 2390 193L2820 490 1785 500Z" fill="#142b31" stroke="#789098" stroke-width="12"/>
      <path d="M1740 548L1730 913 1860 983 2740 976 2850 655 2782 516M1870 588h135M3030 559l480 47M1310 1043h1540" stroke="#73868b" stroke-width="13" fill="none"/>
      <path d="M3860 689l283 83" stroke="#d1dfd7" stroke-width="30"/><path d="M70 776l273 -51" stroke="#b8796e" stroke-width="29"/></g>
      ${wheel(rx,0)}${wheel(fx,1)}</svg>`;
    const parts=[['wheel','Steering'],['cl','Clutch'],['br','Brake'],['ac','Accelerator']];
    $('inputs').innerHTML=parts.map(([k,label],i)=>`<div><svg class="inputsvg" viewBox="0 0 90 76" aria-hidden="true">${i===0?
        '<g id="wheelShape" transform="rotate(0 45 38)"><circle cx="45" cy="38" r="31" stroke="#889ba0" stroke-width="7" fill="none"/><path d="M15 33l21 4 9 24 9 -24 21 -4M45 48v20" stroke="#839499" stroke-width="5" fill="none"/><path d="M41 7h8" stroke="#72e5bc" stroke-width="6"/><circle cx="45" cy="39" r="10" fill="#34464b" stroke="#a4b7b8"/></g>':
        `<path d="M27 66h38" stroke="#34434a"/><circle cx="45" cy="8" r="4" fill="#687b81"/><g id="ped${k}"><path d="M44 10l-5 24" stroke="#879799" stroke-width="5"/><rect x="${i===3?34:25}" y="30" width="${i===3?19:39}" height="${i===3?34:25}" rx="4" fill="#526369" stroke="#a5b4b5"/><path d="${i===3?'M39 36v21m4 -21v21m4 -21v21':'M30 36h29m-29 6h29m-29 6h29'}" stroke="#27383d" stroke-width="2"/></g>`}</svg><span class="inputname">${label}</span><output class="inputval" id="val${k}">—</output></div>`).join('');
  }
  const statusList=[['left','Left signal','Off','On'],['right','Right signal','Off','On'],['doorL','Driver door','Shut','Open'],['doorR','Passenger door','Shut','Open'],['unlock','Unlock bits'],['park','Park brake','Off','On'],['high','High beams','Off','On'],['brakeOn','Brake lamp','Off','On'],['acReq','A/C request','Off','On'],['fan','Cooling fan','Off','On'],['oil','Oil'],['water','Coolant'],['air','Ambient'],['fuel','Fuel']];
  function initStates(){for(const [k,n] of statusList){const el=document.createElement('div');el.className='state';const l=document.createElement('span');l.textContent=n;const v=document.createElement('output');v.id='st'+k;el.append(l,v);$('states').append(el);}}
  const degree=v=>Number.isFinite(v)?Math.abs(v).toFixed(0)+'° '+(Math.abs(v)<.5?'':v>0?'L':'R'):'—';
  const sg=v=>Number.isFinite(v)?(v>0?'+':'')+v.toFixed(2)+' g':'—';
  let landmarkShift=null,landmarks=[];
  function updateLandmarks(s){
    if(landmarkShift!==s){
      landmarkShift=s;
      const events=s?[[s.launch?s.on:s.press,s.launch?'1 km/h':'Clutch down'],[s.off,'Switch released']]:[];
      if(s){
        s.neutral.forEach(([enter,exit],i)=>{
          events.push([enter,'Neutral'],[exit,s.via&&i===0?'Fourth · driver':'Neutral clears']);
        });
        if(s.ratioAt!=null)events.push([s.ratioAt,'Ratio agrees']);
        if(s.pickup)events.push([s.pickup.t,'Possible clutch pickup']);
        for(const p of s.pulses)if(p.afterLift)events.push([p.afterLift.t,'Lift after blip']);
      }
      landmarks=events.sort((a,b)=>a[0]-b[0]).map(([t,label])=>{
        const b=document.createElement('button');b.type='button';b.textContent=label;
        b.title=tp(t,3)+' · '+relative(t-s.off)+' s from switch release';
        b.onclick=()=>{pause();seekTo(t);};return {t,b};
      });
      $('shiftSteps').replaceChildren(...landmarks.map(item=>item.b));
    }
    for(let i=0;i<landmarks.length;i++){
      const {t,b}=landmarks[i];b.toggleAttribute('data-current',time>=t&&(i===landmarks.length-1||time<landmarks[i+1].t));
    }
  }
  function demandPlot(ax,ay){
    const x=a=>55-38*a,y=a=>53-38*a;
    const g=rec.groups.loads;let trail='',previous=null;
    if(g){const first=R.lower(g.t,time-1000),last=R.upper(g.t,time);
      for(let i=first;i<last;i++){const f=g.v[5][i],l=g.v[6][i];if(f===null||l===null){previous=null;continue;}
        const gap=previous===null||g.t[i]-previous>100||R.crosses(rec,previous,g.t[i]);
        trail+=(gap?'M':'L')+x(l).toFixed(1)+' '+y(f).toFixed(1);previous=g.t[i];}
    }
    $('ggTrail').setAttribute('d',trail);const point=$('ggPoint');point.style.display=ax===null||ay===null?'none':'';
    if(ax!==null&&ay!==null){point.setAttribute('cx',x(ay));point.setAttribute('cy',y(ax));}
  }
  function hint(key,o){
    const f=R.fields[key],source=/^[0-9a-f]{3}$/.test(f.id)?' · CAN 0x'+f.id.toUpperCase():'';
    return f.label+source+' · '+o.state+(o.age===null?'':' · '+Math.round(o.age)+' ms since sample');
  }
  function display(){
    if(!rec)return;
    const get=k=>R.val(rec,k,time),speed=get('speed'),rpm=get('rpm'),steer=get('steer'),cl=get('clutch'),br=get('brake'),ped=get('pedal'),gear=get('gear'),rev=get('rev'),n=get('neutral'),d=get('demand'),ax=get('longMean'),ay=get('latMean');
    put('readtime',tp(time));$('readtime').title=tp(time,3);$('seek').value=Math.round(time);$('seek').setAttribute('aria-valuetext',tp(time,3));
    put('speed',fmt(speed,1));put('rpm',fmt(rpm));put('demand',fmt(d,2));put('gear',rev===1?'R':n===1?'N':gear==null?'—':String(gear));put('gearNote',rev===1?'reverse':n===1?'neutral':'reported');
    put('clock',clockTime(get('clock')));put('long',sg(ax));put('lat',sg(ay));const vertical=get('vertical');put('heave',vertical===null?'—':fmt(vertical,1)+' m/s²');demandPlot(ax,ay);
    const front=get('front'),target=get('target'),diff=get('gap'),dest=get('dest'),s=R.shiftAt(rec,time);
    const impact=Number.isFinite(rec.profile.bump)&&Math.abs(time-rec.profile.bump)<=2000;
    let loadkind='Equilibrium estimate';
    if(impact)loadkind='Impact window';else if(rev===1)loadkind='Reverse';else if(front!==null&&speed<.2)loadkind='Static reference';else if(front===null)loadkind=speed!==null&&speed<=5?'Low speed':'Unavailable';
    put('loadkind',loadkind);put('front',pct(front));put('rear',pct(front===null?null:100-front));$('frontbar').style.width=(front??0)+'%';
    const wheels=['FL','FR','RL','RR'];wheels.forEach((w,i)=>{
      const v=get(w.toLowerCase()),patch=$('p'+w),height=v===null?12:Math.min(36,6+v*.65);put('n'+w,pct(v));
      patch.setAttribute('height',height);patch.setAttribute('y',-height/2);patch.setAttribute('fill',v===null?'#475251':`hsl(${58-Math.min(55,v)*.56} ${43+Math.min(45,v)}% ${26+Math.min(55,v)*.68}%)`);
      $('t'+w).setAttribute('transform','rotate('+(i<2&&steer!==null?-Math.max(-38,Math.min(38,steer/C.steeringRatio)):0)+')');$('t'+w).style.opacity=v===null?'.48':'1';
    });
    let mode='Unavailable';
    if(speed!==null&&ax!==null&&ay!==null){
      const move=rev===1?'Reversing':speed<.2?'Stationary':ax<-.12?(get('brakeOn')===1?'Braking':'Slowing'):ax>.12?'Accelerating':'Rolling';
      mode=move+(speed>3&&Math.abs(ay)>.14?' · '+(ay>0?'left':'right'):'');
    }
    put('motion',mode+(impact?' · bump window':''));$('sideBody').setAttribute('transform',`rotate(${ax===null?0:-Math.max(-4,Math.min(4,ax*4))} 2132 995)`);
    $('sideBody').style.opacity=ax===null?'.42':'1';
    const sp=rec.groups['139'];if(sp&&rec.distance){const i=R.upper(sp.t,time)-1,angle=i>=0?rec.distance[i]*360/(Math.PI*C.tireDiameter/1000):0;for(let j=0;j<2;j++)$('spoke'+j).setAttribute('transform','rotate('+angle%360+')');}
    put('valwheel',degree(steer));$('wheelShape').setAttribute('transform',`rotate(${steer===null?0:-steer} 45 38)`);$('wheelShape').style.opacity=steer===null?'.35':'1';
    put('valcl',cl===null?'—':cl?'Down':'Up');put('valbr',br===null?'—':fmt(br,1)+' bar');put('valac',ped===null?'—':fmt(ped)+'%');
    for(const [id,key] of [['speed','speed'],['rpm','rpm'],['demand','demand'],['valwheel','steer'],['valcl','clutch'],['valbr','brake'],['valac','pedal'],['clock','clock'],['heave','vertical']])$(id).title=hint(key,R.obs(rec,key,time));
    for(const [id,v] of [['cl',cl],['br',br===null?null:br/100],['ac',ped===null?null:ped/100]]){
      const e=$('ped'+id),f=Math.max(0,Math.min(1,v??0));e.setAttribute('transform',`translate(0 ${f*19}) translate(45 8) scale(1 ${1-f*.32}) translate(-45 -8)`);e.style.opacity=v===null?'.32':'1';e.querySelector('rect').setAttribute('fill',f>.02?(id==='br'?'#a56c43':'#44816b'):'#526369');
    }
    let shift=target===null?'Target RPM unavailable':`Target ${fmt(target)} rpm · ${diff>=0?'+':''}${fmt(diff)} rpm`;
    if(s){
      const via=s.via?' via '+s.via+' (driver)':'';
      const label=s.launch?'First-gear launch':s.old+' → '+s.next+via;
      shift=label+(s.pulses.length>1?' · '+s.pulses.length+' pedal pulses':'')+(s.launch?'':' · '+fmt((s.off-s.press)/1000,2)+' s switch')+' / '+shift;
    }
    put('shiftline',shift);$('shiftline').title='Offline destination '+(dest??'unknown')+'. Engine RPM minus aligned target; this value includes clutch response.';
    if(section==='Shifts'){
      const focus=shiftNear(time),gap=get('shiftGap');
      updateLandmarks(focus);
      const between=focus?.via&&focus.neutral.length===2&&time>=focus.neutral[0][1]&&time<focus.neutral[1][0];
      put('gearPath','Gear field '+(gear??'—')+'   ·   Neutral switch '+(n==null?'—':n?'on':'off')+
        (between?'   ·   Lever in fourth (driver report)':'')+(focus?'   ·   Destination '+focus.next:''));
      $('shiftRestart').disabled=!focus;
      put('shiftName',focus?(focus.launch?'Standing start → 1':focus.old+' → '+focus.next)+(focus.via?' via fourth (driver report)':''):'Shift analysis');
      put('shiftMoment',focus?relative(time-focus.off)+' s from release'+(gap==null?'':' · Engine '+Math.abs(gap)+' rpm '+(gap>=0?'above':'below')+' target'):'Choose a gear change or standing start to inspect it.');
      put('shiftTiming',focus?[
        (focus.launch?'Motion ≥1 km/h at '+relative(focus.on-focus.off)+' s':'Clutch switch down '+fmt((focus.off-focus.press)/1000,3)+' s'),
        'Ratio agreement '+(focus.ratioAt==null?'unresolved':relative(focus.ratioAt-focus.off)+' s'),
        R.describeApproach(focus.approach),
        focus.pickup?'Possible pickup '+R.signedRpm(focus.pickup.error)+' vs target':'',
        ...focus.pulses.filter(p=>p.peakAt!=null&&p.rpm!=null).map((p,i)=>'Pulse '+(i+1)+' · '+fmt(p.peak)+'% / max '+fmt(p.rpm)+' rpm'+
          (p.afterLift?' · next 100 ms after lift '+R.signedRpm(p.afterLift.delta):''))
      ].filter(Boolean).join('   |   '):'');
    }
    for(const [k,,off,on] of statusList){
      const o=R.obs(rec,k,time),v=o.v,el=$('st'+k);let txt='—',cls='unknown';
      if(v!==null){if(off){txt=v?on:off;cls=v?'on':'';}else if(k==='unlock'){txt='0b'+v.toString(2).padStart(2,'0');cls='raw';}else {txt=fmt(v,k==='fuel'?1:0)+(k==='fuel'?'%':'°C');cls='';}}
      if(el.textContent!==txt)el.textContent=txt;el.className=cls;el.title=R.fields[k].label+' · 0x'+R.fields[k].id.toUpperCase()+' · '+o.state+(o.age===null?'':' · '+Math.round(o.age)+' ms');
    }
    put('condition',rec.profile.condition||'Tire setup unreported');
    $('cursor').style.left=(gutter+(time-left)/Math.max(1,right-left)*(plotW-gutter-pad))+'px';
  }
  const presets={
    Overview:[['Road speed','speed'],['RPM / target','rpm','target'],['Accelerator','pedal'],['Brake pressure','brake'],['Clutch switch','clutch'],['Long. / lateral','ax','ay'],['FL / FR / RL / RR','fl','fr','rl','rr']],
    Shifts:[['Engine / gear targets','rpm','shiftTarget','viaTarget'],['Accelerator','pedal'],['Brake pressure','brake'],['Clutch switch','clutch'],['Neutral indicated','neutral'],['Reported / target gear','gear','dest'],['Road speed','speed'],['Longitudinal accel.','ax'],['RPM above / below target','shiftGap']],
    Dynamics:[['Long. / lateral','longMean','latMean'],['Combined demand','demand'],['FL / FR / RL / RR','fl','fr','rl','rr'],['Front axle','front'],['Steering','steer'],['Yaw rate','yaw'],['Road speed','speed'],['IMU forward / right / up','fore','rightward','vertical']],
    Controls:['steer','pedal','clutch','brake','brakeOn','neutral','gear','rev'],
    Body:['left','right','indicator','doorL','doorR','unlock','park','high','rev2','brake2','doorL2','doorR2','high2','fan','acReq','acClutch','clock'],
    Engine:['rpm','oil','water','air','fuel','fuelRaw','speed','speed2','tpFL','tpFR','tpRL','tpRR'],
    IMU:[['Board accel X / Y / Z','imx','imy','imz'],['Board gyro X / Y / Z','gx','gy','gz'],['IMU forward / right / up','fore','rightward','vertical']],
    Recorder:R.groups.health.keys.concat(R.groups.gateway.keys),All:Object.keys(R.fields),Bytes:[]
  };
  let plotW=500,rowDefs=[],rowOutputs=[],pad=48,axisHeight=30,rowH=55;
  const relative=ms=>(ms>0?'+':'')+(ms/1000).toFixed(2);
  const rpmExtra=()=>section==='Shifts'&&rowDefs[0]?.[1]==='rpm'?75:0;
  const rowTop=j=>axisHeight+j*rowH+(j?rpmExtra():0);
  function shiftNear(t){
    const i=R.upper(rec.shiftTimes||(rec.shiftTimes=rec.shifts.map(s=>s.on)),t);
    return [rec.shifts[i-1],rec.shifts[i]].find(s=>s&&s.left<=t&&t<s.right);
  }
  function fieldRows(keys){return keys.map(k=>[R.fields[k]?.label??k,k]);}
  function configureRows(){
    let defs=(presets[section]||[]).flatMap(d=>Array.isArray(d)?[d]:fieldRows([d]));
    const options=[...new Set(defs.flatMap(row=>row.slice(1)))];
    const prev=$('channel').value;$('channel').replaceChildren(new Option('Group channels',''));
    for(const k of options)$('channel').add(new Option(R.fields[k].label,k));
    if(options.includes(prev))$('channel').value=prev;
    if($('channel').value)defs=fieldRows([$('channel').value]);
    $('channel').hidden=section==='Bytes';$('rawbar').hidden=section!=='Bytes';
    rawMemo=null;rawMemoKey='';
    if(section==='Bytes'){
      const rid=$('rawId'),prevId=rid.value;rid.replaceChildren();
      const ids=Object.keys(rec.ids).sort((a,b)=>parseInt(a.replace('X',''),16)-parseInt(b.replace('X',''),16));
      for(const id of ids)rid.add(new Option('0x'+id.toUpperCase()+' · '+rec.ids[id].toLocaleString()+' frames',id));
      if(ids.includes(prevId))rid.value=prevId;
      const id=rid.value,has=!!rec.raw?.[id],packed=rec.packedRaw?.[id],drive=rec;
      $('rawopen').hidden=has||!!packed||!!rec.rawComplete;
      $('rawnote').textContent=has?'Payload byte values · 0–255':packed?'Opening byte traces…':rec.rawComplete?'No usable data payload for this identifier.':'Open the original recording to inspect individual payload bytes.';
      if(!has&&packed)unpack(packed).then(channel=>{
        drive.raw[id]=channel;
        if(rec===drive&&section==='Bytes'&&rid.value===id)configureRows();
      }).catch(e=>{if(rec===drive&&section==='Bytes'&&rid.value===id)put('rawnote','Could not open byte traces. '+e.message);});
      defs=has?Array.from({length:8},(_,i)=>['Byte '+i,'byte'+i]):[];
    }
    rowDefs=defs;const layer=$('readouts')||document.createElement('div');layer.id='readouts';layer.style.cssText='position:absolute;inset:0 auto 0 12px;pointer-events:none;font:10px Consolas,monospace';layer.replaceChildren();
    $('shiftGuide').hidden=section!=='Shifts';
    rowOutputs=rowDefs.map((row,j)=>{const e=document.createElement('div');e.style.cssText='position:absolute;white-space:nowrap;top:'+(rowTop(j)+27)+'px';
      const out=row.slice(1).map((_,k)=>{const s=document.createElement('span');s.style.color=palette[k%palette.length];s.style.marginRight='5px';s.style.pointerEvents='auto';e.append(s);return s;});layer.append(e);return out;});
    if(!layer.parentNode)$('plotbox').append(layer);
    drawPlot();
  }
  function trace(k){
    if(k.startsWith('byte')){
      const id=$('rawId').value;
      if(rawMemoKey!==id){rawMemo={};rawMemoKey=id;}
      return rawMemo[k]??=(R.rawChannel(rec,id,+k.slice(4))||{t:[],v:[]});
    }
    const f=R.fields[k],g=rec.groups[f.id];return g?{t:g.t,v:g.v[f.col]}:{t:[],v:[]};
  }
  function meta(k){return R.fields[k]||{key:k,kind:'step',unit:'raw',ttl:300,id:'raw'};}
  function pointValue(k,t){
    if(!k.startsWith('byte'))return R.val(rec,k,t);
    const s=trace(k),i=R.upper(s.t,t)-1;return i<0||t-s.t[i]>300||R.crosses(rec,s.t[i],t)?null:s.v[i];
  }
  function traceValue(k,v){
    const m=meta(k);if(v===null||v===undefined)return '—';
    if(m.kind==='bit')return v?'ON':'OFF';if(k==='clock')return clockTime(v);
    if(k==='unlock')return '0b'+v.toString(2).padStart(2,'0');
    if(m.unit==='g')return fmt(v,2);if(['%','km/h','bar','°','°/s','m/s²'].includes(m.unit))return fmt(v,1);return fmt(v);
  }
  function refreshValues(){rowDefs.forEach((row,i)=>row.slice(1).forEach((key,j)=>{
    const o=R.fields[key]?R.obs(rec,key,time):null,v=o?o.v:pointValue(key,time),span=rowOutputs[i][j],txt=traceValue(key,v);
    if(span.textContent!==txt)span.textContent=txt;
    span.title=o?hint(key,o):key+' · '+(v===null?'no current payload':'raw CAN payload');
  }));}
  function placeWindow(force=false){
    if(!rec)return false;
    const fit=$('span').value==='shift',s=fit&&shiftNear(time);
    if(s){const changed=left!==s.left||right!==s.right;left=s.left;right=s.right;return force||changed;}
    const width=Math.max(1,Math.min(rec.duration,fit?2000:Number($('span').value)||rec.duration));
    if(!force&&time>=left&&time<=right&&Math.abs(right-left-width)<.1)return false;
    left=Math.min(Math.max(0,time-width*.42),Math.max(0,rec.duration-width));right=left+width;return true;
  }
  function drawPlot(){
    if(!rec)return;
    const canvas=$('plot'),box=$('plotbox');plotW=Math.max(240,box.clientWidth);gutter=plotW<490?105:plotW<810?147:176;pad=plotW<490?25:42;
    const plotH=rowTop(Math.max(1,rowDefs.length))+14,dpr=Math.min(window.devicePixelRatio||1,2);
    canvas.style.height=plotH+'px';canvas.width=Math.round(plotW*dpr);canvas.height=Math.round(plotH*dpr);
    const ctx=canvas.getContext('2d');ctx.scale(dpr,dpr);ctx.fillStyle='#121a1e';ctx.fillRect(0,0,plotW,plotH);
    const graphW=plotW-gutter-pad,xx=t=>gutter+graphW*(t-left)/(right-left);
    const tickCount=Math.max(2,Math.min(8,Math.floor(graphW/105))),ticks=(right-left)/tickCount;
    const shifts=section==='Shifts'?rec.shifts.filter(s=>s.left<right&&s.right>left):[];
    const fitted=$('span').value==='shift'&&shifts.find(s=>s.left===left&&s.right===right);
    $('viaKey').hidden=!shifts.some(s=>s.via);
    ctx.font='10px Consolas,monospace';ctx.fillStyle='#a6b7bc';ctx.fillText(fitted?'s FROM RELEASE':'ELAPSED',12,17);
    if(section==='Shifts'){
      // Hold each observed switch only through its next sample, freshness limit or capture break.
      for(const [key,color] of [['clutch','#334958'],['neutral','#445f77']]){
        const series=trace(key);ctx.fillStyle=color;let start=null,end=0;
        const fill=()=>{if(start!==null)ctx.fillRect(xx(start),22,xx(end)-xx(start),plotH-29);};
        for(let i=Math.max(0,R.lower(series.t,left)-1);i<series.t.length&&series.t[i]<right;i++){
          if(series.v[i]!==1)continue;
          const t=series.t[i],stop=Math.min(right,series.t[i+1]??Infinity,t+100,rec.breaks[R.upper(rec.breaks,t)]??Infinity);
          if(stop<=left)continue;
          if(start===null||t>end){fill();start=Math.max(left,t);}end=stop;
        }
        fill();
      }
    }
    const spacing=fitted?([100,250,500,1000,2000,5000,10000].find(step=>step>=ticks)||ticks):ticks;
    const firstTick=fitted?fitted.off+Math.ceil((left-fitted.off)/spacing)*spacing:left;
    for(let t=firstTick;t<=right+.001;t+=spacing){const x=xx(t);ctx.strokeStyle='#2e3b41';ctx.setLineDash([2,4]);ctx.beginPath();ctx.moveTo(x,21);ctx.lineTo(x,plotH-7);ctx.stroke();ctx.setLineDash([]);
      ctx.textAlign=x<gutter+25?'left':x>plotW-pad-25?'right':'center';ctx.fillStyle='#9dafb4';ctx.fillText(fitted?relative(t-fitted.off):tp(t,right-left<=8000?1:0),x,17);}
    ctx.textAlign='left';
    for(const event of rec.events){if(event.t<left||event.t>right||event.type!=='flag')continue;const x=xx(event.t);ctx.strokeStyle='#b38a52';ctx.setLineDash([3,5]);ctx.beginPath();ctx.moveTo(x,22);ctx.lineTo(x,plotH-7);ctx.stroke();ctx.setLineDash([]);ctx.fillStyle='#ffbe70';ctx.fillRect(x-2,21,4,4);}
    rowDefs.forEach(([label,...keys],j)=>{
      const top=rowTop(j),height=rowTop(j+1)-top,bottom=top+height-7,upperY=top+6;
      ctx.strokeStyle='#2b363b';ctx.beginPath();ctx.moveTo(0,top-1);ctx.lineTo(plotW,top-1);ctx.stroke();
      ctx.fillStyle='#e1e9e9';ctx.font='12px Bahnschrift,Segoe UI,sans-serif';ctx.textAlign='left';ctx.fillText(label,12,top+18,gutter-19);
      const m=meta(keys[0]);const data=keys.map(k=>{const s=trace(k);return {s,m:meta(k),a:Math.max(0,R.lower(s.t,left)-1),b:Math.min(s.t.length,R.upper(s.t,right)+1)};});
      let low=Infinity,high=-Infinity;
      for(const {s,a,b} of data){for(let i=a;i<b;i++){const v=s.v[i];if(v!=null){low=Math.min(low,v);high=Math.max(high,v);}}}
      const empty=!Number.isFinite(low),digital=m.kind==='bit',scaleText=v=>m.unit==='h:m:s'?clockTime(Math.round(v)):Math.abs(v)>=100?String(Math.round(v)):String(+v.toFixed(m.unit==='g'?2:1));
      if(empty){ctx.fillStyle='#819297';ctx.font='11px Segoe UI,sans-serif';ctx.fillText('No samples in this window',gutter+8,top+27);return;}
      if(digital){low=0;high=1;}else if(section==='Bytes'){low=0;high=255;}else if(low===high){const p=Math.max(.1,Math.abs(low)*.035, m.unit==='g'?.02:1);low-=p;high+=p;}else{const p=(high-low)*.065;low-=p;high+=p;}
      if(['km/h','bar','rpm','%','count'].includes(m.unit)&&!keys.includes('gap')&&!keys.includes('shiftGap'))low=Math.max(0,low);
      if(section==='Shifts'&&keys[0]==='pedal'){low=0;high=100;}
      const yy=v=>bottom-(v-low)/(high-low)*(bottom-upperY);
      if(m.unit){ctx.fillStyle='#829398';ctx.font='9px Consolas,monospace';ctx.fillText(m.unit,12,top+48);}
      ctx.save();ctx.beginPath();ctx.rect(gutter,top,graphW,height-2);ctx.clip();
      for(const [k,{s,m:fm,a,b}] of data.entries()){
        ctx.strokeStyle=palette[k%palette.length];ctx.fillStyle=palette[k%palette.length]+'3a';ctx.lineWidth=digital?1.5:1.45;
        ctx.setLineDash(keys[k]==='shiftTarget'?[7,4]:keys[k]==='viaTarget'?[2,4]:[]);
        const dense=(b-a)>graphW*6;
        if(fm.kind!=='line'&&!dense){
          ctx.beginPath();
          for(let i=a;i<b;i++){const v=s.v[i];if(v===null)continue;const st=s.t[i],limit=s.t[i+1]??(st+fm.ttl);
            let until=Math.min(limit,st+fm.ttl,right);const brk=rec.breaks[R.upper(rec.breaks,st)];if(brk!==undefined&&brk<until)until=brk;
            const x0=Math.max(gutter,xx(st)),x1=xx(until);if(x1<x0)continue;const y=yy(v);
            if(digital&&v)ctx.fillRect(x0,y,Math.max(1,x1-x0),bottom-y);
            ctx.moveTo(x0,y);ctx.lineTo(x1,y);if(until===limit&&limit<=right&&s.v[i+1]!=null)ctx.lineTo(x1,yy(s.v[i+1]));}
          ctx.stroke();
        }else{
          // Preserve spikes at whole-drive zoom by keeping extrema for every display pixel.
          ctx.beginPath();let last=-1,px=null,yFirst=0,yEnd=0,yMin=0,yMax=0,connected=false;
          function flush(){if(px===null)return;if(!connected)ctx.moveTo(px,yFirst);else ctx.lineTo(px,yFirst);ctx.lineTo(px,yMin);ctx.lineTo(px,yMax);ctx.lineTo(px,yEnd);if(digital&&yMin<bottom)ctx.fillRect(px,yMin,1,bottom-yMin);connected=true;px=null;}
          for(let i=a;i<b;i++){const v=s.v[i],t=s.t[i];
            if(v===null||(last>=0&&(t-s.t[last]>fm.ttl||R.crosses(rec,s.t[last],t)))){flush();connected=false;}
            if(v===null){last=-1;continue;}const x=Math.round(xx(t)),y=yy(v);if(x!==px){flush();px=x;yMin=yMax=yFirst=y;}yMin=Math.min(y,yMin);yMax=Math.max(y,yMax);yEnd=y;last=i;}
          flush();ctx.stroke();
        }
      }
      if(section==='Shifts'&&right-left<=12000){
        for(const s of shifts)for(const p of s.pulses){
          const rpm=keys[0]==='rpm',pedal=keys[0]==='pedal';
          if(!rpm&&!pedal)continue;
          const t=rpm?p.rpmAt:p.peakAt,v=rpm?p.rpm:p.peak;
          if(t==null||t<left||t>right)continue;
          const x=xx(t),y=yy(v);ctx.fillStyle=palette[0];ctx.beginPath();ctx.arc(x,y,2.6,0,Math.PI*2);ctx.fill();
          ctx.font='bold 11px Consolas,monospace';ctx.fillText(fmt(v)+(pedal?'%':''),Math.min(x+4,plotW-pad-33),Math.max(top+12,y-5));
        }
      }
      ctx.restore();ctx.font='9px Consolas,monospace';ctx.textAlign='right';ctx.fillStyle='#93a4a9';ctx.fillText(digital?'1':scaleText(high),plotW-3,top+13,pad-2);ctx.fillText(digital?'0':scaleText(low),plotW-3,bottom,pad-2);ctx.textAlign='left';
    });
    if(right-left<=12000)for(const s of shifts){
      for(const [t,label,color,align] of [[s.off,'Release','#e3e8ed','right'],[s.ratioAt,'Ratio band','#8de6cd','left']]){
        if(t==null||t<left||t>right)continue;
        const x=xx(t);ctx.strokeStyle=color;ctx.setLineDash([2,4]);ctx.beginPath();ctx.moveTo(x,23);ctx.lineTo(x,plotH-8);ctx.stroke();ctx.setLineDash([]);
        ctx.font='10px Segoe UI,sans-serif';ctx.textAlign=align;ctx.fillStyle=color;ctx.fillText(label,x+(align==='left'?3:-3),align==='left'?rowTop(1)-9:rowTop(0)+12);
      }
      ctx.textAlign='left';
    }
    if(!rowDefs.length){ctx.fillStyle='#a9b6b8';ctx.font='13px Segoe UI,sans-serif';ctx.fillText('No byte trace selected.',12,axisHeight+30);}
    put('scopeInfo',rowDefs.length+' trace '+(rowDefs.length===1?'lane':'lanes')+' · '+tp(left,1)+' – '+tp(right,1));refreshValues();
    if(rec)display();
  }
  function selectGroup(k){
    section=k;$('channel').value='';
    const fit=$('span').querySelector('[value="shift"]');fit.hidden=k!=='Shifts';
    if(k==='Shifts')$('span').value='shift';else if($('span').value==='shift')$('span').value='8000';
    for(const el of $('tabs').children)el.setAttribute('aria-pressed',String(el.dataset.group===k));
    placeWindow(true);configureRows();
  }
  function configureTabs(){for(const k of Object.keys(presets)){const b=document.createElement('button');b.type='button';b.dataset.group=k;b.textContent=k==='Bytes'?'CAN bytes':k;b.setAttribute('aria-pressed',String(k===section));b.onclick=()=>selectGroup(k);$('tabs').append(b);}}
  function pause(){
    playing=false;cancelAnimationFrame(frame);lastFrame=0;
    put('play','▶ Play');put('shiftPlay','Play');$('play').setAttribute('aria-label','Play recording');
  }
  function seekTo(next,centre=false){
    if(!rec)return;time=Math.max(0,Math.min(rec.duration,next));
    if(placeWindow(centre))drawPlot();else{display();refreshValues();}
  }
  function tick(at){
    if(!playing)return;
    if(lastFrame)seekTo(time+(at-lastFrame)*Number($('rate').value));
    lastFrame=at;
    if(time>=rec.duration){pause();return;}
    frame=requestAnimationFrame(tick);
  }
  function play(){
    if(!rec||importing)return;
    if(playing){pause();return;}
    if(time>=rec.duration)seekTo(0,true);
    playing=true;lastFrame=0;put('play','Ⅱ Pause');put('shiftPlay','Pause');$('play').setAttribute('aria-label','Pause recording');frame=requestAnimationFrame(tick);
  }
  function menuDrives(index){
    $('drives').replaceChildren(...recordings.map((d,i)=>new Option(d.label,String(i))));
    if(index>=0)$('drives').value=String(index);
  }
  function menuEvents(){
    const sel=$('events');sel.replaceChildren(new Option('Choose an event ('+rec.events.length+')',''));
    const gates={};
    for(const [index,e] of rec.events.entries()){
      const category=e.notable?'Drive highlights':e.type==='flag'?'Recorder flags':e.type==='start'?'Standing starts':'Gear changes';
      if(!gates[category]){const group=document.createElement('optgroup');group.label=category;gates[category]=group;sel.append(group);}
      gates[category].append(new Option(tp(e.t)+'  '+e.label,String(index)));
    }
    const ticks=$('ticks');ticks.replaceChildren();
    for(const e of rec.events.filter(x=>x.type==='flag'||x.notable)){
      const mark=document.createElement('i');mark.style.left=(e.t/Math.max(1,rec.duration)*100)+'%';mark.title=e.label;ticks.append(mark);
    }
  }
  function wheelDistance(r){
    if(r.distance||!r.groups['139'])return;const g=r.groups['139'];
    r.distance=new Float64Array(g.t.length);
    for(let i=1;i<g.t.length;i++){
      const dt=g.t[i]-g.t[i-1],rev=R.val(r,'rev',g.t[i]);
      r.distance[i]=r.distance[i-1]+(dt>200||rev===null||R.crosses(r,g.t[i-1],g.t[i])?0:(g.v[0][i]+g.v[0][i-1])/2*dt/3600*(rev?-1:1));
    }
  }
  async function unpack(packed){
    const binary=atob(packed),bytes=new Uint8Array(binary.length);
    for(let i=0;i<bytes.length;i++)bytes[i]=binary.charCodeAt(i);
    const source=new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
    return JSON.parse(await new Response(source).text());
  }
  async function selectDrive(index){
    const entry=recordings[index],ticket=++selection;if(!entry)return;
    pause();put('status','Opening '+entry.label+'…');
    try{
      const next=entry.rec||await unpack(entry.packed);
      if(ticket!==selection)return;
      next.packedRaw=entry.packedRaw;next.rawComplete=true;
      entry.rec=R.prepare(next);rec=entry.rec;wheelDistance(rec);
      menuDrives(index);menuEvents();
      $('app').hidden=false;$('empty').hidden=true;$('seek').max=String(rec.duration);
      put('endtime','/ '+tp(rec.duration));put('filemeta',rec.name+' · '+Object.keys(rec.ids).length+' CAN IDs · '+(rec.stop?'complete':'partial'));
      const s=rec.stats;
      put('quality',rec.name+' · '+rec.source+' source · '+s.frames.toLocaleString()+' CAN frames · '+s.imuSamples.toLocaleString()+' IMU samples · '+s.errors+' rejected records · '+s.sequenceGaps+' packet sequence gaps · '+s.duplicates+' duplicate or out-of-order packets · '+s.sessions+' gateway session(s). '+(rec.stop?'STOP record present.':'End of file without a STOP record. Available samples are shown.')+(rec.header?.gravity?' The recorder saved a mount reference.':' The recording header contains no valid mount reference.')+(rec.mount?' Offline projection used '+rec.mount.idle+' parked and '+rec.mount.moving+' moving IMU samples.':' Vehicle-relative IMU projection unavailable.'));
      const initial=rec.groups['139']?.t[0]??rec.groups.imu?.t[0]??0;
      time=Math.min(rec.duration,rec.profile.initial??(initial+250));placeWindow(true);configureRows();put('status','');
    }catch(err){if(ticket===selection){put('status','Could not open '+entry.name+'. '+err.message);menuDrives(recordings.findIndex(d=>d.rec===rec));}}
  }
  async function importFiles(fileList){
    if(importing||!fileList.length)return;
    importing=true;pause();++selection;$('drives').disabled=true;
    const failures=[];let first=-1;
    try{
      for(const file of fileList){
        try{
          put('status','Reading '+file.name+'…');
          const buf=await file.arrayBuffer(),digest=await crypto.subtle.digest('SHA-256',buf);
          const hash=Array.from(new Uint8Array(digest),b=>b.toString(16).padStart(2,'0')).join('');
          const next=await R.parse(new TextDecoder().decode(buf),file.name,{hash,raw:true,progress:f=>put('status','Reading '+file.name+' · '+Math.round(f*100)+'%')});
          const entry={name:file.name,hash,rec:next,label:R.catalog(hash,file.name).label};
          let index=recordings.findIndex(d=>d.hash===hash);
          if(index<0){index=recordings.length;recordings.push(entry);}else recordings[index]=entry;
          if(first<0)first=index;
        }catch(err){failures.push(file.name+' — '+err.message);}
      }
      if(first>=0)await selectDrive(first);
      if(failures.length)put('status',failures.join(' / '));
    }finally{importing=false;$('drives').disabled=false;$('files').value='';}
  }
  function plotSeek(e){
    const b=$('plot').getBoundingClientRect();const frac=Math.max(0,Math.min(1,(e.clientX-b.left-gutter)/(plotW-gutter-pad)));
    seekTo(left+frac*(right-left));
  }
  svgInit();initStates();configureTabs();
  $('notes').onclick=()=>$('help').showModal();$('choose').onclick=$('rawopen').onclick=()=>$('files').click();
  $('files').onchange=e=>importFiles(Array.from(e.target.files));$('drives').onchange=e=>selectDrive(+e.target.value);
  $('events').onchange=e=>{if(rec&&e.target.value!==''){
    pause();const event=rec.events[+e.target.value];
    if((event.type==='shift'||event.type==='start')&&shiftNear(event.t)){
      time=event.t;selectGroup('Shifts');$('shiftGuide').closest('section').scrollIntoView({block:'start'});
    }
    else seekTo(event.t,true);
    e.target.value='';
  }};
  $('shiftRestart').onclick=()=>{const s=shiftNear(time);if(s){pause();seekTo(s.left,true);play();}};
  $('play').onclick=$('shiftPlay').onclick=play;$('next').onclick=()=>{pause();seekTo(time+50);};$('back').onclick=()=>{pause();seekTo(time-50);};
  $('seek').oninput=e=>{pause();seekTo(+e.target.value,true);};
  $('span').onchange=()=>{if(rec){placeWindow(true);drawPlot();}};
  $('channel').onchange=$('rawId').onchange=()=>{if(rec)configureRows();};
  const canvas=$('plot');
  canvas.onpointerdown=e=>{if(!rec||e.button!==0)return;pause();scrub=true;canvas.focus({preventScroll:true});canvas.setPointerCapture(e.pointerId);plotSeek(e);};
  canvas.onpointermove=e=>{if(scrub)plotSeek(e);};
  canvas.onlostpointercapture=canvas.onpointercancel=()=>{scrub=false;};
  canvas.onpointerup=e=>{if(scrub){plotSeek(e);if(canvas.hasPointerCapture(e.pointerId))canvas.releasePointerCapture(e.pointerId);scrub=false;}};
  document.addEventListener('keydown',e=>{
    if(!rec||e.ctrlKey||e.metaKey||e.altKey||$('help').open||['INPUT','SELECT','TEXTAREA','BUTTON'].includes(e.target.tagName))return;
    if(e.code==='Space'){e.preventDefault();play();}
    else if(e.key==='ArrowLeft'||e.key==='ArrowRight'){e.preventDefault();pause();seekTo(time+(e.key==='ArrowLeft'?-1:1)*(e.shiftKey?1000:50));}
    else if(e.key==='Home'||e.key==='End'){e.preventDefault();pause();seekTo(e.key==='Home'?0:rec.duration,true);}
  });
  document.addEventListener('visibilitychange',()=>{if(document.hidden&&playing)pause();});
  new ResizeObserver(entries=>{if(rec&&Math.abs(entries[0].contentRect.width-plotW)>.75)drawPlot();}).observe($('plotbox'));
  if(recordings.length){menuDrives(0);selectDrive(0);}
})();
