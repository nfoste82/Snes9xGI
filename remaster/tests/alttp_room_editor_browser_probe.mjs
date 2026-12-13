// Start a task-owned editor server and headless Chrome with --remote-debugging-port.
// The effective and mixed modes SAVE offsets; doorway also DELETES a group.
import fs from 'node:fs';
const [server,chrome,screenshot,mode,disposableProfile,baselineScript] = process.argv.slice(2);
if(['doorway','effective','mixed'].includes(mode) && !disposableProfile)throw Error('write-capable modes require the explicit path to a disposable server profile');
const tab = await (await fetch(`http://127.0.0.1:${chrome}/json/new?about:blank`,{method:'PUT'})).json();
const ws = new WebSocket(tab.webSocketDebuggerUrl);
const waiting = new Map(), exceptions = [];
let serial=0;
await new Promise(resolve=>ws.addEventListener('open',resolve,{once:true}));
ws.addEventListener('message',event=>{
    const response=JSON.parse(event.data);
    if(response.id){const [resolve,reject]=waiting.get(response.id);waiting.delete(response.id);response.error?reject(Error(JSON.stringify(response.error))):resolve(response.result);}
    else if(response.method==='Runtime.exceptionThrown')exceptions.push(response.params.exceptionDetails);
    else if(response.method==='Fetch.requestPaused')void call('Fetch.fulfillRequest',{
        requestId:response.params.requestId,responseCode:200,
        responseHeaders:[{name:'Content-Type',value:'application/javascript'}],body:fs.readFileSync(baselineScript).toString('base64')
    });
});
function call(method,params={}) {
    return new Promise((resolve,reject)=>{
        const id=++serial;waiting.set(id,[resolve,reject]);ws.send(JSON.stringify({id,method,params}));
    });
}
try {
    await call('Runtime.enable');await call('Page.enable');await call('Page.bringToFront');
    if(baselineScript)await call('Fetch.enable',{patterns:[{urlPattern:'*/rooms.js'}]});
    const loaded=new Promise(resolve=>{
        const listener=event=>{if(JSON.parse(event.data).method==='Page.loadEventFired'){ws.removeEventListener('message',listener);resolve();}};
        ws.addEventListener('message',listener);
    });
    await call('Page.navigate',{url:`http://127.0.0.1:${server}/`});await loaded;
    const result=await call('Runtime.evaluate',{awaitPromise:true,returnByValue:true,expression:`(async()=>{
        for(let i=0;typeof catalogReady==='undefined'&&i<100;i++)await new Promise(r=>setTimeout(r,25));
        // Observe the offscreen image actually consumed by the room canvas.
        let image, texts=[], rects=[];
        const proto=CanvasRenderingContext2D.prototype, originalText=proto.fillText, originalRect=proto.fillRect;
        proto.fillText=function(text,x,y){if(this.canvas.id==='roomCanvas')texts.push({text,x,y,color:this.fillStyle});return originalText.call(this,text,x,y);};
        proto.fillRect=function(x,y,w,h){if(this.canvas.id==='roomCanvas')rects.push({x,y,w,h,color:this.fillStyle});return originalRect.call(this,x,y,w,h);};
        const put=CanvasRenderingContext2D.prototype.putImageData;
        CanvasRenderingContext2D.prototype.putImageData=function (pixels,...args){
            if(pixels.width===512 && pixels.height===512)image=pixels;
            return put.call(this,pixels,...args);
        };
        const el=id=>document.getElementById(id);
        await catalogReady;
        const effectiveTest=${mode==='effective'};
        const mixedTest=${mode==='mixed'};
        const room=effectiveTest?98:97;
        await new Promise(resolve=>setTimeout(resolve,0));
        const rooms=[...document.querySelectorAll('header button')].find(b=>b.textContent==='Rooms');
        if(rooms&&!window.roomTileEditor.active)await rooms.onclick();
        if(el('roomChoice').value!==String(room)){
            el('roomChoice').value=String(room);el('roomChoice').onchange();
        }
        await new Promise((resolve,reject)=>{
            const t=setInterval(()=>{const s=el('roomStatus').textContent;
                if(s.startsWith('Calculated')){clearInterval(t);clearTimeout(timeout);resolve();}
                else if(/^(Room|Heights) unavailable/.test(s)){clearInterval(t);clearTimeout(timeout);reject(Error(s));}
            },100);
            const timeout=setTimeout(()=>{clearInterval(t);reject(Error('room load timed out: '+el('roomStatus').textContent));},30000);
        });
        el('roomLayer').value=effectiveTest||mixedTest?'0':'1';el('roomLayer').onchange();
        el('roomHeight').checked=true;el('roomOpacity').value='1';el('roomHeight').oninput();
        const response=await fetch('/api/rooms/'+room), report=await response.json();
        if(mixedTest){
            const assert=(ok,why)=>{if(!ok)throw Error(why);};
            assert(response.ok&&report.profile_path===${JSON.stringify(disposableProfile ? fs.realpathSync(disposableProfile) : null)},'expected disposable profile');
            const x=8,y=38,idx=y*64+x,c=report.cells[idx],normal=report.cells[14*64+18];
            assert(c.background===0&&c.x===x&&c.y===y&&c.word===34972&&c.tile_hash==='v1:4bpp:4952263cea5a838f'&&
                !c.hflip&&c.vflip&&c.base===0&&!c.authored_applied&&c.authored_offset===null&&!c.active_per_pixel&&
                c.local_source==='mixed_floor'&&c.visual_claim?.status==='Unsupported'&&c.visual_claim.publication==='unavailable',
                'expected nonconditional V-flipped mixed-floor fixture');
            assert(normal.word===4270&&normal.base===0&&normal.local_source==='authored_default'&&
                normal.authoring_issues.includes('partial_mixed_or_unsupported'), 'expected physical-only comparison with the same broad summary label');
            const canvas=el('roomCanvas'),offset=el('roomOffset'),bake=el('roomBake');
            canvas.setPointerCapture=()=>{};
            function pick(cx,cy,ctrlKey=false){
                el('roomFit').click();
                const box=canvas.getBoundingClientRect(),v=el('roomViewport').getBoundingClientRect();
                const size=Math.max(.1,Math.min(v.width,v.height)/512*.96)*8;
                const args={clientX:box.left+(v.width-64*size)/2+(cx+.5)*size,
                    clientY:box.top+(v.height-64*size)/2+(cy+.5)*size,pointerId:1,button:0,ctrlKey};
                canvas.dispatchEvent(new PointerEvent('pointerdown',args));canvas.dispatchEvent(new PointerEvent('pointerup',args));
            }
            const enter=()=>offset.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true,cancelable:true}));
            const type=value=>{offset.value=value;offset.dispatchEvent(new Event('input',{bubbles:true}));};
            const native=window.fetch.bind(window),writes=[],prompts=[];
            let permit=false,accept=false,last=null;
            window.confirm=text=>{prompts.push(text);return accept;};
            window.fetch=async(url,opt)=>{
                if(url!=='/api/room-offsets'||opt?.method!=='PUT')return native(url,opt);
                writes.push({revision:new Headers(opt.headers).get('If-Match'),body:JSON.parse(opt.body)});
                // Detect even a startup-code write attempt, without letting it mutate the fixture.
                if(!permit)return new Response(JSON.stringify({error:'unexpected offset write'}),{status:400});
                const saved=await native(url,opt);last=await saved.clone().json();return saved;
            };
            function wait(done,why){return new Promise((resolve,reject)=>{
                const t=setInterval(()=>{if(done()){clearInterval(t);clearTimeout(timeout);resolve();}},25);
                const timeout=setTimeout(()=>{clearInterval(t);reject(Error('timed out: '+why));},30000);
            });}
            const noWrites=(why)=>assert(!writes.length&&!prompts.length,why);
            pick(x,y);
            assert(offset.value===''&&bake.disabled&&!el('roomConditionalWarning').hidden&&!el('roomRemove').disabled,'mixed floor pin controls');
            const mixedWarning=()=>{const warning=el('roomTileHeightWarning');return warning&&!warning.hidden&&/mixed floor/i.test(warning.textContent);};
            await wait(mixedWarning,'nonconditional mixed floor warning');
            enter();await bake.onclick();await el('roomSet').onclick();noWrites('mixed floor automatic pin attempted');
            assert(c.offset_pin_guard==='mixed_floor'&&!normal.offset_pin_guard,'precise machine reason, not a blanket summary-label guard');
            pick(18,14);
            assert(offset.value==='0'&&!bake.disabled,'physical-only scalar must remain eligible for Bake');
            enter();await wait(()=>!window.roomTileEditor.writeBusy,'untouched scalar Enter');noWrites('untouched prefill must not save');
            pick(x,y);
            pick(18,14,true);
            assert(window.roomTileEditor.selection().length===2&&offset.value===''&&bake.disabled,'mixed and physical selection controls');
            await wait(()=>mixedWarning()&&el('roomTileHeightWarning').textContent.includes('1 of 2 selected'),'mixed-selection warning');
            enter();await bake.onclick();noWrites('mixed-selection automatic pin attempted');
            type('-8');el('roomSet').click();
            assert(writes.length===0&&prompts.length===1&&/whole-placement.*2 placements/i.test(prompts[0])&&/mixed floor/i.test(prompts[0]),'signed mixed-selection Save must confirm or cancel');
            pick(x,y);
            type('0');enter();
            assert(writes.length===0&&prompts.length===2&&/whole-placement.*1 placement/i.test(prompts[1])&&/mixed floor/i.test(prompts[1]),'explicit zero Enter must confirm or cancel');
            permit=accept=true;
            enter();await wait(()=>last&&!window.roomTileEditor.writeBusy,'explicit zero save');
            assert(writes.length===1&&prompts.length===3&&last.cells[idx].authored_applied&&last.cells[idx].authored_offset===0&&
                last.cells[idx].base===0&&last.cells[idx].offset_pin_guard==='mixed_floor','explicit zero must be stored; underlying mixed guard remains');
            const {revision,body}=writes[0];
            const entry=body.values[0];
            assert(revision===report.revision&&body.snapshot_key===report.snapshot_key&&body.room===97&&body.values.length===1&&
                entry.background===0&&entry.x===x&&entry.y===y&&entry.word===c.word&&entry.tile_hash===c.tile_hash&&
                entry.vflip===true&&entry.hflip===false&&entry.offset===0,'offset request must attest the exact occurrence');
            assert(offset.value===''&&bake.disabled&&!el('roomRemove').disabled,'underlying mixed floor still guards after pin; Clear available');
            const pinRevision=last.revision;
            el('roomRemove').click();await wait(()=>writes.length===2&&!window.roomTileEditor.writeBusy,'clear');
            assert(prompts.length===4&&writes[1].revision===pinRevision&&writes[1].body.values[0].offset===null&&
                JSON.stringify(last.cells[idx])===JSON.stringify(c),'Clear must restore the mixed calculated zero, not an authored zero');
            type('-8');el('roomSet').click();await wait(()=>writes.length===3&&!window.roomTileEditor.writeBusy,'explicit signed Save');
            assert(prompts.length===5&&/whole-placement.*1 placement/i.test(prompts[4])&&/mixed floor/i.test(prompts[4])&&
                last.cells[idx].authored_applied&&last.cells[idx].authored_offset===-8,'confirmed signed value must be stored');
            el('roomRemove').click();await wait(()=>writes.length===4&&!window.roomTileEditor.writeBusy,'clear signed pin');
            assert(prompts.length===6&&JSON.stringify(last.cells[idx])===JSON.stringify(c),'Clear must restore the mixed source after signed Save');
            return {placement:[x,y],guard:c.offset_pin_guard,writes:writes.length,prompts:prompts.length};
        }
        if(effectiveTest){
            const path=${JSON.stringify(disposableProfile ? fs.realpathSync(disposableProfile) : null)};
            const assert=(ok,why)=>{if(!ok)throw Error(why);};
            assert(response.ok&&report.profile_path===path,'expected disposable profile');
            const x=10,y=9,idx=y*64+x,c=report.cells[idx];
            assert(c.base===null&&c.status==='conflict','physical conflict must remain');
            const canvas=el('roomCanvas'), offset=el('roomOffset'), bake=el('roomBake');
            el('roomNumbers').checked=true;el('roomNumbers').oninput();
            await new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)));
            function center(cx,cy){
                const v=el('roomViewport').getBoundingClientRect(),size=Math.max(.1,Math.min(v.width,v.height)/512*.96)*8;
                return [(v.width-size*64)/2+(cx+.5)*size,(v.height-size*64)/2+(cy+.5)*size];
            }
            function label(cx,cy){
                texts=[];el('roomFit').click();const [u,v]=center(cx,cy);
                return texts.find(t=>Math.abs(t.x-u)<.01&&Math.abs(t.y-v)<.01)?.text;
            }
            const labels=[label(x,y),label(30,15)];
            if(${Boolean(baselineScript)}){
                assert(labels.every(l=>l==='?'),'expected physical-only browser baseline: '+labels);
                return {labels,physical:c.status};
            }
            assert(labels.join(',')==='8*,16*','conditional canvas labels: '+labels);
            assert(document.querySelector('.roomHeightSummary').textContent.includes('modeled if selected'),'summary lacks conditional claims');
            const span=el('roomHeightRange').textContent.match(/black (-?\\d+) → white (-?\\d+)/),min=Number(span[1]),max=Number(span[2]);
            const rgb=[];
            for(const [cx,cy,k,h] of [[10,9,0,15],[10,9,63,8],[30,15,0,23],[30,15,63,16]]){
                const at=((cy*8+(k>>3))*512+cx*8+(k%8))*4;
                const color=[...image.data.slice(at,at+3)];rgb.push(color);
                assert(color.every(v=>v===Math.round((h-min)/(max-min)*255)),'actual rendered shade at '+[cx,cy,k]+': '+color);
            }
            canvas.setPointerCapture=()=>{};
            function pick(cx,cy,ctrlKey=false){
                const [u,v]=center(cx,cy),box=canvas.getBoundingClientRect();
                const args={clientX:box.left+u,clientY:box.top+v,pointerId:1,button:0,ctrlKey};
                canvas.dispatchEvent(new PointerEvent('pointerdown',args));canvas.dispatchEvent(new PointerEvent('pointerup',args));
            }
            function wait(done,why){return new Promise((resolve,reject)=>{
                const t=setInterval(()=>{if(done()){clearInterval(t);clearTimeout(timeout);resolve();}},30);
                const timeout=setTimeout(()=>{clearInterval(t);reject(Error('timed out: '+why));},30000);
            });}
            const native=window.fetch.bind(window);let saves=0,pin=null;
            window.fetch=async(url,opt)=>{
                const res=await native(url,opt);
                if(url==='/api/room-offsets'&&opt?.method==='PUT'){saves++;pin=await res.clone().json();}
                return res;
            };
            pick(x,y);
            await wait(()=>document.body.textContent.includes('Modeled base 8 if selected'),'placement detail');
            await wait(()=>document.body.textContent.includes('effective final 15'),'pixel readout');
            assert(offset.value==='' && bake.disabled && !el('roomConditionalWarning').hidden,'conditional pin guards');
            assert(document.body.textContent.includes('physical base unknown (conflict)'),'readout omitted physical conflict');
            offset.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter'}));bake.click();
            assert(saves===0,'implicit pin');
            pick(30,15,true);assert(bake.disabled&&offset.value==='','mixed selection pin guards');pick(x,y);
            offset.value='0';offset.dispatchEvent(new Event('input',{bubbles:true}));let prompts=0;
            window.confirm=()=>{prompts++;return false;};el('roomSet').click();assert(saves===0&&prompts===1,'manual override did not honor cancellation');
            window.confirm=()=>true;el('roomSet').click();await wait(()=>saves===1&&!window.roomTileEditor.busy,'explicit pin');
            assert(pin.cells[idx].base===0&&pin.cells[idx].authored_applied&&pin.cells[idx].visual_claim?.publication!=='conditional','explicit zero precedence');
            assert(label(x,y)==='0','explicit zero canvas');
            const entry={background:0,x,y,offset:5,word:c.word,tile_hash:c.tile_hash,hflip:c.hflip,vflip:c.vflip};
            const put=(revision,snapshot_key,value)=>native('/api/room-offsets',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':revision},
                body:JSON.stringify({room,snapshot_key,values:[value]})});
            assert((await put(report.revision,report.snapshot_key,entry)).status===409,'old profile revision');
            assert((await put(pin.revision,'stale snapshot',entry)).status===409,'wrong snapshot identity');
            assert((await put(pin.revision,report.snapshot_key,{...entry,word:c.word^0x2000})).status===400,'same art on wrong PPU word');
            el('roomRemove').click();await wait(()=>saves===2&&!window.roomTileEditor.busy,'clear');
            assert(pin.cells[idx].visual_claim?.base===8&&label(x,y)==='8*','clear did not restore model');
            return {labels,rgb,saves,physical:c.status};
        }
        if(!response.ok || !report.rom_default_seed || report.boundary?.base!==48)throw Error('expected seeded room and boundary 48');
        const span=el('roomHeightRange').textContent.match(/black (-?\\d+) → white (-?\\d+)/);
        const min=Number(span[1]),max=Number(span[2]), samples=[];
        const checks=[[30,57,0,0,8],[30,57,0,7,15],[30,57,7,7,0],[0,1,0,0,48]];
        if(${JSON.stringify(mode ?? '')}==='diagonal') {
            for(const [y,base] of [[4,48],[5,40],[6,32],[7,24],[41,0],[42,8],[43,16],[44,24],[45,32],[46,40],[47,48]]) {
                const c=report.cells[4096+y*64+11];
                if(c.base!==base)throw Error('unexpected diagonal base '+JSON.stringify({y,base,actual:c.base}));
            }
            for(const y of [42,43,44])if(report.cells[y*64+11].base!==null)throw Error('BG1 diagonal borrowed BG2 base');
            checks.push([11,4,0,0,48],[11,4,7,7,41],[11,6,0,0,39],[11,46,0,0,40],
                [11,46,0,7,47],[11,47,7,0,41]);
        }
        if(${JSON.stringify(mode ?? '')}==='doorway' && !${Boolean(baselineScript)}) {
            checks.push([2,38,0,0,48],[2,38,7,0,41], [7,38,0,0,8],[7,38,0,7,15]);
            checks.push([2,13,0,0,48],[2,13,7,7,41],[61,13,7,0,48],[61,13,0,7,41]);
        }
        for(const [x,y,localX,localY,height] of checks) {
            const at=((y*8+localY)*512+x*8+localX)*4;
            const rgb=[...image.data.slice(at,at+3)], expected=Math.round((height-min)/(max-min)*255);
            if(rgb.some(v=>v!==expected))throw Error('unexpected rendered sample '+JSON.stringify({x,y,localX,localY,height,rgb,expected}));
            samples.push({x,y,localX,localY,height,rgb});
        }
        if(${JSON.stringify(mode ?? '')}==='doorway') {
            const assert=(ok,message)=>{if(!ok)throw Error(message);};
            assert(report.profile_path===${JSON.stringify(disposableProfile ? fs.realpathSync(disposableProfile) : null)},'server is not using the specified disposable profile');
            const canvas=el('roomCanvas'), ctx=canvas.getContext('2d');
            // A persisted Numbers preference may change initial layout. Fit after
            // the settled viewport is available, not during the loading status.
            el('roomNumbers').checked=true;el('roomNumbers').oninput();
            await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));
            texts=[];rects=[];
            el('roomFit').click();
            const center=(x,y)=>{
                const viewport=el('roomViewport').getBoundingClientRect();
                const size=Math.max(.1,Math.min(viewport.width,viewport.height)/512*.96)*8;
                return [(viewport.width-size*64)/2+(x+.5)*size,(viewport.height-size*64)/2+(y+.5)*size,size];
            };
            const labels=[];
            function label(x,y,text,underline,color='#aaaaaa'){
                const [cx,cy,size]=center(x,y), row=texts.find(r=>Math.abs(r.x-cx)<.01&&Math.abs(r.y-cy)<.01);
                assert(row?.text===text && row.color===color,'canvas text/color: '+JSON.stringify({x,y,text,row}));
                const line=rects.find(r=>r.color===color && Math.abs(r.x+r.w/2-cx)<.01 && r.y>cy && r.y<cy+size/2);
                assert(!!line===underline,'canvas underline: '+JSON.stringify({x,y,text,line}));
                if(line){
                    const rgb=[...ctx.getImageData(Math.floor(cx),Math.floor(line.y+line.h/2),1,1).data];
                    assert(rgb[0]===rgb[1] && rgb[1]===rgb[2] && rgb[0]>45,'visible gray underline: '+rgb);
                    labels.push({...row,underline,width:line.w,pixel:rgb});
                }else labels.push({...row,underline});
            }
            const native=window.fetch.bind(window), location={background:1,x:30,y:57};
            const idx=4096+57*64+30, original=report.cells[idx];
            const offset=el('roomOffset'), bake=el('roomBake');
            canvas.setPointerCapture=()=>{}; // Synthetic pointer events still drive the production selection handlers.
            function pick(x,y,ctrlKey=false){
                const [cx,cy]=center(x,y);
                const box=canvas.getBoundingClientRect();
                const args={clientX:box.left+cx,clientY:box.top+cy,pointerId:1,button:0,ctrlKey};
                canvas.dispatchEvent(new PointerEvent('pointerdown',args));
                canvas.dispatchEvent(new PointerEvent('pointerup',args));
            }
            const nextRoom=async()=>{
                el('roomCalculate').click();
                await waitingFor(()=>!window.roomTileEditor.busy,'calculation');
                assert(el('roomStatus').textContent.startsWith('Calculated'),'room reload status');
                el('roomFit').click();
            };
            function waitingFor(done,what){return new Promise((resolve,reject)=>{
                const timeout=setTimeout(()=>{clearInterval(t);reject(Error('timed out: '+what));},30000);
                const t=setInterval(()=>{if(done()){clearInterval(t);clearTimeout(timeout);resolve();}},25);
            });}
            if(${Boolean(baselineScript)}){
                pick(30,57);
                const [cx,cy]=center(30,57), row=texts.find(r=>Math.abs(r.x-cx)<.01&&Math.abs(r.y-cy)<.01);
                assert(row?.text==='8' && offset.value==='8','baseline split text/input: '+JSON.stringify({canvas:row?.text,legacyPxLabels:texts.filter(r=>r.text==='px').length,input:offset.value}));
                throw Error('baseline mode is read-only');
            }
            label(7,31,'0',true);label(30,56,'0',true);label(30,57,'8',true);
            label(2,38,'48',false);label(7,38,'8',false);label(8,38,'0',false);label(9,38,'0',false);
            for(const x of [2,61])label(x,13,'48',false);
            for(const x of [3,60])label(x,13,'40',false);
            for(const x of [4,59])label(x,13,'32',false);
            for(const y of [15,16,17,18]){label(2,y,'40',false,'#66ffff');label(4,y,'24',true);}
            for(const y of [15,18])label(3,y,'32',false,'#66ffff');
            for(const y of [16,17])label(3,y,'0',false);
            let saves=0, confirmations=0;
            window.confirm=()=>{++confirmations;return true;};
            const saved=async(action)=>{
                texts=[];rects=[];action();
                await waitingFor(()=>!window.roomTileEditor.busy,'offset save');
                assert(el('roomStatus').textContent.startsWith('Saved '),el('roomStatus').textContent);
                const current=await (await native('/api/rooms/97')).json();
                texts=[];rects=[];el('roomFit').click();
                return current;
            };
            const assertPin=(current,value)=>{
                const c=current.cells[idx];
                assert(c.authored_applied && c.authored_offset===value && c.base===value && !c.active_per_pixel &&
                    c.display_edit_reference===value && c.calculated_display_edit_reference===8 && c.calculated_base===null &&
                    !('pixel_effective_height' in c) && JSON.stringify(c.local_height)===JSON.stringify(original.local_height),'whole-tile pin');
                assert(current.cells.every((v,i)=>i===idx||JSON.stringify(v)===JSON.stringify(report.cells[i])),'pin changed nonselected placements');
                label(30,57,String(value),false,'#66ffff');
                const [,lo,hi]=el('roomHeightRange').textContent.match(/black (-?\\d+) → white (-?\\d+)/);
                // The lower-right opening sample now follows the same pin + local relief as the frame.
                for(const [x,y,k] of [[0,7,0],[7,7,7]]){
                    const expected=Math.round((value+c.local_height[k]-Number(lo))/(hi-lo)*255);
                    const i=4*((57*8+y)*512+30*8+x), gray=image.data[i];
                    assert(gray===expected,'pinned canvas shading: '+JSON.stringify({value,x,y,expected,gray}));
                }
            };
            const assertClear=current=>{
                assert(JSON.stringify(current.cells)===JSON.stringify(report.cells),'clear failed to restore original cells');
                label(30,57,'8',true);
            };
            window.fetch=async (url,options)=>{
                if((url.startsWith('/api/room-height-jobs/')&&url.endsWith('/run')) || url==='/api/rooms/97'){
                    const synthetic=JSON.parse(JSON.stringify(report));
                    Object.assign(synthetic.cells[idx],{display_edit_reference:null,display_edit_reference_source:'unknown',status:'conflict',visual_claim:null});
                    Object.assign(synthetic.cells[4096+56*64+30],{display_edit_reference:-16,visual_claim:null});
                    if(url!=='/api/rooms/97')await native(url,options); // Consume the reserved job.
                    return new Response(JSON.stringify(synthetic));
                }
                if(url==='/api/room-offsets')++saves;
                return native(url,options);
            };
            texts=[];rects=[];await nextRoom();
            label(30,56,'-16',true);label(30,57,'?',true);
            pick(30,56);assert(offset.value==='','split reference must not prefill');
            pick(30,57);assert(offset.value==='' && bake.disabled,'unknown split must clear stale input');
            window.fetch=(url,options)=>{if(url==='/api/room-offsets')++saves;return native(url,options);};
            await nextRoom();
            pick(30,57);
            await waitingFor(()=>document.body.textContent.includes('Physical diagnostic: 8 (doorway frame reference; not a uniform base)'), 'detail');
            assert(offset.value==='' && bake.disabled && !el('roomSplitWarning').hidden && el('roomSplitWarning').textContent.includes('entire selected tile'),'split control state');
            assert(document.body.textContent.includes('plane 0, frame 8, opening 0'),'doorway detail');
            pick(11,4,true);
            assert(bake.disabled && offset.value==='','mixed selection controls');
            await bake.onclick();assert(saves===0,'mixed Bake must not send a write');
            pick(30,57);
            const type=value=>{offset.value=value;offset.dispatchEvent(new Event('input',{bubbles:true}));};
            type('-16');
            let current=await saved(()=>el('roomSet').click());assertPin(current,-16);
            assert(confirmations===1,'explicit split pin must confirm');
            const body={room:97,values:[{...location,tile_hash:original.tile_hash,hflip:original.hflip,vflip:original.vflip,offset:3}]};
            const putOffset=(revision,payload)=>native('/api/room-offsets',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':revision},body:JSON.stringify(payload)});
            const conflict=await putOffset(report.revision,body);
            assert(conflict.status===409,'stale revision was not rejected: '+conflict.status);
            for(const stale of [{hflip:!original.hflip},{tile_hash:'v1:4bpp:0000000000000001'}]){
                const rejected=await putOffset(current.revision,{...body,values:[{...body.values[0],...stale}]});
                assert(rejected.status===400,'stale identity not rejected: '+rejected.status);
            }
            assert((await (await native('/api/rooms/97')).json()).revision===current.revision,'rejected write changed revision');
            assertClear(await saved(()=>el('roomRemove').click()));
            type('0');current=await saved(()=>el('roomSet').click());assertPin(current,0);
            assertClear(await saved(()=>el('roomRemove').click()));
            const enter=()=>offset.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true,cancelable:true}));
            type('8');current=await saved(enter);assertPin(current,8); // Same frame number, explicitly entered.
            assertClear(await saved(()=>el('roomRemove').click()));
            pick(30,56);assert(offset.value==='','frame zero must not prefill');type('0');
            current=await saved(enter);
            assert(current.cells[4096+56*64+30].authored_applied && current.cells[4096+56*64+30].base===0,'same-value zero Enter');
            assertClear(await saved(()=>el('roomRemove').click()));
            pick(11,4);assert(offset.value==='48' && !bake.disabled,'diagonal Bake controls');
            const diagonalIdx=4096+4*64+11, diagonal=report.cells[diagonalIdx];
            current=await saved(()=>bake.click());
            const baked=current.cells[diagonalIdx];
            assert(baked.authored_applied && baked.base===48-diagonal.diagonal_band_phase && baked.base===24 &&
                baked.local_height.every((h,k)=>h+baked.base===diagonal.local_height[k]+48),'diagonal Bake conservation');
            assertClear(await saved(()=>el('roomRemove').click()));
            pick(2,38);assert(offset.value==='48' && !bake.disabled,'interrupted diagonal Bake controls');
            const interruptedIdx=4096+38*64+2, interrupted=report.cells[interruptedIdx];
            current=await saved(()=>bake.click());
            const interruptedPin=current.cells[interruptedIdx];
            assert(interruptedPin.authored_applied && interruptedPin.base===0 && interruptedPin.local_height.every(
                (h,k)=>h===interrupted.local_height[k]+48),'interrupted diagonal Bake conservation');
            assertClear(await saved(()=>el('roomRemove').click()));
            for(const x of [2,61]) {
                pick(x,13);assert(offset.value==='48' && !bake.disabled,'northern Bake controls');
                const northIdx=4096+13*64+x, north=report.cells[northIdx];
                current=await saved(()=>bake.click());
                const pinned=current.cells[northIdx];
                assert(pinned.authored_applied && pinned.base===24 && pinned.local_height.every(
                    (h,k)=>h+24===north.local_height[k]+48),'northern Bake inversion');
                label(x,13,'24',false,'#66ffff');
                assertClear(await saved(()=>el('roomRemove').click()));
                label(x,13,'48',false);
            }
            await native('/api/rooms/97');
            const group=el('roomObstacleGroups'), del=el('roomObstacleDelete');
            group.value='Large_Pot';group.dispatchEvent(new Event('change'));
            assert(!del.disabled,'saved obstacle group missing');
            window.confirm=()=>false;
            await del.onclick();assert(group.value==='Large_Pot','cancel changed saved group');
            window.confirm=()=>true;
            await del.onclick();
            const result=await (await native('/api/rooms/97')).json();
            assert(!result.obstacle_groups.some(g=>g.name==='Large_Pot') && result.revision!==current.revision,'existing Delete confirmation did not apply');
            pick(30,57);
            await waitingFor(()=>document.body.textContent.includes('Physical diagnostic: 8 (doorway frame reference; not a uniform base)'), 'screenshot detail');
            return {samples,labels,saves,confirmations,passed:'real Save/Clear, same-number Enter, stale guards, mixed selection, diagonal Bake, obstacle delete cancel/confirm'};
        }
        return {status:el('roomStatus').textContent,min,max,samples};
    })()`});
    if(result.exceptionDetails || exceptions.length)throw Error(JSON.stringify({result,exceptions}));
    const png=await call('Page.captureScreenshot',{format:'png'});
    fs.writeFileSync(screenshot,Buffer.from(png.data,'base64'));
    console.log(JSON.stringify(result.result.value,null,2));
} finally {ws.close();}
