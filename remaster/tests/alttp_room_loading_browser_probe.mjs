// Focused CDP probe. Use a task-owned editor with a deliberately slow room 97
// solver; room 98 must solve normally and room 99 must return a solver error.
import assert from 'node:assert/strict';
import fs from 'node:fs';

const [port, chrome, pidFile, screenshots] = process.argv.slice(2);
const url = `http://127.0.0.1:${port}/`;
const tab = (await (await fetch(`http://127.0.0.1:${chrome}/json/list`)).json()).find(x=>x.type==='page');
const ws = new WebSocket(tab.webSocketDebuggerUrl);
const pending = new Map(), exceptions = [];
let serial = 0;
await new Promise(resolve=>ws.addEventListener('open',resolve,{once:true}));
ws.onmessage = event => {
    const m = JSON.parse(event.data);
    if (m.id) {
        const {resolve,reject} = pending.get(m.id); pending.delete(m.id);
        m.error ? reject(Error(JSON.stringify(m.error))) : resolve(m.result);
    } else if (m.method==='Runtime.exceptionThrown') exceptions.push(m.params.exceptionDetails);
};
function call(method,params={}) {
    return new Promise((resolve,reject)=>{
        const id=++serial; pending.set(id,{resolve,reject}); ws.send(JSON.stringify({id,method,params}));
    });
}
async function page(fn) {
    const r=await call('Runtime.evaluate',{expression:`(${fn})()`,returnByValue:true,awaitPromise:true});
    if(r.exceptionDetails)throw Error(r.exceptionDetails.exception?.description ?? r.exceptionDetails.text);
    return r.result.value;
}
async function until(fn,what,ms=15000) {
    const end=Date.now()+ms;
    do { const x=await fn(); if(x)return x; await new Promise(r=>setTimeout(r,40)); } while(Date.now()<end);
    throw Error(`Timed out: ${what}`);
}
const pid=()=>fs.existsSync(pidFile)&&Number(fs.readFileSync(pidFile,'utf8'));
const alive=id=>{try{process.kill(id,0);return true;}catch(e){if(e.code==='ESRCH')return false;throw e;}};
const shot=async name=>{if(screenshots)fs.writeFileSync(`${screenshots}/${name}.png`,Buffer.from((await call('Page.captureScreenshot')).data,'base64'));};
const status=()=>page(()=>document.getElementById('roomStatus')?.textContent);
try {
    await call('Runtime.enable'); await call('Page.enable');
    await call('Emulation.setDeviceMetricsOverride',{width:1500,height:1000,deviceScaleFactor:1,mobile:false});
    await call('Page.navigate',{url});
    await until(()=>page(()=>typeof meta!=='undefined'&&!!meta?.tiles&&!!window.roomTileEditor),'catalog');
    await page(()=>{
        const e=id=>document.getElementById(id);
        localStorage.setItem('alttp-map-room-editor-rooms-v1',JSON.stringify({room:97,layer:'all',tab:true,roomHeight:true,roomNumbers:true}));
        // On refresh, observe actual canvas paints and text, not response timing.
    });
    await call('Page.addScriptToEvaluateOnNewDocument',{source:`
        window.roomProbe={art:null,labels:0,late:false};
        const p=CanvasRenderingContext2D.prototype, drawImage=p.drawImage, fillText=p.fillText;
        p.drawImage=function(image,...args){if(this.canvas.id==='roomCanvas')roomProbe.art=args;return drawImage.call(this,image,...args);};
        p.fillText=function(...args){if(this.canvas.id==='roomCanvas')roomProbe.labels++;return fillText.apply(this,args);};
        const native=window.fetch.bind(window);
        window.fetch=async (url,opts)=>{
            if(String(url).endsWith('/run') && window.roomTileEditor?.room===97 && !roomProbe.held){
                roomProbe.held=true;
                // Simulate a stale successful transport completion, independent
                // of whether aborting the browser's fetch was effective.
                await native(url,{...opts,signal:undefined});
                await new Promise(resolve=>roomProbe.release=resolve);
                roomProbe.late=true;
                return Response.json({room_id:97,revision:meta.revision,cells:Array(8192).fill({})});
            }
            if(String(url).endsWith('/run') && window.roomTileEditor?.room===98){
                const result=await native(url,opts);
                await new Promise(resolve=>roomProbe.finishB=resolve);
                return result;
            }
            return native(url,opts);
        };
    `});
    await call('Page.reload');
    const a=await until(pid,'slow 97 solver start');
    const before=await page(()=>{
        const e=id=>document.getElementById(id), c=e('roomCanvas');
        const pixels=c.getContext('2d').getImageData(0,0,c.width,c.height).data;
        let colored=0;
        for(let i=0;i<pixels.length;i+=4)if(pixels[i+3]&&(pixels[i]!==pixels[i+1]||pixels[i]!==pixels[i+2]))colored++;
        return {status:e('roomStatus').textContent,role:e('roomStatus').getAttribute('role'),colored,
            shading:e('roomHeight').checked,labels:roomProbe.labels,roomDisabled:e('roomChoice').disabled,
            layerDisabled:e('roomLayer').disabled,offsetDisabled:e('roomSet').disabled,obstacleDisabled:e('roomObstacleSave').disabled,
            reviewDisabled:e('flagForReview').disabled};
    });
    await shot('pending');
    console.log(JSON.stringify({before,pid:a}));
    assert(alive(a),'solver already exited: did not observe in-flight work');
    assert(before.colored>1000,'room artwork hidden while native solver is still running');
    assert(before.shading&&before.labels===0&&before.role==='status'&&before.status.startsWith('Calculating heights'));
    assert(!before.roomDisabled&&!before.layerDisabled&&before.offsetDisabled&&before.obstacleDisabled&&before.reviewDisabled);
    const pan=await page(()=>{
        const e=id=>document.getElementById(id), canvas=e('roomCanvas');
        e('roomLayer').value='1'; e('roomLayer').onchange();
        const start=roomProbe.art, {left,top}=canvas.getBoundingClientRect();
        canvas.setPointerCapture=()=>{};
        for(const [type,x,y] of [['pointerdown',200,200],['pointermove',234,224],['pointerup',234,224]])
            canvas.dispatchEvent(new PointerEvent(type,{button:0,pointerId:1,clientX:left+x,clientY:top+y}));
        return [start,roomProbe.art];
    });
    assert.equal(pan[1][0]-pan[0][0],34); assert.equal(pan[1][1]-pan[0][1],24);
    const switched=Date.now();
    await page(()=>document.getElementById('roomNext').click());
    await until(()=>!alive(a),'old PID gone',3000);
    const cancelledMs=Date.now()-switched;
    await until(()=>page(()=>!!roomProbe.finishB),'room B native result held for view test',12000);
    const view=await page(()=>{
        const e=id=>document.getElementById(id), canvas=e('roomCanvas');
        e('roomLayer').value='0';e('roomLayer').onchange();
        const {left,top}=canvas.getBoundingClientRect();
        canvas.dispatchEvent(new WheelEvent('wheel',{clientX:left+200,clientY:top+200,deltaY:-200,cancelable:true}));
        const art=roomProbe.art; roomProbe.finishB();return art;
    });
    await until(async()=>(await status()).startsWith('Calculated'),'room 98 settles',12000);
    assert.deepEqual(await page(()=>[document.getElementById('roomLayer').value,roomProbe.art]),['0',view]);
    assert.equal(await page(()=>roomTileEditor.room),98);
    await page(async()=>{
        roomProbe.release();
        await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));
        if(!roomProbe.late || !document.getElementById('roomStatus').textContent.startsWith('Calculated') ||
            !document.getElementById('detail').textContent.includes('Room 0x062'))throw Error('late room A replaced room B');
    });
    await shot('calculated');
    await page(()=>document.getElementById('roomNext').click());
    await until(async()=>(await status()).startsWith('Heights unavailable'),'room 99 solver error');
    const error=await page(()=>({status:document.getElementById('roomStatus').textContent,
        alpha:document.getElementById('roomCanvas').getContext('2d').getImageData(350,350,1,1).data[3]}));
    assert(error.alpha>0,'solver error erased artwork');
    await shot('error');
    await page(()=>{
        const select=document.getElementById('roomChoice');select.value='97';select.dispatchEvent(new Event('change'));
    });
    const leaving=await until(()=>pid()!==a&&pid(),'second slow 97 solver start');
    await page(()=>[...document.querySelectorAll('header button')].find(b=>b.textContent==='Tile grid').click());
    await until(()=>!alive(leaving),'leaving Rooms kills native job',3000);
    await page(()=>[...document.querySelectorAll('header button')].find(b=>b.textContent==='Rooms').click());
    const refresh=await until(()=>pid()!==leaving&&pid(),'third slow 97 solver start');
    await call('Page.reload');
    await until(()=>!alive(refresh),'refresh kills old native job',3000);
    await until(()=>pid()!==refresh&&pid(),'room resumes after refresh');
    await page(()=>[...document.querySelectorAll('header button')].find(b=>b.textContent==='Tile grid').click());
    await until(()=>!alive(pid()),'final leave kills native job',3000);
    assert.deepEqual(exceptions,[]);
    console.log(JSON.stringify({pan,cancelledMs,error,lateResponseRejected:true,leaveAndRefreshCancelled:true}));
} finally {ws.close();}
