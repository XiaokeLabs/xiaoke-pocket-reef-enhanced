// SPDX-License-Identifier: MIT
// Replay two ordinary browser sessions, never connect to a physical device.
const pw=require('playwright'),fs=require('node:fs'),assert=require('node:assert/strict');
const child=require('node:child_process').spawn(process.argv[2]+'/browser/bridge');
const q=[];require('node:readline').createInterface({input:child.stdout}).on('line',s=>q.shift()(s));
const run=s=>new Promise(resolve=>{q.push(resolve);child.stdin.write(s+'\n')});
const send=async s=>run(s+'@'+(JSON.parse(await run('state')).revision>>>0).toString(16).padStart(8,'0'));
const html=fs.readFileSync('main/play.html','utf8');
(async()=>{
 const browser=await pw.chromium.launch({headless:true,executablePath:process.env.CHROMIUM_PATH});
 const writes=[],hits={A:0,B:0},full={A:0,B:0};
 try {
   for(const hex of ['41','42','43']) assert.equal(await send('draw,'+hex+',80808001ff01'),hex==='43'?'stored':'ok');
   const open=async(label,width)=>{
     const p=await browser.newPage({viewport:{width,height:800}});p.setDefaultTimeout(11000);
     await p.route('**/*',async route=>{
       const req=route.request(),url=new URL(req.url());
       if(url.origin!=='http://reef.test')return route.abort();
       if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
       if(!['/state','/action','/farewell.ima'].includes(url.pathname))return route.abort();
       if(req.headers()['x-reef']!=='314159')return route.fulfill({status:403,body:'Pair'});
       if(url.pathname==='/farewell.ima')return route.fulfill({contentType:'application/octet-stream',body:
        Buffer.from(fs.readFileSync('main/farewell_data.inc','utf8').match(/\d+/g).map(Number))});
       const read=url.pathname==='/state',basis=req.headers()['x-reef-base'];
       const msg=read?'state,'+basis:req.postData(),answer=await run(msg);
       if(read){
         const entry=JSON.parse(answer);
         assert.match(basis,/^(0|[a-f0-9]{16})$/);
         if(entry.details)full[label]++;
         else{assert.equal(entry.basis,basis);hits[label]++}
       }else assert.equal(basis,undefined);
       if(!read)writes.push([label,msg.split(',')[0],answer]);
       await route.fulfill({contentType:read?'application/json':'text/plain',body:answer});
     });
     await p.goto('http://reef.test/#314159');
     await p.waitForSelector('#home');
     await p.locator('nav button').nth(3).click();
     await p.getByRole('heading',{name:'C',exact:true}).waitFor();
     return p;
   };
   const a=await open('A',390),b=await open('B',1060);
   for(const p of [a,b])await p.waitForFunction(()=>baseData && state && state.diary.length===8);
   for(let n=0;n<16 && (!hits.A || !hits.B);++n)await Promise.all([a.evaluate(()=>refresh()),b.evaluate(()=>refresh())]);
   for(const k of ['A','B'])assert(full[k] && hits[k]);
   // Drop the cached body on one page while leaving the other page live.
   const priorReads=full.A;
   await a.evaluate(()=>{baseData=null;return refresh()});
   await a.waitForFunction(()=>baseData && state.art.length===4);
   assert(full.A>priorReads);
   console.log('PASS independent delta cursors and full resync after cache loss');
   // Both last seats hold drawings. Offer the last eligible resident, not
   // either drawing. Dismissing the dialog must not submit anything.
   const outgoing=await a.evaluate(()=>state.traits[5][0]);
   const beforeCancel=writes.length;
   const artPrompt=a.waitForEvent('dialog');
   const cancelled=a.locator('#album .row').last().getByText('换入',{exact:true}).click();
   const artwork=await artPrompt;
   assert(artwork.message().includes(' · '+outgoing+' 将暂时换出'));
   await artwork.dismiss();await cancelled;
   assert.equal(writes.length,beforeCancel);
   const waitDialog=a.waitForEvent('dialog');
   const first=a.locator('#album .red').click();
   const confirm=await waitDialog;
   assert.equal(confirm.type(),'confirm');
   b.once('dialog',d=>d.accept());
   await b.locator('#album .red').click();
   await b.waitForFunction(()=>!state.art[2][0] && !pending);
   await b.locator('nav button').nth(1).click();
   await b.click('#sample');
   await b.fill('#name','D');
   await b.click('#release');
   await b.waitForFunction(()=>state.art[2][0]==='44'&&!pending);
   const before=JSON.parse(await run('state')).art[2][0];
   assert.equal(before,'44');
   await confirm.accept();await first;
   await a.bringToFront();await a.waitForFunction(()=>!pending && state.art[2][0]!=='43');
   const after=JSON.parse(await run('state')).art[2][0];
   console.log('OBS delayed-confirmation',JSON.stringify({before,after,writes}));
   assert.equal(writes[0][0],'B');assert.equal(writes[1][1],'draw');
   assert.deepEqual(writes[2],['A','erase','changed']);
   assert.equal(after,'44');
   await b.bringToFront();
   await b.waitForFunction(expected=>state.art[2][0]===expected,after);
   const sections=await b.evaluate(()=>({
     tasks:document.getElementById('tasks').textContent,
     historyKeys:Object.keys(state).filter(k=>/history|diary|journal|log/i.test(k)),
     observationControls:[...document.querySelectorAll('button,option')].map(e=>e.textContent.trim()).filter(x=>/跟随观察|跟随单鱼|鱼只日记|个体日记|悬浮花园/.test(x))
   }));
   assert.ok(sections.historyKeys.includes('diary'));
   await b.locator('nav button').first().click();
   await b.selectOption('#observe','-1');
   assert.equal(await b.evaluate(()=>watched),-1);
   await b.selectOption('#observe',{index:2});
   const id=await b.evaluate(()=>watched);
   assert.ok(id>0);
   const slot=await b.evaluate(()=>state.traits.findIndex(t=>t[0]===watched));
   assert.equal(await send('refuge,'+slot),'ok');
   await b.waitForFunction(()=>watched===0);
   assert.equal(await b.locator('#observe').inputValue(),'0');
   console.log('PASS stale confirmation, garden, follow by id and exit on removal');
   await b.locator('nav button').nth(2).click();
   const switchTo=async i=>{
     await b.locator('#prismProfiles button').nth(i).click();
     await b.locator('#saveView').click();
     await b.waitForFunction(i=>!pending && state.profile===i && !draft,i);
   };
   await switchTo(1);
   assert.equal(await b.locator('#side').textContent(),'240 px');
   await b.locator('#size').focus();
   await b.keyboard.press('ArrowLeft');
   await b.locator('#saveView').click();
   await b.waitForFunction(()=>!pending && state.device.prism[1]===1);
   await switchTo(0);
   assert.equal(await b.locator('#side').textContent(),'216 px');
   await switchTo(1);
   assert.equal(await b.locator('#side').textContent(),'238 px');
   await a.bringToFront();
   await a.waitForFunction(()=>state.profile===1 && state.device.prism[1]===1);
   assert.deepEqual(await a.evaluate(()=>state.profiles.map(p=>p[1])),[12,1]);
   console.log('PASS two prism profiles and independent adjustment across sessions');
   console.log('PASS both sessions converged to the same device response');
   assert.equal(await run('@lastFish'),'ok');
   await a.locator('nav button').first().click();
   await a.waitForFunction(()=>state?.intake && !state.device.farewell);
   await run('@advance,1000');
   await a.waitForFunction(()=>state.device.farewell && state.device.marchMs>=0);
   assert.equal(await a.evaluate(()=>state.device.bandBytes>0 && state.device.pose>=0 && state.shoal[1]===0 &&
     state.shoal[2]===4 && state.shoal[6]===10 && state.shoal[7]===8),true);
   assert.match(await a.locator('#groupNote').textContent(),/洞内亲鱼供卵.*10 分钟/);
   assert.match(await a.locator('#eggStatus').textContent(),/30 分钟/);
   assert.deepEqual(await a.evaluate(()=>state.nursery),[30,1]);
   assert.equal(await a.locator('#farewellMusic').getAttribute('aria-checked'),'true');
   await a.locator('nav button').nth(2).click();
   await a.locator('#listen').click();
   await a.waitForFunction(()=>hearing && marchTrack && marchVoice);
   await a.evaluate(()=>{
     const pcm=marchTrack.getChannelData(0);
     if(marchTrack.sampleRate!==16000 || marchTrack.length!==131200 ||
        !pcm.some(x=>Math.abs(x)>.02) || pcm.some(x=>!Number.isFinite(x)))throw Error('invalid farewell audio');
     if(marchVoice.buffer!==marchTrack || Math.abs(audioContext.currentTime-marchStart-state.device.marchMs/1000)>.5)
      throw Error('did not join at current position');
     const voice=marchVoice;
     marchStart-=.8;
     syncMarch(state.device);
     if(marchVoice!==voice)throw Error('late poll restarted the recording');
     marchStart+=.8;
   });
   await a.locator('nav button').first().click();
   await a.locator('#farewellMusic').click();
   await a.waitForFunction(()=>!pending && !state.device.farewellMusic && !state.device.farewell && !marchVoice && !state.band.length && state.device.pose<0);
   await b.bringToFront();
   await b.locator('nav button').first().click();
   await b.waitForFunction(()=>!state.device.farewell && !state.device.farewellMusic && !state.band.length && state.device.pose<0);
   assert.equal(await b.locator('#farewellMusic').getAttribute('aria-checked'),'false');
   await run('@advance,2000');
   await b.waitForFunction(()=>state.time===3 && state.device.pose<0 && state.device.marchMs===-1);
   await b.locator('#farewellMusic').click();
   await b.waitForFunction(()=>!pending && state.device.farewellMusic && !state.device.farewell && !state.band.length);
   await run('@advance,1000');
   await a.bringToFront();
   await a.waitForFunction(()=>state.device.farewellMusic && state.time===4 && state.device.marchMs===-1);
   assert.equal(await a.evaluate(()=>!state.device.farewell && !marchVoice && !state.band.length),true);
   await run('@advance,5200');
   await a.waitForFunction(()=>!state.device.farewell && state.device.pose<0 && !marchVoice);
   await run('@advance,591800');
   await a.waitForFunction(()=>state.shoal[1]===4 && !state.shoal[2] && state.shoal[9]===4);
   assert.equal(await a.evaluate(()=>state.shoal[7]),8);
   await b.bringToFront();
   await b.waitForFunction(()=>state.shoal[1]===4 && !state.device.farewell);
   assert.deepEqual(await b.evaluate(()=>state.nursery),[20,0]);
   assert.match(await b.locator('#eggStatus').textContent(),/还需 20 分钟/);
   assert.equal(await b.locator('#groupAid').isEnabled(),true);
   await b.locator('#groupAid').click();
   await b.waitForFunction(()=>!pending && state.shoal[3]===2 && state.shoal[1]===6);
   assert.equal(await b.locator('#groupAid').isEnabled(),false);
   console.log('PASS both screens: last catch, 8.2 s recorded march, cancel sound and picture without replay, four hatchlings and optional parents');
   assert.equal(await run('@nursery'),'ok');
   for(const p of [a,b]){
     await p.bringToFront();await p.waitForFunction(()=>state.shoal[0]===1 && state.canPlaceEggs);
     assert.equal(await p.locator('#placeEggs').isEnabled(),true);
   }
   const version=await b.evaluate(()=>state.version);
   const start=writes.length;
   await Promise.all([a,b].map(p=>p.evaluate(v=>act('eco',[v,12,0,120,199].join(',')),version)));
   assert.deepEqual(writes.slice(start).map(w=>w[2]).sort(),['changed','ok']);
   for(const p of [a,b]){
     await p.bringToFront();await p.waitForFunction(()=>state.shoal[2]===4 && state.nursery[0]===30);
     assert.equal(await p.locator('#placeEggs').isDisabled(),true);
     assert.equal(await p.evaluate(()=>state.shoal[1]),8);
   }
   await run('@nursery');
   await b.waitForFunction(()=>state.canPlaceEggs);
   await b.locator('#placeEggs').click();
   await b.waitForFunction(()=>state.shoal[2]===4 && !pending);
   console.log('PASS cave egg button, concurrent placement consumes exactly one clutch');
   assert.equal(await run('@external'),'ok');
   const checkDance=async(p,enabled)=>{
     await p.bringToFront();
     await p.waitForFunction(on=>!pending && !!state.device.autoDance===on && !!state.device.external===on &&
       state.device.pose===(on?172:-1) && document.querySelector('#autoDance').getAttribute('aria-checked')===String(on),enabled);
     assert.match(await p.locator('#rhythm').textContent(),enabled?/正在跟随外部音乐/:/外部音乐起舞已关闭/);
   };
   for(const p of [a,b]){
     await p.bringToFront();await p.locator('nav button').nth(2).click();
     await checkDance(p,true);
   }
   await b.locator('#autoDance').click();
   await checkDance(b,false);await checkDance(a,false);
   await a.getByRole('switch',{name:'外部音乐起舞'}).click();
   await checkDance(a,true);await checkDance(b,true);
   assert.equal(await run('@quiet'),'ok');
   await b.waitForFunction(()=>!state.device.external && state.device.autoDance && state.device.pose<0);
   console.log('PASS external music dance synchronized both ways across phone and desktop');
   const errors=[];
   for(const p of [a,b])p.on('pageerror',e=>errors.push(e.message));
   await run('@nursery');
   for(const p of [a,b]){
     await p.bringToFront();await p.locator('nav button').first().click();
     await p.waitForFunction(()=>state.fish.filter(f=>!f[0]).length===2&&!pending);
   }
   await b.locator('#skins button').nth(1).click();
   for(const p of [a,b]){
     await p.bringToFront();
     await p.waitForFunction(()=>!pending&&state.skin===1&&document.documentElement.dataset.skin==='1');
     assert.equal(await p.locator('#skins button').nth(1).getAttribute('aria-pressed'),'true');
   }
   for(const p of [a,b]){
     const size=p===a?'phone':'desktop';
     assert(await p.evaluate(()=>document.querySelector('#skins').closest('.card').nextElementSibling.contains(document.querySelector('#waters'))));
     await p.locator('#skins').evaluate(el=>el.closest('.card').scrollIntoView({block:'start',behavior:'instant'}));
     await p.screenshot({animations:'disabled',path:process.argv[2]+'/skin-card-'+size+'.png'});
     await p.locator('nav button').nth(3).click();
     assert(await p.locator('#book #admitRay').isVisible());
     assert(await p.evaluate(()=>state.refuge.length===4 && state.traits[4][1]===8 && state.traits[5][1]===9));
     await p.screenshot({animations:'disabled',path:process.argv[2]+'/guide-'+size+'.png'});
   }
   // Rays and jellyfish use a separate renderer from the eight scaled
   // profiles. Exercise that renderer in both real skin states on both pages.
   const swimmerPixels=async(p,skin)=>{
     const count=await p.evaluate(expected=>{
       if(state.skin!==expected)throw Error('skin changed during capture');
       const sheet=document.createElement('canvas');sheet.width=sheet.height=144;
       const ctx=sheet.getContext('2d',{willReadFrequently:true});
       ctx.reefNeon=!!state.skin;
       let samples=0;
       for(const k of [8,9])for(const g of [0,25,50,75])for(const z of [0,.5,1])
        for(const dir of [-1,1])for(const turn of [-1,-.5,0,.5,1]){
         const size=displayFishSize(240,g,0,k)*depthScale(z)*(state.skin?cyberScale:1);
         const phases=new Set();
         for(let n=0;n<4;++n){
           ctx.clearRect(0,0,144,144);
           fish(ctx,72,72,size,k,n*.25,dir,0,[k,k],[turn,.17*dir,n*cycle/4,dir,0,3,z]);
           const rgba=ctx.getImageData(0,0,144,144).data;
           let ink=0,hash=0;
           for(let i=3;i<rgba.length;i+=4){
             if(rgba[i]<32)continue;
             const px=(i>>2)%144,py=Math.floor((i>>2)/144);
             if(!px||!py||px===143||py===143)throw Error('swimmer overflow');
             ++ink;hash=Math.imul(hash^i,16777619)^rgba[i];
           }
           if(ink<24)throw Error('invisible swimmer '+[k,g,z,dir,turn,n]);
           phases.add(hash);++samples;
         }
         if(phases.size<2)throw Error('frozen swimmer '+[k,g,z,dir,turn]);
        }
       return samples;
     },skin);
     assert.equal(count,960);
   };
   const admissionRevision=await a.evaluate(()=>state.revision);
   await a.locator('#admitRay').click();
   for(const p of [a,b]){
     await p.bringToFront();await p.waitForFunction(()=>state.traits[6][1]===8&&!pending);
   }
   assert.equal(await b.evaluate(v=>act('admit',8,null,v),admissionRevision),'changed');
   await b.locator('#admitJelly').click();
   for(const p of [a,b]){
     await p.bringToFront();
     await p.waitForFunction(()=>state.traits[7][1]===9&&(state.seen&768)===768&&!pending);
     assert.equal(await p.locator('#admitRay').isDisabled(),true);
     assert.equal(await p.locator('#admitJelly').isDisabled(),true);
     assert.ok(await p.evaluate(()=>{
       for(const dir of [-1,1]){
         for(const u of [-1,-.5,0,.5,1]){
           const a=mantaPose(u,dir,0),b=mantaPose(u,dir,cycle);
           const equal=(x,y)=>Math.abs(x-y)<1e-6;
           if(!a.tail.every(([x,y],i)=>equal(x,b.tail[i][0])&&equal(y,b.tail[i][1])))return false;
           for(const side of [-1,1]){
             const edge=a.wing(side);
             if(!edge.every(([x,y])=>Math.abs(x)<=27&&Math.abs(y)<=26))return false;
             if(!equal(edge.at(-1)[0],snout(u,dir,8)[0]))return false;
             if(!u&&!equal(edge[5][0],dir*(.57*edge[5][1]+.011*edge[5][1]**2)))return false;
           }
         }
         const down=mantaPose(dir,dir,0),up=mantaPose(dir,dir,Math.PI);
         if(down.wing(1)[5][1]<=-2*down.wing(-1)[5][1] || -up.wing(-1)[5][1]<=3*up.wing(1)[5][1])return false;
       }
       return true;
     }));
     await p.locator('nav button').first().click();
     await swimmerPixels(p,1);
     await p.locator('#sea').screenshot({path:process.argv[2]+'/cyber-'+(p===a?'phone':'desktop')+'.png'});
     await p.locator('nav button').nth(3).click();
     for(const species of [/蝠鲼/,/水母/])await p.locator('#catalog h3').filter({hasText:species}).first().waitFor();
     await p.locator('nav button').first().click();
   }
   assert.equal(await run('@external'),'ok');
   for(const p of [a,b]){
     await p.bringToFront();
     await p.waitForFunction(()=>state.device.external&&state.band.length>0&&state.skin===1);
     await p.locator('#sea').screenshot({path:process.argv[2]+'/stage-'+(p===a?'phone':'desktop')+'.png'});
   }
   assert.equal(await run('@quiet'),'ok');
   await a.locator('#skins button').first().click();
   for(const p of [a,b]){
     await p.bringToFront();await p.waitForFunction(()=>!pending&&state.skin===0&&document.documentElement.dataset.skin==='0');
     assert.deepEqual(await p.evaluate(()=>state.traits.slice(6).map(g=>g[1])),[8,9]);
     await swimmerPixels(p,0);
   }
   console.log('PASS 3840 ray and jellyfish poses on two screens, both skins and four sizes');
   for(const p of [a,b])await p.locator('nav button').nth(3).click();
   const original=await a.evaluate(()=>state.traits.map(g=>g[0]));
   const stale=await b.evaluate(()=>state.revision);
   await b.locator('#swapFish').selectOption('1');
   await a.locator('#swapFish').selectOption('0');
   a.once('dialog',d=>d.dismiss());await a.locator('#admitRay').click();
   assert.equal(await a.evaluate(()=>state.revision),stale);
   for(let i=0;i<4;i++){
     const p=i%2?b:a;
     await p.bringToFront();await p.locator('#swapFish').selectOption(String(i));
     p.once('dialog',d=>d.accept());
     await p.locator(i%2?'#admitJelly':'#admitRay').click();
     for(const page of [a,b]){
       await page.bringToFront();
       await page.waitForFunction(([i,id])=>!pending && state.refuge[i][2]===id &&
        state.traits[i][1]===8+i%2 && state.restDiary[i][15]===1,[i,original[i]]);
       assert.equal(await page.locator('#swapFish').inputValue(),'');
       assert(await page.locator('#admitRay').isDisabled());
     }
     if(!i)assert.equal(await b.evaluate(v=>act('welcome',91,null,v),stale),'changed');
   }
   assert.equal(await b.locator('#refuge button').count(),4);
   const returnButton=b.locator('#refuge button').nth(3);
   const prior=writes.length;
   const returnPrompt=b.waitForEvent('dialog'),attempt=returnButton.click();
   const rest=await returnPrompt;
   assert(rest.message().includes(' · '+original[3]+'？'));
   assert(rest.message().includes(' · '+original[7]+' 将去休养'));
   await rest.dismiss();await attempt;
   assert.equal(writes.length,prior);
   const oldDialog=a.waitForEvent('dialog'),lateReturn=a.locator('#refuge button').first().click();
   const pendingReturn=await oldDialog;
   b.once('dialog',d=>d.accept());await returnButton.click();
   await b.waitForFunction(id=>!pending&&state.traits[7][0]===id,original[3]);
   await pendingReturn.accept();await lateReturn;
   await a.waitForFunction(()=>!pending);
   assert(writes.some(([source,cmd,result])=>source==='A'&&cmd==='return'&&result==='changed'));
   assert.equal(JSON.parse(await run('state')).refuge[0][2],original[0]);
   console.log('PASS explicit outgoing identity, cancelled artwork, cancelled return and stale return');
   for(const p of [a,b]){
     await p.bringToFront();
     await p.waitForFunction(id=>!pending && state.traits[7][0]===id,original[3]);
   }
   console.log('PASS fish guide admission, explicit swap, stale choice and four resting fish');
   assert.deepEqual(errors,[]);
   console.log('PASS shared skin, new species, stale and full roster, catalog and classic restoration');
 } finally {await browser.close();child.stdin.end()}
})().catch(e=>{console.error(e);child.kill();process.exitCode=1});
