// Focused real-browser regression. Run against a task-owned atlas server with
// disposable profile/annotation copies; this probe writes semantic metadata.
// Node 22+: node probe_tile_metadata_browser.js CDP_PORT ATLAS_PORT grid|rooms|world|race|mixed|room-stale
const assert = require('node:assert/strict');
const [cdpPort, atlasPort, mode = 'grid'] = process.argv.slice(2);
if (!cdpPort || !atlasPort || atlasPort === '8765') throw Error('Pass a disposable atlas port (not 8765) and Chrome debugger port');
const base = `http://127.0.0.1:${atlasPort}`;
const pause = ms => new Promise(resolve => setTimeout(resolve, ms));
async function main() {
    const target = await fetch(`http://127.0.0.1:${cdpPort}/json/new?about:blank`, {method:'PUT'}).then(r=>r.json());
    const ws = new WebSocket(target.webSocketDebuggerUrl), calls = new Map();
    let serial = 0;
    ws.onmessage = e => { const {id,result,error} = JSON.parse(e.data); if (calls.has(id)) { calls.get(id)(result ?? {error}); calls.delete(id); } };
    await new Promise(resolve=>ws.onopen=resolve);
    const call = (method,params = {}) => new Promise(resolve=>{ const id=++serial; calls.set(id,resolve); ws.send(JSON.stringify({id,method,params})); });
    async function evalJS(expression) {
        const reply=await call('Runtime.evaluate',{expression,awaitPromise:true,returnByValue:true});
        if(reply.exceptionDetails || reply.error) throw Error(reply.exceptionDetails?.exception?.description || JSON.stringify(reply));
        return reply.result.value;
    }
    async function until(expression) {
        for(let i=0;i<350;i++){const result=await evalJS(expression);if(result)return result;await pause(100);}
        throw Error('Timed out: '+expression);
    }
    async function click(x,y,modifiers=0) {
        for(const type of ['mousePressed','mouseReleased']) await call('Input.dispatchMouseEvent',{type,x,y,button:'left',clickCount:1,modifiers});
    }
    try {
        await call('Page.enable');
        await call('Page.addScriptToEvaluateOnNewDocument',{source:`
            try {
                localStorage.removeItem('alttp-tile-semantic-workspace-v1');
                localStorage.removeItem('alttp-map-room-editor-rooms-v1');
            } catch {}
            window.probeWrites=[];
            const realFetch=fetch;
            window.fetch=async (...args)=>{
                const [url,opts]=args;
                if(window.probeHoldRoom&&String(url).endsWith('/run'))await new Promise(resolve=>window.probeReleaseRoom=resolve);
                const delayed=opts?.method==='PUT'&&window.probeHold;
                if(delayed)window.probeHold=false;
                const fail=opts?.method==='PUT'&&window.probeFail;
                if(fail)window.probeFail=false;
                const response=fail?new Response(JSON.stringify({error:'probe transient failure'}),{status:503}):await realFetch(...args);
                if(opts?.method==='PUT')probeWrites.push({url,status:response.status,body:JSON.parse(opts.body)});
                if(delayed)await new Promise(resolve=>window.probeRelease=resolve);
                if(String(url).endsWith('/run')&&response.ok)window.probeRoom=await response.clone().json();
                return response;
            };`});
        await call('Page.navigate',{url:base});
        await until('typeof tiles!=="undefined" && tiles.length && window.roomTileEditor && window.experimentalHeightUI');
        let picks;
        if(mode==='rooms' || mode==='room-stale') {
            await evalJS('window.probeHoldRoom=true');
            await evalJS(`[...document.querySelectorAll('header button')].find(b=>b.textContent==='Rooms').click()`);
            await until('window.probeReleaseRoom && true');
            assert.equal(await evalJS('window.roomTileEditor.heightsReady'),false);
            assert.equal(await evalJS(`!!detail.querySelector('.sharedMetadata')`),false);
            await evalJS('probeReleaseRoom()');
            await until('window.roomTileEditor.heightsReady');
            await evalJS(`document.getElementById('roomLayer').value='1';document.getElementById('roomLayer').onchange();document.getElementById('roomFit').click()`);
            picks=await evalJS(`(()=>{const r=document.getElementById('roomCanvas').getBoundingClientRect(),s=Math.max(.1,Math.min(r.width,r.height)/512*.96);
                const used=new Set(), rows=[];let repeat;
                for(const c of probeRoom.cells){const t=byId.get(c.tile_hash);
                    if(c.background!==1||!t||!complete(t.annotation||{role:'unknown',normals:[]}))continue;
                    const row={id:t.content_id,x:r.left+(r.width-512*s)/2+(c.x+.5)*8*s,y:r.top+(r.height-512*s)/2+(c.y+.5)*8*s};
                    if(rows[1]?.id===row.id)repeat??=row;
                    if(rows.length<3&&!used.has(t.aliases[0])){used.add(t.aliases[0]); rows.push(row);}
                    if(rows.length===3&&repeat)return [...rows,repeat];
                }
                return rows;
            })()`);
            await click(picks[0].x,picks[0].y);
            await until(`detailData && selected===${JSON.stringify(picks[0].id)}`);
            await click(picks[1].x,picks[1].y,2);
            if(picks[3]) {
                await click(picks[3].x,picks[3].y,2);
                await until('window.roomTileEditor.selection().length===3');
            }
        } else if (mode==='world') {
            await evalJS('switcher.click()');
            await until('worldGrid && worldImage');
            picks=await evalJS(`(()=>{const rows=[],used=new Set();for(let y=0;y<512;y++)for(let x=0;x<512;x++){
                const key=worldManifest.content_ids[worldRecord(x,y).id], t=worldTarget(key);
                if(!t||used.has(t.aliases[0])||!complete(t.annotation||{role:'unknown',normals:[]}))continue;
                used.add(t.aliases[0]);rows.push({id:t.content_id,x,y});if(rows.length===3)return rows;
            }})()`);
            await evalJS(`(async()=>{await selectWorldLocations([${JSON.stringify(picks[0])}],{});
                await selectWorldLocations([${JSON.stringify(picks[1])}],{metaKey:true});})()`);
        } else {
            picks=await evalJS(`(()=>{const used=new Set(),rows=[];for(const b of grid.querySelectorAll('.tile')){const t=byId.get(b.querySelector('.id').textContent);
                if(used.has(t.aliases[0])||!complete(t.annotation||{role:'unknown',normals:[]}))continue;
                used.add(t.aliases[0]);rows.push({id:t.content_id});if(rows.length===3)return rows;
            }})()`);
            await evalJS(`grid.querySelectorAll('.tile')[Array.from(grid.querySelectorAll('.id')).findIndex(x=>x.textContent===${JSON.stringify(picks[0].id)})].click()`);
            await until(`detailData && selected===${JSON.stringify(picks[0].id)}`);
            await evalJS(`[...grid.querySelectorAll('.tile')].find(b=>b.querySelector('.id').textContent===${JSON.stringify(picks[1].id)}).dispatchEvent(new MouseEvent('click',{ctrlKey:true}))`);
        }
        await until(`detailData && selected===${JSON.stringify(picks[1].id)} && detail.querySelector('textarea')`);
        const ids=picks.slice(0,3).map(x=>x.id);
        if (mode==='room-stale') {
            const old=await evalJS('probeRoom.revision');
            const selection=await evalJS('window.roomTileEditor.selection()');
            async function note(value) {
                await evalJS(`(()=>{const e=detail.querySelector('textarea');e.value=${JSON.stringify(value)};e.dispatchEvent(new Event('input'));})()`);
            }
            await note('stale-room-first-edit');
            await until('probeWrites.length===1 && !pendingId');
            const stale=await evalJS(`({ready:window.roomTileEditor.heightsReady,disabled:document.getElementById('roomSet').disabled,
                numbers:document.getElementById('roomNumbers').disabled,status:document.getElementById('roomStatus').textContent,
                revision:meta.revision,selection:window.roomTileEditor.selection()})`);
            console.log(JSON.stringify({phase:'stale',old,stale}));
            assert.equal(stale.ready,false); assert.equal(stale.disabled,true); assert.equal(stale.numbers,true);
            assert.match(stale.status,/stale/i); assert.notEqual(stale.revision,old);
            assert.deepEqual(stale.selection,selection);
            await note('stale-room-second-edit');
            await until('probeWrites.length===2 && !pendingId');
            await evalJS(`window.probeHoldRoom=false;document.getElementById('roomCalculate').click()`);
            await until('window.roomTileEditor.heightsReady && probeRoom.revision===meta.revision');
            assert.deepEqual(await evalJS('window.roomTileEditor.selection()'),selection);
            assert.equal(await evalJS(`document.getElementById('roomSet').disabled`),false);
            console.log(JSON.stringify({phase:'recalculated',revision:await evalJS('probeRoom.revision'),writes:await evalJS('probeWrites')}));

            // A save dispatched from Grid can return after the cached Rooms tab
            // was shown again. It must invalidate that calculation as well.
            const roomTab=()=>evalJS(`[...document.querySelectorAll('header button')].filter(b=>['Rooms','Tile grid'].includes(b.textContent)).at(-1).click()`);
            await roomTab(); await until('!window.roomTileEditor.active');
            await evalJS(`grid.querySelector('.tile').click()`);
            await until('!!detail.querySelector("textarea")');
            await evalJS('window.probeHold=true');
            await note('metadata from grid');
            await until('window.probeRelease && probeWrites.length===3');
            await roomTab(); await until('window.roomTileEditor.active && window.roomTileEditor.heightsReady');
            await evalJS('probeRelease()'); await until('!pendingId');
            assert.equal(await evalJS('window.roomTileEditor.heightsReady'),false);
            assert.match(await evalJS(`document.getElementById('roomStatus').textContent`),/stale/i);
            assert.deepEqual(await evalJS('window.roomTileEditor.selection()'),selection);
            console.log(JSON.stringify({phase:'cross-tab stale',revision:await evalJS('meta.revision')}));
            return;
        }
        if (mode==='mixed') {
            const catalog=await fetch(`${base}/api/catalog`).then(r=>r.json());
            const seed=async (index,normals,note,context_dependent,revision)=>{
                const response=await fetch(`${base}/api/annotations`,{method:'PUT',headers:{'If-Match':revision,'Content-Type':'application/json'},
                    body:JSON.stringify({content_ids:[ids[index]],edits:{role:'wall',normals,note,context_dependent}})});
                const result=await response.json(); assert.equal(response.status,200,JSON.stringify(result)); return result.revision;
            };
            const revision=await seed(0,['north'],'north-facing note',false,catalog.revision);
            await seed(1,['east'],'east-facing note',true,revision);
            await call('Page.navigate',{url:base});
            await until('typeof tiles!=="undefined" && tiles.length && window.experimentalHeightUI');
            for (let i=0;i<2;i++) {
                await evalJS(`[...grid.querySelectorAll('.tile')].find(b=>b.querySelector('.id').textContent===${JSON.stringify(ids[i])}).dispatchEvent(new MouseEvent('click',{ctrlKey:${i===1}}))`);
                await until(`detailData && selected===${JSON.stringify(ids[i])} && detail.querySelector('textarea')`);
            }
            assert.match(await evalJS('detail.querySelector("textarea").placeholder'),/Mixed/);
            assert.equal(await evalJS('detail.querySelector(".context input").indeterminate'),true);
            assert.match(await evalJS('detail.querySelector(".normalBox").textContent'),/Mixed/);
            await evalJS('detail.querySelector(".context input").click()');
            await until('probeWrites.length===1 && !pendingId');
            const final=await fetch(`${base}/api/catalog`).then(r=>r.json());
            const annotations=ids.slice(0,2).map(id=>final.tiles.find(t=>t.content_id===id).annotation);
            assert.deepEqual(annotations,[
                {role:'wall',normals:['north'],context_dependent:true,note:'north-facing note'},
                {role:'wall',normals:['east'],context_dependent:true,note:'east-facing note'}]);
            await evalJS(`[...grid.querySelectorAll('.tile')].find(b=>b.querySelector('.id').textContent===${JSON.stringify(ids[1])}).dispatchEvent(new MouseEvent('click',{ctrlKey:true}))`);
            await until(`detailData && selected===${JSON.stringify(ids[0])} && detail.querySelector('textarea')`);
            assert.equal(await evalJS('detail.querySelector("textarea").value'),'north-facing note');
            console.log(JSON.stringify({mode,ids,annotations,writes:await evalJS('probeWrites')}));
            return;
        }
        if (mode==='race') {
            const role=(label, container='detail')=>evalJS(`[...${container}.querySelectorAll('.roleButtons button')].find(b=>b.textContent===${JSON.stringify(label)}).click()`);
            const note=value=>evalJS(`(()=>{const input=detail.querySelector('textarea');input.value=${JSON.stringify(value)};input.dispatchEvent(new Event('input'));})()`);
            const gridPick=(n,plus=false)=>evalJS(`[...grid.querySelectorAll('.tile')].find(b=>b.querySelector('.id').textContent===${JSON.stringify(ids[n])}).dispatchEvent(new MouseEvent('click',{ctrlKey:${plus}}))`);
            const ready=n=>until(`detailData && selected===${JSON.stringify(ids[n])} && detail.querySelector('textarea')`);
            const review=()=>evalJS(`metadataStatus.querySelector('button').click()`);
            const label=(text)=>evalJS(`[...metadataDialog.querySelectorAll('button')].find(b=>b.textContent===${JSON.stringify(text)}).click()`);
            await role('Doorway');
            await pause(500);
            assert.equal(await evalJS('probeWrites.length'),0,'incomplete role is not persisted');
            await gridPick(2); await ready(2);
            await review();
            await evalJS(`[...metadataDialog.querySelectorAll('.normalButtons button')].find(b=>b.textContent==='N').click()`);
            await until('probeWrites.length===1 && !pendingId');
            let writes=await evalJS('probeWrites');
            assert.deepEqual(new Set(writes[0].body.content_ids),new Set(ids.slice(0,2)));
            assert.deepEqual(writes[0].body.edits,{role:'doorway',normals:['north']});

            await gridPick(0); await ready(0); await gridPick(1,true); await ready(1);
            await evalJS('window.probeHold=true'); await note('snapshot before selection change');
            // The first save is still in the debounce window when the selection changes.
            await gridPick(2); await ready(2); await until('window.probeRelease && true');
            await note('new selection during old request');
            await evalJS('probeRelease()');
            await until('probeWrites.length===3 && !pendingId');
            writes=await evalJS('probeWrites');
            assert.deepEqual(new Set(writes[1].body.content_ids),new Set(ids.slice(0,2)));
            assert.deepEqual(writes[2].body.content_ids,[ids[2]]);

            await evalJS('window.probeFail=true'); await note('retained after network failure');
            await until('probeWrites.length===4 && metadataQueue[0]?.error');
            await gridPick(0); await ready(0); await review(); await label('Retry save');
            await until('probeWrites.length===5 && !pendingId');
            writes=await evalJS('probeWrites');
            assert.equal(writes[3].status,503);
            assert.deepEqual(writes[3].body,writes[4].body);

            // Advance the actual server revision on an unrelated third tile while
            // the browser remains on a different tile with a pending edit.
            const catalog=await fetch(`${base}/api/catalog`).then(r=>r.json());
            const external=await fetch(`${base}/api/annotations`,{method:'PUT',headers:{'If-Match':catalog.revision,'Content-Type':'application/json'},
                body:JSON.stringify({content_ids:[ids[2]],edits:{note:'external unrelated update'}})});
            assert.equal(external.status,200);
            await note('retained across revision conflict');
            await until('probeWrites.length===6 && metadataQueue[0]?.conflict');
            await review(); await label('Retry save'); await until('probeWrites.length===7 && !pendingId');
            const final=await fetch(`${base}/api/catalog`).then(r=>r.json());
            assert.deepEqual(ids.map(id=>final.tiles.find(t=>t.content_id===id).annotation.note),[
                'retained across revision conflict','snapshot before selection change','external unrelated update']);
            console.log(JSON.stringify({mode,ids,writes:await evalJS('probeWrites')}));
            return;
        }
        const before=await fetch(`${base}/api/catalog`).then(r=>r.json());
        const note=`metadata-probe-${mode}-${Date.now()}`;
        await evalJS(`(()=>{const input=detail.querySelector('textarea');input.value=${JSON.stringify(note)};input.dispatchEvent(new Event('input'));})()`);
        await until('probeWrites.length && !pendingId && !saving');
        const after=await fetch(`${base}/api/catalog`).then(r=>r.json());
        const all=(doc,id)=>doc.tiles.find(t=>t.content_id===id).annotation;
        const actual=ids.map(id=>all(after,id)?.note===note);
        console.log(JSON.stringify({mode,ids,edited:actual,writes:await evalJS('probeWrites')}));
        assert.deepEqual(actual,[true,true,false]);
        for (const id of ids.slice(0,2)) {
            const prev=all(before,id) || {role:'unknown',normals:[],context_dependent:false,note:''};
            assert.deepEqual(all(after,id),{...prev,note});
        }
        assert.deepEqual(all(after,ids[2]),all(before,ids[2]));
        assert.deepEqual((await evalJS('probeWrites')).map(x=>x.url), ['/api/annotations']);
        if (mode==='rooms' && picks[3]) assert.match(await evalJS('detail.querySelector(".sharedMetadata").textContent'),/3 room placements · 2 distinct tile IDs/);
    } finally { ws.close(); await fetch(`http://127.0.0.1:${cdpPort}/json/close/${target.id}`); }
}
main().catch(error=>{console.error(error);process.exitCode=1;});
