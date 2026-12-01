/* Build the recorded-drive track used by tools/clutch-club.html from your own .ZD8 recordings.
   Usage: node tools/build-clutch-club-track.cjs <drive1.ZD8> [drive2.ZD8 ...]
   Output goes to recordings/clutch-club/, which is not committed. */
'use strict';
const fs=require('node:fs/promises'),path=require('node:path'),{createHash}=require('node:crypto');
const R=require('./can-replay.js'),Road=require('./clutch-club-road.js');

async function main(){
  const root=path.resolve(__dirname,'..');
  const files=process.argv.slice(2);
  if(!files.length)throw Error('Pass one or more .ZD8 recordings recorded by the Waveshare dashboard.');
  const drives=[];
  for(const file of files){
    const bytes=await fs.readFile(file),hash=createHash('sha256').update(bytes).digest('hex');
    const drive=R.prepare(await R.parse(bytes.toString('utf8'),path.basename(file),{hash,raw:false}));
    drives.push(drive);
  }
  const track=Road.stitch(drives);
  if(!track.events.length)throw Error('No forward shifts or launches identified.');
  const output=path.join(root,'recordings/clutch-club');
  const data='globalThis.clutchClubTrack='+JSON.stringify(track).replace(/</g,'\\u003c')+';';
  const original=await fs.readFile(path.join(__dirname,'alcy1-shift-game.html'),'utf8');
  const adapter=await fs.readFile(path.join(__dirname,'raijin-road.js'),'utf8');
  const startup="sizeLcd(); applyPreset('g4_70'); requestAnimationFrame(loop);";
  if(!original.includes(startup))throw Error('Alcy1 startup changed. Check recorded playback integration.');
  const page=original.replace(startup,()=>adapter);
  const pageScript='globalThis.raijinRoadHTML='+JSON.stringify(page).replace(/</g,'\\u003c')+';';
  let html=await fs.readFile(path.join(__dirname,'clutch-club.html'),'utf8');
  for(const filename of ['can-replay.js','clutch-club-road.js']){
    const src=await fs.readFile(path.join(__dirname,filename),'utf8');
    html=html.replace('<script src="'+filename+'"></script>',()=>'<script>\n'+src.replace(/<\/script/gi,'<\\/script')+'\n</script>');
  }
  html=html.replace('<!-- recorded-track -->',()=>'<script>'+data+pageScript+'</script>');
  await fs.mkdir(output,{recursive:true});
  await fs.writeFile(path.join(output,'drive-track.js'),data,'utf8');
  await fs.writeFile(path.join(output,'raijin-page.js'),pageScript,'utf8');
  await fs.writeFile(path.join(output,'clutch-club.html'),html,'utf8');
  const starts=track.events.filter(e=>e.launch).length;
  console.log((track.events.length-starts)+' shifts, '+starts+' launches, '+track.sections.length+' sections, '+(track.duration/1000).toFixed(3)+' seconds');
  console.log(path.join(output,'clutch-club.html'));
}
main().catch(error=>{console.error(error.message);process.exitCode=1;});
