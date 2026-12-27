/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Execute production cards panel against bounded in-memory FS/native doubles.
 * Native parser/handle admission is tested separately by card_catalog_capacity.c.
 * This suite isolates rollback, staged bytes and persistence sequencing. */
const fs = require('node:fs'), vm = require('node:vm'), assert = require('node:assert/strict');
const crypto = require('node:crypto');
const path = require('node:path'), root = path.resolve(__dirname,'..');
const source = fs.readFileSync(root+'/web/app.js','utf8');
const defines = Object.fromEntries([...fs.readFileSync(root+'/native/card_catalog_limits.h','utf8').matchAll(/^#define NP_CARD_(\w+) (\d+)$/gm)].map(m=>[m[1],+m[2]]));
const limits = ['LIBRARY_CARDS','CATALOG_COLLECTIONS','CATALOG_CARDS','LIBRARY_BYTES','CATALOG_BYTES','FILE_BYTES','LIBRARY_FILES'].map(n=>defines[n]);
const data = n => new Uint8Array(n), encode = s => new TextEncoder().encode(s);
let checks=0;
function fixture(count, bytes=0) {
  const manifest=encode(JSON.stringify({count}));
  const files=[{name:'manifest.xml',data:manifest},{name:'card.xml',data:encode('metadata only')}];
  let remaining=bytes-files.reduce((t,f)=>t+f.data.length,0),i=0;
  while(remaining>0){const size=Math.min(remaining,defines.FILE_BYTES);files.push({name:'extra'+i++,data:data(size)});remaining-=size;}
  return files;
}
function harness() {
  const files=new Map(), dirs=new Set(), handles=new Map(), elements=new Map();
  let snapshot=[], puts=0, captureSize=0, manifestGrowth=0, failWrite=false, failRename=false;
  function element(id) {if(!elements.has(id))elements.set(id,{value:'',textContent:'',childNodes:[],appendChild(){},append(){},setAttribute(){},replaceChildren(...nodes){this.childNodes=nodes;},close(){},showModal(){}});return elements.get(id);}
  const FS={mkdirTree:d=>dirs.add(d),writeFile:(p,d)=>{if(failWrite&&p.includes('/.manifest-update-')){files.set(p,new Uint8Array(d).slice(0,1));throw Error('Injected partial temporary write');}files.set(p,new Uint8Array(d));},open:(p,flags)=>{assert.equal(flags,0o301);if(files.has(p))throw Error('exists');files.set(p,new Uint8Array());return p;},close(){},rename:(from,to)=>{if(failRename)throw Error('Injected rename failure');assert(files.has(from));files.set(to,files.get(from));files.delete(from);},readFile:p=>{assert(files.has(p),p);return files.get(p);},stat:p=>({size:FS.readFile(p).length}),unlink:p=>files.delete(p),rmdir:d=>{if([...files.keys()].some(p=>p.startsWith(d+'/')))throw Error('not empty');dirs.delete(d);}};
  function open(p) {const count=JSON.parse(new TextDecoder().decode(FS.readFile(p))).count;if(count>512||handles.size>=defines.CATALOG_COLLECTIONS||[...handles.values()].reduce((t,h)=>t+h.count,0)+count>8192)return 0;let h=1;while(handles.has(h))h++;handles.set(h,{count,path:p,labels:['','','','','']});return h;}
  const context=vm.createContext({console,Uint8Array,TextEncoder,TextDecoder,Number,Set,Map,Array,Promise,Error,Object,JSON,
    document:{createElement:()=>element(Symbol()),createTextNode:s=>s},Option:function(t,v){this.text=t;this.value=v;},$:element,M:{FS},
    drawFace:()=>{},showCardPreview:()=>{},cStr:(s,f)=>f(s),stageUnlink:p=>FS.unlink(p),
    cCall:(name,...args)=>{const [h]=args;switch(name){
      case 'library_limit':return limits[h];case 'library_open':return open(h);case 'library_close':handles.delete(h);return;
      case 'library_count':return handles.get(h).count;
      case 'card_flags':return 0;
      case 'library_capture':{const dir=h.slice(0,h.lastIndexOf('/'));for(const f of fixture(1,captureSize))FS.writeFile(dir+'/'+f.name,f.data);return open(h);}
      default:throw Error(name);}},
    text:(name,h,index,field)=> name==='library_error'?'Native limit: 512/library, '+defines.CATALOG_COLLECTIONS+' collections, 8192 cards.':['p','C'+index,'Metadata','card.xml','Fixture','67/97',...(handles.get(h)?.labels||[])][field],
    stagedResult:(name,fn)=>{const p='/stage/'+name;try{return fn(p)?FS.readFile(p):null;}finally{FS.unlink(p);}},
    indexedDB:{open(){const req={};queueMicrotask(()=>{req.result={close(){},transaction(store,mode){const tx={objectStore(){return {get(){const r={};queueMicrotask(()=>{r.result=snapshot;r.onsuccess();});return r;},put(value){snapshot=value;puts++;queueMicrotask(()=>tx.oncomplete());}};}};return tx;}};req.onsuccess();});return req;}}
  });
  vm.runInContext('let currentModel="67", modelGeneration=0, bundledCardInventory=null, cardBandCache=null; const toolInputs=new Set();',context);
  const panel=source.slice(source.indexOf('const cardLibraries = [];'),source.indexOf("$('card-insert').onclick"));
  vm.runInContext(panel,context);
  const run=s=>vm.runInContext(s,context);
  // Rendering is orthogonal; retain the real selection state.
  run('refreshLibrary = () => {};');
  function install(f){context.fixture=f;return run('installLibrary(fixture,"fixture")');}
  function signature(){return {handles:[...handles.keys()],labels:[...handles].map(([h,l])=>[h,l.labels]),list:element('library-list').childNodes,files:[...files].map(([p,d])=>[p,crypto.createHash('sha256').update(d).digest('hex')]),dirs:[...dirs],count:run('allCards().length'),selected:run('selectedCard && cardIdentity(selectedCard)')};}
  return {run,context,install,files,dirs,handles,element,signature,setSnapshot:s=>snapshot=s,getSnapshot:()=>snapshot,puts:()=>puts,
    captureSize:n=>captureSize=n,growth:n=>manifestGrowth=n,failWrite:v=>failWrite=v,failRename:v=>failRename=v};
}
function rejectsUnchanged(h,action,pattern) {const before=h.signature();assert.throws(action,pattern);assert.deepEqual(h.signature(),before);checks++;}
(async()=>{
  let h=harness();h.install(fixture(512));h.install(fixture(1));assert.equal(h.run('allCards().length'),513);checks++;
  h.run('selectedCard=cardLibraries[0].cards[0]');
  rejectsUnchanged(h,()=>h.install(fixture(513)),/512/);
  h=harness();for(let i=0;i<16;i++)h.install(fixture(512));assert.equal(h.run('allCards().length'),8192);
  rejectsUnchanged(h,()=>h.install(fixture(1)),/8192/);
  h=harness();for(let i=0;i<defines.CATALOG_COLLECTIONS;i++)h.install(fixture(1));rejectsUnchanged(h,()=>h.install(fixture(1)),new RegExp(defines.CATALOG_COLLECTIONS+' collections'));
  h=harness();rejectsUnchanged(h,()=>h.install([{name:'manifest.xml',data:data(defines.FILE_BYTES+1)}]),/size limit/);
  h=harness();h.install(fixture(1,defines.LIBRARY_BYTES));rejectsUnchanged(h,()=>h.install(fixture(1,defines.LIBRARY_BYTES+1)),/size limit/);
  for(let i=1;i<8;i++)h.install(fixture(1,defines.LIBRARY_BYTES));assert.equal(h.run('cardLibraries.reduce((t,l)=>t+stagedLibraryBytes(l),0)'),defines.CATALOG_BYTES);checks++;
  rejectsUnchanged(h,()=>h.run('cardAdmission(0,0,1)'),/128 MiB/);
  rejectsUnchanged(h,()=>h.install(fixture(1)),/128 MiB/);
  // Author can fail only after capture reveals its exact byte size. Simulated
  // capture publishes exactly manifest+card, matching the production contract.
  h=harness();h.install(fixture(1));h.run('selectedCard=cardLibraries[0].cards[0]');h.element('card-title').value='Snapshot';
  h.run(`cardAdmission = (old => (c,n,b) => {old(c,n,b);if(b>0)throw Error('Injected byte admission failure');})(cardAdmission)`);
  let before=h.signature();h.element('card-author').onclick();assert.match(h.element('card-out').textContent,/byte admission failure/);assert.deepEqual(h.signature(),before);checks++;
  h=harness();for(let i=0;i<7;i++)h.install(fixture(1,defines.LIBRARY_BYTES));
  const capturedBytes=fixture(1).reduce((t,f)=>t+f.data.length,0);
  h.install(fixture(1,defines.LIBRARY_BYTES-capturedBytes+1));
  h.run('selectedCard=cardLibraries[0].cards[0]');h.element('card-title').value='Snapshot';
  before=h.signature();h.element('card-author').onclick();assert.match(h.element('card-out').textContent,/128 MiB/);assert.deepEqual(h.signature(),before);checks++;
  h=harness();h.element('card-title').value='Snapshot';h.element('card-author').onclick();assert.equal(h.run('allCards().length'),1);await h.run('cardStoreQueue');assert.equal(h.getSnapshot().length,1);checks++;
  // Restore exercises the production IndexedDB callbacks and all-or-nothing
  // staging. Its DB double never mutates the snapshot on a failed read/admit.
  h=harness();h.install(fixture(1));h.run('selectedCard=cardLibraries[0].cards[0]');
  const saved=[{source:'valid',files:fixture(512)},{source:'bad',files:fixture(513)}];h.setSnapshot(saved);before=h.signature();await h.run('restoreCardLibraries()');assert.deepEqual(h.signature(),before);assert.equal(h.getSnapshot(),saved);assert.equal(h.puts(),0);assert.match(h.element('card-out').textContent,/512/);checks++;
  const restoring=h.run('restoreCardLibraries()');h.install(fixture(1));before=h.signature();await restoring;
  assert.deepEqual(h.signature(),before);checks++;
  h.setSnapshot(Array.from({length:defines.CATALOG_COLLECTIONS},()=>({source:'x',files:fixture(1)})));before=h.signature();await h.run('restoreCardLibraries()');assert.deepEqual(h.signature(),before);assert.match(h.element('card-out').textContent,new RegExp(defines.CATALOG_COLLECTIONS+' collections'));checks++;
  h=harness();h.setSnapshot(Array.from({length:16},()=>({source:'x',files:fixture(512)})));await h.run('restoreCardLibraries()');assert.equal(h.run('allCards().length'),8192);checks++;
  h=harness();h.setSnapshot([...Array.from({length:16},()=>({source:'x',files:fixture(512)})),{source:'extra',files:fixture(1)}]);before=h.signature();await h.run('restoreCardLibraries()');assert.deepEqual(h.signature(),before);assert.match(h.element('card-out').textContent,/8192/);checks++;
  h=harness();h.setSnapshot(Array.from({length:defines.CATALOG_COLLECTIONS},()=>({source:'x',files:fixture(1)})));await h.run('restoreCardLibraries()');assert.equal(h.run('cardLibraries.length'),defines.CATALOG_COLLECTIONS);checks++;
  // Refresh deliberately mutates selection and list before throwing.
  // Only the candidate is rolled back; no closed handle remains published.
  h=harness();h.install(fixture(1));h.run('selectedCard=cardLibraries[0].cards[0]');
  h.run(`refreshLibrary = () => {selectedCard=cardLibraries.at(-1).cards[0];$('library-list').replaceChildren('damaged');throw Error('Injected refresh failure');}`);
  rejectsUnchanged(h,()=>h.install(fixture(1)),/refresh failure/);
  h.setSnapshot([{source:'valid',files:fixture(1)}]);before=h.signature();await h.run('restoreCardLibraries()');assert.deepEqual(h.signature(),before);assert.match(h.element('card-out').textContent,/refresh failure/);checks++;
  h.element('card-title').value='Refresh failure';before=h.signature();h.element('card-author').onclick();assert.deepEqual(h.signature(),before);assert.match(h.element('card-out').textContent,/refresh failure/);checks++;
  console.log('PASS '+checks+' production web admission/rollback/staged-byte/IndexedDB-callback checks (FS/native/IDB doubles; metadata only)');
})().catch(e=>{console.error(e);process.exitCode=1;});
