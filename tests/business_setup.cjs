// SPDX-License-Identifier: MIT
// Exercise the embedded setup page with local, synthetic Wi-Fi settings.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {chromium}=require('playwright');

const html=fs.readFileSync('main/setup.html','utf8');
const places=fs.readFileSync('main/weather_places.tsv','utf8');
const region=places.split('\n').find(line=>line.startsWith('广东省\t珠海市\t香洲\t'));
assert(region);
const selected=region.split('\t').slice(0,3).join('\t');

async function checkSetup(browser,profile,width,colorScheme) {
    const page=await browser.newPage({viewport:{width,height:810},colorScheme});
    const errors=[],writes=[];
    page.on('pageerror',error=>errors.push(error));
    let failSettings=true,failPlaces=true,failSave=true;
    try {
        await page.route('http://setup.test/**',async route=>{
            const pathname=new URL(route.request().url()).pathname;
            if(pathname==='/')return route.fulfill({contentType:'text/html; charset=UTF-8',body:html});
            if(pathname==='/settings'){
                if(failSettings){failSettings=false;return route.abort()}
                return route.fulfill({json:profile});
            }
            if(pathname==='/places.tsv'){
                if(failPlaces){failPlaces=false;return route.abort()}
                return route.fulfill({contentType:'text/plain; charset=UTF-8',body:places});
            }
            assert.equal(pathname,'/save');
            if(failSave){failSave=false;return route.fulfill({status:500,body:'Simulated save failure'})}
            const data=route.request().postDataJSON();
            writes.push(data);
            if(data.place)profile={...profile,place:data.place};
            else profile={...profile,ssid:data.ssid,inherited:false,online:false};
            return route.fulfill({json:profile});
        });
        const click=selector=>page.locator(selector).click();
        const see=message=>page.getByText(message,{exact:true}).waitFor();
        await page.goto('http://setup.test/');
        await click('#retry');
        await page.locator('#change-place').waitFor();
        const cellular=profile.cellular;
        if(cellular)assert(await page.locator('#wifi-section').isHidden());
        else {
            if(profile.ssid){
                assert((await page.locator('#source').textContent()).includes('启动器已提供'));
                await click('#change-wifi');
                await page.fill('#ssid','Ignored');
                await click('#cancel-wifi');
                await click('#change-wifi');
                assert.equal(await page.inputValue('#ssid'),'');
            }
            await page.fill('#ssid','海'.repeat(11));
            await click('#wifi-form .primary');
            await see('网络名称最多 32 字节，密码最多 64 字节。');
            assert.equal(writes.length,0);
            await page.fill('#ssid','A'.repeat(32));
            await page.fill('#pass','p'.repeat(64));
            await click('#wifi-form .primary');
            await see('Wi-Fi 保存失败，请检查连接并重试。');
            await click('#wifi-form .primary');
            await see('Wi-Fi 已保存，鱼缸正在连接。');
            assert.deepEqual(writes,[{ssid:'A'.repeat(32),password:'p'.repeat(64)}]);
            assert.equal(await page.inputValue('#pass'),'');
        }
        await click('#change-place');
        await see('地址清单读取失败，请重新选择地点。');
        await click('#cancel-place');
        await click('#change-place');
        await see('显示前 30 项，可输入更具体的地点。');
        await page.fill('#query','不存在的测试地点');
        await see('没有匹配地点，可试试城市名或区县名。');
        assert(await page.locator('#apply-place').isDisabled());
        await page.fill('#query','珠海 香洲');
        await page.locator('#hits button').first().click();
        if(cellular) {
            await click('#apply-place');
            await see('地点保存失败，请检查连接并重试。');
        }
        await click('#apply-place');
        await see('天气地点已更新。');
        assert.equal(await page.locator('#place').textContent(),'香洲');
        assert.deepEqual(writes.at(-1),{place:selected});
        assert(await page.evaluate(()=>document.body.scrollWidth<=innerWidth));
        assert.deepEqual(errors,[]);
    } finally {
        await page.close();
    }
}
(async()=>{
    const browser=await chromium.launch({headless:true,executablePath:process.env.CHROMIUM_PATH});
    try {
        for(const [width,scheme] of [[320,'light'],[390,'dark'],[1280,'light']]) {
            for(const profile of [
                {ssid:'',cellular:false,inherited:false,online:false,place:'珠海'},
                {ssid:'Launcher Wi-Fi',cellular:false,inherited:true,online:true,place:'珠海'},
                {ssid:'',cellular:true,inherited:false,online:true,place:'珠海'},
            ])await checkSetup(browser,profile,width,scheme);
        }
        console.log('PASS setup-browser 9 combinations of Wi-Fi / cellular, viewport and theme');
    } finally {await browser.close()}
})().catch(error=>{console.error(error);process.exitCode=1});
