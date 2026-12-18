// SPDX-License-Identifier: MIT
// Run from the repository root with Playwright and Chromium installed.
// Route only the transport. The actual embedded page and game command parser run unchanged.
const pw=require('playwright'), fs=require('node:fs'), path=require('node:path');
const assert=require('node:assert/strict'), cp=require('node:child_process'), readline=require('node:readline');
const here=path.resolve(process.argv[2] || 'build/browser');
fs.mkdirSync(here,{recursive:true});
const wordFixtures=path.join(here,'word-actions.txt');
fs.writeFileSync(wordFixtures,'');
const binary=path.join(here,'bridge');
cp.execFileSync(process.env.CXX || 'c++',['-std=c++17','-O2','-Wall','-Wextra','-Werror',
  '-Imain','tests/play_bridge.cpp','-o',binary],{stdio:'inherit'});
const bridge=cp.spawn(binary), lines=readline.createInterface({input:bridge.stdout}), q=[], errors=[];
lines.on('line',s=>q.shift()(s));
function run(s){return new Promise(r=>{q.push(r);bridge.stdin.write(s+'\n')})}
(async()=>{
 const browser=await pw.chromium.launch({headless:true,executablePath:process.env.CHROMIUM_PATH});
 try{
 const ctx=await browser.newContext({viewport:{width:390,height:844},isMobile:true,hasTouch:true,deviceScaleFactor:1});
 const page=await ctx.newPage();page.setDefaultTimeout(5400);ctx.on('weberror',e=>{errors.push(e.error().message)});
 let offline=false,interactionCode='314159',pairingHold=false,nextFault='';
 const actionRequests=[];
 let replyGate;
 const html=fs.readFileSync('main/play.html','utf8');
 async function aquariumTransport(r){
  const req=r.request(),url=new URL(req.url());
  if(url.pathname==='/')return r.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(offline)return r.abort();
  if(pairingHold)return r.fulfill({status:429,body:'Wait'});
  if(req.headers()['x-reef']!==interactionCode)return r.fulfill({status:403,body:'Pair'});
  if(url.pathname==='/farewell.ima')return r.fulfill({contentType:'application/octet-stream',body:
   Buffer.from(fs.readFileSync('main/farewell_data.inc','utf8').match(/\d+/g).map(Number))});
  const read=url.pathname==='/state';
  const command=read?'state':req.postData();
  const fault=read?'':nextFault;
  if(!read){
   actionRequests.push(command);
   nextFault='';
   if(fault==='before')return r.abort();
  }
  const result=await run(command);
  if(fault==='after')return r.abort();
  if(fault==='hold')await new Promise(resolve=>{replyGate=resolve});
  // The native text triptych belongs to the main client only.
  if(req.frame().page()===page && command.startsWith('word,') && result==='ok')fs.appendFileSync(wordFixtures,command.split('@')[0]+'\n');
  await r.fulfill({contentType:read?'application/json':'text/plain',body:result});
 }
 await ctx.route('http://reef.test/**',aquariumTransport);
 const snap=async name=>{await page.waitForTimeout(220);
 await page.screenshot({path:here+'/'+name+'.png'})};
 const click=selector=>page.locator(selector).click();
 // The fragment is read by the page only. Use the same transport and
 // authentication header for scans, manual entry and restored sessions.
 const scan=await ctx.newPage();
 scan.setDefaultTimeout(6000);
 const sent=[],leaks=[];
 scan.on('request',req=>{
  const url=new URL(req.url());
  if(url.search || req.headers().referer?.includes('#'))leaks.push(url.pathname);
  if(url.pathname==='/state')sent.push(req.headers()['x-reef']);
 });
 const home='http://reef.test/';
 await scan.goto(home);
 for(const vw of [320,390,720,768,1024,1440]){
  await scan.setViewportSize({width:vw,height:900});
  const sizes=await scan.evaluate(()=>{
   show('app',true);show('home',true);
   const width=$('sea').clientWidth;
   const measure=(g,d)=>Math.round(displayFishSize(width,g,d)*240/width*1000)/1000;
   const normal=growthWidths.map((_,k)=>[0,24,25,49,50,74,75,100].map(g=>
    Math.round(displayFishSize(width,g,0,k)*240/width)));
   const saved=art;art=Array.from({length:6},(_,i)=>({path:[[0,0,128+(i+3)*8],[255,255,1]]}));
   const drawn=art.map((_,i)=>measure(100,i+1));art=saved;
   show('app',false);
   return [normal,drawn];
  });
  assert.equal(sizes[0].length,10);
  for(const row of sizes[0]){
   assert.deepEqual(row.filter((_,i)=>i%2===1),row.filter((_,i)=>i%2===0));
   assert.equal(new Set(row).size,4);assert.deepEqual([...row].sort((a,b)=>a-b),row);
  }
  assert.equal(new Set(sizes[0].map(row=>row.join(','))).size,10);
  assert.deepEqual(sizes[0].slice(8),[[45,45,54,54,63,63,72,72],[44,44,52,52,60,60,68,68]]);
  assert.deepEqual(sizes[1],[34,39,42,45,50,54]);
 }
 await scan.setViewportSize({width:390,height:844});
 assert.deepEqual(await scan.evaluate(()=>{
  const frame={first:{food:[[20,70,4,500,1]]},second:{food:[]},fraction:.5};
  const feed=id=>feedFrame(frame,{fish:[[2]],traits:[[id]]});
  return [feed(4)[0][3],feed(8).length];
 }),[.84375,0]);
 console.log('PASS true four growth tiers and six drawing tiers at six viewport widths, no stale pellet');
 // Headers can arrive promptly while the reply body stalls. Accelerate
 // only the request timeout and keep a separate watchdog for the fixture.
 assert.deepEqual(await scan.evaluate(async()=>{
  const original=window.fetch,timer=window.setTimeout;
  const results=[];
  try{
   window.setTimeout=(fn,ms,...args)=>timer(fn,ms===5500||ms===1800?30:ms,...args);
   window.fetch=async(url,{signal})=>{
    const read=()=>new Promise((_,reject)=>signal.addEventListener('abort',
      ()=>reject(new DOMException('reply body','AbortError')),{once:true}));
    return {ok:true,status:200,text:read,json:read};
   };
   for(const packet of [undefined,'song,1']){
    const result=await Promise.race([request(packet).catch(e=>e.name),
      new Promise(resolve=>timer(()=>resolve('stalled'),1200))]);
    results.push(result);
   }
  }finally{window.fetch=original;window.setTimeout=timer}
  return results;
 }),['AbortError','AbortError']);
 console.log('PASS timeouts include stalled JSON and command bodies');
 const enterByScan=async pin=>{
  interactionCode=pin;
  await scan.goto(home+'#'+pin);
  await scan.waitForFunction(p=>location.hash==='' && !document.querySelector('#app').hidden &&
      sessionStorage.getItem('reef')===p,pin);
  assert.equal(scan.url(),home);
 };
 await enterByScan('314159');
 assert.equal(sent[0],interactionCode);
 // Stall one live state body, leaving the browser's real timers intact.
 // The next read must reach the bridge without any duplicate action.
 const stalled=await scan.evaluate(async()=>{
  while(polling)await new Promise(done=>setTimeout(done,10));
  const original=window.fetch,before=state,started=performance.now();
  let reads=0,writes=0,aborted=0;
  try{
   window.fetch=async(url,options)=>{
    if(options.method==='GET'){
     if(++reads===1)return {ok:true,status:200,json:()=>new Promise((_,reject)=>{
      options.signal.addEventListener('abort',()=>{
       ++aborted;reject(new DOMException('lost state body','AbortError'));
      },{once:true});
     })};
    }else ++writes;
    return original(url,options);
   };
   await refresh();
   while(state===before && performance.now()-started<5000)
    await new Promise(done=>setTimeout(done,25));
   return {updated:state!==before,reads,writes,aborted,elapsed:Math.round(performance.now()-started)};
  }finally{window.fetch=original}
 });
 assert(stalled.updated && stalled.reads>=2 && stalled.writes===0 &&
        stalled.aborted===1 && stalled.elapsed<5000,JSON.stringify(stalled));
 console.log('PASS automatic recovery from stalled live state without replay',stalled.elapsed);
 await scan.reload();
 await scan.waitForSelector('#home');
 // A device restart at the same IP must supersede the tab's old code.
 await enterByScan('000073');
 await scan.goto(home+'#123456');
 await scan.getByText('互动码有误或已更新，请查看鱼缸屏幕。',{exact:true}).waitFor();
 assert.equal(await scan.evaluate(()=>sessionStorage.getItem('reef')),null);
 assert.equal(scan.url(),home);
 const rejected=sent.length;
 await scan.goto(home+'#12abc3');
 await scan.getByText('请重新扫码或输入屏幕上的六位互动码。',{exact:true}).waitFor();
 assert.equal(sent.length,rejected);
 assert.equal(scan.url(),home);
 pairingHold=true;
 await scan.goto(home+'#000073');
 await scan.getByText('请等 30 秒再试。',{exact:true}).waitFor();
 pairingHold=false;
 offline=true;
 await scan.goto(home+'#000073');
 await scan.getByText('连接失败，请确认设备在同一无线网络。',{exact:true}).waitFor();
 assert.equal(await scan.inputValue('#pin'),'000073');
 offline=false;
 await scan.click('#enter');
 await scan.waitForSelector('#home');
 await scan.addInitScript(()=>{
  Object.defineProperty(window,'sessionStorage',{get(){throw Error('disabled')}});
 });
 interactionCode='000000';
 await scan.goto(home+'#000000');
 await scan.waitForFunction(()=>code==='000000' && !location.hash && !!state);
 assert.equal(scan.url(),home);
 assert.deepEqual(leaks,[]);
 assert.equal(actionRequests.length,0);
 await scan.close();
 interactionCode='314159';
 console.log('PASS invitation scan, leading zeros, session replacement, invalid and stale codes, retry and blocked storage');
 await page.goto('http://reef.test/');
 await snap('pair');
 await page.fill('#pin','000000');
 await click('#enter');
 await page.waitForSelector('#error:not(:empty)');
 await page.fill('#pin','314159');
 await click('#enter');
 await page.waitForSelector('#home');
 assert.deepEqual(await page.evaluate(()=>[0,59,3600,86399,86400,315360000,4294967295].map(tankAgeText)),
   ['已养 00:00:00','已养 00:00:59','已养 01:00:00','已养 23:59:59','已养 1天','已养 3650天','已养 49710天']);
 await page.waitForFunction(()=>state && document.querySelector('#tankAge').textContent===tankAgeText(state.time));
 await snap('mobile');
 offline=true;
 await page.waitForFunction(()=>document.getElementById('connection').textContent==='正在重连');
 offline=false;
 await page.waitForFunction(()=>document.getElementById('connection').textContent==='已连接');
 const second=await page.context().newPage();
 await second.goto('http://reef.test/');
 await second.fill('#pin','314159');
 await second.click('#enter');
 await second.waitForSelector('#home');
 await page.bringToFront();
 await click('nav button:nth-child(3)');
 await page.waitForFunction(()=>document.querySelector('#readings').textContent.includes('335 lx') && document.querySelector('#readings').textContent.includes('57%'));
 await page.selectOption('#city',{index:8});await page.waitForFunction(()=>state.device.city===8);
 await page.selectOption('#lamp',{index:1});await page.waitForFunction(()=>state.device.lamp===1);
 await page.selectOption('#volume',{index:4});await page.waitForFunction(()=>state.device.volume===4);
 await click('#sound');await page.waitForFunction(()=>state.device.sound===0 && !state.device.gain);
 await click('#sound');await page.waitForFunction(()=>state.device.gain===4);
 await click('#listen');await page.waitForSelector('#listen[aria-checked=true]');
 assert(await page.evaluate(()=>{
  const waves=new Set();
  for(let i=1;i<=27;i++){
   const data=soundBuffer(i,state.device).getChannelData(0);
   if(!data.every(Number.isFinite)||!data.some(x=>Math.abs(x)>.001))return false;
   waves.add(data.slice(30,60).join());
  }
  return waves.size===27;
 }));
 await page.selectOption('#direction',{index:1});
 await page.locator('#dx').focus();await page.keyboard.press('ArrowRight');
 await page.locator('#dy').focus();await page.keyboard.press('ArrowLeft');
 await snap('settings');
 await click('#saveView');await page.waitForFunction(()=>state.device.prism.join()==='1,12,1,-1');
 await second.bringToFront();await second.click('nav button:nth-child(3)');
 await second.waitForFunction(()=>state.device.prism.join()==='1,12,1,-1' && state.device.volume===4 && state.device.lamp===1 && state.device.city===8);
 assert.equal(await second.locator('#listen').getAttribute('aria-checked'),'false');
 await second.selectOption('#direction',{index:2});
 await run('@keys');
 await second.waitForFunction(()=>state.device.prism[0]===0 && state.device.volume===2 && state.device.lamp===0 && state.device.city===0 && !draft);
 await page.bringToFront();
 await page.waitForFunction(()=>state.device.volume===2 && document.querySelector('#direction').selectedIndex===0);
 await click('#service button[data-n="10"]');
 await page.waitForFunction(()=>state.tools[0]===10 && state.vectors.length>0 && document.querySelector('#passLabel').textContent.includes('抽水'));
 await page.locator('#during').scrollIntoViewIfNeeded();
 await page.waitForTimeout(1050);await snap('service');
 await page.waitForFunction(()=>document.querySelector('#passLabel').textContent.includes('注水') && state.device.cues.some(c=>c[2]===15) && cursor===state.device.seq);
 await page.waitForFunction(()=>state.tools[0]===0);
 await click('nav button:nth-child(1)');
 await run('@external');
 await page.waitForFunction(()=>state.device.external && !state.device.gain && state.vectors.length>500 && document.querySelector('#songState').textContent.includes('外部音乐'));
 await snap('concert');
 await second.waitForFunction(()=>state.device.external && state.band.length>200);
 const snapshot=client=>client.evaluate(()=>state.band);
 const firstPose=await snapshot(page);
 assert.deepEqual(firstPose,await snapshot(second));
 await run('@perform,256');
 await page.waitForFunction(()=>state.device.pose===256);
 const sample=await page.evaluate(first=>{
  const last=state.band;
  const c=document.createElement('canvas');c.width=240;c.height=240;
  const ctx=c.getContext('2d',{willReadFrequently:true});
  const midpoints=[];
  for(const fraction of [0,.25,.5,.75,1]){
   ctx.clearRect(0,0,240,240);
   const a={device:{external:1},skin:state.skin,band:first};
   paintBand(ctx,240,240,{first:a,second:state,fraction,seconds:.18},state);
   const data=ctx.getImageData(0,0,240,240).data;
   let hash=0;
   for(const b of data)hash=Math.imul(31,hash)+b|0;
   midpoints.push(hash);
  }
  return {layers:last.length,consistent:last.every((p,i)=>p.op===first[i].op && p.color===first[i].color),
          frames:new Set(midpoints).size};
 },firstPose);
 assert.equal(sample.layers,firstPose.length);assert(sample.consistent);assert.equal(sample.frames,5);
 console.log('PASS two-client band, stable layers and intermediate poses',JSON.stringify(sample));
 await run('@quiet');
 await page.waitForFunction(()=>!state.device.external && !state.vectors.length);

 await page.bringToFront();
 await click('#waters button:nth-child(2)');
 await page.waitForSelector('#waters button:nth-child(2).active');
 await click('#modes button:nth-child(4)');
 // A second touch or keyboard selection must not retarget the first drag.
 const area=await page.locator('#sea').boundingBox();
 const startDrag=async()=>{
  await page.mouse.move(area.x+area.width*118/240,area.y+area.height*194/240);
  await page.mouse.down();
  await page.mouse.move(area.x+area.width*.48,area.y+area.height*.74);
  assert.equal(await page.evaluate(()=>moving?.object),1);
 };
 const initial=await page.evaluate(()=>JSON.stringify(state.places));
 for(const type of ['pointercancel','lostpointercapture']){
  await startDrag();
  const result=await page.evaluate(event=>{
   const sea=document.querySelector('#sea'),{id}=moving;
   const send=pointerId=>sea.dispatchEvent(new PointerEvent(event,{pointerId}));
   send(id+10);
   const kept=moving?.id===id && moving.object===1;
   send(id);
   return [kept,moving===null];
  },type);
  assert.deepEqual(result,[true,true]);
  await page.mouse.up();
 }
 console.log('PASS independent pointer cancellation and lost capture');
 await startDrag();
 await page.locator('#objects button:nth-child(4)').evaluate(button=>button.click());
 await page.mouse.up();
 assert.equal(await page.evaluate(()=>moving),null);
 assert.equal(JSON.stringify(JSON.parse(await run('state')).places),initial);
 // Advance the real device revision from the second page. A local mutation
 // could be overwritten by a poll between the two browser events.
 await startDrag();
 const priorDrag=await page.evaluate(()=>moving.version);
 const beforeMoves=actionRequests.filter(x=>x.startsWith('eco,')).length;
 assert.equal(await second.evaluate(v=>request('eco,'+v+',9,3,94,199'),priorDrag),'ok');
 await page.waitForFunction(v=>state.version!==v && state.places[3][0]===94,priorDrag);
 await page.mouse.up();
 await page.waitForFunction(()=>!pending && !moving);
 const afterPeer=JSON.parse(initial);afterPeer[3]=[94,199];
 assert.deepEqual(JSON.parse(await run('state')).places,afterPeer);
 assert.deepEqual(await page.evaluate(()=>state.places),afterPeer);
 assert.equal(actionRequests.filter(x=>x.startsWith('eco,')).length,beforeMoves+1);
 console.log('PASS drag target locked, changed selection and stale scene cancelled');
 await click('#objects button:nth-child(4)');
 const sea=await page.locator('#sea').boundingBox();
 await page.mouse.move(sea.x+sea.width*.36,sea.y+sea.height*.82);
 await page.mouse.down();
 await page.mouse.move(sea.x+sea.width*.45,sea.y+sea.height*.74,{steps:10});
 await page.mouse.up();
 await page.waitForFunction(()=>state.places[3][0]===108 && state.places[3][1]===178);
 await snap('layout');
 await click('#done');
 await second.bringToFront();
 await second.waitForFunction(()=>state.theme===1 && state.places[3][0]===108);
 await page.bringToFront();
 await click('nav button:nth-child(4)');
 const profiles=await page.evaluate(()=>state.traits.flatMap((g,i)=>{
  if(state.fish[i][0]!==2)return [];
  const card=document.getElementById('now'+i).parentNode.textContent;
  const label=personality(g);
  return [{label,visible:card.includes(label)&&card.includes('捕食倾向 ×'+(g[11]/100).toFixed(2)),
           count:label.split(' · ').length,drive:g[11]}];
 }));
 assert(profiles.length>1 && profiles.every(p=>p.visible && p.count===3 && p.drive>0));
 assert(new Set(profiles.map(p=>p.label)).size>1);
 await page.locator('#catalog button').first().click();
 await page.waitForSelector('#refuge button');
 await snap('refuge');
 const note=await page.locator('#refuge details a[download]').first().getAttribute('href');
 assert.match(decodeURIComponent(note),/成长日记.*[\s\S]*休养中/);
 await click('#refuge button');
 await page.waitForFunction(()=>state.fish.filter(f=>f[0]).length===6);
 assert(await page.locator('#medals .earned').count()>=1);
 await click('nav button:nth-child(3)');assert.equal(await page.locator('#spots button').count(),12);
 await click('#zones button:first-child');
 await page.locator('#spots button').first().click();
 await page.waitForFunction(()=>document.querySelector('#toast').textContent.includes('无需照料'));
 await click('#zones button:nth-child(2)');
 await page.locator('#spots button').nth(4).click();
 await page.waitForFunction(()=>state.tools[0]===12 && state.tools[3]===4);
 await snap('spots');
 await page.waitForFunction(()=>state.plants[1][7]===0 && state.plants[1][8]===9,null,{timeout:10000});
 await page.waitForFunction(()=>state.tools[0]===0,null,{timeout:12000});
 await click('#sweep button:nth-child(2)');
 await page.waitForFunction(()=>state.tools[0]===9 && state.tools[1]===0);
 await page.locator('#during').scrollIntoViewIfNeeded();
 await snap('vacuum');
 await page.waitForFunction(()=>state.tools[0]===9 && state.tools[1]===2,null,{timeout:11500});
 await page.waitForFunction(()=>state.waste===0 && state.tools[0]===0,null,{timeout:10000});
 assert(await page.locator('#sweep button:nth-child(2)').isDisabled());
 await click('nav button:nth-child(1)');
 await click('#create');
 await click('#sample');
 const r=await page.locator('#pad').boundingBox();
 await page.mouse.move(r.x+25,r.y+68);
 await page.mouse.down();
 await page.mouse.move(r.x+88,r.y+121,{steps:8});
 await page.mouse.up();
 await click('#undo');
 await page.fill('#name','海星小鱼');
 await snap('draw');
 await click('#release');
 await page.waitForSelector('#home');
 await page.waitForFunction(()=>document.querySelector('#stock').textContent.includes('7 尾'));
 await snap('released');
 await second.bringToFront();
 await second.click("nav button:nth-child(1)");
 await second.waitForFunction(()=>document.querySelector('#stock').textContent.includes('7 尾'));
 await second.click('nav button:nth-child(4)');
 await second.getByText('海星小鱼').first().waitFor();
 await second.close();
 await page.bringToFront();
 await click('nav button:nth-child(4)');
 await page.getByText('海星小鱼').first().waitFor();
 await snap('book');
 await click('nav button:nth-child(3)');
 await click('#auto');
 await page.waitForSelector('#auto[aria-checked=false]');
 await snap('care');
 await click('#auto');
 await page.waitForSelector('#auto[aria-checked=true]');
 await click('nav button:nth-child(1)');
 await page.locator('#sea').click({position:{x:150,y:110}});
 await page.waitForFunction(()=>document.querySelector('#hint').textContent.includes('秒'));
 await page.waitForTimeout(2500);
 await click('nav button:nth-child(3)');
 await snap('care-on');
 await click('nav button:nth-child(1)');
 await page.setViewportSize({width:1280,height:870});
 await page.emulateMedia({colorScheme:'dark'});
 await snap('desktop');
 await click('#songs button:first-child');
 await page.waitForFunction(()=>document.querySelector('#songState').textContent.includes('初潮'));
 await click('#songs button:nth-child(2)');
 await page.waitForFunction(()=>document.querySelector('#songState').textContent.includes('下一首'));
 await click('#songs button:nth-child(3)');
 await page.waitForFunction(()=>document.querySelector('#queue').textContent.includes('月湾'));
 await page.waitForFunction(()=>state.device.pose>=0 && state.vectors.length>500);
 await snap('queue');
 for(let i=0;i<2;i++){await click('#create');
 await click('#sample');
 await page.fill('#name','客人'+i);
 await click('#release');
 await page.waitForSelector(i?'#book':'#home')}
 const exchangeId=await page.evaluate(()=>state.traits[5][0]);
 const exchangePrompt=page.waitForEvent('dialog');
 const drawSwap=page.getByText('换入',{exact:true}).click();
 const exchange=await exchangePrompt;
 assert(exchange.message().includes(' · '+exchangeId+' 将暂时换出'));
 await exchange.accept();await drawSwap;
 await page.waitForFunction(()=>document.querySelectorAll('#album .row button:not(.red)').length===3 && [...document.querySelectorAll('#album .row button')].every(x=>x.textContent==='收回'));
 await snap('full');
 await page.locator('#album .row').last().getByText('收回',{exact:true}).click();
 await page.getByText('换入',{exact:true}).waitFor();
 await page.locator('#album details a[download]').first().waitFor({state:'attached'});
 assert.match(decodeURIComponent(await page.locator('#album details a[download]').first().getAttribute('href')),/已收回/);
 await page.reload();
 await page.waitForSelector('#home');
 await page.waitForFunction(()=>state.places[3][0]===108 && state.theme===1);
 const photo=page.waitForEvent('download');
 await click('#photo');
 const download=await photo;
 assert(download.suggestedFilename().endsWith('.png'));
 assert.equal(await download.failure(),null);
 const fishCanvas=await page.locator('#sea').boundingBox();
 await click('#modes button:nth-child(2)');
 await page.locator('#sea').click({position:{x:Math.floor(fishCanvas.width/2),y:110}});
 await page.getByText('咚，鱼群感受到了敲击',{exact:true}).waitFor();
 await page.waitForFunction(()=>state.tap?.[2]>0);
 const tap=await page.evaluate(()=>state.tap);
 assert(Math.abs(tap[0]-120)<=2 && Math.abs(tap[1]-110*240/fishCanvas.height)<=2);
 await page.selectOption('#toy',{index:2});
 await page.waitForFunction(()=>state.toy===2);
 await click('#modes button:nth-child(3)');
 for(let count=1;count<=3;count++){
  const cell=await page.evaluate(()=>state.shell);
  await page.locator('#sea').click({position:{x:Math.round(fishCanvas.width*(cell+.5)/3),y:Math.round(fishCanvas.height*.87)}});
  await page.waitForFunction(n=>state.found===n,count);
 }
 await click('#waters button:nth-child(3)');
 await page.waitForFunction(()=>state.theme===2);
 await click('#themes button:nth-child(3)');
 await page.waitForFunction(()=>state.decor===2);
 await click('#modes button:nth-child(4)');
 await click('#reset');
 await page.waitForFunction(()=>state.places[3][0]===87 && state.places[3][1]===199);
 await click('#done');
 await click('#create');
 await click('#sample');
 await click('#clear');
 assert(await page.locator('#release').isDisabled());
 await click('nav button:nth-child(4)');
 await page.locator('#album .row').last().getByText('换入',{exact:true}).waitFor();
 page.once('dialog',dialog=>dialog.accept());
 await page.locator('#album .row').last().getByText('移除',{exact:true}).click();
 await page.waitForFunction(()=>state.art.filter(([name])=>name).length===2);
 await page.emulateMedia({reducedMotion:'reduce'});
 // A system arrow used to sit against the right edge on phones. Check the
 // reserved space and the longest visible option, including narrow cards.
 const checkPickers=async()=>{
  const clipped=await page.evaluate(()=>{
   const measure=document.createElement('canvas').getContext('2d');
   return [...document.querySelectorAll('select')].filter(el=>{
    const css=getComputedStyle(el);
    if(css.appearance!=='none'||css.backgroundImage==='none'||css.textAlign!=='right')return true;
    if(!el.getClientRects().length)return false;
    const box=el.getBoundingClientRect(),end=parseFloat(css.paddingRight);
    const inset=parseFloat(css.backgroundPositionX.match(/([\d.]+)px/)?.[1]??0);
    if(box.height<44||inset<6||end-inset-parseFloat(css.backgroundSize)<8)return true;
    measure.font=css.fontSize+' '+css.fontFamily;
    return [...el.options].some(o=>measure.measureText(o.text).width>box.width-end-parseFloat(css.paddingLeft)+1);
   }).map(el=>el.id);
  });
  assert.deepEqual(clipped,[]);
 };
 for(const colorScheme of ['light','dark']) for(const mobileWidth of [320,390,768,1280]){
  await page.emulateMedia({colorScheme});
  await page.setViewportSize({width:mobileWidth,height:830});
  for(let i=1;i<=4;i++){
   await click('nav button:nth-child('+i+')');
   const size=await page.evaluate(()=>[document.body.scrollWidth,innerWidth]);
   assert(size[0]<=size[1],JSON.stringify([i,size]));
   await checkPickers();
  }
 }
 console.log('PASS picker spacing, touch targets and options across four widths and both themes');
 // Freeze the simulated clock so every manual tool can be seen in use
 // and then stepped to completion through the same embedded page.
 await click('nav button:nth-child(3)');
 await run('@manual');
 await page.waitForFunction(()=>state.auto===0 && state.temp===225 && state.clog===85);
 const verifyCare=async (selector,id)=>{
  // Passive status messages can overlap the next control on narrow screens.
  assert.equal(await page.locator('#toast').evaluate(el=>getComputedStyle(el).pointerEvents),'none');
  // The fixture resets the bridge immediately. Wait for this client to
  // receive that snapshot before operating controls from the next case.
  await page.waitForFunction(action=>!pending && !state.time && !state.tools[0] &&
       state.clog===85 && state.temp===(action===5?282:225),id);
  await click(selector);
  await page.waitForFunction(action=>state.tools[0]===action &&
       !document.querySelector('#livePass').hidden, id);
  await run('@advance,1500');
  await page.waitForFunction(action=>state.tools[0]===action &&
       ([9,12,14].includes(action)?state.strokes.length:state.vectors.length), id);
  await run('@advance,26000');
  await page.waitForFunction(action=>state.tools[0]===0 && state.log[0][5]===action,id);
 };
 for(const action of [4,5,6,7,8,10,11]){
  // Start each device action with the correct temperature and sufficient work.
  await run('@manual');
  if(action===5) await run('@warm');
  await verifyCare('#service button[data-n="'+action+'"]',action);
 }
 for(const [selector,action] of [
  ['#spots button',12], ['#work button[data-op="wipe"]',12],
  ['#sweep button[data-n="12"]',12], ['#work button[data-op="vacuum"]',9],
  ['#sweep button[data-n="9"]',9], ['#work button[data-op="trim"]',13],
  ['#work button[data-op="leaves"]',14], ['#sweep button[data-n="14"]',14],
 ]){
  await run('@manual');
  await click('#zones button:nth-child(3)');
  const selectorAtTarget=selector==='#spots button'?
   '#spots button:nth-child('+await page.evaluate(()=>state.plants[2].slice(3).findIndex(x=>x>0)+1)+')':selector;
  await verifyCare(selectorAtTarget,action);
 }
 console.log('PASS manual-browser 15 operations through real controls, activity and completion records');
 await click('nav button:nth-child(1)');
 await click('#createText');
 await page.fill('#wordContent','一二三四五六七');
 assert(await page.locator('#releaseWord').isDisabled());
 await page.fill('#wordContent','潮汐A8');
 await page.selectOption('#wordSize',{index:2});
 await page.selectOption('#wordFont',{index:1});
 await page.selectOption('#wordColor',{index:2});
 await page.selectOption('#wordLayout',{index:2});
 await page.selectOption('#wordStyle',{index:2});
 await checkPickers();
 await snap('workshop-text');
 await click('#releaseWord');
 await page.waitForFunction(()=>tab===0 && state.words.length===1);
 const originalX=await page.evaluate(()=>state.words[0][9]);
 const countBefore=await page.evaluate(()=>state.fish.filter(f=>f[0]===2).length);
 await run('@advance,5000');
 await page.waitForFunction(x=>state.words[0][9]!==x,originalX);
 assert.equal(await page.evaluate(()=>state.fish.filter(f=>f[0]===2).length),countBefore);
 await snap('floating-text');
 for(const [word,style] of [['海风🌟',1],['小岛',3]]){
  await click('#createText');
  await page.fill('#wordContent',word);
  await page.selectOption('#wordStyle',{index:style});
  await click('#releaseWord');
  await page.waitForFunction(()=>tab===0);
 }
 await click('#createText');
 assert.equal(await page.locator('#wordShelf button').count(),3);
 await page.fill('#wordContent','另一行');
 assert(await page.locator('#releaseWord').isDisabled());
 await page.locator('#wordShelf button').first().click();
 await page.waitForFunction(()=>state.words.length===2);
 assert(await page.locator('#releaseWord').isEnabled());
 await page.reload();
 await page.waitForFunction(()=>state?.words.length===2);
 const originalCount=actionRequests.length;
 nextFault='after';
 await page.evaluate(()=>act('word','012000101,41,c0'));
 await page.reload();
 await page.waitForFunction(()=>state?.words.length===3);
 assert.equal(actionRequests.length,originalCount+1);
 assert.equal(await page.evaluate(()=>act('word','012000101,41,c0')),'changed');
 assert.equal(actionRequests[originalCount+1],actionRequests[originalCount]);
 assert.equal(await page.evaluate(()=>state.words.length),3);
 const cleanup=await page.evaluate(()=>state.words.find(w=>w[0]===Math.max(...state.words.map(t=>t[0])))[0]);
 assert.equal(await page.evaluate(id=>act('unword',id.toString(16).padStart(8,'0')),cleanup),'ok');
 await page.waitForFunction(()=>state?.words.length===2);
 console.log('PASS lost artwork receipt survives reload without duplicate creation');
 await click('#create');
 await click('#sample');
 await page.selectOption('#fishSize',{index:2});
 await page.fill('#name','云朵');
 await click('#release');
 await page.waitForFunction(()=>state.art[0][1].slice(4,6)==='a8' && state.fish.some(f=>f[7]===1));
 await click('#create');
 const widths=['38 px','43 px','47 px','50 px','55 px','60 px'];
 const sizes=['34 px','39 px','42 px','45 px','50 px','54 px'];
 assert.deepEqual(await page.locator('#fishSize option').allTextContents(),sizes);
 assert.equal(await page.locator('#fishSize').inputValue(),'42 px');
 await page.selectOption('#fishSize','54 px');
 await click('#workshopType button:nth-child(3)');
 await click('#workshopType button:nth-child(1)');
 assert.equal(await page.locator('#fishSize').inputValue(),'54 px');
 await click('#workshopType button:nth-child(3)');
 assert.deepEqual(await page.locator('#fishSize option').allTextContents(),widths);
 assert.equal(await page.locator('#fishSize').inputValue(),'47 px');
 await page.locator('#pad').scrollIntoViewIfNeeded();
 const pad=await page.locator('#pad').boundingBox();
 // Preserve the failed state without retrying the interaction, changing
 // the test timeout or collecting any drawing content or credentials.
 const waitForInk=async(stage,check,arg)=>{
  try{await page.waitForFunction(check,arg)}
  catch(error){
   const client=await page.evaluate(()=>({tab,workshopMode,points:path.length,
    hidden:document.hidden,frameAge:performance.now()-tick,polling,pending,
    connected:$('connection').classList.contains('live'),ms:state?.device.ms,
    words:state?.words.map(w=>[w[0],...w.slice(7,11)])})).catch(()=>null);
   const device=await Promise.race([run('state').then(s=>{
    const d=JSON.parse(s);
    return {ms:d.device.ms,words:d.words.map(w=>[w[0],...w.slice(7,11)])};
   }).catch(()=>null),new Promise(resolve=>setTimeout(()=>resolve(null),500))]);
   console.error('Handwriting check',JSON.stringify({stage,client,device,errors}));
   throw error;
  }
 };
 await page.mouse.move(pad.x+pad.width*.15,pad.y+pad.height*.33);
 await page.mouse.down();
 await page.mouse.move(pad.x+pad.width*.66,pad.y+pad.height*.33,{steps:6});
 await page.mouse.move(pad.x+pad.width*.42,pad.y+pad.height*.73,{steps:6});
 await page.mouse.up();
 await page.selectOption('#fishSize','60 px');
 await waitForInk('preview',()=>{
  const canvas=document.querySelector('#preview');
  const pixels=canvas.getContext('2d').getImageData(0,0,canvas.width,canvas.height).data;
  return pixels.some((value,index)=>index%4===3 && value>0);
 });
 await click('#release');
 await waitForInk('release',()=>tab===0 && state.words.some(word=>word[5]===2 && word[7]===60));
 const handwriting=await page.evaluate(()=>state.words.find(word=>word[5]===2));
 await run('@advance,5000');
 await waitForInk('swim',before=>state.words.some(word=>word[0]===before[0] &&
  word[7]===before[7] && word[8]===before[8] && word[9]!==before[9] && word[11]===before[11]),handwriting);
 await page.reload();
 await waitForInk('restore',before=>state?.words.some(word=>word[0]===before[0] &&
  word[7]===before[7] && word[8]===before[8] && word[11]===before[11]),handwriting);
 await click('#createText');
 await page.emulateMedia({colorScheme:'light'});
 await page.setViewportSize({width:320,height:820});
 await click('#workshopType button:nth-child(3)');
 assert(await page.evaluate(()=>document.body.scrollWidth<=innerWidth));
 await click('#workshopType button:nth-child(2)');
 await page.fill('#wordContent','漂游试字');
 assert(await page.evaluate(()=>document.body.scrollWidth<=innerWidth));
 await page.locator('#wordCanvas').scrollIntoViewIfNeeded();
 await snap('workshop-text-mobile');
 console.log('PASS typed words, six artwork sizes and handwriting through preview, movement, capacity, removal and reload');
 // Simulate a returning player after a network change. The old code is
 // invalidated, a temporarily unavailable pairing attempt reports the wait,
 // and a fresh session opens the same aquarium and saved creations.
 await click('nav button:nth-child(1)');
 interactionCode='161803';
 await page.waitForFunction(()=>!document.querySelector('#pair').hidden && !sessionStorage.getItem('reef'));
 pairingHold=true;
 await page.fill('#pin',interactionCode);
 await click('#enter');
 await page.getByText('请等 30 秒再试。',{exact:true}).waitFor();
 pairingHold=false;
 await page.fill('#pin',interactionCode);
 await click('#enter');
 await page.waitForFunction(()=>state?.words.length===3 && state.fish.some(f=>f[7]===1));
 console.log('PASS player-repair session invalidation, wait feedback and return to existing creations');

 // If a tap never gets through, the current value returns on reconnect.
 // If only its acknowledgement is lost, the newly applied result returns.
 await click('nav button:nth-child(3)');
 const volumeBefore=await page.evaluate(()=>state.device.volume);
 const attempted=(volumeBefore+1)%6;
 let sentBefore=actionRequests.length;
 nextFault='before';
 await page.selectOption('#volume',{index:attempted});
 await page.getByText('连接中断，请查看鱼缸后再试',{exact:true}).waitFor();
 await page.waitForFunction(level=>state.device.volume===level &&
    document.querySelector('#volume').selectedIndex===level,volumeBefore).catch(async error=>{
    console.error('Lost write',volumeBefore,actionRequests.slice(sentBefore),errors,await page.evaluate(()=>({
     hidden:document.hidden,tab,pending,polling,age:performance.now()-lastSeen,
     device:state?.device.volume,control:$('volume').selectedIndex,connection:$('connection').textContent
    })));
    throw error;
 });
 assert.deepEqual(actionRequests.slice(sentBefore),['volume,'+attempted]);
 await page.selectOption('#volume',{index:attempted});
 await page.waitForFunction(level=>state.device.volume===level,attempted);
 console.log('PASS player-write-before-drop unsuccessful action preserves device state and supports explicit retry');

 // Queueing a tune is non-idempotent. Losing its acknowledgement must not
 // cause the browser to queue the same request twice on its next poll.
 await click('nav button:nth-child(1)');
 sentBefore=actionRequests.length;
 nextFault='after';
 await click('#songs button:first-child');
 await page.getByText('连接中断，请查看鱼缸后再试',{exact:true}).waitFor();
 await page.waitForFunction(()=>state.song===1 && state.playlist.length===0);
 assert.equal(actionRequests.length,sentBefore+1);
 assert.match(actionRequests[sentBefore],/^song,0@[0-9a-f]{16}:[0-9a-f]{16}$/);
 await page.reload();
 await page.waitForFunction(()=>state?.song===1 && !pending);
 assert.equal(actionRequests.length,sentBefore+1);
 await click('#songs button:first-child');
 await page.waitForFunction(()=>!pending);
 assert.deepEqual(actionRequests.slice(sentBefore),Array(2).fill(actionRequests[sentBefore]));
 assert.equal(await page.evaluate(()=>state.playlist.length),0);
 console.log('PASS player-write-after-drop applied request becomes visible without automatic replay');

 const guestContext=await browser.newContext({viewport:{width:844,height:600}});
 try {
  await guestContext.route('http://reef.test/**',aquariumTransport);
  const guest=await guestContext.newPage();
  await guest.goto('http://reef.test/');
  assert(await guest.locator('#pair').isVisible());
  await guest.fill('#pin',interactionCode);
  await guest.click('#enter');
  await guest.waitForFunction(()=>state?.song===1 && state.words.some(word=>word[5]===2 && word[7]===60));
  sentBefore=actionRequests.length;
  await guest.evaluate(()=>{
   const button=document.querySelector('#songs button:nth-child(2)');
   button.click();
   button.click();
  });
  await guest.waitForFunction(()=>state.playlist.join()==='2');
  assert.equal(actionRequests.length,sentBefore+1);
  assert.match(actionRequests[sentBefore],/^song,1@[0-9a-f]{16}:[0-9a-f]{16}$/);
  await page.bringToFront();
  await page.waitForFunction(()=>state.playlist.join()==='2');
  assert.equal(await page.locator('#queue').textContent(),'待播 · 泡泡');
 } finally {await guestContext.close()}
 console.log('PASS player-pair-multiclient independent pairing, shared queue and rapid double tap suppression');
 await run('@year');
 await page.waitForFunction(()=>state.device.ms>=31536000000 && state.found===365);
 await click('nav button:nth-child(4)');
 await page.getByText('第 366 天 · 今日小事',{exact:true}).waitFor();
 assert((await page.locator('#milestones').textContent()).includes('145816'));
 assert((await page.locator('#milestones').textContent()).includes('365'));
 await click('nav button:nth-child(3)');
 assert((await page.locator('#helpers').textContent()).includes('70270'));
 console.log('PASS annual-browser day 366, lifetime counters and millisecond clock');
 await run('@decade');
 await page.waitForFunction(()=>state.device.ms>=315360000000 && state.found===3650);
 await click('nav button:nth-child(4)');
 await page.getByText('第 3651 天 · 今日小事',{exact:true}).waitFor();
 assert((await page.locator('#milestones').textContent()).includes('539130'));
 assert((await page.locator('#milestones').textContent()).includes('3650'));
 await page.locator('#catalog').getByText(/255 代及以上/).waitFor();
 await click('nav button:nth-child(3)');
 assert((await page.locator('#helpers').textContent()).includes('703650'));
 await page.waitForFunction(before=>state.words.some(word=>word[0]===before[0] &&
  word[7]===before[7] && word[8]===before[8] && word[11]===before[11]),handwriting);
 await click('nav button:nth-child(1)');
 await click('#createText');
 await page.locator('#wordShelf .row').filter({hasText:'手写字'}).locator('button').click();
 await page.waitForFunction(()=>state.words.length===2);
 console.log('PASS decade-browser day 3651, lifetime totals, generation limit and retained handwriting');
 await run('@manual');
 await page.setViewportSize({width:320,height:810});
 await click('nav button:nth-child(1)');
 await page.waitForFunction(()=>state?.temp===225 && state.shoal[0]===0 && !pending);
 await page.selectOption('#habits',{index:1});
 await page.waitForFunction(()=>state.shoal[0]===1 && state.shoal[1]===8 && !pending);
 const before=actionRequests.length;
 page.once('dialog',d=>d.dismiss());
 await page.selectOption('#habits',{index:3});
 assert.equal(actionRequests.length,before);
 assert.equal(await page.locator('#habits').evaluate(e=>e.selectedIndex),1);
 page.once('dialog',d=>d.accept());
 await page.selectOption('#habits',{index:3});
 await page.waitForFunction(()=>state.shoal[0]===3 && !pending);
 await page.selectOption('#diet',{index:2});
 await page.waitForFunction(()=>state.diet===2 && !pending);
 await click('#groupFeed');
 await page.waitForFunction(()=>state.crumb && !pending);
 await run('@advance,16000');
 await page.waitForFunction(()=>!state.crumb && !pending);
 await page.selectOption('#habits',{index:0});
 await page.waitForFunction(()=>state.shoal[0]===0 && !pending);
 await page.selectOption('#habits',{index:2});
 await page.waitForFunction(()=>state.shoal[0]===2 && state.shoal[1]===8 && !pending);
 await snap('small-fish');
 const peer=await ctx.newPage();
 await peer.goto('http://reef.test/');
 await peer.fill('#pin',interactionCode);
 await peer.click('#enter');
 await peer.waitForFunction(()=>state?.shoal[0]===2 && state.diet===2);
 await peer.selectOption('#toy',{index:2});
 await peer.waitForFunction(()=>!pending && state.toy===2 && state.toyOn===1);
 await peer.click('#toyOn');
 await peer.waitForFunction(()=>!pending && !state.toyOn && $('toy').disabled);
 await page.bringToFront();
 await page.waitForFunction(()=>!state.toyOn && $('toyOn').getAttribute('aria-checked')==='false' &&
  $('toy').disabled && $('toy').selectedIndex===2);
 assert.equal(await page.evaluate(()=>request('toy,0')),'changed');
 assert(await page.evaluate(()=>{
  const canvas=document.createElement('canvas');
  canvas.style.cssText='position:fixed;left:0;top:0;width:240px;height:240px';
  document.body.append(canvas);
  try{
   const render=(toyOn,ball,toy)=>{
    // Each capture starts with identical canvas state (caps, alpha, clips).
    canvas.width=240;canvas.height=240;
    const s={...state,toyOn,ball,toy,fish:state.fish.map(()=>[0])};
    const view={first:s,second:s,fraction:1,seconds:.1,ahead:0};
    reef(canvas,s,1,view,careFrame(view));
    return canvas.toDataURL();
   };
   const off=render(0,90,0);
   for(const k of [0,1,2]){
    if(render(0,160,k)!==off)throw Error('hidden toy moved '+k);
    if(render(1,90,k)===off)throw Error('missing visible toy '+k);
   }
   return true;
  }finally{canvas.remove()}
 }));
 await click('#toyOn');
 await page.waitForFunction(()=>!pending && state.toyOn===1 && !$('toy').disabled);
 await peer.bringToFront();
 await peer.waitForFunction(()=>state.toyOn===1 && $('toyOn').getAttribute('aria-checked')==='true' &&
  !$('toy').disabled && $('toy').selectedIndex===2);
 console.log('PASS two clients hide all three toys, reject stale changes and restore the duck');
 const prior=await peer.evaluate(()=>state.version);
 await page.bringToFront();
 await click('#modes button:nth-child(4)');
 await page.selectOption('#seed',{index:3});
 await click('#sow');
 const pond=await page.locator('#sea').boundingBox();
 await page.mouse.click(pond.x+pond.width*148/240,pond.y+pond.height*194/240);
 await page.waitForFunction(()=>state.grove[3][0]===3 && !pending);
 assert(await page.evaluate(()=>document.body.scrollWidth<=innerWidth));
 await page.locator('#roots').scrollIntoViewIfNeeded();
 await snap('plants');
 await peer.bringToFront();
 await peer.waitForFunction(()=>state.grove[3][0]===3);
 assert.equal(await peer.evaluate(v=>request('eco,'+v+',2,3,120,199'),prior),'changed');
 assert.equal(await peer.evaluate(async()=>(await request()).grove[3][0]),3);
 // Feed both pages the same real device samples. Exercise the interpolator
 // between replies, including uneven polling intervals and the turn at a wall.
 await run('@encounter');
 const frames=[JSON.parse(await run('state'))];
 // The slow territorial swimmer pauses on its way across the tank.
 // Observe both wall turns, keeping the same step and reversal checks.
 for(let i=0;i<76;i++){
  await run('@advance,'+[180,220,310,190][i%4]);
  frames.push(JSON.parse(await run('state')));
 }
 const trace=client=>client.evaluate(samples=>{
  const result=[];
  for(const index of [0,3]){
   let x=samples[0].fish[index][1],facing=index===0?1:-1,turns=0,step=0;
   for(let i=1;i<samples.length;i++){
    const first=samples[i-1],second=samples[i],seconds=(second.device.ms-first.device.ms)/1000;
    const n=Math.ceil(seconds*60);
    for(let k=1;k<=n;k++){
     const [px,,[turn]]=fishPose({first,second,fraction:k/n,seconds,ahead:0},second,index);
     step=Math.max(step,Math.abs(px-x));
     if(i<10 && ((px-x)*facing<-.001 || Math.abs(turn)<.99))throw Error('unstable encounter');
     if((turn>=0)!==(facing>0)){turns++;facing=-facing}
     x=px;
    }
   }
   result.push([turns,step,x]);
  }
  return result;
 },frames);
 const desktopTrace=await trace(peer);
 assert.deepEqual(await trace(page),desktopTrace);
 for(const [turns,step] of desktopTrace){assert.equal(turns,1);assert(step<.65)}
 console.log('PASS browser encounter trajectories',JSON.stringify(desktopTrace));
 // Use actual packets including signed yaw, velocities, phase and rate.
 // The two viewers must interpolate the same arc across a phase wrap.
 await run('@shoal');
 const school=[JSON.parse(await run('state'))];
 for(let n=0;n<60;n++){
  await run('@advance,'+[180,260,310,190][n%4]);
  school.push(JSON.parse(await run('state')));
 }
 const fryTrace=client=>client.evaluate(samples=>{
  let wraps=0,turns=0,step=0,tail=0;
  const poses=[];
  for(let i=0;i<12;i++){
   const start=samples[0].fry[i];
   if(start.length!==11 || Math.abs(start[9])!==1 || start[10]<0 || start[10]>630)throw Error('incomplete minnow pose');
   let [x,y,face,phase]=[start[1]/10,start[2]/10,start[4]/100,start[7]/100];
   for(let n=1;n<samples.length;n++){
    const first=samples[n-1],second=samples[n],p=second.fry[i];
    const seconds=(second.device.ms-first.device.ms)/1000;
    const frames=Math.ceil(seconds*60);
    if(first.fry[i][7]>p[7])wraps++;
    for(let k=1;k<=frames;k++){
     const pose=minnowPose({first,second,fraction:k/frames,seconds,ahead:0},second,i);
     const [u,v,yaw,,angle]=pose;
     const z=lerp(first.fry[i][10],p[10],k/frames)/1000;
     if(Math.abs(pose[7]-z)>.00001 || z<.089 || z>.631)throw Error('school depth drift');
     if(!pose.every(Number.isFinite) || pose[5]!==p[9] || Math.abs(yaw-face)>.16)throw Error('abrupt minnow turn');
     step=Math.max(step,Math.hypot(u-x,v-y));
     tail=Math.max(tail,Math.abs(Math.atan2(Math.sin(angle-phase),Math.cos(angle-phase))));
     if((face>=0)!==(yaw>=0))turns++;
     [x,y,face,phase]=[u,v,yaw,angle];
     if(k===Math.floor(frames/2))poses.push(pose);
    }
    if(Math.abs(x-p[1]/10)>.001 || Math.abs(y-p[2]/10)>.001 ||
       Math.abs(face-p[4]/100)>.001 || Math.abs(Math.sin(phase)-Math.sin(p[7]/100))>.001)
     throw Error('missed device pose');
   }
  }
  const second=samples[1],frame={first:samples[0],second,fraction:.5,seconds:.18,ahead:0};
  if(minnowPose(frame,{fry:[[0]]},0) || minnowPose(frame,{fry:[[10,1250,1880]]},0))
   throw Error('empty slot or egg swimming');
  const fresh=minnowPose(frame,{fry:[[11,1340,1870,1]]},0);
  if(fresh[0]!==134 || fresh[1]!==187)throw Error('old occupant after hatching');
  return {poses,wraps,turns,step,tail};
 },school);
 // The narrower client was reloaded with reduced motion for picker tests.
 // Verify its still tail before comparing two fully animated clients.
 assert.equal(await page.evaluate(([first,second])=>{
  if(motion)return false;
  const pose=minnowPose({first,second,fraction:1,seconds:.18,ahead:0},second,0);
  return pose[4]===0 && pose[0]===second.fry[0][1]/10;
 },school.slice(0,2)),true);
 await page.emulateMedia({reducedMotion:'no-preference'});
 await page.reload();
 await page.waitForFunction(()=>motion && state?.shoal[1]===12);
 const restTrace=JSON.parse(await run('@settle'));
 for(const p of [page,peer]){
  const checks=await p.evaluate(([id,...frames])=>frames.map((s,index)=>{
   const note=growthDiary(id,s.diary[0]),label='休养 '+index+' 次';
   return note.textContent.includes(label) && decodeURIComponent(note.querySelector('a').href).includes(label);
  }),restTrace);
  assert.deepStrictEqual(checks,[true,true]);
 }
 console.log('PASS two clients show and export a single completed rest');
 // State replies arrive less often than paint frames. Hold the last
 // visible fry through interpolation, but never bind it to a new occupant.
 const visit=JSON.parse(await run('@visit'));
 const caveTrace=client=>client.evaluate(([slot,approach,inside,exit,back])=>{
  const trace=[];
  try{
   for(const sample of [approach,inside,exit,back]){
    updateGarden(sample);
    const pose=minnowPose({first:sample,second:sample,fraction:1,seconds:0,ahead:0},sample,slot);
    if(sample.shoal[1]!==8||!pose)throw Error('lost cave visitor');
    const visiting=$('groupNote').textContent.includes('回访育苗洞');
    if(visiting!==(sample!==back))throw Error('stale cave status');
    if(sample===inside){
     const [x,y]=sample.places[3];
     if(Math.abs(pose[0]-x)>3.2||Math.abs(pose[1]-y+8)>3.2||pose[7]<.62)throw Error('missed arch');
    }
    trace.push([pose[0],pose[1],pose[7],visiting]);
   }
   return trace;
  }finally{updateGarden(state)}
 },visit);
 assert.deepEqual(await caveTrace(page),await caveTrace(peer));
 console.log('PASS both clients follow the same minnow into a relocated cave and back');
 const speeds=JSON.parse(await run('@paces'));
 const activityTrace=client=>client.evaluate(samples=>{
  const original=state,previousTab=tab,labels=new Set(),trace=[];
  let dash=0,escape=0;
  try{
   state=samples[0];go(3);
   for(let n=1;n<samples.length;n++){
    const first=samples[n-1],second=samples[n];
    state=second;book();updateGarden(state);
    labels.add(document.getElementById('now0').textContent);
    const frame={first,second,fraction:.5,seconds:.125,ahead:0};
    const [x,y]=fishPose(frame,second,0);
    const p=minnowPose(frame,second,0);
    trace.push([x,y,p?.[0],p?.[1]]);
    if(second.traits[0][8]!==13)continue;
    const [endX,endY]=fishPose({...frame,fraction:1},second,0);
    const a=first.fish[0],b=second.fish[0];
    if(Math.abs(endX-b[1])>.001||Math.abs(endY-b[2])>.001)throw Error('missed lunge endpoint');
    dash=Math.max(dash,Math.hypot(endX-a[1],endY-a[2])/.125);
    escape=Math.max(escape,Math.hypot(second.fry[0][5],second.fry[0][6])/10);
   }
   for(const name of ['潜伏','伏击','追捕','吞咽'])if(!labels.has(name))throw Error('missing phase '+name);
   if(dash<60||escape<38)throw Error('clipped burst');
   return trace;
  }finally{state=original;go(previousTab)}
 },speeds);
 assert.deepEqual(await activityTrace(page),await activityTrace(peer));
 console.log('PASS both clients, uncut escape and lunge, stalk through swallow');
 const bites=JSON.parse(await run('@suction'));
 assert.equal(await page.evaluate(([first,a,b])=>{
  const [i,j]=a.shoal.slice(12,14);
  if(!a.intake || b.intake || b.shoal[7]!==a.shoal[7]+1 || b.fry[j][0] || a.device.farewell || !b.device.farewell)return false;
  const frame={first:a,second:b,fraction:.24,seconds:.22,ahead:0};
  const meal=intakePose(frame,b);
  if(!meal || meal.i!==i || meal.j!==j || meal.depth<=.72 || !meal.pose.every(Number.isFinite))return false;
  if(intakePose({...frame,fraction:1},b))return false;
  const stale=structuredClone(b);stale.traits[i][0]++;
  const cancel=structuredClone(a);cancel.shoal[0]=1;
  if(intakePose(frame,stale) || intakePose(frame,cancel))return false;
  const arriving={first,second:a,fraction:.5,seconds:.46,ahead:0};
  const g=intakePose(arriving,a);
  return Boolean(g && g.depth>0 && g.depth<meal.depth);
 },bites),true);
 console.log('PASS lip closure, delayed receipt, changed fish and cancellation');
 const paired=JSON.parse(await run('@doubleSuction'));
 for(const client of [page,peer])assert(await client.evaluate(([first,a,b])=>{
  if(a.hunts?.length!==2 || b.hunts || b.shoal[7]!==2 || !b.device.farewell)return false;
  const frame={first:a,second:b,fraction:.25,seconds:.22,ahead:0};
  const meals=mealsInFrame(frame,b);
  if(meals[0]?.j!==1 || meals[1]?.j!==2 || mealsInFrame({...frame,fraction:1},b).some(Boolean))return false;
  const replaced=structuredClone(b);replaced.traits[0][0]++;
  const keep=mealsInFrame(frame,replaced);
  if(keep[0] || keep[1]?.j!==2)return false;
  const hovering=mealsInFrame({first,second:a,fraction:.5,seconds:.46,ahead:0},a);
  if(!hovering[0] || !hovering[1])return false;
  // Identical endpoints can enclose a fast reversal. Preserve both slopes.
  const pos=u=>easedAxis(100,100,u,.1,180,-180);
  return pos(.5)>104 && Math.abs((pos(.00001)-pos(0))/.000001-180)<.01;
 },paired));
 console.log('PASS simultaneous meals, independent cancellation and velocity interpolation on both clients');
 const swimTest=client=>client.evaluate(()=>{
  for(const z of [0,.5,1])for(const age of [11,31,51,71]){
   const size=minnowSize(age,z);
   if(Math.abs(size/depthScale(z)-(.46+.26*(age-11)/60))>.00001)throw Error('wrong fry size');
   for(const heading of [-1,1])for(const dir of [-1,1])for(const width of [37,42]){
    const meal={depth:.33,j:0,age,pose:[120+heading*21,100,dir,0,.7,dir,4,z]};
    const probe=document.createElement('canvas');probe.width=240;probe.height=240;
    const pen=probe.getContext('2d'),scale=pen.scale.bind(pen);
    let fit;
    pen.scale=(x,y)=>{if(!fit && x<1)fit=[x,y];scale(x,y)};
    drawIntake(pen,meal,120,100,width*depthScale(1-z),[heading,0,0,heading,0,4,1-z],240,240,null,2);
    const gap=3.4*mouthProfiles[2].gape*width*depthScale(1-z)/54;
    if(!fit || Math.abs(fit[1]*6.5-Math.min(gap,size*6.5))>.001 || fit[0]<fit[1]-.001)
     throw Error('prey does not fit mouth '+[age,z,heading,dir,width]);
   }
  }
  const first={traits:[[32]],fish:[[2,110,90,1,60,75,91,0,0,1,0,100,0,619,10,0,3,0]]};
  const second=structuredClone(first);second.fish[0][13]=52;second.fish[0][16]=9;
  const f={first,second,fraction:.5,seconds:.1,ahead:0};
  const p=fishPose(f,second,0)[2];
  if(p[5]!==6 || !Number.isFinite(p[2]))throw Error('lost interpolated effort');
  const replacement=structuredClone(second);replacement.traits[0][0]=44;
  if(fishPose(f,replacement,0)[2][5]!==9)throw Error('effort leaked across fish');
  if(p[6]!==0)throw Error('old scene needs the native near plane');
  first.fish[0][18]=200;second.fish[0][18]=800;replacement.fish[0][18]=940;
  if(fishPose(f,second,0)[2][6]!==.5 || fishPose(f,replacement,0)[2][6]!==.94)
   throw Error('depth blended across identities');
  for(const k of [2,6]){
   const [x,y]=snout(1,1,k),[slim]=snout(1,1,4);
   if(slim-x<1 || Math.abs(y)>.6)throw Error('clownfish muzzle too long or off centre');
   for(const dir of [-1,1])for(const size of [27,32,37,42]){
    const [px,py]=mouthPoint(120,100,size,[dir,0,0,dir],k);
    if(Math.abs(px-120-dir*x*size/54)>.001 || Math.abs(py-100-y*size/54)>.001)
     throw Error('feeding missed the clownfish lip');
   }
  }
  // Measure the aperture in the actual canvas. A pointed, hinged wedge
  // or a horizontal slit at peak suction must fail on either flank.
  const canvas=document.createElement('canvas');canvas.width=288;canvas.height=182;
  const c=canvas.getContext('2d',{willReadFrequently:true});
  for(let k=0;k<8;k++){
   let previous;
   for(const z of [0,.5,1]){
    const size=240*depthScale(z);
    c.clearRect(0,0,288,182);
    fish(c,144,91,size,k,0,1,0,[1,k,0,0],[1,0,0,1,0,3,z]);
    const data=c.getImageData(0,0,288,182).data;
    let n=0,light=0;
    for(let j=0;j<data.length;j+=4)if(data[j+3]>185){n++;light+=data[j]+data[j+1]+data[j+2]}
    if(!n || (previous && (n>=previous.n*.9||light/n>=previous.light*.98)))
     throw Error('depth silhouette or lighting '+k+' '+z);
    previous={n,light:light/n};
   }
  }
  for(const side of [-1,1])for(let k=0;k<8;k++){
   c.clearRect(0,0,288,182);
   fish(c,144,91,270,k,0,side,0,[1,k,0,0],[side,0,0,side],.36);
   const pixels=c.getImageData(side>0?244:4,80,40,32).data;
   const rows=[];
   for(let y=0;y<32;y++){
    let span=0;
    for(let x=0;x<40;x++){
     const j=4*(40*y+x),r=pixels[j],g=pixels[j+1],b=pixels[j+2];
     if(pixels[j+3]>210 && r>g+13 && b>g && g<92 && b<105)span++;
    }
    if(span)rows.push(span);
   }
   const width=Math.max(...rows);
   if(rows.length<14 || width<8 || width>13 || rows.length<width*1.25 ||
      rows[0]>=width || rows.at(-1)>=width)throw Error('suction silhouette '+k+' '+side+' '+rows);
  }
  const stages=[0,.15,.29,.44,.68,.76,1].map(u=>ventilation(3,32,0,u));
  if(stages[2][0]<.99 || stages[3][2]>.25 || stages[4][2]<.99 || stages[5][0]>.23)
   throw Error('jaw and swallow phases');
  return stages;
 });
 assert.deepEqual(await swimTest(page),await swimTest(peer));
 console.log('PASS two clients interpolate effort by fish identity and match jaw, gill and swallow phases');
 const shared=await fryTrace(peer);
 assert.deepEqual(await fryTrace(page),shared);
 assert(shared.wraps>0 && shared.turns>=12 && shared.step<.55 && shared.tail<.32);
 console.log('PASS browser minnows',shared.poses.length,'midpoints',shared.wraps,'wraps',shared.turns,'turns',shared.step,shared.tail);
 await peer.waitForFunction(()=>state?.shoal[1]===12);
 await peer.locator('#sea').screenshot({path:here+'/shoal.png'});
 // Inspect the pixels from the production renderer on both clients. Vary
 // the projection and size to exercise reuse of the shared scratch canvas.
 const inspectVolume=client=>client.evaluate(()=>{
  const sheet=document.createElement('canvas');sheet.width=720;sheet.height=8*90;
  const c=sheet.getContext('2d',{willReadFrequently:true});
  const widths=[];
  for(let k=0;k<8;k++){
   const row=[];
   for(const [j,turn] of [-1,-.55,0,.55,1].entries()){
    const x=144*j,y=90*k;
    fish(c,x+72,y+45,124,k,0,1,0,[k,k,0,0],[turn,0,1.57]);
    const data=c.getImageData(x,y,144,90).data;
    let left=144,right=-1;
    for(let i=3;i<data.length;i+=4)if(data[i]>80){
     const u=(i>>2)%144;
     left=Math.min(left,u);right=Math.max(right,u);
    }
    row.push(right-left+1);
    // The head leads, so the inbound and outbound flanks can have
    // different widths. Opposite turns at the same instant must mirror.
    const opposite=document.createElement('canvas');
    opposite.width=144;opposite.height=90;
    const other=opposite.getContext('2d');
    fish(other,72,45,124,k,0,-1,0,[k,k,0,0],[-turn,0,1.57]);
    const mirrored=other.getImageData(0,0,144,90).data;
    let delta=0;
    for(let v=0;v<90;v++)for(let u=0;u<144;u++)
     delta+=Math.abs(data[4*(v*144+u)+3]-mirrored[4*(v*144+143-u)+3]);
    if(delta>255*24)throw Error('turn changed silhouette when mirrored');
   }
   widths.push(row);
  }
  c.globalCompositeOperation='destination-over';c.fillStyle='#041628';c.fillRect(0,0,720,720);
  const png=sheet.toDataURL();
  c.globalCompositeOperation='source-over';
  for(let i=0;i<32;i++){
   c.setTransform(i%3+1,0,0,i%3+1,0,0);
   fish(c,64,64,[27,32,37,42][i%4],0,0,1,0,[1,i%8,(i+1)%8,i%4],[1-i/16,.19,i*.72]);
  }
  return {widths,png,memory:[...fishViews.values()].reduce((n,img)=>n+img.data.byteLength,0)};
 });
 const projected=await inspectVolume(page),remote=await inspectVolume(peer);
 assert.deepEqual(projected.widths,remote.widths);
 for(const [a,b,front,d,e] of projected.widths){
  assert(front>35 && front<70 && a>b && b>front && d>front && e>d);
  assert(Math.abs(a-e)<2 && Math.abs(b-d)<front*.2);
 }
 for(const {memory} of [projected,remote])assert(memory>0 && memory<=2*1024*1024);
 fs.writeFileSync(here+'/volume.png',Buffer.from(projected.png.split(',')[1],'base64'));
 console.log('PASS fish projections, two clients, eight shapes, four sizes, markings and 2 MiB cache');
 await peer.close();
 console.log('PASS ecology-browser two clients, confirmation, feeding, pause, preferences, planting, stale edit and narrow display');
 // Delay a real receipt while the next artwork is being edited.
 await run('@manual');
 const studio=await ctx.newPage();
 studio.setDefaultTimeout(5000);
 await studio.goto('http://reef.test/');
 await studio.fill('#pin',interactionCode);
 await studio.click('#enter');
 await studio.waitForSelector('#home');
 const delayed=async(selector,edit)=>{
  replyGate=null;nextFault='hold';
  await studio.click(selector);
  for(let i=0;i<150 && !replyGate;i++)await studio.waitForTimeout(10);
  assert(replyGate);
  try{await edit()}finally{replyGate()}
  await studio.waitForFunction(()=>!pending);
 };
 await studio.click('#create');
 await studio.click('#sample');
 await studio.fill('#name','旧稿');
 await delayed('#release',async()=>{
  await studio.fill('#name','新稿');
  await studio.click('#undo');
  await studio.selectOption('#fishSize',{index:4});
 });
 assert.deepEqual(await studio.evaluate(()=>[tab,workshopMode,$('name').value,path.length,$('fishSize').selectedIndex]),[1,0,'新稿',17,4]);
 await studio.click('#workshopType button:nth-child(3)');
 const stroke=async()=>{
  const pad=studio.locator('#pad');
  await pad.scrollIntoViewIfNeeded();
  const b=await pad.boundingBox();
  for(const x of [.2,.7])await studio.touchscreen.tap(b.x+x*b.width,b.y+.4*b.height);
 };
 await stroke();
 await delayed('#release',async()=>{
  await studio.click('#clear');await stroke();
  await studio.click('#workshopType button:nth-child(1)');
 });
 assert.deepEqual(await studio.evaluate(()=>[tab,workshopMode,$('name').value,path.length,drawingDrafts[2].length]),[1,0,'新稿',17,2]);
 await studio.click('#workshopType button:nth-child(2)');
 await studio.fill('#wordContent','旧字');
 await delayed('#releaseWord',async()=>{
  await studio.fill('#wordContent','新字');
  await studio.selectOption('#wordSize',{index:2});
  await studio.evaluate(()=>act('knock','100,100'));
  assert.match(await studio.textContent('#toast'),/正在同步/);
 });
 assert.deepEqual(await studio.evaluate(()=>[tab,workshopMode,$('wordContent').value,wordDraft.size]),[1,1,'新字',2]);
 await studio.waitForFunction(()=>state.words.length===2 && state.art[0][0]===encodeName('旧稿'));
 await studio.route('**/action',r=>r.fulfill({status:403,body:'Pair'}));
 await studio.evaluate(async()=>{
  $('habits').selectedIndex=2;
  await $('habits').onchange();
 });
 assert(await studio.isVisible('#pair'));
 assert.equal(await studio.evaluate(()=>state),null);
 console.log('PASS expired pairing during shoal change returns to pairing');
 await studio.close();
 assert.equal(fs.readFileSync(wordFixtures,'utf8').trim().split('\n').length,3);
 console.log('PASS delayed receipts preserve drawing, handwriting, typed word and tab, busy tap has feedback');
 assert.deepStrictEqual(errors,[]);console.log('Passed two-page sync, PIN, reconnect, theme, drag, refuge, spot wipe, draw, care, queue, photo, knock, toys, shells, decor, reset, delete artwork and layouts.');
 } finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1}).finally(()=>bridge.kill());
