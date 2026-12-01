/* Installed in the private copy at the Alcy1 page's simulator startup. The host owns the clock. */
const roadStyle=document.createElement('style');
roadStyle.textContent=`
  .clock,.stage>.card:first-child,.stage>.card:has(kbd),.tester>.card:first-child,
  .tester>.card:last-child,#truthBox,.legend span:last-child,#linkTable,.drive>div:nth-child(3),
  .gatecap,.drive .note,.pad .hint,#biteZone,#swMark{display:none}
  .stage>.card:has(.drive){display:block}.pad,#gate{pointer-events:none}
  .drive{grid-template-columns:1fr 1fr}.top{position:static}
`;
document.head.append(roadStyle);
document.querySelector('.brand span').textContent='Recorded drive · Alcy1 shift scoring';
document.querySelector('.stage .drive').closest('.card').querySelector('h2').textContent='Recorded pedals and gear';
document.querySelector('.tester #log').closest('.card').querySelector('small').textContent='Recorded drive';
document.querySelectorAll('#gate button').forEach(b=>b.disabled=true);
document.querySelectorAll('.pad').forEach(p=>p.inert=true);
window.addEventListener('keydown',e=>{
  e.stopImmediatePropagation();
  if(e.code==='Space'&&!e.repeat&&!['BUTTON','SELECT','INPUT'].includes(e.target.tagName)){
    e.preventDefault();parent.document.getElementById('play').click();
  }
},true);
startT=0;
let roadRecords=null,recordIndex=0,roadTick=0,lastRoadTime=-1;

function recordedFrames(data){
  const records=[];
  for(const s of data.sections){
    const offset=s.at-s.start;
    records.push({t:s.at,reset:true});
    for(const b of s.breaks)if(b>s.start&&b<s.end)records.push({t:b+offset,reset:true});
    for(const [id,g] of Object.entries(s.groups)){
      for(let i=0;i<g.t.length;i++){
        if(g.t[i]<s.start||g.t[i]>=s.end)continue;
        const t=g.t[i]+offset, a=g.v[0][i], b=g.v[1]?.[i], c=g.v[2]?.[i];
        const f={id:parseInt(id,16),t};
        switch(id){
          case '040': Object.assign(f,{rpm:a,ped:Math.round(b*2.55),neu:c});break;
          case '139': Object.assign(f,{spd:Math.round(a/(.015694*3.6)),bp:Math.round(b/1.28),bsw:c});break;
          case '241': Object.assign(f,{gear:a??0,clu:b});break;
          case '228': f.rev=a;break;
          default:continue;
        }
        records.push(f);
      }
    }
  }
  return records.sort((a,b)=>a.t-b.t||Number(!!b.reset)-Number(!!a.reset));
}
function resetRoadScore(){
  recordIndex=0;roadTick=0;newDisplay();
  $('evHead').textContent='No clutch activity yet.';$('evList').replaceChildren();$('evWhen').textContent='';
}
function roadPedal(key,value,label,maximum){
  const pad=document.querySelector('.pad[data-p='+key+']');
  pad.querySelector('.fill').style.height=(value===null?0:Math.min(100,value/maximum*100))+'%';
  pad.querySelector('.val').textContent=value===null?'—':label;
}
window.showDrive=(data,time,f,displayRpm)=>{
  if(!roadRecords){roadRecords=recordedFrames(data);resetRoadScore();}
  else if(time<lastRoadTime)resetRoadScore();
  lastRoadTime=time;
  while(roadTick<=time){
    while(recordIndex<roadRecords.length&&roadRecords[recordIndex].t<=roadTick){
      const frame=roadRecords[recordIndex++];
      if(frame.reset)disp.linkReset();
      else disp.ingest({seq:recordIndex,frames:[frame]},frame.t);
    }
    disp.tick(roadTick);roadTick+=50;
  }
  if(displayRpm.blended){
    const screen=Object.create(disp);
    screen.view={...disp.view,rpm:displayRpm.rpm};
    render(lctx,screen);txt(lctx,'BLEND',314,53,8,K.amber,'right');
  }else render(lctx,disp);
  updateLive();
  if(T.dirty){updateTester();T.dirty=false;}
  roadPedal('clu',f.clutch,f.clutch?'Down':'Up',1);
  roadPedal('brk',f.brake,f.brake?.toFixed(1)+' bar',100);
  roadPedal('thr',f.pedal,f.pedal?.toFixed(1)+'%',100);
  const gear=f.reverse===1?-1:f.neutral===1?0:f.gear;
  document.querySelectorAll('#gate button').forEach(b=>b.classList.toggle('cur',gear===Number(b.dataset.g)));
  $('frameNo').textContent=disp.frame;
};
sizeLcd();
new ResizeObserver(()=>{if(window.frameElement)window.frameElement.style.height=document.body.scrollHeight+'px';}).observe(document.body);
