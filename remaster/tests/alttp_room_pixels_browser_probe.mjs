// Use only an editor server with explicit disposable profile and annotations.
import assert from 'node:assert/strict';
import fs from 'node:fs';
const [port, chrome, disposableProfile, mode, baselineMetadata] = process.argv.slice(2);
assert(disposableProfile, 'pass the exact disposable profile path');
const url = `http://127.0.0.1:${port}`;
const debugURL=`http://127.0.0.1:${chrome}`;
// Use a fresh target, not whichever page happens to be first in Chrome's
// discovery list. Parallel/repeated probes must not navigate one another.
const tab = await (await fetch(`${debugURL}/json/new?about:blank`,{method:'PUT'})).json();
const ws = new WebSocket(tab.webSocketDebuggerUrl);
const replies = new Map();
const exceptions=[];
let id = 0;
await new Promise((resolve,reject)=>{ws.onopen=resolve;ws.onerror=reject;});
ws.onmessage = e => {
    const r = JSON.parse(e.data);
    if (r.id) { const [ok, bad] = replies.get(r.id); replies.delete(r.id); r.error ? bad(Error(r.error.message)) : ok(r.result); }
    else if(r.method==='Fetch.requestPaused')void call('Fetch.fulfillRequest',{
        requestId:r.params.requestId,responseCode:200,responseHeaders:[{name:'Content-Type',value:'application/javascript'}],
        body:fs.readFileSync(baselineMetadata).toString('base64')
    });
    else if(r.method==='Runtime.exceptionThrown')exceptions.push(r.params.exceptionDetails.exception?.description||r.params.exceptionDetails.text);
};
const call = (method, params={}) => new Promise((ok,bad)=>{
    const serial=++id, timeout=setTimeout(()=>{replies.delete(serial);bad(Error('CDP timed out: '+method));},75000);
    replies.set(serial,[v=>{clearTimeout(timeout);ok(v);},e=>{clearTimeout(timeout);bad(e);}]);
    ws.send(JSON.stringify({id:serial,method,params}));
});
async function run(code) {
    const result = await call('Runtime.evaluate',{expression:code,awaitPromise:true,returnByValue:true});
    if (result.exceptionDetails) throw Error(result.exceptionDetails.exception?.description ?? result.exceptionDetails.text);
    return result.result.value;
}
async function wait(expression) {
    for(let i=0;i<450;i++){
        if(await run(expression))return;
        await new Promise(ok=>setTimeout(ok,70));
    }
    throw Error('Timed out: '+expression+' · '+await run(`['roomStatus','roomPixelStatus'].map(x=>document.getElementById(x)?.textContent).join(' / ')`));
}
async function mouse(type,x,y,modifiers=0) {
    await call('Input.dispatchMouseEvent',{type,x,y,button:'left',buttons:type==='mouseReleased'?0:1,
        clickCount:type==='mouseMoved'?0:1,modifiers});
}
async function click(x,y,modifiers=0) {await mouse('mousePressed',x,y,modifiers);await mouse('mouseReleased',x,y,modifiers);}
const rp = suffix=>`document.getElementById('roomPixel${suffix}')`;
const status = rp('Status')+'.textContent';
try {
    await call('Page.enable');
    await call('Runtime.enable');
    await call('Page.bringToFront');
    if(mode==='warning-baseline'){
        assert(baselineMetadata,'pass the startup metadata.js snapshot for the warning baseline');
        await call('Fetch.enable',{patterns:[{urlPattern:'*/metadata.js'}]});
    }
    await call('Emulation.setDeviceMetricsOverride',{width:1500,height:1000,deviceScaleFactor:1,mobile:false});
    if(mode==='warning'||mode==='warning-baseline') await call('Page.addScriptToEvaluateOnNewDocument',{source:`
        window.warningProbe={mode:'warning'};
        const originalFetch=window.fetch.bind(window);
        window.fetch=async(url,options)=>{
            if(String(url)==='/api/revision')return Response.json({revision:meta.revision,...(warningProbe.mode==='clear'?{sidecar_warning:null}:{})});
            if(String(url)==='/api/catalog'){
                const response=await originalFetch(url,options), body=await response.json();
                return Response.json({...body,sidecar_warning:'Probe: annotation sidecar sync pending'});
            }
            if(String(url)==='/api/annotations'&&options?.method==='PUT'){
                if(warningProbe.mode==='hold')await new Promise(ok=>warningProbe.release=ok);
                if(warningProbe.mode==='error')return Response.json({error:'simulated queue error'},{status:400});
                const {content_ids}=JSON.parse(options.body);
                const extra=warningProbe.mode==='warning'?{sidecar_warning:'Probe: annotation sidecar sync pending'}:{};
                return Response.json({revision:meta.revision,annotations:Object.fromEntries(content_ids.map(id=>[id,{role:'floor',normals:[],note:'probe'}])),...extra});
            }
            return originalFetch(url,options);
        };`});
    if(mode==='progressive')await call('Page.addScriptToEvaluateOnNewDocument',{source:`{
        const real=window.fetch.bind(window);let held=false;
        window.fetch=async(url,options)=>{
            if (!held && /\\/api\\/room-height-jobs\\/[^/]+\\/run$/.test(String(url))) {
                held=true;
                await new Promise(ok=>window.releaseProgressive=ok);
            }
            return real(url,options);
        };
    }`});
    const destination=url+'/?pixel_probe='+Date.now();
    await call('Page.navigate',{url:destination});
    await wait(`location.href===${JSON.stringify(destination)} && document.readyState==='complete'`);
    for (let i=0; i<100 && !await run(`typeof catalogReady !== 'undefined' && !!window.roomTileEditor`); i++)
        await new Promise(ok=>setTimeout(ok,50));
    if(mode==='warning'||mode==='warning-baseline'){
        await wait(`!!window.warningProbe && typeof meta!=='undefined' && !!meta?.tiles`);
        const visible=`document.getElementById('metadataMirrorWarning')?.hidden===false`;
        assert(await run(visible),'catalog mirror warning is not independently visible');
        await run(`{const b=[...document.querySelectorAll('header button')].find(b=>b.textContent==='Tile grid');if(b?.onclick)void b.onclick();}`);
        await wait(`!window.roomTileEditor?.active`);
        await run(`(async()=>{
            const tile=meta.tiles.find(t=>!t.annotation), ids=[tile.content_id];
            const scope={ids, aliases:new Set(tile.aliases), count:1, kind:'probe', key:JSON.stringify(ids)};
            applyMetadataEdit(scope,'role','wall');
            if(!pendingId||!${visible})throw Error('incomplete facing draft hid warning');
            applyMetadataEdit(scope,'role','floor');
            warningProbe.mode='hold';void save(pendingId);
        })()`);
        await wait(`!!warningProbe.release`); assert(await run(visible),'in-flight save hid warning');
        await run(`warningProbe.mode='error';warningProbe.release()`);
        await wait(`!!metadataQueue[0]?.error`); assert(await run(visible),'save error hid warning');
        await run(`warningProbe.mode='omit';retryMetadata(metadataQueue[0])`);
        await wait(`!pendingId`); assert(await run(visible),'unrelated success cleared warning');
        await run(`warningProbe.mode='clear'`); await wait(`!(${visible})`);
        console.log('catalog, incomplete draft, in-flight, error, unrelated success, confirmed reconciliation: PASS');
    } else {
    await run(`(async()=>{
        await catalogReady;
        if (meta.profile_path !== ${JSON.stringify(disposableProfile)}) throw Error('Not the specified disposable profile');
        // The Rooms startup hook may already be queued from persisted prefs.
        // Let that continuation settle before manually opening the tab.
        await new Promise(resolve=>setTimeout(resolve,0));
        if (!window.roomTileEditor.active) await [...document.querySelectorAll('header button')].find(b=>b.textContent==='Rooms').onclick();
        const choice=document.getElementById('roomChoice');
        if (choice.value!=='97') {choice.value='97'; choice.onchange();}
        const until=async(test)=>{for(let i=0;i<600;i++){if(test())return;await new Promise(ok=>setTimeout(ok,100));}throw Error(document.getElementById('roomStatus').textContent);};
        await until(()=>${mode==='baseline' ? 'window.roomTileEditor.metadataReady && !window.roomTileEditor.busy' : "document.getElementById('roomStatus').textContent.startsWith('Calculating')||window.roomTileEditor.heightsReady"});
    })()`);
    if(mode==='baseline') assert(await run(`!!document.getElementById('roomEditPixels')`), 'ROM Rooms has no Edit pixels action (read-only baseline)');
        await run(`window.pixelProbe={};{
        const original=CanvasRenderingContext2D.prototype.drawImage;
        const text=CanvasRenderingContext2D.prototype.fillText;
        CanvasRenderingContext2D.prototype.fillText=function(s,...args){
            if(this.canvas.id==='roomCanvas'&&s==='Draft / authored local only')pixelProbe.draftPaint=true;
            return text.call(this,s,...args);
        };
        CanvasRenderingContext2D.prototype.drawImage=function(image,...args){
            if(this.canvas.id==='roomCanvas'&&image.width===512){pixelProbe.draw=args;pixelProbe.image=image;}
            return original.call(this,image,...args);
        };
        document.getElementById('roomLayer').value='1';document.getElementById('roomLayer').onchange();
    }`);
    async function pick(x,y,mod=0) {
        const [a,b,w]=await run(`(()=>{const r=document.getElementById('roomCanvas').getBoundingClientRect();return [r.left+pixelProbe.draw[0],r.top+pixelProbe.draw[1],pixelProbe.draw[2]]})()`);
        await click(a+(x+.5)*w/64,b+(y+.5)*w/64,mod);
        await run(`document.getElementById('roomEditPixels')?.click()`); // Startup baseline only.
        await wait(`${rp('Placement')}.textContent.includes('(${x}, ${y})') && ${rp('Source')}.options.length>0 && !${rp('Refresh')}.disabled`);
    }
    async function point(x,y,layer) {
        return run(`(async()=>{const n=${layer?`document.querySelector('canvas[data-layer="${layer}"]')`:rp('Canvas')};n.scrollIntoView({block:'nearest'});
            await new Promise(ok=>requestAnimationFrame(()=>requestAnimationFrame(ok)));
            const r=n.getBoundingClientRect();return [r.left+r.width*(${x}+.5)/8,r.top+r.height*(${y}+.5)/8]})()`);
    }
    const button=async suffix=>run(`${rp(suffix)}.click()`);
    const read=()=>run(`${rp('Readout')}.textContent`);
    const value=async text=>run(`${rp('Value')}.value=${JSON.stringify(text)};${rp('Value')}.dispatchEvent(new Event('input'))`);
    const info=()=>run(`(async()=>{
        const at=window.roomTileEditor.selection().at(-1), room=window.roomTileEditor.room;
        const data=await fetch('/api/rooms/'+room+'/preview').then(r=>r.json());
        const c=data.cells[at.background*4096+at.y*64+at.x];
        return fetch('/api/room-pixels?'+new URLSearchParams({...at,room,tileID:c.tile_hash,word:c.word,snapshot_key:data.snapshot_key})).then(r=>r.json());
    })()`);
    await pick(1,1);
    const first=await info();
    if (mode==='layer-multipaste') {
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const readAt=async (x,y,layer='height')=>{
            const c=art.cells[4096+y*64+x];
            return (await fetch(url+'/api/room-pixels?'+new URLSearchParams({room:97,background:1,x,y,
                tileID:c.tile_hash,word:c.word,snapshot_key:art.snapshot_key,layer}))).json();
        };
        const first=await readAt(1,1), second=await readAt(14,4);
        assert.notEqual(first.active.tileID,second.active.tileID);
        const samples=[-110,254,310,...Array(61).fill(20)];
        const payload={type:'alttp-room-pixel-layer',version:1,order:'canonical',layer:'height',pixels:64,channels:1,samples};
        const cb=rp('Clipboard')+'.textContent', label=()=>run(`document.querySelector('.room-pixel-height-labels span').textContent`);
        const clipboard=p=>run(`window.multiClipboard=${JSON.stringify(JSON.stringify(p))}`);
        const set=(s,v)=>run(`${rp(s)}.value=${JSON.stringify(v)};${rp(s)}.onchange()`);
        const layer=async name=>{await set('Layer',name);await wait(`!${rp('Refresh')}.disabled&&${rp('Source')}.options.length>0`);};
        const save=async()=>{await button('Save');await wait(`${status}.startsWith('Saved ') && !window.roomTileEditor.busy`);};
        await run(`window.multiAttest=[];window.multiPuts=[];window.originalFetch=fetch;
            window.fetch=async (...args)=>{
                if(args[0]==='/api/room-pixels/attest'){multiAttest.push(JSON.parse(args[1].body));
                    if(window.holdAttest){const response=await originalFetch(...args);return new Promise(resolve=>window.releaseAttest=()=>resolve(response));}}
                if(args[0]==='/api/room-pixels'&&args[1]?.method==='PUT')multiPuts.push(JSON.parse(args[1].body));
                return originalFetch(...args);
            };
            Object.defineProperty(navigator,'clipboard',{value:{async readText(){
                if(window.holdClipboard)return new Promise(resolve=>window.releaseClipboard=()=>resolve(multiClipboard));
                return multiClipboard;
            }}})`);
        await clipboard(payload);
        await pick(14,4,2);
        assert.equal(await run('window.roomTileEditor.selection().length'),2);
        const original=fs.readFileSync(disposableProfile);
        // Even changing only a non-focused member cancels the old visit.
        // Select A,B again after leaving, while clipboard permission is pending.
        await run('window.holdClipboard=true');await button('PasteLayer');await wait('!!window.releaseClipboard');
        await pick(1,1);await pick(14,4,2);
        await run('window.holdClipboard=false;releaseClipboard()');
        await wait(`${cb}.startsWith('Paste cancelled')`);
        assert.equal(await run('multiAttest.length'),0);
        // Timeout behaves like cancellation even if an eventual response wins.
        await run(`window.holdClipboard=true;window.releaseClipboard=null;{
            const orig=setTimeout;window.setTimeout=(cb,ms,...args)=>{if(ms===30000){window.setTimeout=orig;ms=50;}return orig(cb,ms,...args);};}`);
        await button('PasteLayer');await wait(`${cb}.includes('timed out')`);
        await run('window.holdClipboard=false;releaseClipboard()');
        assert.equal(await run('multiAttest.length'),0);
        await run('window.holdAttest=true');await button('PasteLayer');await wait('!!window.releaseAttest');
        await pick(1,1);await pick(14,4,2);
        await run('window.holdAttest=false;releaseAttest()');
        await wait(`${cb}.startsWith('Paste cancelled')`);
        assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        // Preexisting focused draft must survive batch Undo, not be
        // substituted with the stored base or another target's old values.
        await value('45');await button('Fill');assert.equal(await label(),'45');
        await run(`window.multiStamps=[];{
            const real=CanvasRenderingContext2D.prototype.drawImage;
            CanvasRenderingContext2D.prototype.drawImage=function(image,x,y,...rest){
                if(this.canvas.id==='roomCanvas'&&image.width===8){const [ox,oy,w]=pixelProbe.draw;
                    multiStamps.push([Math.round((x-ox)*64/w),Math.round((y-oy)*64/w)]);}
                return real.call(this,image,x,y,...rest);
            };
            const overlay=document.getElementById('roomOverlay');overlay.value='height';overlay.oninput();
            document.getElementById('roomHeight').checked=true;multiStamps.length=0;
        }`);
        await button('PasteLayer');
        await wait(`${cb}.startsWith('Pasted')`);
        assert.deepEqual(fs.readFileSync(disposableProfile),original);
        assert.match(await run(`${rp('BatchScope')}.textContent`),/2 selected placements · 2 distinct tile IDs · 2 tile sources/);
        assert.equal(await label(),'-110');
        assert(await run('multiStamps.some(([x,y])=>x===1&&y===1)&&multiStamps.some(([x,y])=>x===14&&y===4)'));
        await run(`{const n=${rp('BatchScope')};n.scrollIntoView({block:'center'});}`);
        const picture=await call('Page.captureScreenshot',{format:'png'});
        fs.writeFileSync(disposableProfile+'.multipaste.png',Buffer.from(picture.data,'base64'));
        await button('Undo');assert.equal(await label(),'45');
        await pick(1,1);assert.equal(await label(),String(first.options[0].samples[0]));
        await button('Redo');assert.equal(await label(),'-110');
        assert(await run(`${rp('Fill')}.disabled`));
        await wait('window.roomTileEditor.heightsReady');
        // Flush must keep both drafts when facing metadata is incomplete.
        // Complete it as a note on an unrelated tile; Save must re-attest
        // every original target against the *new* semantic revision.
        await run(`{
            const tile=meta.tiles.find(t=>!t.annotation && !${JSON.stringify([first.active.tileID,second.active.tileID])}.includes(t.content_id));
            const ids=[tile.content_id], scope={ids,aliases:new Set(tile.aliases),count:1,kind:'probe',key:JSON.stringify(ids)};
            window.multiMetadataScope=scope;
            if(!applyMetadataEdit(scope,'role','wall')||!metadataIncomplete(metadataQueue[0]))throw Error('Missing incomplete facing fixture');
        }`);
        await button('Save');await wait(`${status}.includes('Complete or discard the pending facing/corner draft first.')`);
        assert(await run('!!pendingId && !!window.roomTileEditor.pixelDraftsPending && multiPuts.length===0'));
        assert.deepEqual(fs.readFileSync(disposableProfile),original);
        // A seeded no-op role completion would not advance the revision.
        // A real note is flushed; the verifier accounts for it separately.
        await run(`if(!applyMetadataEdit(multiMetadataScope,'role','unknown')||
            !applyMetadataEdit(multiMetadataScope,'note','multipaste flush probe'))throw Error('Could not complete pending metadata');
            clearTimeout(saveTimer);`);
        await run(`document.getElementById('roomClearSelection').click()`);
        assert(await run(`!document.getElementById('roomPixelHost').hidden&&${rp('BatchScope')}.offsetWidth>0`));
        const attestCount=await run('multiAttest.length');
        await save();assert.equal(await run('multiPuts.length'),1);
        assert.equal(await run('multiAttest.length'),attestCount+1);
        assert(!await run('pendingId'));
        console.log('Metadata flush:',await run('JSON.stringify([...multiMetadataScope.aliases].sort())'));
        const actual=[(await readAt(1,1)).options[0].samples,(await readAt(14,4)).options[0].samples];
        console.log('two selected IDs:',first.active.tileID,second.active.tileID,'after Save:',actual.map(a=>a?.slice(0,3)));
        assert.deepEqual(actual,[samples,samples],'Paste and Save must update both selected sources');
        await pick(13,4);await layer('normal');
        const normal=[128,128,128,8,120,200,...Array(186).fill(128)];
        const hBefore=await readAt(13,4,'normal'), nBefore=await readAt(5,15,'normal');
        assert(hBefore.options[1].can_initialize_variant);
        const normalPaste={...payload,layer:'normal',channels:3,samples:normal};
        await clipboard(normalPaste);
        await pick(5,15);await pick(13,4,2);await set('Source','1');
        await button('PasteLayer');await wait(`${cb}.startsWith('Pasted')`);
        await button('Undo');assert(await run(`${rp('CopyLayer')}.disabled`),'Undo must restore missing H variant');
        await button('Redo');await save();
        assert.deepEqual((await readAt(13,4,'normal')).options[0].samples,normal);
        assert.deepEqual((await readAt(5,15,'normal')).options[0].samples,normal);
        assert.deepEqual((await readAt(13,4,'normal')).options[1].samples,hBefore.options[0].samples);
        console.log('normal explicit H variant + independent V context:',nBefore.active,(await readAt(5,15,'normal')).options[0].samples.slice(0,6));

        await pick(12,5);await pick(13,4,2);await layer('emission');
        const emission=Array.from({length:64},(_,p)=>[p,2,255-p,p*4,0]).flat();
        await clipboard({...payload,layer:'emission',channels:5,samples:emission});
        await button('PasteLayer');await wait(`${cb}.startsWith('Pasted')`);
        await save();
        for(const [x,y] of [[12,5],[13,4]])assert.deepEqual((await readAt(x,y,'emission')).options[0].samples,emission);

        await pick(31,6);await pick(30,6,2);await layer('doorframe');
        await clipboard({...payload,layer:'doorframe',samples:Array(64).fill(false)});
        const afterNormal=fs.readFileSync(disposableProfile);
        await button('PasteLayer');await wait(`${cb}.includes('1 of 2 selected placements are not writable')`);
        assert.match(await run(cb),/BG2 \(31, 6\)/);
        assert(!await run(`window.roomTileEditor.pixelDraftsPending||!${rp('Undo')}.disabled`));
        assert.deepEqual(fs.readFileSync(disposableProfile),afterNormal);

        await pick(1,1);await pick(14,4,2);await layer('height');
        await clipboard({...payload,samples:Array(64).fill(62)});await button('PasteLayer');await wait(`${cb}.startsWith('Pasted')`);
        fs.appendFileSync(disposableProfile,'\n# independent external profile edit\n');
        const external=fs.readFileSync(disposableProfile);
        await button('Save');await wait(`${status}.startsWith('Not saved; entire paste batch retained.')`);
        assert.deepEqual(fs.readFileSync(disposableProfile),external);
        assert(await run('window.roomTileEditor.pixelDraftsPending'));
        await button('Undo');await button('DismissBatch');
        assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        await call('Page.reload');
        await wait(`document.readyState==='complete' && window.roomTileEditor?.active`);
        assert.deepEqual((await readAt(1,1)).options[0].samples,samples);
        assert.deepEqual((await readAt(14,4)).options[0].samples,samples);
        assert.deepEqual((await readAt(13,4,'normal')).options[0].samples,normal);
        assert.deepEqual((await readAt(5,15,'normal')).options[0].samples,normal);
        for(const [x,y] of [[12,5],[13,4]])assert.deepEqual((await readAt(x,y,'emission')).options[0].samples,emission);
        console.log('Scoped Undo/Redo, missing variant, current target isolation, delayed/timeout clipboard, delayed attestation, incompatible doorway, stale whole-batch rejection, and reload: PASS');
    } else if (mode==='layer-clipboard') {
        assert(first.options[0]?.samples?.length===64 && !await run('window.roomTileEditor.pixelDraftsPending'));
        assert(await run(`!!${rp('CopyLayer')} && !!${rp('PasteLayer')} && !${rp('CopyLayer')}.disabled`),
            'Expected layer clipboard controls and Copy layer enabled on unchanged authored Height');
        assert(await run(`${rp('Copy')}.disabled`),'Raw draft export should remain draft-only');
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const at=(x,y)=>({room:97,background:1,x,y,tileID:art.cells[4096+y*64+x].tile_hash,
            word:art.cells[4096+y*64+x].word,snapshot_key:art.snapshot_key});
        const sourceAt=async (x,y,layer)=>{
            const r=await fetch(url+'/api/room-pixels?'+new URLSearchParams({...at(x,y),layer}));
            const result=await r.json();assert(r.ok,JSON.stringify(result));return result;
        };
        const set=(s,v)=>run(`${rp(s)}.value=${JSON.stringify(v)};${rp(s)}.onchange()`);
        async function layer(name){
            await set('Layer',name);
            await wait(`!${rp('Refresh')}.disabled && ${rp('Source')}.options.length>0`);
        }
        const cb=rp('Clipboard')+'.textContent', enabled=s=>run(`!${rp(s)}.disabled`);
        const paste=async (expected='Pasted')=>{await button('PasteLayer');await wait(`${cb}.startsWith(${JSON.stringify(expected)})`);};
        const bytes=()=>fs.readFileSync(disposableProfile);
        const original=bytes();
        const labels=()=>run(`[...document.querySelectorAll('.room-pixel-height-labels span')].map(n=>n.textContent)`);
        const normalRGB=p=>run(`Array.from(document.querySelector('canvas[data-layer="normal"]').getContext('2d').getImageData(${p%8},${p>>3},1,1).data.slice(0,3))`);
        await run(`window.layerProbe={read:'denied',write:'denied',writes:[]};Object.defineProperty(navigator,'clipboard',{value:{
            async writeText(s){layerProbe.writes.push(s);if(layerProbe.write==='denied')throw Error('denied');},
            async readText(){if(layerProbe.read==='denied')throw Error('denied');
                if(layerProbe.read==='pending')return new Promise(ok=>layerProbe.release=ok);
                return layerProbe.text;}}});`);
        const copy=async (name,option)=>{
            assert(await enabled('CopyLayer'),`Copy disabled: ${name}`);
            await button('CopyLayer');
            const payload=await run('JSON.parse(layerProbe.writes.at(-1))');
            assert.deepEqual([payload.type,payload.version,payload.order,payload.layer,payload.pixels,payload.channels],
                ['alttp-room-pixel-layer',1,'canonical',name,64,option.samples.length/64]);
            assert.deepEqual(payload.samples,option.samples);
            assert.equal(payload.source.tileID,option.target.tileID);assert.equal(payload.source.scope,option.target.scope);
            assert.equal(payload.source.flip,option.target.flip);assert.equal(payload.source.name,option.target.name);
            return payload;
        };
        const save=async()=>{assert(await enabled('Save'));await button('Save');await wait(`${status}.startsWith('Saved ') && !window.roomTileEditor.busy`);};
        async function roundTrip(name,x,y,expected,{before,option=0,reset=false}={}){
            before??=await sourceAt(x,y,name);
            const old=before.options[option].samples, file=bytes();
            assert(await enabled('PasteLayer')&& !await enabled('Undo')&& !await enabled('Save'));
            await paste();assert(await enabled('Undo')&&await enabled('Save'));
            assert.deepEqual(bytes(),file,'Paste wrote the profile before Save');
            assert.deepEqual(await sourceAt(x,y,name),before,'Draft changed readback/attestation before Save');
            await button('Undo');assert(!await enabled('Undo')&&!await enabled('Save')&&await enabled('Redo'));
            assert.equal(await enabled('CopyLayer'),old!==null,'Undo did not restore authored presence');
            await button('Redo');assert(await enabled('Save')&&!await enabled('Redo'));
            if(reset){await button('Reset');assert.deepEqual(bytes(),file);return;}
            await save();const result=await sourceAt(x,y,name);
            const changed=result.options.find(o=>JSON.stringify(o.target)===JSON.stringify(before.options[option].target));
            assert.deepEqual(changed.samples,expected);assert.equal(changed.sampling,before.options[option].sampling);
            assert.equal(changed.normal_ignore_transform,before.options[option].normal_ignore_transform);
            console.log(`${name}: ${at(x,y).tileID} ${changed.target.scope} ${JSON.stringify(old?.slice(0,10)??null)} → ${JSON.stringify(changed.samples.slice(0,10))}`);
            return result;
        }

        const h=await copy('height',first.options[0]);
        assert.deepEqual(h.samples.slice(0,3),[-32768,255,32767]);
        // Modify the source after copying, without saving. No later stroke can
        // alias the frozen snapshot. Switching layer does not change the copy.
        await value('21');await button('Fill');assert.match(await read(),/Draft local: 21/);
        await layer('normal');await paste('Not pasted. Clipboard layer does not match');
        assert(!await enabled('Undo')&&!await enabled('Save'));await layer('height');
        await pick(14,4,2);
        assert.equal(await run('window.roomTileEditor.selection().length'),2);
        assert(at(14,4).tileID!==at(1,1).tileID);
        const invalid=async (payload,message)=>{
            const file=bytes();
            await run(`layerProbe.read='external';layerProbe.text=${JSON.stringify(typeof payload==='string'?payload:JSON.stringify(payload))}`);
            await paste('Not pasted. '+message);
            assert(!await enabled('Undo')&&!await enabled('Save'));assert.deepEqual(bytes(),file);
        };
        await invalid('arbitrary text','System clipboard');
        await invalid({...h,version:2},'Clipboard does not contain');
        await invalid({...h,samples:h.samples.slice(1)},'Invalid Height clipboard sample count');
        await invalid({...h,samples:[32768,...h.samples.slice(1)]},'Invalid Height clipboard samples');
        // Delayed OS read: return after leaving and re-selecting the same target.
        await run(`layerProbe.read='pending';layerProbe.release=null`);await button('PasteLayer');
        await wait('!!layerProbe.release');await pick(1,1);await pick(14,4);
        await run(`layerProbe.release(${JSON.stringify(JSON.stringify(h))})`);
        await wait(`${cb}.startsWith('Paste cancelled')`);
        assert(!await enabled('Undo')&&!await enabled('Save'));assert.deepEqual(bytes(),original);
        // Mixed-selection cancels correctly; the dedicated layer-multipaste
        // probe checks successful multi-target replacement and persistence.
        await pick(1,1);await pick(14,4,2);
        assert.equal(await run('window.roomTileEditor.selection().length'),2);
        await run(`layerProbe.read='denied'`);
        await pick(14,4);
        const beforeH=await sourceAt(14,4,'height');
        await run(`{const overlay=document.getElementById('roomOverlay');overlay.value='height';overlay.oninput();
            document.getElementById('roomHeight').checked=true;pixelProbe.draftPaint=false;}`);
        await roundTrip('height',14,4,h.samples,{before:beforeH});
        assert(await run('pixelProbe.draftPaint'),'paste did not repaint the active room overlay');
        assert.deepEqual((await sourceAt(1,1,'height')).options,first.options);
        assert.deepEqual(await labels(),h.samples.map(String));
        await pick(1,1);assert.match(await read(),/Draft local: 21/);await button('Reset');

        // Use actual placements/preview canvases in every orientation and
        // target the missing V context (not the shared V/HV fallback).
        for(const [x,y,flip] of [[13,4,1],[5,15,2],[58,15,3]]){
            await pick(x,y);const before=await sourceAt(x,y,'height');
            assert.equal(at(x,y).word>>14,flip);
            if(flip===2)assert(before.active.scope==='context'&&before.options[0].samples===null);
            if(flip===1)assert.equal(before.active.flip,1);
            await paste();
            const xor=(flip&1?7:0)^(flip&2?56:0);
            assert.deepEqual(await labels(),h.samples.map((_,i)=>String(h.samples[i^xor])));
            await set('Orientation','canonical');assert.deepEqual(await labels(),h.samples.map(String));await set('Orientation','placed');
            await button('Undo');assert.deepEqual(await labels(),before.options[0].samples?.map((_,i)=>String(before.options[0].samples[i^xor]))??Array(64).fill(''));
            await button('Redo');
            if(flip===2){await save();const result=await sourceAt(x,y,'height');assert.deepEqual(result.options[0].samples,h.samples);
                assert.deepEqual(result.options[1],before.options[1]);}
            else await button('Reset');
        }

        await pick(1,1);await layer('normal');
        const n=await copy('normal',(await sourceAt(1,1,'normal')).options[0]);
        assert.deepEqual(n.samples.slice(3,6),[128,128,128]);
        for(const [x,y,flip] of [[14,4,0],[13,4,1],[5,15,2],[58,15,3]]){
            await pick(x,y);assert.equal(at(x,y).word>>14,flip);
            const before=await sourceAt(x,y,'normal'), opt=before.options[0];
            await paste();
            const xor=(flip&1?7:0)^(flip&2?56:0);
            for(const k of [0,1,20]){
                const raw=n.samples.slice(k*3,k*3+3);
                assert.deepEqual(await normalRGB(k^xor),raw.map((v,j)=>j<2&&(flip&(1<<j))&&!opt.normal_ignore_transform?255-v:v));
            }
            await set('Orientation','canonical');assert.deepEqual(await normalRGB(1),[128,128,128]);
            await set('Orientation','placed');await button('Reset');
        }
        await pick(13,4);const missingVariant=await sourceAt(13,4,'normal');
        assert(missingVariant.options[1].can_initialize_variant&&missingVariant.options[1].samples===null);
        await set('Source','1');
        const savedVariant=await roundTrip('normal',13,4,n.samples,{before:missingVariant,option:1});
        assert.equal(savedVariant.active.flip,1);assert.deepEqual(savedVariant.options[1].samples,missingVariant.options[0].samples);

        for(const name of ['occlusion','material']){
            await pick(13,4);await layer(name);const payload=await copy(name,(await sourceAt(13,4,name)).options[0]);
            await pick(14,4);assert(!await enabled('CopyLayer'));assert.match(await run(cb),/No authored/);
            if(name==='occlusion')assert.match(await read(),/implicit 255/);
            else {
                await invalid({...payload,samples:['missing_material',...payload.samples.slice(1)]},'Clipboard contains material selectors');
                // A readable, different valid OS payload takes precedence;
                // its changed first selector must be sampled before undo.
                const external={...payload,samples:['dungeon_floor',...payload.samples.slice(1)]};
                await run(`layerProbe.text=${JSON.stringify(JSON.stringify(external))}`);await paste();
                assert.match(await read(),/Draft: dungeon_floor/);
                await button('Undo');assert(!await enabled('Save'));assert(!await enabled('CopyLayer'));
                await run(`layerProbe.read='denied'`);
            }
            await roundTrip(name,14,4,payload.samples);
        }
        await run(`layerProbe.read='denied'`);
        await pick(12,5);await layer('emission');const intensity=await copy('emission',(await sourceAt(12,5,'emission')).options[0]);
        await pick(1,1);await roundTrip('emission',1,1,intensity.samples);
        await pick(13,4);const rgba=await copy('emission',(await sourceAt(13,4,'emission')).options[0]);
        assert.deepEqual(rgba.samples.slice(0,5),[20,4,7,0,0]);assert(rgba.samples.every((v,i)=>i%5!==4||v===0));
        await pick(12,5);await roundTrip('emission',12,5,rgba.samples);

        await pick(30,6);await layer('doorframe');const door=await copy('doorframe',(await sourceAt(30,6,'doorframe')).options[0]);
        assert(door.samples.includes(true)&&door.samples.includes(false));
        await pick(31,6);
        assert.deepEqual((await sourceAt(31,6,'doorframe')).options,[]);
        await wait(`${rp('Layer')}.querySelector('[value="doorframe"]').hidden && ${rp('Layer')}.value==='height'`);
        await paste('Not pasted. Clipboard layer does not match');
        assert(!await enabled('Save')&&!await enabled('Undo'));
        await layer('height');await pick(30,4);await layer('doorframe');assert(!await enabled('CopyLayer'));
        assert.match(await read(),/unknown \(no authored mask\)/);await roundTrip('doorframe',30,4,door.samples);
        assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        await run('window.__beforePixelReload=true');await call('Page.reload');
        await wait(`!window.__beforePixelReload && document.readyState==='complete' && window.roomTileEditor?.active`);
        for(const [x,y,name,p] of [[14,4,'height',h],[5,15,'height',h],[13,4,'normal',n],[12,5,'emission',rgba],[30,4,'doorframe',door]])
            assert.deepEqual((await sourceAt(x,y,name)).options[0].samples,p.samples);
        console.log('Six single-source authored layers, signed bounds/neutral normal bytes, four flips, context and missing variant, fallback, rejects, delayed read, explicit Save and reload: PASS');
    } else if (['placement-warning','notes-continuity'].includes(mode)) {
        const w=`document.getElementById('roomTileHeightWarning')`;
        const n=`document.getElementById('tileMetadataNote')`;
        const calculate=`document.getElementById('roomCalculate').click()`;
        const heading=(x,y)=>`document.querySelector('#detail h3')?.textContent.includes('BG1 (${x}, ${y})')`;
        const pickBG1=async(x,y,mod=0)=>{
            await pick(x,y,mod); await wait(`${heading(x,y)} && !!${n}`);
        };
        await wait('window.roomTileEditor.heightsReady');
        await run(`{const layer=document.getElementById('roomLayer');layer.value='0';layer.onchange();}`);
        const solved=await (await fetch(url+'/api/rooms/97')).json();
        const unsupported=solved.cells[14*64+26];
        assert.deepEqual([unsupported.background,unsupported.x,unsupported.y,unsupported.status,unsupported.base],[0,26,14,'unsupported',null]);
        const supported=solved.cells.slice(0,4096).find(c=>c.status==='calculated'&&c.base===0&&c.tile_hash!==unsupported.tile_hash);
        assert(supported,'No real supported zero on BG1');
        console.log(JSON.stringify({snapshot:solved.snapshot_key,unsupported:[26,14,unsupported.tile_hash],supported:[supported.x,supported.y,supported.tile_hash,0]}));
        const holdTile=async x=>run(`window.holdTileX=${x};window.noteTileRelease=null`);
        const releaseTile=async()=>run(`window.holdTileX=null;window.noteTileRelease()`);
        await run(`window.tileDetailsReturned=0;{const real=window.fetch.bind(window);window.fetch=async(url,options)=>{
            const path=new URL(url,location.href);
            if(path.pathname.startsWith('/api/tile/')&&path.searchParams.get('x')===String(window.holdTileX)){
                await new Promise(ok=>window.noteTileRelease=ok);
            }
            if(window.holdRoomRun&&/\\/api\\/room-height-jobs\\/[^/]+\\/run$/.test(path.pathname)){
                await new Promise(ok=>window.roomRunRelease=ok);
            }
            const response=await real(url,options);
            if(path.pathname.startsWith('/api/tile/')){
                const json=response.json.bind(response);
                response.json=async()=>{const data=await json();++tileDetailsReturned;return data;};
            }
            return response;
        };}`);
        if(mode==='placement-warning'){
            await pickBG1(26,14);
            const warning=()=>run(`({hidden:${w}.hidden,text:${w}.textContent,closed:!document.querySelector('.tile-details').open,outside:!${w}.closest('details')})`);
            const actual=await warning();console.log(JSON.stringify(actual));
            assert(actual.closed&&actual.outside&&!actual.hidden&&/unsupported/i.test(actual.text),JSON.stringify(actual));
            await pickBG1(supported.x,supported.y,2);
            assert.match((await warning()).text,/1 of 2.*unsupported/i);
            await pickBG1(supported.x,supported.y);
            assert((await warning()).hidden,'Explicit calculated zero triggered a warning');
            await pickBG1(26,14);
            await run(`window.holdRoomRun=true;${calculate}`);
            await wait('!!window.roomRunRelease');
            assert.match((await warning()).text,/calculat/i);
            assert.doesNotMatch((await warning()).text,/unsupported/i);
            await run(`window.holdRoomRun=false;window.roomRunRelease()`);
            await wait('window.roomTileEditor.heightsReady');
            await wait(`${w}?.textContent.match(/unsupported/i)`);
            const split=solved.cells[4096+56*64+32];
            assert(split.hflip&&split.vflip&&split.active_per_pixel&&split.base===null&&split.display_edit_reference===0);
            await run(`{const layer=document.getElementById('roomLayer');layer.value='1';layer.onchange();}`);
            await pick(split.x,split.y);
            await wait(`document.querySelector('#detail h3')?.textContent.includes('BG2 (32, 56)')`);
            assert((await warning()).hidden,'A valid split doorway without a uniform base triggered a warning');
            console.log('Current unsupported, mixed selection, supported numeric zero, H/V split doorway, and progressive refresh: PASS');
        } else {
            await pickBG1(26,14);
            const noteText='Notes continuity probe\n'+'Scroll witness\n'.repeat(40);
            await run(`window.liveNote=${n};liveNote.value=${JSON.stringify(noteText)};liveNote.dispatchEvent(new Event('input'));`);
            await wait('!pendingId && !window.roomTileEditor.heightsReady');
            const fingerprint=()=>run(`(()=>{const a=${n};return {same:a===liveNote,focused:document.activeElement===a,connected:liveNote.isConnected,
                range:a&&[a.selectionStart,a.selectionEnd,a.selectionDirection],scroll:a?.scrollTop,value:a?.value};})()`);
            await run(`liveNote.focus();liveNote.setSelectionRange(4,13,'backward');liveNote.scrollTop=160;`);
            const before=await fingerprint();assert(before.scroll>0);assert.deepEqual(before.range,[4,13,'backward']);
            assert.equal(before.value,noteText);
            await holdTile(26);
            await run(`window.holdRoomRun=true;${calculate}`);
            await wait('!!window.roomRunRelease && !!window.noteTileRelease');
            const pending=await fingerprint();console.log(JSON.stringify({phase:'pending',...pending,value:pending.value?.slice(0,22)}));
            // Release the pending detail response before completing the real room job.
            await releaseTile();
            await run(`window.holdRoomRun=false;window.roomRunRelease()`);
            await wait(`window.roomTileEditor.heightsReady && !!${n} && /Status: unsupported/.test(document.getElementById('roomTileHeightDetails')?.textContent)`);
            const after=await fingerprint();console.log(JSON.stringify({phase:'after',...after,value:after.value?.slice(0,22)}));
            assert.deepEqual(after,before,'Same-placement recalc replaced or reset live Notes');
            assert.deepEqual(pending,before,'Loading placeholder disturbed live Notes');

            // A synthetic composition follows the same event contract as IME:
            // intermediate input is not persisted; same-scope rerenders keep the buffer.
            const composition=noteText+'変換';
            await run(`liveNote.dispatchEvent(new CompositionEvent('compositionstart'));
                liveNote.value=${JSON.stringify(composition)};liveNote.dispatchEvent(new InputEvent('input',{isComposing:true}));
                renderDetail();`);
            assert.equal((await fingerprint()).value,composition);
            assert(await run(`document.activeElement===liveNote && !pendingId`));
            await run(`liveNote.dispatchEvent(new CompositionEvent('compositionend'));`);
            assert(await run(`metadataQueue.at(-1)?.edits.note===${JSON.stringify(composition)}`));
            await wait('!pendingId');

            // A held same-selection tile fetch can neither steal another
            // control's focus nor retarget an in-flight save to a new scope.
            await holdTile(26);
            let returned=await run('tileDetailsReturned');
            await run(`void select(selected,{room:97,background:0,x:26,y:14});`);
            await wait('!!window.noteTileRelease');
            assert(await run(`document.getElementById('roomFit').focus();document.activeElement.id==='roomFit'`));
            await releaseTile(); await wait(`tileDetailsReturned>${returned}`);
            assert(await run(`document.activeElement.id==='roomFit'`));
            const oldIDs=await run('metadataScope().ids');
            await run(`{const real=window.fetch.bind(window);window.notePuts=[];window.fetch=async(url,options)=>{
                if(url==='/api/annotations'&&options?.method==='PUT'){
                    notePuts.push(JSON.parse(options.body));
                    await new Promise(ok=>window.notePutRelease=ok);
                }
                return real(url,options);
            };}`);
            await run(`liveNote.focus();liveNote.value='Original scope only';liveNote.dispatchEvent(new Event('input'));`);
            await wait('!!window.notePutRelease');
            await holdTile(26);
            await run(`void select(selected,{room:97,background:0,x:26,y:14});`);
            await wait('!!window.noteTileRelease');
            await pickBG1(supported.x,supported.y,2);
            assert.equal((await run('metadataScope().ids')).length,2);
            await run(`window.newNote=${n};newNote.focus();newNote.setSelectionRange(0,0);`);
            returned=await run('tileDetailsReturned');
            await releaseTile();await run('window.notePutRelease()');
            await wait(`!pendingId && tileDetailsReturned>${returned}`);
            assert(await run(`document.activeElement===newNote && newNote!==liveNote && !liveNote.isConnected && ${n}===newNote`));
            const multiIDs=await run('metadataScope().ids');
            await run(`window.notePutRelease=null;newNote.value='Original two IDs only';newNote.dispatchEvent(new Event('input'));`);
            await pickBG1(supported.x,supported.y);
            await wait('!!window.notePutRelease');
            assert(await run(`${n}!==newNote && !newNote.isConnected && document.activeElement!==${n}`));
            await run('window.notePutRelease()'); await wait('!pendingId');
            assert.deepEqual(await run('notePuts'),[
                {content_ids:oldIDs,edits:{note:'Original scope only'}},
                {content_ids:multiIDs,edits:{note:'Original two IDs only'}},
            ]);
            const catalog=await (await fetch(url+'/api/catalog')).json();
            for(const id of multiIDs)assert.equal(catalog.tiles.find(t=>t.content_id===id).annotation.note,'Original two IDs only');
            console.log('Retained real focus/range/direction/scroll, composition and same-scope refresh; late responses and fixed-target saves isolated: PASS');
        }
    } else if (mode==='overlay') {
        const shot=async suffix=>{if(baselineMetadata)fs.writeFileSync(baselineMetadata+suffix+'.png',Buffer.from((await call('Page.captureScreenshot')).data,'base64'));};
        await run(`window.overlayFetches=[];{const real=window.fetch.bind(window);window.fetch=async(url,options)=>{
            if(String(url).startsWith('/api/room-pixel-overlay?')) {
                const query=Object.fromEntries(new URL(url,location.href).searchParams);overlayFetches.push(query);
                const response=await real(url,{...options,signal:undefined});
                if(window.holdOverlay===query.layer)await new Promise(ok=>window.releaseOverlay=ok);
                return response;
            } return real(url,options);
        };}`);
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const sourceAt=(c,layer)=>fetch(url+'/api/room-pixels?'+new URLSearchParams({room:97,background:c.background,x:c.x,y:c.y,tileID:c.tile_hash,word:c.word,snapshot_key:art.snapshot_key,layer})).then(r=>r.json());
        const choose=async layer=>run(`{const n=document.getElementById('roomOverlay');n.value=${JSON.stringify(layer)};n.dispatchEvent(new Event('input'));}`);
        const legend=needle=>wait(`document.getElementById('roomOverlayStatus').textContent.includes(${JSON.stringify(needle)})`);
        const readPixel=(c,p)=>run(`Array.from(pixelProbe.image.getContext('2d').getImageData(${c.x*8+p%8},${c.y*8+(p>>3)},1,1).data.slice(0,3))`);
        const mask=w=>((w&0x4000)?7:0)^((w&0x8000)?56:0);
        const pal=(c,p)=>art.palette[((c.word>>10)&7)*16+art.assets[c.tile_hash][p^mask(c.word)]];
        const visible=(c,filter=()=>true)=>Array.from({length:64},(_,p)=>p).find(p=>art.assets[c.tile_hash][p^mask(c.word)]&&filter(p^mask(c.word)));
        const c=(x,y,bg=1)=>art.cells[bg*4096+y*64+x];
        await run(`{const n=document.getElementById('roomOpacity');n.value='1';n.oninput();}`);
        // Start with normal so the delayed startup solver can prove it is independent.
        await choose('normal');await legend('Packed authored XYZ');
        if(baselineMetadata?.includes('progressive'))assert(!await run('window.roomTileEditor.heightsReady'),'metadata overlay waited for height solve');
        const norm=async(cell,p)=>{
            const r=await sourceAt(cell,'normal'),o=r.options[0],k=p^mask(cell.word);
            return o?.samples?o.samples.slice(k*3,k*3+3).map((n,i)=>i<2&&!o.normal_ignore_transform&&(cell.word&(0x4000<<i))?255-n:n):(p%8+(p>>3))&1?[45,48,60]:[80,84,100];
        };
        for(const [x,y,flip,scope] of [[1,1,0,'default'],[13,4,1,'default'],[5,15,2,'context'],[58,15,3,'default']]){
            const cell=c(x,y),p=visible(cell);assert.equal(cell.word>>14,flip);assert.equal((await sourceAt(cell,'normal')).active.scope,scope);
            assert(Number.isInteger(p));assert.deepEqual(await readPixel(cell,p),await norm(cell,p));
        }
        await shot('-normal');
        const cell=c(13,4), even=visible(cell,k=>!(k%2)), odd=visible(cell,k=>k%2);
        assert(Number.isInteger(even)&&Number.isInteger(odd));
        const above=c(8,38), bgUnder=c(8,38,0), underPixel=art.assets[above.tile_hash].findIndex(n=>n===0)^mask(above.word);
        // This ROM fixture has transparent upper pixels, but none over opaque
        // lower pixels. Compare the actual BG1 render rather than inventing art.
        assert.equal(art.assets[above.tile_hash][underPixel^mask(above.word)],0);
        await run(`{const n=document.getElementById('roomLayer');n.value='0';n.onchange();}`);
        const underneath=await readPixel(bgUnder,underPixel);
        const bgWitness=c(1,1,0), bgP=visible(bgWitness);
        assert.equal((await sourceAt(bgWitness,'normal')).active.name,'overlay BG1 context');
        assert.deepEqual(await readPixel(bgWitness,bgP),[41,93,234]);
        const bgOther=art.cells.slice(0,4096).find(a=>a.tile_hash===bgWitness.tile_hash&&(a.x!==1||a.y!==1));
        assert(bgOther);assert.notDeepEqual(await readPixel(bgOther,visible(bgOther)),[41,93,234]);
        await run(`{const n=document.getElementById('roomLayer');n.value='all';n.onchange();}`);
        assert.deepEqual(await readPixel(bgUnder,underPixel),underneath);
        assert.deepEqual(await readPixel(cell,odd),await norm(cell,odd));
        await run(`{const n=document.getElementById('roomLayer');n.value='1';n.onchange();}`);await pick(13,4);
        await run(`window.holdOverlay='occlusion'`);await choose('occlusion');await wait('!!window.releaseOverlay');
        await choose('emission');await legend('Authored color');
        await run(`window.holdOverlay=null;window.releaseOverlay()`);
        const emission=(await sourceAt(cell,'emission')).options[0].samples;
        for(const p of [even,odd]){
            const i=(p^mask(cell.word))*5;
            assert.deepEqual(await readPixel(cell,p),(emission[i+4]?emission.slice(i,i+3):pal(cell,p)).map(n=>Math.round(n*emission[i+3]/255)));
        }
        await shot('-emission');
        await choose('occlusion');await legend('Coverage bytes');
        const coverage=(await sourceAt(cell,'occlusion')).options[0].samples;
        assert.deepEqual(await readPixel(cell,odd),Array(3).fill(coverage[odd^mask(cell.word)]));
        const bulk=await (await fetch(url+'/api/room-pixel-overlay?'+new URLSearchParams({room:97,layer:'occlusion',snapshot_key:art.snapshot_key,revision:first.revision}))).json();
        assert.equal(bulk.placements.length,8192);
        const missing=art.cells.slice(4096).find((a,i)=>!bulk.sources[bulk.placements[4096+i]].samples&&visible(a)!==undefined);
        assert.deepEqual(await readPixel(missing,visible(missing)),[207,229,255]);
        await choose('material');await legend('inherit tile/rule');
        assert.deepEqual(await readPixel(cell,even),[130,130,130]);
        assert.notDeepEqual(await readPixel(cell,odd),[130,130,130]);
        await choose('doorframe');await legend('Cyan = frame');
        const door=c(30,6),d=visible(door);
        assert.deepEqual(await readPixel(door,d),(d^mask(door.word))%2?[60,220,245]:[45,55,70]);
        assert.deepEqual(await readPixel(cell,odd),pal(cell,odd));
        await choose('none');assert.deepEqual(await readPixel(cell,odd),pal(cell,odd));
        assert(await run(`document.getElementById('roomNumbers').disabled`));
        await choose('normal');await legend('Packed authored XYZ');
        const count=await run('overlayFetches.length');assert(count<=6,count);
        // A Height draft must not leak into the chosen Normal overlay.
        await value('-91');await button('Fill');assert(!await run('pixelProbe.draftPaint'));await button('Reset');
        await run(`${rp('Layer')}.value='normal';${rp('Layer')}.onchange()`);await wait(`!${rp('Apply')}.disabled`);
        const view=await run('pixelProbe.draw');
        await run(`document.getElementById('roomNormalX').value='1';document.getElementById('roomNormalY').value='0';document.getElementById('roomNormalZ').value='0';document.getElementById('roomNormalUpdate').click()`);
        await click(...await point(odd%8,odd>>3));await button('Save');await wait(`${status}.startsWith('Saved authored normal pixels')`);
        await legend('Packed authored XYZ');assert.deepEqual(await readPixel(cell,odd),[255,128,128]);
        assert.deepEqual(await run('pixelProbe.draw'),view,'save/overlay refresh reset pan or zoom');
        // Keep a real payload outstanding while changing rooms. It cannot land in 0x062.
        await run(`window.holdOverlay='emission';window.releaseOverlay=null`);await choose('emission');await wait('!!window.releaseOverlay');
        await run(`window.holdOverlay=null;document.getElementById('roomNext').click();window.releaseOverlay()`);
        await wait('window.roomTileEditor.room===98');await legend('Authored color');
        assert.equal(await run('overlayFetches.at(-1).room'),'98');
        console.log(JSON.stringify({center:'all metadata modes',normalFlips:4,bgComposition:true,nativeContext:true,requestCountBeforeSave:count,staleIgnored:true,savePixel:[255,128,128],progressive:baselineMetadata?.includes('progressive')}));
    } else if (mode==='right'||mode==='details') {
        const shot=async suffix=>{if(baselineMetadata)fs.writeFileSync(baselineMetadata+suffix+'.png',Buffer.from((await call('Page.captureScreenshot')).data,'base64'));};
        if(await run(`!document.getElementById('roomPixelViews')`))await shot('-before');
        assert.deepEqual(await run(`[...document.querySelectorAll('.detail .room-pixel-views canvas')].filter(n=>!n.closest('[hidden]')).map(n=>n.dataset.layer)`),
            ['art','height','normal','emission','occlusion','material']);
        assert(!await run(`!!document.querySelector('.filters #roomPixelPlacement') || !!document.querySelector('.detail .tile-layer-previews:not(.room-pixel-views)')`));
        await wait(`!!document.getElementById('tileMetadataNote')`);
        assert(await run(`(()=>{const d=document.getElementById('detail'),notes=document.getElementById('tileMetadataNote'),last=d.lastElementChild;
            return last?.matches('details.tile-details:not([open])') && last.previousElementSibling.contains(notes) &&
                /ROM provenance/i.test(last.textContent) && /Bit depth/.test(last.textContent) && /Height grayscale/.test(last.textContent) &&
                /distinct tile/.test(last.textContent) && !!d.querySelector('.roleButtons') && !last.contains(d.querySelector('.roleButtons'));})()`), 'expected collapsed Details and immediately preceding live Notes');
        await run(`document.querySelector('.tile-details summary').click();renderDetail()`);
        assert(await run(`document.querySelector('.tile-details').open`),'Details collapsed during a rerender');
        await run(`document.querySelector('.tile-details summary').click()`);
        if(mode==='details'){
            const shot=async suffix=>{if(baselineMetadata)fs.writeFileSync(baselineMetadata+suffix+'.png',Buffer.from((await call('Page.captureScreenshot')).data,'base64'));};
            await wait('window.roomTileEditor.heightsReady');
            await run(`document.getElementById('tileMetadataNote').scrollIntoView({block:'center'})`);await shot('-collapsed');
            await run(`document.querySelector('.tile-details summary').click();document.querySelector('.tile-details').scrollIntoView({block:'start'})`);await shot('-expanded');
            await pick(13,4,2);
            await wait(`document.querySelector('.tile-details')?.open`);
            const expected=await run('metadataScope().ids');assert.equal(expected.length,2);
            await run(`{const d=document.getElementById('detail'),n=document.getElementById('tileMetadataNote'),extra=d.lastElementChild;
                if(extra.contains(n)||!extra.previousElementSibling.contains(n))throw Error('Notes is not directly before Details');
                if(extra.contains(d.querySelector('#saveState')))throw Error('Save state is hidden in Details');
                n.value='Details probe: two exact selection targets';n.dispatchEvent(new Event('input'));
                if(JSON.stringify(metadataQueue.at(-1).scope.ids)!==JSON.stringify(${JSON.stringify(expected)}))throw Error('Queued note lost captured selection');
            }`);
            await pick(14,4);
            await run('flushSharedMetadata()');
            for(const id of expected){
                const catalog=await (await fetch(url+'/api/catalog')).json();
                assert.equal(catalog.tiles.find(t=>t.content_id===id).annotation.note,'Details probe: two exact selection targets');
            }
            await wait(`!!document.querySelector('.tile-details')?.open && !!document.getElementById('tileMetadataNote') && !document.querySelector('.tile-details').contains(document.getElementById('tileMetadataNote'))`);
            console.log('Collapsed-by-default Details, lifetime across rerenders/selection, visible Notes and status, queued multi-ID notes retain original targets: PASS');
        } else {
        const checkLayout=async(minimum)=>{
            const sizes=await run(`(()=>{const grid=${rp('Views')},sidebar=grid.closest('.detail'), figures=[...grid.children].filter(n=>!n.hidden);
                return {cols:getComputedStyle(grid).gridTemplateColumns.split(' ').map(parseFloat),r:figures.map(n=>{const r=n.querySelector('canvas').getBoundingClientRect();return [r.width,r.x,r.y]}), overflow:sidebar.scrollWidth-sidebar.clientWidth,
                    room:document.getElementById('roomViewport').clientWidth}})()`);
            assert.equal(sizes.cols.length,2);assert(Math.abs(sizes.cols[0]-sizes.cols[1])<1);
            assert(sizes.r.every(([w],i)=>w>minimum&&sizes.r[i-i%2][2]===sizes.r[i][2]));
            assert(sizes.overflow<=1&&sizes.room>275,JSON.stringify(sizes));
        };
        const checkOutline=async(p)=>{
            const actual=await run(`[...${rp('Views')}.children].filter(n=>!n.hidden).map(n=>{const o=n.querySelector('.room-pixel-outline'),s=getComputedStyle(o);return [o.style.left,o.style.top,s.width,s.height,s.borderTopWidth]})`);
            assert(actual.length>=6&&actual.every(([x,y,w,h,b])=>x===`${(p%8)*12.5}%`&&y===`${(p>>3)*12.5}%`&&w===h&&parseFloat(b)>0),JSON.stringify(actual));
        };
        const labels=()=>run(`[...document.querySelectorAll('.room-pixel-height-labels span')].map(n=>n.textContent)`);
        const canvasRGB=(layer,p)=>run(`Array.from(document.querySelector('canvas[data-layer="${layer}"]').getContext('2d').getImageData(${p%8},${p>>3},1,1).data.slice(0,3))`);
        const chooseLayer=async(layer)=>{await run(`${rp('Layer')}.value=${JSON.stringify(layer)};${rp('Layer')}.onchange()`);await wait(`!${rp('Refresh')}.disabled`);};
        const dismissScroll=()=>run(`document.querySelector('.detail').scrollTop=0`);
        await checkLayout(165);await dismissScroll();await shot('-right');
        await call('Emulation.setDeviceMetricsOverride',{width:950,height:900,deviceScaleFactor:1,mobile:false});
        await checkLayout(150);
        await call('Emulation.setDeviceMetricsOverride',{width:1500,height:1000,deviceScaleFactor:1,mobile:false});
        await wait(`window.roomTileEditor.heightsReady`);
        assert.equal((await labels()).length,64);
        await click(...await point(2,3,'art'));await checkOutline(26);
        assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        await call('Input.dispatchKeyEvent',{type:'keyDown',key:'ArrowRight',code:'ArrowRight',windowsVirtualKeyCode:39});
        await checkOutline(27);
        assert.match(await read(),/canonical \(3, 3\)/);
        await click(...await point(4,2,'normal'));await checkOutline(20);
        assert.equal(await run(`${rp('Layer')}.value`),'normal');
        assert(!await run('window.roomTileEditor.pixelDraftsPending'),'first inactive click painted');
        await chooseLayer('height');await checkOutline(20);
        for(const [x,y,v] of [[1,2,-32768],[2,2,255],[3,2,32767]]){
            await value(String(v));await click(...await point(x,y));assert.equal((await labels())[y*8+x],String(v));
        }
        await button('Undo');assert.notEqual((await labels())[19],'32767');await button('Redo');assert.equal((await labels())[19],'32767');
        await click(...await point(3,2,'art'));assert.equal((await labels())[19],'32767');
        await dismissScroll();await shot('-draft-height');
        await run(`${rp('Value')}.focus();window.previousEditor=${rp('Views')};renderDetail()`);
        assert(await run(`document.activeElement===${rp('Value')} && window.previousEditor===${rp('Views')} && ${rp('Value')}.value==='32767'`));
        await button('Reset');assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const get=(x,y,layer,bg=1)=>{const c=art.cells[bg*4096+y*64+x];return fetch(url+'/api/room-pixels?'+new URLSearchParams({room:97,background:bg,x,y,tileID:c.tile_hash,word:c.word,snapshot_key:art.snapshot_key,layer})).then(r=>r.json());};
        for(const [x,y,flip] of [[1,1,0],[13,4,1],[5,15,2],[58,15,3]]) {
            await chooseLayer('height');await pick(x,y);
            const expected=(1*8+1)^((flip&1)?7:0)^((flip&2)?56:0);
            const normal=await get(x,y,'normal'),height=await get(x,y,'height');
            await click(...await point(1,1,'art'));await checkOutline(9);
            assert.equal((await labels())[9],height.options[0].samples?String(height.options[0].samples[expected]):'');
            await click(...await point(1,1,'normal'));await wait(`!${rp('Refresh')}.disabled`);
            const opted=normal.options[0];
            if(opted?.samples){
                const raw=opted.samples.slice(expected*3,expected*3+3), rgb=raw.map((n,i)=>i<2&&(flip&(1<<i))&&!opted.normal_ignore_transform?255-n:n);
                assert.deepEqual(await canvasRGB('normal',9),rgb);
                await run(`${rp('Orientation')}.value='canonical';${rp('Orientation')}.onchange()`);
                await checkOutline(expected);assert.deepEqual(await canvasRGB('normal',expected),raw);
                await run(`${rp('Orientation')}.value='placed';${rp('Orientation')}.onchange()`);
            }
        }
        await chooseLayer('height');await pick(30,6);
        await wait(`!document.querySelector('canvas[data-layer="doorframe"]').closest('figure').hidden`);
        await click(...await point(1,1,'doorframe'));await checkOutline(9);
        assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        await chooseLayer('height');
        // Force a real response to finish out of order despite the AbortSignal.
        await run(`{const real=window.fetch.bind(window);window.fetch=async(url,options)=>{
            if(String(url).startsWith('/api/room-pixels?')&&new URL(url,location.href).searchParams.get('x')==='12') {
                const response=await real(url,{...options,signal:undefined});await new Promise(ok=>{(pixelProbe.releases??=[]).push(ok);});return response;
            } return real(url,options);
        };}`);
        async function rawPick(x,y){const [a,b,w]=await run(`(()=>{const r=document.getElementById('roomCanvas').getBoundingClientRect();return [r.left+pixelProbe.draw[0],r.top+pixelProbe.draw[1],pixelProbe.draw[2]]})()`);await click(a+(x+.5)*w/64,b+(y+.5)*w/64);}
        await rawPick(12,4);await click(...await point(5,5,'art'));await checkOutline(45);
        await wait(`pixelProbe.releases?.length===6`);await pick(13,4);
        await run(`pixelProbe.releases.forEach(f=>f());`);await wait(`${rp('Placement')}.textContent.includes('(13, 4)')`);
        assert.equal((await labels())[1],String((await get(13,4,'height')).options[0].samples[6]));
        assert(!await run('window.roomTileEditor.pixelDraftsPending'));
        console.log('Right stable 2-column DOM, all six views + doorframe, all outlines, first-click activation, signed draft numbers, four orientations, async placement isolation: PASS');
        }
    } else if (mode==='variant') {
        await wait(`window.roomTileEditor?.heightsReady`);
        await pick(13,4);
        await run(`${rp('Layer')}.value='normal';${rp('Layer')}.onchange()`);
        await wait(`${rp('Source')}.options.length===2 && !${rp('Refresh')}.disabled`);
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const c=art.cells[4096+4*64+13], at={room:97,background:1,x:13,y:4,tileID:c.tile_hash,word:c.word,snapshot_key:art.snapshot_key};
        const get=(layer,guard=at)=>fetch(url+'/api/room-pixels?'+new URLSearchParams({...guard,layer})).then(r=>r.json());
        const before=await get('normal'), height=await get('height');
        assert.equal(before.active.scope,'default');
        assert.match(await run(`${rp('Source')}.options[0].textContent`),/active fallback/);
        assert.match(await run(`${rp('Source')}.options[1].textContent`),/missing.*initialize/);
        const savedDefault=before.options[0].samples.slice();
        assert.deepEqual(savedDefault.slice(3,6),[128,128,128]);
        // Edit an unrelated default sample first; the valid neutral is untouched.
        await click(...await point(1,1));
        await button('Save');await wait(`${status}.startsWith('Saved authored normal pixels')`);
        savedDefault.splice(42,3,127,128,255);
        assert.deepEqual((await get('normal')).options[0].samples,savedDefault);
        await run(`${rp('Source')}.value='1';${rp('Source')}.onchange()`);
        assert.match(await run(`${rp('Scope')}.textContent`),/missing variant; not yet active/);
        assert.match(await read(),/Stored normal \(canonical bytes\): missing/);
        await button('Init');await button('Undo');
        assert.doesNotMatch(await read(),/Draft normal/);
        await button('Redo');assert.match(await read(),/Draft normal \(canonical bytes\): \[128, 128, 255\]/);
        await click(...await point(1,1,'height'));
        assert.equal(await run(`${rp('Layer')}.value`),'height');
        assert.match(await run(`document.querySelector('canvas[data-layer="normal"]').closest('figure').innerText`),/missing.*initialize.*Draft/s);
        await click(...await point(1,1,'normal'));
        assert.equal(await run(`${rp('Source')}.value`),'1','normal source choice lost on layer switch');
        assert.match(await read(),/Draft normal \(canonical bytes\): \[128, 128, 255\]/);
        const n=s=>`document.getElementById('roomNormal${s}')`;
        await run(`${n('X')}.value='1';${n('Y')}.value='0';${n('Z')}.value='0';${n('Update')}.click()`);
        await click(...await point(1,1));
        assert.match(await read(),/Draft normal \(canonical bytes\): \[255, 128, 128\]/);
        assert.equal((await get('normal')).active.scope,'default','unsaved variant changed active fallback');
        await button('Save');await wait(`${status}.startsWith('Saved authored normal pixels')`);
        const stored=await get('normal');assert.equal(stored.active.flip,1);
        assert.deepEqual(stored.options[0].samples.slice(42,45),[255,128,128]);
        assert.deepEqual(stored.options[1].samples,savedDefault);
        assert.deepEqual((await get('height')).options[0].samples,height.options[0].samples);
        await run(`${rp('Layer')}.value='height';${rp('Layer')}.onchange()`);
        await pick(12,4);
        const unflipped={...at,x:12,word:art.cells[4096+4*64+12].word};
        const defaultHeight=await get('height',unflipped);
        assert.equal(defaultHeight.active.scope,'default');
        assert.match(await run(`${rp('Source')}.options[1].textContent`),/none .*missing/);
        await run(`${rp('Source')}.value='1';${rp('Source')}.onchange()`);
        await button('Init');await button('Undo');assert.match(await read(),/Stored local: missing/);
        await button('Redo');await value('-4');await click(...await point(1,1));
        await button('Save');await wait(`${status}.startsWith('Saved authored pixels')`);
        const activated=await get('height',unflipped);
        assert.equal(activated.active.flip,0);
        assert.deepEqual(activated.options[0].samples,Array.from({length:64},(_,i)=>i===9?-4:0));
        assert.deepEqual(activated.options[1].samples,defaultHeight.options[0].samples);
        assert.deepEqual((await get('height')).options[0].samples,height.options[0].samples);
        await run('window.__beforePixelReload=true');await call('Page.reload');
        await wait(`!window.__beforePixelReload && document.readyState==='complete' && window.roomTileEditor?.heightsReady`);
        const reloaded=await get('normal');
        assert.deepEqual(reloaded.active,stored.active);
        assert.deepEqual(reloaded.options,stored.options);
        assert.deepEqual(await get('height',unflipped),activated);
        console.log('Native neutral bytes preserved; missing H normal and unflipped height initialized/undone/redone/painted; activation and reload preserve shared and other variant data: PASS');
    } else if (mode==='normal') {
        await wait(`window.roomTileEditor?.heightsReady`);
        await pick(13,4);
        await run(`${rp('Layer')}.value='normal';${rp('Layer')}.onchange()`);
        await wait(`${rp('Source')}.options.length>0 && !${rp('Refresh')}.disabled`);
        const n=s=>`document.getElementById('roomNormal${s}')`;
        const xyz=()=>run(`[${['X','Y','Z'].map(c=>`Number(${n(c)}.value)`).join(',')}]`);
        const setXYZ=arr=>run(arr.map((v,i)=>`${n('XYZ'[i])}.value=${JSON.stringify(String(v))}`).join(';')+`;${n('Update')}.click()`);
        async function axis(dx,dy){return run(`(()=>{const n=${n('Axis')};n.scrollIntoView({block:'center'});const r=n.getBoundingClientRect();
            return [r.left+r.width*(88+${dx})/176,r.top+r.height*(70+${dy})/150]})()`);}
        async function dragAxis(dx,dy,mod,upMod=mod){
            await mouse('mousePressed',...await axis(0,0),mod);await mouse('mouseMoved',...await axis(dx,dy),mod);
            await mouse('mouseReleased',...await axis(dx,dy),upMod);
        }
        await setXYZ([.3,.4,.8660254]);
        const orig=await xyz();
        await click(...await axis(20,20),4); assert.deepEqual(await xyz(),orig,'Cmd click snapped');
        await mouse('mousePressed',...await axis(0,0),4);
        await mouse('mouseMoved',...await axis(0,18),4);
        await run(`${n('Axis')}.blur()`);await mouse('mouseReleased',...await axis(0,18),4);
        assert.deepEqual(await xyz(),orig,'blur did not cancel the unfinished brush gesture');
        await dragAxis(10,10,4,0); const tilted=await xyz();assert(tilted[2]<orig[2]&&Math.abs(tilted[0]/tilted[1]-.75)<1e-5);
        await dragAxis(12,-4,8); const lockX=await xyz();assert.equal(lockX[0],tilted[0]);assert(lockX[1]>tilted[1]);
        await dragAxis(-8,6,1); const lockY=await xyz();assert.equal(lockY[1],lockX[1]);assert(lockY[0]<lockX[0]);
        await dragAxis(7,8,9); assert.deepEqual(await xyz(),lockY);
        await run(`${n('LockY')}.click();${n('Back')}.click()`);
        await dragAxis(6,-8,0); const rear=await xyz(); assert.equal(rear[1],lockY[1]);assert(rear[2]<0);
        await run(`${n('LockY')}.click()`);
        await run(`${n('Tilt')}.click()`);
        await dragAxis(10,8,9);const fallbackTilt=await xyz();
        assert(Math.abs(fallbackTilt[2])<Math.abs(rear[2]) && Math.abs(fallbackTilt[0]/fallbackTilt[1]-rear[0]/rear[1])<1e-5);
        await run(`${n('Tilt')}.click()`);
        await setXYZ([0,0,0]);assert.match(await run(n('Message')+'.textContent'),/nonzero/);
        await setXYZ([1,0,0]); assert(!await run('window.roomTileEditor.pixelDraftsPending'),'brush gesture authored pixels');
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const c=art.cells[4096+4*64+13], at={room:97,background:1,x:13,y:4,tileID:c.tile_hash,word:c.word,snapshot_key:art.snapshot_key};
        const get=layer=>fetch(url+'/api/room-pixels?'+new URLSearchParams({...at,layer})).then(r=>r.json());
        const baseline=await get('normal'), heights=await get('height');
        assert.equal(baseline.active.scope,'default');assert.equal(heights.active.scope,'flip');
        if(!baseline.options[0].samples)await button('Init');
        await click(...await point(1,1));assert.match(await read(),/canonical \(6, 1\).*Draft normal \(canonical bytes\): \[0, 128, 128\]/);
        await button('Undo');assert.doesNotMatch(await read(),/Draft normal \(canonical bytes\): \[0, 128, 128\]/);
        await button('Redo');await button('Save');await wait(`${status}.startsWith('Saved authored normal pixels')`);
        assert.deepEqual((await get('normal')).options[0].samples.slice(42,45),[0,128,128]);
        assert.deepEqual((await get('height')).options[0].samples,heights.options[0].samples);
        assert.match(await run(`document.getElementById('roomStatus').textContent`),/Normals participate/);
        console.log('Actual axis mouse modifiers, fallback lock & Back, zero rejection, H normal painting/undo/save, height channel unchanged: PASS');
    } else if (mode==='channels') {
        await wait(`window.roomTileEditor?.heightsReady`);
        const art=await (await fetch(url+'/api/rooms/97/preview')).json();
        const sourceAt=(x,y,layer)=>{
            const c=art.cells[4096+y*64+x];
            return fetch(url+'/api/room-pixels?'+new URLSearchParams({room:97,background:1,x,y,
                tileID:c.tile_hash,word:c.word,snapshot_key:art.snapshot_key,layer})).then(r=>r.json());
        };
        const set=async(s,v)=>run(`${rp(s)}.value=${JSON.stringify(v)};${rp(s)}.dispatchEvent(new Event('input'));${rp(s)}.dispatchEvent(new Event('change'))`);
        async function layer(name,available=true){
            await run(`${rp('Layer')}.value=${JSON.stringify(name)};${rp('Layer')}.onchange()`);
            await wait(`${rp('Refresh')}.disabled===false && ${rp('Source')}.options.length${available?'>0':'===0'}`);
        }
        const waitSaved=()=>wait(`${status}.startsWith('Saved ') && !window.roomTileEditor.busy`);
        async function reset(){await button('RemoveLayer');await button('Undo');await button('Redo');await button('Save');await waitSaved();}
        const x=13,y=4, p=14;
        await pick(x,y);
        const heightBefore=(await sourceAt(x,y,'height')).options[0].samples;
        await layer('occlusion');
        const o=(await sourceAt(x,y,'occlusion')).options[0].samples;
        if(!o){assert.match(await read(),/implicit 255/);await button('Init');}
        await set('Byte','256');assert(await run(rp('Fill')+'.disabled'));
        await set('Byte','12');await click(...await point(1,1));assert.match(await read(),/canonical \(6, 1\).*Draft: 12/);
        await button('Undo');await button('Redo');await button('Dropper');await click(...await point(1,1));
        assert.equal(await run(rp('Byte')+'.value'),'12');await button('Fill');await button('Save');await waitSaved();
        assert.deepEqual((await sourceAt(x,y,'occlusion')).options[0].samples,Array(64).fill(12));
        await reset();assert.equal((await sourceAt(x,y,'occlusion')).options[0].samples,null);

        await run(`document.getElementById('roomCalculate').click()`);
        await wait(`window.roomTileEditor?.heightsReady`);
        await layer('material');const m=await sourceAt(x,y,'material'), chosen=m.materials.find(n=>n==='dungeon_floor');
        assert(chosen);if(!m.options[0].samples)await button('Init');
        await set('Material',chosen);
        assert.equal(await run(rp('Material')+'.value'),chosen,'material choice was not installed');
        assert.equal(await run(rp('Material')+'.disabled'),false);
        await click(...await point(1,1));assert.match(await read(),/Draft: dungeon_floor/);
        await button('Undo');await button('Redo');
        await button('Dropper');await click(...await point(1,1));assert.equal(await run(rp('Material')+'.value'),chosen);
        await button('Fill');await button('Save');await waitSaved();assert.deepEqual((await sourceAt(x,y,'material')).options[0].samples,Array(64).fill(chosen));
        assert(await run('window.roomTileEditor.heightsReady'),'material unnecessarily invalidated a current physical solve');
        await reset();assert.equal((await sourceAt(x,y,'material')).options[0].samples,null);

        await layer('emission');const e=(await sourceAt(x,y,'emission')).options[0].samples;
        if(!e)await button('Init');
        await set('Byte','20');await button('Fill');
        await set('EmissionMode','rgb');await set('EmissionColor','#112233');await click(...await point(1,1));
        assert.match(await read(),/intensity 20, custom RGB 17, 34, 51/);await button('Undo');await button('Redo');
        await button('Dropper');await click(...await point(1,1));assert.equal(await run(rp('EmissionColor')+'.value'),'#112233');
        await button('Save');await waitSaved();const emission=(await sourceAt(x,y,'emission')).options[0].samples;
        assert(await run('window.roomTileEditor.heightsReady'),'emission unnecessarily invalidated a current physical solve');
        assert.deepEqual(emission.slice(p*5,p*5+5),[17,34,51,20,1]);
        assert.deepEqual(emission.filter((_,i)=>i%5===3),Array(64).fill(20));
        await set('EmissionMode','art');await click(...await point(1,1));await button('Save');await waitSaved();
        assert.deepEqual((await sourceAt(x,y,'emission')).options[0].samples.slice(p*5,p*5+5),[17,34,51,20,0]);

        await wait(`document.querySelector('canvas[data-layer="doorframe"]').closest('figure').hidden`);
        assert(await run(`${rp('Layer')}.querySelector('[value="doorframe"]').hidden`));
        await layer('height');await pick(30,6);await layer('doorframe');
        const d=(await sourceAt(30,6,'doorframe')).options[0].samples;
        if(d)await reset();
        assert.match(await read(),/unknown \(no authored mask\)/);
        await button('Init');await button('Save');await waitSaved();
        assert.deepEqual((await sourceAt(30,6,'doorframe')).options[0].samples,Array(64).fill(false));
        await run(`${rp('Door')}.checked=true`);await click(...await point(1,1));
        await button('Undo');await button('Redo');await button('Dropper');await click(...await point(1,1));assert(await run(rp('Door')+'.checked'));
        await button('Fill');await button('Save');await waitSaved();
        assert.deepEqual((await sourceAt(30,6,'doorframe')).options[0].samples,Array(64).fill(true));
        await reset();assert.equal((await sourceAt(30,6,'doorframe')).options[0].samples,null);
        assert.deepEqual((await sourceAt(x,y,'height')).options[0].samples,heightBefore);
        await run('window.__beforePixelReload=true');await call('Page.reload');
        await wait(`!window.__beforePixelReload && document.readyState==='complete' && window.roomTileEditor?.heightsReady`);
        assert.deepEqual((await sourceAt(x,y,'emission')).options[0].samples.slice(p*5,p*5+5),[17,34,51,20,0]);
        assert.equal((await sourceAt(30,6,'doorframe')).options[0].samples,null);
        // Transparent artwork is still an editable canonical address. Draft
        // on a real zero-index texel, then reset without changing ROM art.
        const transparent=art.cells.find(c=>c.background===1&&c.x>3&&c.x<60&&c.y>4&&c.y<59&&
            art.assets[c.tile_hash].some(n=>!n)&&art.assets[c.tile_hash].some(n=>n));
        assert(transparent,'missing transparent fixture');
        await run(`window.pixelProbe={};const old=CanvasRenderingContext2D.prototype.drawImage;
            CanvasRenderingContext2D.prototype.drawImage=function(image,...args){
                if(this.canvas.id==='roomCanvas'&&image.width===512)pixelProbe.draw=args;
                return old.call(this,image,...args);
            };document.getElementById('roomFit').click()`);
        await pick(transparent.x,transparent.y);await layer('occlusion');
        if ((await sourceAt(transparent.x,transparent.y,'occlusion')).options[0].samples===null)await button('Init');
        const zp=art.assets[transparent.tile_hash].indexOf(0)^((transparent.word&0x4000)?7:0)^((transparent.word&0x8000)?56:0);
        await set('Byte','21');await click(...await point(zp%8,zp>>3));
        assert.match(await read(),/artwork index 0.*Draft: 21/);
        await button('Reset');
        console.log('Occlusion, material, emission, doorway masks: actual paint/fill/eyedropper/undo/save/reset and persisted readback PASS');
    } else if (mode==='progressive') {
        await wait('!!window.releaseProgressive');
        assert(await run('!window.roomTileEditor.heightsReady && document.getElementById("roomSet").disabled'),'authoring waited for solver or placement editing enabled early');
        assert.match(await read(),/Effective room height unavailable/);
        await run(`document.getElementById('roomNext').click()`);
        await run('releaseProgressive()');
        await wait(`window.roomTileEditor.room===98 && window.roomTileEditor.heightsReady`);
        console.log('native-authored lookup during progressive artwork; room switch cancels old solve: PASS');
    } else {
    await wait(`window.roomTileEditor?.heightsReady`);
    await pick(2,38);
    assert.match(await read(),/diagonal_band_continuation/);
    const generated=await info();
    assert.notDeepEqual(generated.options[0].samples, (await (await fetch(url+'/api/rooms/97')).json()).cells[4096+38*64+2].local_height);
    await pick(31,5); assert.match(await read(),/pixel-specific doorway base/);
    await pick(1,1);
    await value('-'); assert(await run(rp('Fill')+'.disabled'));
    await value('-32768');
    await mouse('mousePressed',...await point(1,2)); await mouse('mouseMoved',...await point(4,2)); await mouse('mouseReleased',...await point(4,2));
    assert.match(await read(),/canonical \(4, 2\).*Draft local: -32768/);
    assert(await run('pixelProbe.draftPaint'),'no live draft-local overlay');
    await button('Undo');assert.doesNotMatch(await read(),/Draft local/);
    await button('Redo');assert.match(await read(),/Draft local: -32768/);
    await button('Dropper');await click(...await point(2,2));assert.equal(await run(rp('Value')+'.value'),'-32768');
    assert.equal((await info()).revision,first.revision,'painting wrote without Save');
    await run(`document.getElementById('roomNext').click()`); await wait(`window.roomTileEditor.room===98 && window.roomTileEditor.heightsReady`);
    assert(await run('window.roomTileEditor.pixelDraftsPending'));
    await run(`document.getElementById('roomPrevious').click()`);await wait(`window.roomTileEditor.room===97 && window.roomTileEditor.heightsReady`);
    await pick(1,1); await button('Undo'); assert.doesNotMatch(await read(),/Draft local/); await button('Redo');
    await button('Save'); await wait(`${status}.startsWith('Saved authored pixels')`);
    const painted=(await info()).options[0].samples;
    assert.deepEqual(painted.slice(17,21),Array(4).fill(-32768));
    assert.deepEqual(painted.map((n,i)=>i>=17&&i<=20?first.options[0].samples[i]:n),first.options[0].samples);
    assert(await run(`!window.roomTileEditor.heightsReady && document.getElementById('roomSet').disabled && window.roomTileEditor.selection().length===1`));
    assert.match(await read(),/Effective room height unavailable/);

    const expected = [[13,4,1,'flip',14],[5,15,2,'context',49],[58,15,3,'default',54]];
    for(const [x,y,flip,scope,index] of expected) {
        await pick(x,y,2); // Focus only, retaining the previous placement in the multiselection.
        const before=await info();
        assert.equal(before.placement.word>>14,flip);assert.equal(before.active.scope,scope);
        if(!before.options[0].samples){
            assert(before.options.every(o=>o.target.scope==='context'),'missing context can switch to shared default');
            await button('Init');await button('Undo');assert.match(await read(),/Stored local: missing/);
            await button('Redo');
        }
        await value(flip===1?'255':flip===2?'-7':'32767');await click(...await point(1,1));
        if(flip===3){
            await run(`${rp('Orientation')}.value='canonical';${rp('Orientation')}.onchange()`);
            assert.match(await read(),/canonical \(6, 6\) · as placed \(1, 1\)/);
            assert.match(await read(),/Draft local: 32767/);
            await button('Save');await wait(`${status}.startsWith('Saved authored pixels')`);
            const afterFlip=before.options[0].samples.slice();afterFlip[index]=32767;
            assert.deepEqual((await info()).options[0].samples,afterFlip);
            await value('32767');await button('Fill');
            await run(`document.querySelector('[data-pixel-step="8"]').click()`);
            await run(`document.querySelector('[data-pixel-step="-8"]').click()`);
            await run(`document.querySelector('[data-pixel-step="-1"]').click()`);
            await run(`document.querySelector('[data-pixel-step="1"]').click()`);
        }
        await button('Save');await wait(`${status}.startsWith('Saved authored pixels')`);
        const samples=(await info()).options[0].samples;
        const original=before.options[0].samples??Array(64).fill(0);
        if(flip===3)assert.deepEqual(samples,Array(64).fill(32759));
        else {
            original[index]=flip===1?255:-7;
            assert.deepEqual(samples,original);
        }
    }
    // A pending, incomplete semantic transaction must not become a pixel
    // write. Completing it lets a single explicit pixel Save flush in order.
    await value('5');await button('Fill');
    const queued = await run(`(()=>{
        const t=meta.tiles.find(t=>!t.annotation),ids=[t.content_id];
        window.queueScope={ids,aliases:new Set(t.aliases),count:1,kind:'probe',key:JSON.stringify(ids)};
        return applyMetadataEdit(queueScope,'role','wall');
    })()`);
    assert(queued);
    await button('Save');await wait(`${status}.startsWith('Not saved; draft retained')`);
    assert.match(await run(status),/Complete or discard/);
    assert(await run('window.roomTileEditor.pixelDraftsPending'));
    await run(`applyMetadataEdit(queueScope,'normals',['north'])`);
    await button('Save');await wait(`${status}.startsWith('Saved authored pixels')`);
    assert(!await run('pendingId || window.roomTileEditor.pixelDraftsPending'));

    // An external atomic publisher is not silently merged or overwritten.
    await value('6');await button('Fill');
    fs.appendFileSync(disposableProfile,'\n# external edit from test\n');
    await button('Save');await wait(`${status}.startsWith('Not saved; draft retained')`);
    assert.match(fs.readFileSync(disposableProfile,'utf8'),/# external edit from test\n$/);
    assert(await run('window.roomTileEditor.pixelDraftsPending'));
    await button('Refresh');await wait(`${status}.includes('Latest authored source reviewed')`);
    await button('Reset');assert(!await run('window.roomTileEditor.pixelDraftsPending'));
    await run(`document.getElementById('roomCalculate').click()`);
    await wait(`window.roomTileEditor?.heightsReady`);
    // Explicitly reload the page and read back a persisted source, not the
    // in-memory save result. Verify no leave warning after all drafts resolve.
    const beforeReload=await run(`window.__beforePixelReload=true`);
    await call('Page.reload');
    await wait(`!window.__beforePixelReload && document.readyState==='complete' && window.roomTileEditor?.heightsReady`);
    assert(beforeReload && !await run('window.roomTileEditor?.pixelDraftsPending'));
    const finalProfile=await run(`fetch('/api/catalog').then(r=>r.json()).then(x=>x.profile_path)`);
    assert.equal(finalProfile,disposableProfile);
    const art=await (await fetch(url+'/api/rooms/97/preview')).json();
    const cell=art.cells[4096+15*64+58];
    const persisted=await (await fetch(url+'/api/room-pixels?'+new URLSearchParams({room:97,background:1,x:58,y:15,
        tileID:cell.tile_hash,word:cell.word,snapshot_key:art.snapshot_key}))).json();
    assert.deepEqual(persisted.options[0].samples,Array(64).fill(5));
    console.log(JSON.stringify({orientation:'all flips + canonical view', generated:generated.active, doorway:true,
        initial:painted.slice(17,21), brush:255, endpoint:32767, queueInterlock:true, externalConflict:'retained', reload:true}));
    }
    }
    assert.deepEqual(exceptions,[]);
} finally { ws.close(); await fetch(`${debugURL}/json/close/${tab.id}`,{signal:AbortSignal.timeout(3000)}).catch(()=>{}); }
