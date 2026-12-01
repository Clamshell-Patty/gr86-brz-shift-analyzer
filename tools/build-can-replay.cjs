/* Build a private, self-contained offline replay of a directory of .ZD8 recordings.
   Run: node tools/build-can-replay.cjs <recording-directory> <output.html> */
'use strict';
const fs = require('node:fs/promises');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {gzipSync} = require('node:zlib');
const replay = require('./can-replay.js');

function pack(value) {
  return gzipSync(JSON.stringify(value), {level:6}).toString('base64');
}
async function main() {
  const [directory, output] = process.argv.slice(2);
  if (!directory || !output || process.argv.length !== 4 || !/\.html$/i.test(output)) {
    throw Error('Usage: node tools/build-can-replay.cjs <recording-directory> <output.html>');
  }
  const target = path.resolve(output);
  if (path.dirname(target) === __dirname) throw Error('Choose a private output folder outside tools.');
  const names = (await fs.readdir(directory,{withFileTypes:true}))
    .filter(entry => entry.isFile() && /\.zd8$/i.test(entry.name)).map(entry => entry.name).sort();
  if (!names.length) throw Error('No .ZD8 files found in '+directory);
  const entries = [];
  for (const name of names) {
    const bytes = await fs.readFile(path.join(directory,name));
    const hash = createHash('sha256').update(bytes).digest('hex');
    const r = await replay.parse(bytes.toString('utf8'),name,{hash,raw:true});
    const raw = {};
    for (const [id,channel] of Object.entries(r.raw)) raw[id] = pack(channel);
    r.raw = {};
    entries.push({name,hash,data:pack(r),raw});
    console.log(name+' · '+r.stats.frames.toLocaleString()+' frames · '+Object.keys(raw).length+' payload IDs');
  }
  const order = [];  // optional: profile labels in the order you want them listed
  const rank = entry => { const i=order.indexOf(replay.catalog(entry.hash,entry.name).label); return i<0?order.length:i; };
  entries.sort((a,b)=>rank(a)-rank(b));
  let html = await fs.readFile(path.join(__dirname,'can-replay.html'),'utf8');
  for (const name of ['can-replay.js','can-replay-ui.js']) {
    const code = await fs.readFile(path.join(__dirname,name),'utf8');
    html = html.replace('<script src="'+name+'"></script>',()=>'<script>\n'+code.replace(/<\/script/gi,'<\\/script')+'\n</script>');
  }
  html = html.replace('<script id="recordings" type="application/json">[]</script>',
    ()=>'<script id="recordings" type="application/json">'+JSON.stringify(entries).replace(/</g,'\\u003c')+'</script>');
  await fs.mkdir(path.dirname(target),{recursive:true});
  await fs.writeFile(target,html,'utf8');
  console.log(target+' · '+(Buffer.byteLength(html)/1048576).toFixed(1)+' MiB');
}
main().catch(e=>{console.error(e.message);process.exitCode=1;});
