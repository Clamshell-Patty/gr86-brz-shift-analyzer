/* Local Clutch Club playback, using the native CAN clock within each retained section. */
'use strict';
const ClutchRoad=((R)=>{
  const margin=1000;

  function clipGroup(group,start,end){
    // Preserve the last observation on entry, including its original age.
    const a=Math.max(0,R.lower(group.t,start)-1),b=R.upper(group.t,end);
    return {t:group.t.slice(a,b),v:group.v.map(values=>values.slice(a,b))};
  }
  function stitch(drives){
    const track={version:1,duration:0,sources:[],sections:[],events:[]};
    for(const drive of drives){
      if(!drive.shifts.length)continue;
      const source=track.sources.length,ranges=[];
      track.sources.push({label:drive.profile.label,ratios:drive.ratios});
      for(const shift of drive.shifts){
        const start=Math.max(0,shift.press-margin),end=Math.min(drive.duration,shift.off+margin);
        const previous=ranges.at(-1);
        if(previous&&start<=previous.end){
          previous.end=Math.max(previous.end,end);previous.shifts.push(shift);
        }else ranges.push({start,end,shifts:[shift]});
      }
      for(const {start,end,shifts} of ranges){
        const at=track.duration,groups={};
        for(const id of ['040','139','241','228']){
          // Speed at +120 ms supplies the offline target even near the last frame.
          if(drive.groups[id])groups[id]=clipGroup(drive.groups[id],start,end+(id==='139'?220:0));
        }
        const firstSource=Math.min(start,...Object.values(groups).map(g=>g.t[0]??start));
        const breaks=drive.breaks.filter(t=>t>firstSource&&t<=end+220);
        track.sections.push({at,source,start,end,groups,breaks});
        for(const s of shifts)track.events.push({...s,source,at:at+s.press-start,motionAt:s.launch?at+s.on-start:null,until:at+s.off-start});
        track.duration+=end-start;
      }
    }
    return track;
  }
  function eventName(e){
    if(e.launch)return 'Launch in 1st';
    return e.old+' → '+e.next+(e.via?' via 4th':'');
  }
  class Player{
    constructor(data){
      if(data?.version!==1||!data.duration||!data.sections.length||!data.events.length)throw Error('No recorded shifts in this track.');
      this.data=data;this.sectionTimes=data.sections.map(s=>s.at);
      this.eventTimes=data.events.map(e=>e.at);
      this.joins=[];
      for(let k=1;k<data.sections.length;k++){
        const right=data.sections[k],left=data.sections[k-1];
        const next=R.lower(this.eventTimes,right.at),before=data.events[next-1],after=data.events[next];
        if(!before||!after||after.at<=before.until)continue;
        const from=R.val(left,'rpm',before.off),to=R.val(right,'rpm',after.press);
        if(from!==null&&to!==null&&!R.crosses(left,before.off,left.end)&&!R.crosses(right,right.start,after.press))
          this.joins.push({start:before.until,end:after.at,from,to});
      }
      this.joinStarts=this.joins.map(j=>j.start);
      this.time=0;this.playing=false;this.rate=1;
    }
    seek(t){this.time=Math.max(0,Math.min(this.data.duration,t));}
    advance(ms){
      if(!this.playing)return;
      this.seek(this.time+ms*this.rate);
      if(this.time>=this.data.duration)this.playing=false;
    }
    eventIndexAt(t,sourceIndex){
      let i=Math.max(0,R.upper(this.eventTimes,t)-1);
      const following=this.data.events[i+1];
      if(following&&following.source===sourceIndex&&
         (this.data.events[i].source!==sourceIndex||t>=(this.data.events[i].until+following.at)/2))i++;
      return i;
    }
    frame(t=this.time){
      const k=R.upper(this.sectionTimes,t)-1,section=this.data.sections[Math.max(0,k)];
      const source=this.data.sources[section.source],ms=section.start+t-section.at;
      const i=this.eventIndexAt(t,section.source);
      const event=this.data.events[i],value=key=>R.val(section,key,ms);
      const goal=this.targetAt(section,source,event,ms);
      return {section,source,ms,event,index:i,goal,rpm:value('rpm'),speed:value('speed'),pedal:value('pedal'),
        brake:value('brake'),clutch:value('clutch'),gear:value('gear'),neutral:value('neutral'),reverse:value('rev')};
    }
    targetAt(section,source,event,ms){
      const speed=R.linear(section,'speed',ms+120),ratio=source.ratios[event.next];
      return speed===null||!ratio||R.val(section,'rev',ms)!==0||R.crosses(section,ms,ms+120)?null:Math.round(speed*ratio);
    }
    rpmTrace(t){
      const samples=[];
      for(let age=0;age<=2550&&age<=t;age+=10){
        const time=t-age,s=this.data.sections[R.upper(this.sectionTimes,time)-1];
        const join=this.joins[R.upper(this.joinStarts,time)-1];
        const blended=!!join&&time>join.start&&time<join.end;
        let rpm=R.val(s,'rpm',s.start+time-s.at);
        if(blended){
          const u=(time-join.start)/(join.end-join.start);
          rpm=join.from+(join.to-join.from)*u*u*(3-2*u);
        }
        const ms=s.start+time-s.at;
        samples.push({rpm,blended,breakBefore:R.crosses(s,ms-10,ms)||(!blended&&time-s.at<10&&s.at>0)});
      }
      return samples;
    }
    history(frame){
      // Start a new trace at an edit or gateway discontinuity. Never connect the two sides.
      const s=frame.section,breakIndex=R.upper(s.breaks,frame.ms)-1;
      const start=Math.max(s.start,s.breaks[breakIndex]??s.start,frame.ms-2550),trace=[];
      for(let ms=frame.ms;ms>=start;ms-=10){
        const event=this.data.events[this.eventIndexAt(s.at+ms-s.start,s.source)];
        trace.push({rpm:R.val(s,'rpm',ms),targetGear:event.next,goal:this.targetAt(s,frame.source,event,ms),
          pedal:R.val(s,'pedal',ms),brake:R.val(s,'brake',ms),clutch:R.val(s,'clutch',ms)});
      }
      return trace;
    }
  }
  return {stitch,eventName,Player};
})(typeof module!=='undefined'&&module.exports?require('./can-replay.js'):CanReplay);
if(typeof module!=='undefined'&&module.exports)module.exports=ClutchRoad;
