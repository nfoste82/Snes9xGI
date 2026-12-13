/* Portable editor integration mock; no browser, ROM, profile or network writes. */
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const {calculateHeights} = require('./alttp_tile_height_worker.js');
const {heightGroundContactOffsets} = require('./alttp_tile_height_ui.js');
const wallFacing = (normal,role='wall') => ({role,normals:[normal]});
for (const [normal,flips,expected] of [
    ['north',0,[[0,-1]]],['north',2,[[0,1]]],['south',2,[[0,-1]]],
    ['east',0,[[1,0]]],['east',1,[[-1,0]]],['west',1,[[1,0]]],
    ['south_east',0,[[0,1],[1,0]]],['south_east',3,[[0,-1],[-1,0]]],
    ['north_west',1,[[0,-1],[1,0]]],
]) assert.deepEqual(heightGroundContactOffsets(wallFacing(normal),flips),expected);
assert.deepEqual(heightGroundContactOffsets({role:'wall_corner',normals:['south','east']},1),[[0,1],[-1,0]]);
assert.deepEqual(heightGroundContactOffsets({role:'wall',normals:['north'],context_dependent:true},0),[]);
assert.deepEqual(heightGroundContactOffsets({role:'wall',normals:[]},0),[]);
assert.deepEqual(heightGroundContactOffsets(wallFacing('invalid'),0),[]);

async function main() {
    const elements = new Map(), workers = [],heightImages=[];
    const element = id => {
        if (!elements.has(id)) elements.set(id, {value: '', checked: false, textContent: '',
            style: {}, children:[], setAttribute(k,v){this[k]=v;}, focus(){context.document.activeElement=this;}, append(...items) {this.children.push(...items);}, remove() {}, addEventListener(event, handler) { this[event] = handler; }});
        return elements.get(id);
    };
    for (const [id, value] of [['worldChoice', 'light'], ['heightReference', '0'], ['heightOpacity', '.85']]) element(id).value = value;
    const drawing = new Proxy({}, {get: (target, key) => target[key] || (() => {})});
    const config = {revision: 'weights-1', semantic_revision: 'semantics-1', weights: {}, path: 'temporary-mock-only'};
    const offsets = {revision:'semantics-1',path:'mock-profile',enabled:true,offsets:{},heights:{},nonuniform:[],terrain:[],backdrop_floors:{}};
    let persist = false, calculated = {path:null,revision:'empty',cells:null,ramp_revision:'ramps-1'};
    let publishConfirmation = false, confirmationText = '', calculatedWrites = 0;
    const floor = {content_id: 'bg', annotation: {role: 'floor'}, aliases: ['bg']};
    const context = {
        console, setInterval() {}, clearInterval() {}, clearTimeout() {}, setTimeout() {},
        document: {getElementById: element, createElement: () => ({style: {},children:[],
            setAttribute(){}, replaceChildren(){this.children=[];}, append(...items) {this.children.push(...items);}, getContext: () => ({...drawing,
                createImageData: (w, h) => ({data: new Uint8ClampedArray(w * h * 4)}), putImageData(pixels) {heightImages.push(pixels.data.slice());}})})},
        worldPane: {insertBefore() {}}, vp: {getBoundingClientRect: () => ({width: 24, height: 16})},
        worldX: -800, worldY: -1600, worldScale: 1, worldName: 'light', worldActive: true,
        worldGrid: {}, worldManifest: {content_ids: ['bg']}, worldCell: {x: 101, y: 201},
        worldRecord: () => ({id: 0, flips: 0}), worldTarget: () => floor,
        worldHasBackdrop: (x,y) => { const ink=context.worldTileInk?.(x,y); return !!ink && ink.includes(0) && ink.some(v=>v!==0); },
        flippedFacing: (normal, flips) => { assert.equal(flips, 0); return normal; },
        byId: new Map([['bg', floor]]), selected: null, detailData: null,
        saving: false, pendingId: null, saveTimer: null, meta: {revision: 'semantics-1'},
        renderDetail() {context.detail?.replaceChildren();}, renderGrid() {},
        fetch: async (url, options) => {
            if(url==='/api/calculated-heights') {
                if(options?.method==='PUT') {
                    calculatedWrites++;
                    const {world,bounds,cells,input_revision,ramp_revision}=JSON.parse(options.body);
                    if (options.headers['If-Match']!==calculated.revision || input_revision!==config.revision || ramp_revision!==calculated.ramp_revision)
                        return {ok:false,json:async()=>({error:'Saved inputs changed; recalculate before saving'})};
                    const data=calculated.cells?Buffer.from(calculated.cells,'base64'):Buffer.alloc(2*512*512*3);
                    cells.forEach((cell,i)=>{
                        const at=3*((world==='dark'?512*512:0)+(bounds.y0+Math.floor(i/bounds.width))*512+bounds.x0+i%bounds.width);
                        data[at]=cell?.[0]??0;data.writeInt16LE(cell?.[1]??0,at+1);
                    });
                    calculated={...calculated,path:'mock-profile.calculated-heights.bin',revision:calculated.revision+'-saved',cells:data.toString('base64')};
                } else if(persist && !calculated.path) calculated.path='mock-profile.calculated-heights.bin';
                return {ok:true,json:async()=>structuredClone(calculated)};
            }
            if(url==='/api/annotations'&&options?.method==='PUT'){
                const {content_ids,edits}=JSON.parse(options.body);
                const annotations=Object.fromEntries(content_ids.map(id=>[id,vm.runInContext(
                    `previewMetadata(${JSON.stringify(context.byId.get(id).annotation)},${JSON.stringify(edits)})`,context)]));
                config.semantic_revision+='-batch';offsets.revision=config.semantic_revision;config.revision+='-batch';
                return {ok:true,json:async()=>({annotations,revision:config.semantic_revision})};
            }
            if(url.startsWith('/api/annotation/')&&options?.method==='PUT') {
                const id=decodeURIComponent(url.split('/').at(-1)),annotation=JSON.parse(options.body);
                config.semantic_revision+='-semantic';offsets.revision=config.semantic_revision;config.revision+='-semantic';
                return {ok:true,json:async()=>({annotation,content_ids:[id],revision:config.semantic_revision})};
            }
            if(url.startsWith('/api/weights/')&&options?.method==='PUT') {
                config.weights[decodeURIComponent(url.split('/').at(-1))]=JSON.parse(options.body).weight;
                config.revision+='-weight';
            }
            if ((url === '/api/height-offsets' || url === '/api/backdrop-floors') && options?.method === 'PUT') {
                const value=JSON.parse(options.body);
                assert.equal(options.headers['If-Match'],context.meta.revision);
                for(const at of value.values||value.locations){const {x,y}=at,key=`${value.world}:${x}:${y}`,offset=value.values?at.offset:value.offset;
                if(url==='/api/backdrop-floors'){
                    if(offset===null)delete offsets.backdrop_floors[key];else offsets.backdrop_floors[key]=offset;
                    continue;
                }
                if(value.action==='remove-terrain-heights'){
                    delete offsets.terrain_heights[key];offsets.terrain=offsets.terrain.filter(k=>k!==key);offsets.nonuniform=offsets.nonuniform.filter(k=>k!==key);
                    if(Object.hasOwn(offsets.offsets,key))offsets.heights[key]=offsets.offsets[key];else delete offsets.heights[key];continue;
                }
                if(offset===null){delete offsets.offsets[key];delete offsets.heights[key];}
                else {offsets.offsets[key]=offset;offsets.heights[key]=offset;}
                }
                offsets.revision+='-saved';config.semantic_revision=offsets.revision;config.revision+='-saved';
            }
            return {ok:true,json:async()=>structuredClone(url==='/api/height-offsets'||url==='/api/backdrop-floors'?offsets:config)};
        },
        Worker: class {
            constructor() { workers.push(this); }
            postMessage(message) { this.message = structuredClone(message); }
            terminate() { this.terminated = true; }
            async finish() {
                const data = calculateHeights(this.message.input);
                await this.onmessage({data});
            }
        }
    };
    const workspace={light:{},dark:{}};
    const heightView={};
    const heightViewWorkspace=state=>({getHeightView:()=>state,updateHeightView:patch=>Object.assign(state,structuredClone(patch))});
    context.window = {atob,confirm:text=>{confirmationText=text;return publishConfirmation;},
        tileSemanticWorkspace:{getWorld:name=>workspace[name],updateWorld:(name,patch)=>Object.assign(workspace[name],structuredClone(patch)),...heightViewWorkspace(heightView)}};
    context.drawWorld = () => {
        context.window.experimentalHeightUI?.viewChanged();
        context.window.experimentalHeightUI?.showPlacement();
    };
    vm.createContext(context);
    const metadataSource=fs.readFileSync(require.resolve('./alttp_tile_semantic_metadata.js'),'utf8');
    function installMetadata(ctx) {
        ctx.document.body={append(){}};
        ctx.document.querySelector=()=>({prepend(){}});
        ctx.document.createTextNode=text=>text;
        ctx.window.addEventListener=()=>{};
        vm.runInContext(metadataSource,ctx);
    }
    installMetadata(context);
    vm.runInContext(fs.readFileSync(require.resolve('./alttp_tile_height_ui.js'), 'utf8'), context);
    const ui = context.window.experimentalHeightUI;
    const setRole=ids=>vm.runInContext(`(()=>{const ids=${JSON.stringify(ids)};applyMetadataEdit({ids,aliases:new Set(ids),key:JSON.stringify(ids),count:ids.length,kind:'map locations'},'role','other');return flushSharedMetadata();})()`,context);
    assert(element('worldHeightSidebar').children.includes(element('heightViewControls')));
    const markup=fs.readFileSync(require.resolve('./alttp_tile_height_ui.js'),'utf8');
    const sidebarMarkup=markup.split('controls.innerHTML = `')[1].split('</details>')[0];
    for(const id of ['worldHeight','heightOpacity','worldWeights','worldCalculatedHeights','worldHeightArrows','heightAlgorithm','heightRun','heightRunPrevious','heightCancel','heightActivity','heightAnchor','heightReference','heightFindWallMismatches'])
        assert(sidebarMarkup.includes(`id="${id}"`),`${id} must be inside the sidebar disclosure`);
    assert(sidebarMarkup.indexOf('id="heightAlgorithm"') < sidebarMarkup.indexOf('id="heightRun"'));
    assert(!sidebarMarkup.includes('id="heightOffset"'));
    for(const id of ['worldHeight','worldWeights','worldCalculatedHeights','worldHeightArrows'])
        assert.match(sidebarMarkup,new RegExp(`<input id="${id}" type="checkbox"><span>[^<]+</span></label>`));
    assert(!sidebarMarkup.includes('width:190px'));
    assert(sidebarMarkup.includes('class="height-opacity"'));
    const page=fs.readFileSync(require.resolve('./alttp_tile_semantic_atlas.py'),'utf8');
    assert(page.includes('font-size:clamp(11px,5.6cqi,14px)'));
    assert(page.includes('grid-template-columns:auto minmax(0,1fr)'));
    assert(!page.includes('#worldHeightSidebar label{flex-wrap:wrap}'));
    await Promise.resolve(); await Promise.resolve();
    const run = () => element('heightRun').onclick();
    const setHeight = value => { element('heightReference').value = value; element('heightReference').oninput(); };
    assert.equal(element('heightRunPrevious').disabled,true);
    await run();
    assert.match(element('heightStatus').textContent, /Select a visible tile/);
    assert.equal(workers.length, 0);
    assert.equal(element('heightRunPrevious').disabled,true);
    if (process.argv.includes('--metadata-wiring')) {
        floor.annotation={role:'floor',normals:[],note:'preserve me',context_dependent:false};
        vm.runInContext(`applyMetadataEdit({ids:['bg'],aliases:new Set(['bg']),key:'bg',count:1,kind:'map location'},'role','doorway')`,context);
        await assert.rejects(ui.prepareProfileSwitch(),/Complete or discard the pending facing/);
        assert.equal(floor.annotation.role,'floor');
        vm.runInContext(`applyMetadataEdit({ids:['bg'],aliases:new Set(['bg']),key:'bg',count:1,kind:'map location'},'normals',['north'])`,context);
        await ui.prepareProfileSwitch();
        assert.equal(floor.annotation.role,'doorway');
        assert.equal(floor.annotation.note,'preserve me');
        assert.equal(context.pendingId,null);
        assert.equal(context.meta.revision,config.semantic_revision);
        console.log('Height UI flushes the shared metadata queue before profile switching.');
        return;
    }

    element('heightAnchor').onclick(); setHeight('7.5');
    await run();
    const first = workers.at(-1), input = first.message.input;
    assert.equal(element('heightRunPrevious').disabled,true);
    assert.deepEqual(input.bounds, {x0: 100, y0: 200, width: 3, height: 2});
    assert.equal(input.grid.byteLength, 3 * 2 * 8);
    assert.deepEqual(input.reference, {x: 101, y: 201, world: 'light', height: 7.5});
    assert.equal(input.algorithm,'directional');
    assert.equal(input.tiles[0].placedId,'bg');
    await first.finish();
    assert.match(element('heightStatus').textContent, /light calculated/);
    assert.match(element('heightPlacement').textContent, /raw height 7.5/);
    assert.match(element('heightPlacement').textContent, /processed directions:.*stops here:/);
    assert.equal(element('worldHeight').checked,true);
    assert.equal(heightView.worldHeight,true);
    assert.match(element('heightActivity').textContent,/Complete — heightmap shown/);
    assert.equal(element('heightCancel').disabled,true);
    assert.equal(element('heightRunPrevious').disabled,false);
    const freshStatus = element('heightStatus').textContent;
    element('worldWeights').checked=true;element('worldWeights').oninput();
    element('worldCalculatedHeights').checked=true;element('worldCalculatedHeights').oninput();
    assert.equal(element('worldWeights').checked,false);
    const labels=[];
    const labelDrawing={save(){},restore(){},strokeText(){},fillText(text){labels.push(text);}};
    context.worldScale=2;ui.drawHeightLabels(labelDrawing);assert.equal(labels.length,0);
    context.worldScale=3;context.worldX=-2400;context.worldY=-4800;
    ui.drawHeightLabels(labelDrawing);assert(labels.includes('7.5'));
    context.worldTileInk=()=>[0,1];
    labels.length=0;
    ui.drawHeightLabels(labelDrawing);
    assert(labels.length>0 && labels.every((text,i)=>i%2 ? text==='-' : text.endsWith(' /')));
    delete context.worldTileInk;
    context.worldName='dark';labels.length=0;ui.drawHeightLabels(labelDrawing);
    assert(labels.length>0);assert(labels.every(text=>text==='0')); // no calculation in this world
    context.worldName='light';context.worldScale=1;context.worldX=-800;context.worldY=-1600;
    element('worldWeights').checked=true;element('worldWeights').oninput();
    assert.equal(element('worldCalculatedHeights').checked,false);
    element('worldWeights').checked=false;element('worldWeights').oninput();
    const strokes=[];
    const arrowDrawing=new Proxy({save(){},restore(){},setLineDash(){},beginPath(){},
        moveTo(){},lineTo(){},stroke(){strokes.push(this.strokeStyle);}},
        {get:(target,key)=>target[key]||(()=>{})});
    element('worldHeightArrows').checked=true;
    context.worldScale=2;
    ui.drawTraversal(arrowDrawing);
    assert(strokes.includes('#00ffff'));
    assert(strokes.includes('#ff4040'));
    assert.match(element('heightArrowLegend').textContent,/Showing recorded/);
    context.worldScale=1;
    ui.drawTraversal(arrowDrawing);
    assert.match(element('heightArrowLegend').textContent,/Zoom to/);
    element('worldHeightArrows').checked=false;
    for (let i = 0; i < 10; i++) context.drawWorld();
    assert.equal(element('heightStatus').textContent, freshStatus); // no redraw invalidation loop

    context.worldX -= 8; context.drawWorld();
    assert.match(element('heightStatus').textContent, /STALE.*view/);
    element('worldHeightArrows').checked=true;
    context.worldScale=2; ui.drawTraversal(arrowDrawing);
    assert.match(element('heightArrowLegend').textContent,/STALE/);
    context.worldScale=1; element('worldHeightArrows').checked=false;
    assert.match(element('heightBounds').textContent, /Last calculated light/);
    await run();
    context.worldX -= 8; context.drawWorld();
    await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent, /discarded/); // movement while computing

    context.worldX = -800; context.drawWorld();
    await run();
    const beforeSwitch = workers.at(-1);
    element('worldChoice').value = 'dark'; element('worldChoice').change();
    context.worldName = 'dark'; context.worldCell = {x: 101, y: 201}; context.drawWorld();
    assert.equal(element('heightRunPrevious').disabled,true); // no successful dark calculation yet
    await beforeSwitch.finish();
    assert.match(element('heightStatus').textContent, /discarded/);
    assert.equal(element('heightReference').value, '0');
    assert.match(element('heightAnchorInfo').textContent, /dark: no reference/);
    assert.match(element('heightPlacement').textContent, /unknown/); // never expose light result as dark
    await run();
    assert.match(element('heightStatus').textContent, /Select a visible tile/);
    element('heightAnchor').onclick(); setHeight('-3.25');
    await run(); await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent, /dark calculated/);
    assert.match(element('heightPlacement').textContent, /raw height -3.25/);
    setHeight('-4');
    assert.match(element('heightStatus').textContent, /STALE/);
    await run(); ui.metadataChanged(); await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent, /discarded/); // semantic edits while computing

    element('worldChoice').value = 'light'; element('worldChoice').change();
    context.worldName = 'light'; context.drawWorld();
    assert.equal(element('heightReference').value, '7.5');
    assert.match(element('heightAnchorInfo').textContent, /light reference: cell \(101, 201\)/);
    context.worldX = -1600; context.drawWorld();
    const count = workers.length;
    await run();
    assert.equal(workers.length, count);
    assert.match(element('heightStatus').textContent, /Reference is outside visible bounds/);
    // Display saved scalar and configured raw deltas separately from actual skip.
    context.worldX = -800; context.worldCell = {x:101,y:201};
    floor.annotation = {role:'wall',normals:['south_east']}; config.weights.bg = .5;
    ui.metadataChanged(); context.drawWorld();
    await run(); await workers.at(-1).finish();
    assert.match(element('heightPlacement').textContent, /weight 0\.5 × 2 · cardinal-axis ΔN 1 · ΔE -1/);
    assert.match(element('heightPlacement').textContent, /diagonal crossings use one signed contribution/);
    floor.annotation = {role:'doorway',normals:['south']};
    ui.metadataChanged(); context.drawWorld();
    assert.match(element('heightPlacement').textContent, /doorway wall-plane rise 8 \(saved weight 0\.5 not used\) · cardinal-axis ΔN 8 · ΔE 0/);
    floor.annotation = {role:'unknown'};
    context.worldCell = {x:100,y:200}; ui.metadataChanged();
    await run(); await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent, /1 assigned, 5 NO HEIGHT/);
    assert.match(element('heightPlacement').textContent, /UNSET — no path assigned a height/);
    element('worldCalculatedHeights').checked=true;context.worldScale=3;
    context.worldX=-2424;context.worldY=-4800;
    labels.length=0;ui.drawHeightLabels(labelDrawing);assert(labels.includes('?'));
    context.worldScale=1;context.worldX=-800;context.worldY=-1600;element('worldCalculatedHeights').checked=false;
    context.worldX -= 8; context.drawWorld();
    assert.match(element('heightPlacement').textContent, /STALE/);
    await run();
    const cancelled = workers.at(-1);
    element('heightCancel').onclick();
    assert.equal(cancelled.terminated,true);
    assert.equal(element('heightRun').disabled,false);
    assert.match(element('heightActivity').textContent,/Cancelled/);
    await cancelled.finish();
    assert.match(element('heightActivity').textContent,/Cancelled/);
    await run();
    await workers.at(-1).onmessage({data:{heights:new Float64Array(6),stats:{version:'old-worker'}}});
    assert.match(element('heightStatus').textContent,/version mismatch/);
    assert.match(element('heightActivity').textContent,/Failed/);
    assert.equal(element('heightRun').disabled,false);
    await run();
    workers.at(-1).onmessageerror();
    assert.match(element('heightStatus').textContent,/could not be decoded/);
    assert.equal(element('heightRun').disabled,false);
    const createElement = context.document.createElement;
    await run();
    context.document.createElement = () => { throw Error('simulated canvas failure'); };
    await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent,/Calculation\/display failed: simulated canvas failure/);
    assert.equal(element('heightRun').disabled,false);
    context.document.createElement = createElement;
    // Placement save is independent of artwork metadata, including explicit zero.
    floor.annotation={role:'floor'};
    context.worldCell={x:101,y:201};context.drawWorld();
    element('heightOffset').value='12';
    let prevented=false;
    await element('heightOffset').onkeydown({key:'Enter',preventDefault(){prevented=true;}});
    assert(prevented);
    element('worldCalculatedHeights').checked=true;
    context.worldScale=3;context.worldX=-2424;context.worldY=-4824;
    labels.length=0;ui.drawHeightLabels(labelDrawing);assert(labels.includes('12')); // immediate, before recalculation
    assert.equal(labelDrawing.fillStyle,'#66ffff');assert.equal(labelDrawing.globalAlpha,1);
    context.worldScale=1;context.worldX=-800;context.worldY=-1600;
    await run();
    assert.deepEqual(workers.at(-1).message.input.authoredHeights,[{x:101,y:201,height:12}]);
    await workers.at(-1).finish();
    assert.match(element('heightPlacement').textContent,/raw height 12/);
    element('heightOffset').value='0';await element('heightOffsetSave').onclick();
    context.worldScale=3;context.worldX=-2424;context.worldY=-4824;
    labels.length=0;ui.drawHeightLabels(labelDrawing);assert.deepEqual(labels,['0']); // authored zero wins over old 12
    assert.equal(labelDrawing.fillStyle,'#66ffff');
    context.worldScale=1;context.worldX=-800;context.worldY=-1600;
    await run();assert.equal(workers.at(-1).message.input.authoredHeights[0].height,0);
    await workers.at(-1).finish();
    await element('heightOffsetRemove').onclick();await run();
    assert.equal(workers.at(-1).message.input.authoredHeights.length,0);await workers.at(-1).finish();
    // Compact multi-selection: mixed settings, bulk role changes and weights.
    const second={content_id:'second',annotation:{role:'other',normals:[],note:'preserve me'}};
    context.byId.set('second',second);floor.annotation={role:'floor',normals:[],note:'first note',water:true};
    context.worldSelection=new Map([['1:1',{x:1,y:1}],['2:1',{x:2,y:1}]]);
    context.worldSelectedTiles=()=>[floor,second];context.selected='bg';context.detailData={};
    context.roles=['floor','other'];context.labels={floor:'Floor',other:'Other'};
    context.detail={children:[],append(...items){this.children.push(...items);},replaceChildren(){this.children=[];}};
    config.weights.bg=1;config.weights.second=2;
    vm.runInContext('renderDetail()',context);
    const panel=context.detail.children.find(e=>e.id==='experimentalWeightPanel');
    const inputWeight=panel.children.find(e=>e.type==='number');
    assert.equal(inputWeight.placeholder,'–');assert.equal(inputWeight.disabled,false);
    await setRole(['bg','second']); await ui.selectionChanging();
    assert.equal(floor.annotation.role,'other');assert.equal(second.annotation.role,'other');
    assert.equal(floor.annotation.water,undefined);assert.equal(second.annotation.note,'preserve me');
    vm.runInContext('renderDetail()',context);
    const weightPanel=context.detail.children.find(e=>e.id==='experimentalWeightPanel');
    const bulkWeight=weightPanel.children.find(e=>e.type==='number');
    assert.equal(bulkWeight.step,'1');assert.equal(bulkWeight.max,'32');
    bulkWeight.value='2.5';bulkWeight.onchange();
    assert.equal(config.weights.bg,1);assert.equal(config.weights.second,2);
    bulkWeight.value='3';bulkWeight.onchange();await ui.selectionChanging();
    assert.equal(config.weights.bg,3);assert.equal(config.weights.second,3);
    // Bulk offsets target coordinates, not unique artwork or just the active cell.
    offsets.offsets['light:1:1']=2;offsets.heights['light:1:1']=2;
    await run();await workers.at(-1).finish();
    context.worldCell={x:2,y:1};ui.selectionChanged();context.drawWorld();
    assert.equal(element('heightOffset').placeholder,'–');
    element('heightOffset').value='18';await element('heightOffsetSave').onclick();
    for(const key of ['light:1:1','light:2:1'])assert.equal(offsets.heights[key],18);
    assert.equal(element('heightOffset').value,'18');
    element('heightOffset').value='0';await element('heightOffset').onkeydown({key:'Enter',preventDefault(){}});
    for(const key of ['light:1:1','light:2:1'])assert.equal(offsets.heights[key],0);
    await element('heightOffsetRemove').onclick();
    for(const key of ['light:1:1','light:2:1'])assert(!Object.hasOwn(offsets.heights,key));
    // Bake each coordinate's own calculated value, with no fallback to zero.
    context.worldSelection=new Map([['100:200',{x:100,y:200}],['101:200',{x:101,y:200}]]);
    context.worldCell={x:101,y:200};floor.annotation={role:'floor',normals:[]};context.selected=null;
    context.worldSelectedTiles=()=>[floor,second];second.annotation={role:'floor',normals:[]};
    setHeight('6');await run();await workers.at(-1).finish();
    assert.equal(element('heightOffsetBake').disabled,false);
    // Selection-panel resize/pan stales viewport scope, not calculated cells.
    context.worldX-=8;context.drawWorld();
    assert.match(element('heightStatus').textContent,/STALE.*view/);
    assert.equal(element('heightOffsetBake').disabled,false);
    await element('heightOffsetBake').onclick();
    assert.equal(offsets.heights['light:100:200'],6);assert.equal(offsets.heights['light:101:200'],6);
    context.worldX+=8;context.drawWorld();
    offsets.heights['light:100:200']=20;offsets.offsets['light:100:200']=20;
    await run();await workers.at(-1).finish();
    await element('heightOffsetBake').onclick();
    assert.equal(offsets.heights['light:100:200'],20);assert.equal(offsets.heights['light:101:200'],6);
    const baked=JSON.stringify(offsets.heights);
    await element('heightOffsetBake').onclick(); // result now stale
    assert.equal(JSON.stringify(offsets.heights),baked);
    assert.match(element('heightOffsetState').textContent,/Baked 2 displayed heights/);
    // Conflicting retained numbers are explicitly user-approvable, even stale.
    await element('heightOffsetRemove').onclick();await run();
    const conflictWorker=workers.at(-1),conflicting=calculateHeights(conflictWorker.message.input);
    conflicting.heights[0]=16;conflicting.heights[1]=12;conflicting.conflicts[0]=1;
    await conflictWorker.onmessage({data:conflicting});
    setHeight('9'); // stale reference input, numbers still displayed
    await element('heightOffsetBake').onclick();
    assert.equal(offsets.heights['light:100:200'],16);assert.equal(offsets.heights['light:101:200'],12);
    // Bake another selection without recalculating after the first bake.
    context.worldSelection=new Map([['102:200',{x:102,y:200}]]);context.worldCell={x:102,y:200};
    await element('heightOffsetBake').onclick();assert.equal(offsets.heights['light:102:200'],6);
    // Exact label precedence: authored value, including zero, overrides old calculation.
    context.worldSelection=new Map([['100:200',{x:100,y:200}]]);context.worldCell={x:100,y:200};
    element('heightOffset').value='0';await element('heightOffsetSave').onclick();
    await element('heightOffsetBake').onclick();assert.equal(offsets.heights['light:100:200'],0);
    // Display-default 0 is intentionally bakeable; ? is not.
    context.worldSelection=new Map([['110:210',{x:110,y:210}]]);context.worldCell={x:110,y:210};
    await element('heightOffsetBake').onclick();assert.equal(offsets.heights['light:110:210'],0);
    context.worldSelection=new Map([['100:200',{x:100,y:200}],['101:200',{x:101,y:200}]]);context.worldCell={x:101,y:200};
    await element('heightOffsetRemove').onclick();await run();
    const missingWorker=workers.at(-1),missing=calculateHeights(missingWorker.message.input);
    missing.assigned[1]=0;missing.heights[1]=NaN;await missingWorker.onmessage({data:missing});
    const beforeMissing=JSON.stringify(offsets.heights);
    await element('heightOffsetBake').onclick();
    assert.match(element('heightOffsetState').textContent,/shows \?/);
    assert.equal(JSON.stringify(offsets.heights),beforeMissing);
    // Unreached authored tiles use grayscale shading and magenta numeric labels;
    // saving/removing updates the existing overlay without recalculating.
    context.worldSelection=new Map([['101:200',{x:101,y:200}]]);context.worldCell={x:101,y:200};
    element('heightOffset').value='-16';await element('heightOffsetSave').onclick();
    const shade=heightImages.at(-1).slice(4,8);
    assert.equal(shade[3],255);
    assert.equal(shade[0],shade[1]);assert.equal(shade[1],shade[2]);
    const coverageLabels=[];
    const coverageDrawing={save(){},restore(){},strokeText(){},fillText(text){coverageLabels.push({text,color:this.fillStyle});}};
    element('worldCalculatedHeights').checked=true;
    context.worldScale=3;context.worldX=-2424;context.worldY=-4800;
    ui.drawHeightLabels(coverageDrawing);
    assert(coverageLabels.some(label=>label.text==='-16'&&label.color==='#ff66ee'));
    assert.equal(missing.assigned[1],0); // display treatment never assigns traversal coverage
    const expectedGray=Math.max(0,Math.min(255,Math.round((-16-missing.stats.min)/(missing.stats.max-missing.stats.min||1)*255)));
    assert.deepEqual([...shade],[expectedGray,expectedGray,expectedGray,255]);
    await element('heightOffsetRemove').onclick();
    assert.equal(heightImages.at(-1)[7],255);
    context.worldScale=1;context.worldX=-800;context.worldY=-1600;
    // Previous-area recalculation uses current inputs, not the current viewport.
    const previous = () => element('heightRunPrevious').onclick();
    const savedBounds=structuredClone(workers.at(-1).message.input.bounds);
    context.worldX=-1600;context.worldScale=2;context.drawWorld();setHeight('32');
    assert.equal(element('heightRunPrevious').disabled,false);
    await previous();
    assert.equal(element('heightRunPrevious').disabled,true);
    assert.deepEqual(workers.at(-1).message.input.bounds,savedBounds);
    assert.equal(workers.at(-1).message.input.reference.height,32);
    await workers.at(-1).finish();
    assert.match(element('heightActivity').textContent,/Complete/);
    assert.equal(element('heightRunPrevious').disabled,false);
    // A cancelled, failed, or discarded visible-area attempt cannot replace it.
    context.worldScale=1;context.worldX=-808;context.drawWorld();
    await run();element('heightCancel').onclick();
    await previous();assert.deepEqual(workers.at(-1).message.input.bounds,savedBounds);
    await workers.at(-1).finish();
    await run();workers.at(-1).onerror({message:'test failure'});
    await previous();assert.deepEqual(workers.at(-1).message.input.bounds,savedBounds);
    await workers.at(-1).finish();
    await run();context.worldX-=8;context.drawWorld();await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent,/discarded/);
    await previous();assert.deepEqual(workers.at(-1).message.input.bounds,savedBounds);
    await workers.at(-1).finish();
    // A new successful visible calculation becomes the next previous area.
    context.worldX=-808;context.drawWorld();await run();await workers.at(-1).finish();
    const newBounds=structuredClone(workers.at(-1).message.input.bounds);
    assert.notDeepEqual(newBounds,savedBounds);
    context.worldX=-1600;context.drawWorld();await previous();
    assert.deepEqual(workers.at(-1).message.input.bounds,newBounds);
    await workers.at(-1).finish();
    // Relative edits snapshot each displayed value, not one common scalar.
    context.worldScale=1;context.worldX=-800;context.drawWorld();
    context.worldSelection=new Map([['100:200',{x:100,y:200}],['101:200',{x:101,y:200}]]);context.worldCell={x:101,y:200};
    await element('heightOffsetRemove').onclick();await run();
    const adjustWorker=workers.at(-1),adjusted=calculateHeights(adjustWorker.message.input);
    adjusted.heights[0]=16;adjusted.heights[1]=12;adjusted.conflicts[0]=1;
    await adjustWorker.onmessage({data:adjusted});setHeight('9');
    // A resize/pan arriving during save preparation must not reject captured values.
    const originalFetch=context.fetch;
    let duringVerification=null;
    context.fetch=async(url,options)=>{
        if(url==='/api/weights'&&duringVerification){const callback=duringVerification;duringVerification=null;callback();}
        return originalFetch(url,options);
    };
    duringVerification=()=>{context.worldX-=8;context.drawWorld();};
    element('heightOffsetDelta').value='3';await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.heights['light:100:200'],19);assert.equal(offsets.heights['light:101:200'],15);
    assert.match(element('heightOffsetState').textContent,/Adjusted 2 displayed heights by \+3/);
    // Repeated edits use newly authored values without recalculating.
    element('heightOffsetDelta').value='-5';let adjustedEnter=false;
    await element('heightOffsetDelta').onkeydown({key:'Enter',preventDefault(){adjustedEnter=true;}});
    assert(adjustedEnter);assert.equal(offsets.heights['light:100:200'],14);assert.equal(offsets.heights['light:101:200'],10);
    const beforeInvalid=JSON.stringify(offsets.heights);
    // Genuine concurrent edits are still rejected, with adjustment-specific wording.
    element('heightOffsetDelta').value='1';
    duringVerification=()=>setHeight('10');
    await element('heightOffsetAdjust').onclick();
    assert.match(element('heightOffsetState').textContent,/Editing inputs changed while preparing the adjustment/);
    assert.equal(JSON.stringify(offsets.heights),beforeInvalid);
    setHeight('9');
    duringVerification=()=>{config.revision+='-external';};
    await element('heightOffsetAdjust').onclick();
    assert.match(element('heightOffsetState').textContent,/Saved profile, metadata or weights changed while preparing the adjustment/);
    assert.equal(JSON.stringify(offsets.heights),beforeInvalid);
    context.fetch=originalFetch;
    // Refresh the saved-input revision after the simulated external weight edit.
    context.worldX=-800;context.drawWorld();await run();await workers.at(-1).finish();
    for(const delta of ['', '0.5', 'Infinity', '32767']) {
        element('heightOffsetDelta').value=delta;await element('heightOffsetAdjust').onclick();
        assert.match(element('heightOffsetState').textContent,/Not adjusted/);
        assert.equal(JSON.stringify(offsets.heights),beforeInvalid);
    }
    // Any unknown height rejects all cells atomically.
    await element('heightOffsetRemove').onclick();await run();
    const unknownWorker=workers.at(-1),unknown=calculateHeights(unknownWorker.message.input);
    unknown.assigned[1]=0;unknown.heights[1]=NaN;await unknownWorker.onmessage({data:unknown});
    const beforeUnknown=JSON.stringify(offsets.heights);
    element('heightOffsetDelta').value='2';await element('heightOffsetAdjust').onclick();
    assert.match(element('heightOffsetState').textContent,/Not adjusted:.*shows \?/);
    assert.equal(JSON.stringify(offsets.heights),beforeUnknown);
    // Display-default zero and negative results work; independent terrain is not doubled.
    context.worldSelection=new Map([['110:211',{x:110,y:211}]]);context.worldCell={x:110,y:211};
    element('heightOffsetDelta').value='-4';await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.heights['light:110:211'],-4);
    offsets.terrain.push('light:110:211'); // Pixel detail doesn't change scalar -4.
    await run();await workers.at(-1).finish(); // refresh editor's authored snapshot
    element('heightOffsetDelta').value='2';await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.offsets['light:110:211'],-2);assert.equal(offsets.heights['light:110:211'],-2);
    assert.deepEqual(workspace.light.previousArea,workers.at(-1).message.input.bounds);
    assert.equal(workspace.light.referenceHeight,'9');
    assert.deepEqual(workspace.light.reference,{x:101,y:201,world:'light'});
    assert.equal(workspace.dark.referenceHeight,'-4');
    // Recalculate into the generated layer without editing the authored offsets.
    persist=true;
    const authored=JSON.stringify(offsets);
    await element('heightRunPrevious').onclick();await workers.at(-1).finish();
    assert.equal(JSON.stringify(offsets),authored);
    assert.match(element('heightStatus').textContent,/Calculated layer saved/);
    assert(calculated.cells);
    const baselineCalculation = structuredClone(calculated);
    const sameArea = workers.at(-1).message.input.bounds;
    context.worldCell={x:sameArea.x0,y:sameArea.y0};
    element('heightAlgorithm').value='ground-anchored';
    element('heightAlgorithm').onchange();
    assert.match(element('heightStatus').textContent,/STALE — showing Current directional walk.*Recalc previous area/);
    assert.match(element('heightPlacement').textContent,/Current directional walk.*STALE/);
    await previous();
    assert.equal(element('heightAlgorithm').disabled,true);
    assert.equal(workers.at(-1).message.input.algorithm,'ground-anchored');
    assert.deepEqual(workers.at(-1).message.input.bounds,sameArea);
    await workers.at(-1).finish();
    assert.equal(element('heightAlgorithm').disabled,false);
    assert.match(element('heightStatus').textContent,/Ground-anchored walls.*Preview only — saved heights unchanged/);
    assert.match(element('heightPlacement').textContent,/Ground-anchored walls/);
    assert.doesNotMatch(element('heightPlacement').textContent,/STALE/);
    assert.deepEqual(calculated,baselineCalculation);
    assert.equal(JSON.stringify(offsets),authored);
    element('heightAlgorithm').value='ground-anchored-walk';
    element('heightAlgorithm').onchange();
    await previous();
    assert.equal(workers.at(-1).message.input.algorithm,'ground-anchored-walk');
    assert.deepEqual(workers.at(-1).message.input.bounds,sameArea);
    await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent,/Ground-anchored walk.*Preview only.*Traversal seeds/);
    assert.deepEqual(calculated,baselineCalculation);
    assert.equal(JSON.stringify(offsets),authored);
    const publish = element('heightPublish');
    assert.equal(publish.disabled,false);
    const writesBeforePublish = calculatedWrites;
    await publish.onclick();
    assert.match(confirmationText,/light cells.*Baked offsets/s);
    assert.equal(calculatedWrites,writesBeforePublish);
    publishConfirmation = true;
    calculated.ramp_revision = 'ramps-external';
    await publish.onclick();
    assert.match(element('heightStatus').textContent,/not published.*inputs changed/);
    assert.equal(calculated.cells,baselineCalculation.cells);
    await previous();
    const reviewWorker = workers.at(-1), review = calculateHeights(reviewWorker.message.input);
    const firstUnbaked = Array.from(review.assigned).findIndex((assigned,i)=>assigned &&
        !Object.hasOwn(offsets.offsets,`light:${sameArea.x0+i%sameArea.width}:${sameArea.y0+Math.floor(i/sameArea.width)}`));
    assert(firstUnbaked>=0);
    review.heights[firstUnbaked] = 24.5;
    await reviewWorker.onmessage({data:review});
    await publish.onclick();
    assert.match(element('heightStatus').textContent,/must be an integer/);
    assert.equal(calculatedWrites,writesBeforePublish+1);
    review.heights[firstUnbaked] = 24;
    await publish.onclick();
    const publishedAt = 3*((sameArea.y0+Math.floor(firstUnbaked/sameArea.width))*512+sameArea.x0+firstUnbaked%sameArea.width);
    assert.equal(Buffer.from(calculated.cells,'base64').readInt16LE(publishedAt+1),24);
    assert.equal(JSON.stringify(offsets),authored);
    assert.equal(publish.disabled,true);
    assert.match(element('heightStatus').textContent,/Published calculated heights.*Reload the selected profile in Snes9x/);
    await previous();await workers.at(-1).finish();
    element('heightAlgorithm').value='directional';
    assert.equal(publish.disabled,false);
    element('heightAlgorithm').onchange();
    assert.equal(publish.disabled,true);
    await publish.onclick();
    assert.equal(calculatedWrites,writesBeforePublish+2);
    await previous();await workers.at(-1).finish();
    assert.match(element('heightStatus').textContent,/Current directional walk.*Calculated layer saved/);
    // Refresh restores the active world's last calculation once its data is ready.
    element('worldHeight').checked=false;element('worldHeight').oninput();
    element('heightOpacity').value='0';element('heightOpacity').oninput();
    element('worldWeights').checked=true;element('worldWeights').oninput();
    element('worldCalculatedHeights').checked=true;element('worldCalculatedHeights').oninput();
    element('worldHeightArrows').checked=true;element('worldHeightArrows').oninput();
    element('showNorthWallTileBases').checked=true;element('showNorthWallTileBases').oninput();
    element('heightAlgorithm').value='ground-anchored';element('heightAlgorithm').onchange();
    element('heightViewControls').open=false;element('heightViewControls').ontoggle();
    const restoredElements=new Map();
    const restoredElement=id=>{
        if(!restoredElements.has(id))restoredElements.set(id,{value:'',checked:false,style:{},append(){},remove(){},setAttribute(k,v){this[k]=v;},addEventListener(event,handler){this[event]=handler;}});
        return restoredElements.get(id);
    };
    restoredElement('worldChoice').value='light';
    for(const [id,prop,value] of [['worldWeights','checked',true],['heightOpacity','value','.85'],['heightAlgorithm','value','directional'],['heightViewControls','open',true]])
        restoredElement(id)[prop]=value;
    let resolveCatalog;
    const restored={...context,worldGrid:null,catalogReady:new Promise(resolve=>{resolveCatalog=resolve;}),
        window:{atob,tileSemanticWorkspace:{...context.window.tileSemanticWorkspace,...heightViewWorkspace(JSON.parse(JSON.stringify(heightView)))}},
        document:{...context.document,getElementById:restoredElement},
        update(){},save(){},renderDetail(){},renderGrid(){},changeRole(){},toggleNormal(){},scheduleSave(){}};
    restored.drawWorld=()=>{restored.window.experimentalHeightUI?.viewChanged();};
    const workerCountBeforeRestore=workers.length;
    vm.createContext(restored);
    installMetadata(restored);
    vm.runInContext(fs.readFileSync(require.resolve('./alttp_tile_height_ui.js'),'utf8'),restored);
    await new Promise(resolve=>setImmediate(resolve));
    assert.equal(workers.length,workerCountBeforeRestore);
    assert.equal(restoredElement('worldHeight').checked,false);
    assert.equal(restoredElement('heightOpacity').value,'0');
    assert.equal(restoredElement('worldWeights').checked,false);
    assert.equal(restoredElement('worldCalculatedHeights').checked,true);
    assert.equal(restoredElement('worldHeightArrows').checked,true);
    assert.equal(restoredElement('showNorthWallTileBases').checked,true);
    assert.equal(restoredElement('heightAlgorithm').value,'ground-anchored');
    assert.equal(restoredElement('heightViewControls').open,false);
    assert.match(restoredElement('heightStatus').textContent,/Waiting for editor data to recalculate/);
    assert.equal(restoredElement('heightReference').value,'9');
    assert.equal(restoredElement('heightRunPrevious').disabled,false);
    assert.match(restoredElement('heightAnchorInfo').textContent,/light reference: cell \(101, 201\)/);
    resolveCatalog();
    await new Promise(resolve=>setImmediate(resolve));
    assert.equal(workers.length,workerCountBeforeRestore);
    restored.worldGrid=context.worldGrid;
    restored.drawWorld();
    restored.drawWorld();
    await new Promise(resolve=>setImmediate(resolve));
    assert.equal(workers.length,workerCountBeforeRestore+1);
    assert.deepEqual(workers.at(-1).message.input.bounds,workspace.light.previousArea);
    assert.equal(workers.at(-1).message.input.reference.height,9);
    assert.equal(workers.at(-1).message.input.algorithm,'ground-anchored');
    await workers.at(-1).finish();
    assert.match(restoredElement('heightStatus').textContent,/Ground-anchored.*Preview only/);
    assert.equal(restoredElement('worldHeight').checked,false);
    restored.worldName='dark';restoredElement('worldChoice').value='dark';restored.drawWorld();
    assert.equal(workers.length,workerCountBeforeRestore+1);
    assert.equal(restoredElement('heightReference').value,'-4');
    assert.equal(restoredElement('heightRunPrevious').disabled,false);
    await restoredElement('heightRunPrevious').onclick();
    assert.deepEqual(workers.at(-1).message.input.bounds,workspace.dark.previousArea);
    assert.equal(workers.at(-1).message.input.reference.height,-4);
    await workers.at(-1).finish();
    // Wall audit uses underlying scalar heights, honors baked zero, ignores
    // separate pixel relief, and scans beyond the viewport without writing.
    {
        const cells=Buffer.alloc(2*512*512*3);
        const put=(x,y,flag,height)=>{const p=(y*512+x)*3;cells[p]=flag;cells.writeInt16LE(height,p+1);};
        for(let x=0;x<9;x++){put(x,20,1,16);put(x,21,1,0);}
        put(33,510,1,16);put(33,511,1,0);put(33,509,1,16);
        put(34,510,1,16);put(34,511,1,16);put(34,509,1,0);
        put(36,510,1,16);put(36,509,1,0);put(36,511,1,16); // Flipped north faces south.
        put(38,510,1,16);put(38,509,1,16);put(38,511,1,0);
        put(3,21,2,0); // Conflicted ground, even with an authored offset.
        put(4,21,3,0); // Unassigned ground is not zero.
        put(7,21,1,16); // Matching heights in the saved layer.
        put(8,20,2,16); // A wall conflict does not disqualify the pair.
        put(40,20,1,16);put(40,21,1,0); // Offscreen candidate.
        put(80,20,1,0);put(81,20,1,16); // Wet and dry short-wall caps.
        const [shoreEdge,shoreFoot,shoreCap]=['f27f1b88ca1911bf','2fd949479cbccda8','b5feff4c50e80514']
            .map(id=>'v1:4bpp:'+id);
        const px=(row,h)=>Array.from({length:64},(_,i)=>Math.floor(i/8)===row?h:0);
        const auditOffsets={...offsets,offsets:{},heights:{'light:1:20':0,'light:3:21':0,'light:5:20':0},
            terrain_heights:{'light:0:20':px(7,-16),'light:5:20':px(7,8),'light:6:21':px(0,16)}};
        const auditElements=new Map();
        const auditElement=id=>{
            if(!auditElements.has(id))auditElements.set(id,{value:'',checked:false,style:{},append(){},remove(){},
                setAttribute(k,v){this[k]=v;},addEventListener(k,v){this[k]=v;}});
            return auditElements.get(id);
        };
        auditElement('worldChoice').value='light';
        auditElement('heightReference').value='0';
        const audit={...restored,worldName:'light',worldX:0,worldY:-160,worldScale:1,worldCell:{x:7,y:21},
            vp:{getBoundingClientRect:()=>({width:72,height:16})},worldManifest:{content_ids:['floor','wall','water','north',shoreEdge,shoreFoot,shoreCap]},
            worldRecord:(x,y)=>{
                if (x===80 && y===18) return {id:4,flips:3};
                if (x===80 && y===19) return {id:5,flips:0};
                if ([80,81].includes(x) && y===20) return {id:6,flips:0};
                return {id:y===20&&(x<9||x===40)?1:y===21&&x===2?2:y===510&&[33,34,36,38].includes(x)?3:0,
                    flips:y===510&&(x===36||x===38)?2:0};
            },
            worldTarget:id=>({annotation:id==='wall'?{role:'wall',normals:['south']}:id==='north'?{role:'wall',normals:['north']}:{role:'floor',water:id==='water'}}),
            document:{...context.document,getElementById:auditElement},
            window:{atob},selected:null,pendingId:null,saving:false,drawWorld(){},
            fetch:async(url,options)=>{
                assert.notEqual(options?.method,'PUT');
                return {ok:true,json:async()=>structuredClone(url==='/api/height-offsets'?auditOffsets:
                    url==='/api/calculated-heights'?{path:'/mock',revision:'audit',cells:cells.toString('base64'),
                        northWallRamps:[[0,20,'wall',0,64,64,0,null],
                            [80,20,shoreCap,0,0,-16,16,null],[81,20,shoreCap,0,0,-16,16,null]]}:config)};
            }};
        vm.createContext(audit);
        vm.runInContext(markup,audit);
        await new Promise(resolve=>setImmediate(resolve));
        const auditUI=audit.window.experimentalHeightUI, auditButton=auditElement('heightFindWallMismatches');
        const marks=()=>{
            const found=[];
            auditUI.drawWallMismatches({save(){},restore(){},fillRect(x,y){found.push([x,y]);}});
            return found;
        };
        const countBefore=workers.length;
        auditElement('worldCalculatedHeights').checked=true;
        audit.worldScale=3;
        audit.worldY=-20*24;
        const firstLabel=()=>{
            const labels=[];
            auditUI.drawHeightLabels({save(){},restore(){},strokeText(){},fillText(text){labels.push([text,this.fillStyle]);}});
            return labels[0];
        };
        assert.deepEqual(firstLabel(),['0','#fff']);
        auditElement('showNorthWallTileBases').checked=true;
        auditElement('showNorthWallTileBases').oninput();
        assert.deepEqual(firstLabel(),['21.333','#ffdf45']);
        auditElement('showNorthWallTileBases').checked=false;
        auditElement('showNorthWallTileBases').oninput();
        assert.deepEqual(firstLabel(),['0','#fff']);
        audit.worldX=-80*24;
        assert.deepEqual(firstLabel(),['0','#fff']);
        audit.worldX=-81*24;
        assert.deepEqual(firstLabel(),['32','#fff']);
        audit.worldX=0;
        audit.worldScale=1;
        audit.worldY=-160;
        auditButton.onclick();
        assert.equal(workers.length,countBefore);
        assert.match(auditElement('heightWallMismatchStatus').textContent,/6 green highlights \/ 11 contacts checked/);
        // The ramp control at x0 matches ground, but its physical base differs.
        // Pixel detail at x5 cannot turn two equal scalar bases into a hit.
        assert.deepEqual(marks(),[[0,0],[48,0],[64,0]]);
        auditElement('showNorthWallTileBases').checked=true;
        auditElement('showNorthWallTileBases').oninput();
        assert.deepEqual(marks(),[[0,0],[48,0],[64,0]]);
        auditElement('showNorthWallTileBases').checked=false;
        auditElement('showNorthWallTileBases').oninput();
        assert.deepEqual(marks(),[[0,0],[48,0],[64,0]]);
        audit.worldX=-33*8;audit.worldY=-510*8;auditUI.viewChanged();
        assert.deepEqual(marks(),[[8,0],[40,0]],'North wall checks placed facing, not the opposite side');
        audit.worldY=-160;
        audit.worldX=-320;auditUI.viewChanged();
        assert.deepEqual(marks(),[[0,0]]);
        auditButton.onclick();assert.deepEqual(marks(),[]);
        assert.equal(auditButton['aria-pressed'],'false');
        audit.worldX=0;
        auditElement('heightAlgorithm').value='ground-anchored-walk';
        auditElement('heightAnchor').onclick();
        auditElement('heightReference').value='0';
        await auditElement('heightRun').onclick();
        const auditWorker=workers.at(-1), data=calculateHeights(auditWorker.message.input);
        assert.deepEqual(JSON.parse(JSON.stringify(auditWorker.message.input.northWallRamps)),
            [[0,20,'wall',0,64,64,0,null],[81,20,shoreCap,0,0,-16,16,null]]);
        data.assigned[0]=data.conflicts[0]=1;data.heights[0]=-32;
        data.assigned[7]=data.assigned[16]=1;data.heights[7]=8;data.heights[16]=0;
        await auditWorker.onmessage({data});
        audit.worldScale=3;
        audit.worldY=-20*24;
        assert.deepEqual(firstLabel(),['0','#ff9100']);
        auditElement('showNorthWallTileBases').checked=true;
        auditElement('showNorthWallTileBases').oninput();
        assert.deepEqual(firstLabel(),['21.333','#ffdf45']);
        auditElement('showNorthWallTileBases').checked=false;
        auditElement('showNorthWallTileBases').oninput();
        assert.deepEqual(firstLabel(),['0','#ff9100']);
        audit.worldScale=1;
        audit.worldY=-160;
        auditButton.onclick();
        assert.match(auditElement('heightWallMismatchStatus').textContent,/Ground-anchored walk in calculated area/);
        assert(marks().some(([x,y])=>x===56&&y===0));
        auditElement('heightReference').oninput();
        assert.deepEqual(marks(),[]);
        auditButton.onclick();
        assert.match(auditElement('heightWallMismatchStatus').textContent,/STALE Ground-anchored walk/);
        assert(marks().some(([x,y])=>x===56&&y===0),'Stale displayed preview must outrank saved data');
    }
    // All-instance saves include aliases and offscreen copies, with explicit consent.
    context.worldName='light';element('worldChoice').value='light';
    context.worldSelection=new Map([['100:200',{x:100,y:200}]]);context.worldCell={x:100,y:200};
    const oldRecord=context.worldRecord,oldManifest=context.worldManifest;
    context.worldManifest={content_ids:['other','bg','bg-alias']};
    context.worldRecord=(x,y)=>({id:x===100&&y===200?1:x===450&&y===450?2:0,flips:0});
    floor.aliases=['bg','bg-alias'];
    context.worldTarget=id=>id==='bg'||id==='bg-alias'?floor:null;
    element('heightOffsetAll').checked=true;element('heightOffset').value='-16';
    const prior=JSON.stringify(offsets),prompts=[];
    context.window.confirm=message=>{prompts.push(message);return false;};
    await element('heightOffsetSave').onclick();
    assert.equal(JSON.stringify(offsets),prior);assert.match(element('heightOffsetState').textContent,/Cancelled/);
    assert.match(prompts[0],/ALL 2 matching tile locations in the Light World/);
    context.window.confirm=message=>{prompts.push(message);return true;};
    await element('heightOffset').onkeydown({key:'Enter',preventDefault(){}});
    assert.equal(offsets.offsets['light:100:200'],-16);assert.equal(offsets.offsets['light:450:450'],-16);
    assert.equal(offsets.offsets['dark:450:450'],undefined);
    element('heightOffsetDelta').value='4';await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.offsets['light:100:200'],-12);assert.equal(offsets.offsets['light:450:450'],-12);
    assert.match(prompts.at(-1),/Adjust each displayed height by \+4/);
    await element('heightOffsetRemove').onclick();
    assert.equal(offsets.offsets['light:100:200'],undefined);assert.equal(offsets.offsets['light:450:450'],undefined);
    assert.match(prompts.at(-1),/Remove authored scalar offsets/);
    element('heightOffsetAll').checked=false;
    context.worldRecord=oldRecord;context.worldManifest=oldManifest;
    // Explicit two-boundary gradient: preview/cancel are read-only; saves
    // replace existing offsets after explicit confirmation, even if all exist.
    const select=points=>{context.worldSelection=new Map(points.map(p=>[`${p.x}:${p.y}`,p]));context.worldCell=points.at(-1);};
    select([{x:10,y:10},{x:12,y:10}]);element('gradientA').onclick();
    select([{x:10,y:12},{x:12,y:12}]);element('gradientB').onclick();
    element('gradientHeightA').value='48';element('gradientHeightB').value='32';
    select([{x:11,y:11}]);element('heightOffset').value='99';await element('heightOffsetSave').onclick();
    const gradientBefore=JSON.stringify(offsets);
    element('gradientPreview').onclick();
    assert.equal(JSON.stringify(offsets),gradientBefore);
    assert.match(element('gradientStatus').textContent,/9 offsets; 1 existing offsets will be overwritten/);
    context.window.confirm=()=>false;await element('gradientSave').onclick();
    assert.equal(JSON.stringify(offsets),gradientBefore);
    context.window.confirm=message=>{assert.match(message,/1 existing scalar offsets will be overwritten/);return true;};await element('gradientSave').onclick();
    assert.equal(offsets.heights['light:10:10'],48);assert.equal(offsets.heights['light:10:12'],32);
    assert.equal(offsets.heights['light:10:11'],40);assert.equal(offsets.heights['light:11:11'],40);
    element('gradientPreview').onclick();
    assert.match(element('gradientStatus').textContent,/9 offsets; 9 existing offsets will be overwritten/);
    context.window.confirm=message=>{assert.match(message,/9 existing scalar offsets will be overwritten/);return true;};
    await element('gradientSave').onclick();assert.equal(offsets.heights['light:11:11'],40);
    element('gradientPreview').onclick();
    context.worldName='dark';await element('gradientSave').onclick();
    assert.match(element('gradientStatus').textContent,/stale/);assert.equal(offsets.heights['dark:11:11'],undefined);
    element('gradientPreview').onclick();assert.match(element('gradientStatus').textContent,/current world/);
    context.worldName='light';
    select([{x:11,y:11}]);element('gradientMask').checked=true;
    element('gradientPreview').onclick();assert.match(element('gradientStatus').textContent,/1 offsets/);
    element('gradientHeightA').oninput();assert.equal(element('gradientSave').disabled,true);
    element('gradientClear').onclick();assert.match(element('gradientStatus').textContent,/cleared/);
    // Per-pixel authoring is labeled as a range and visible without traversal.
    offsets.terrain_heights={'light:10:10':Array.from({length:64},(_,i)=>i)};
    offsets.terrain=['light:10:10'];offsets.nonuniform=['light:10:10'];
    await run();element('heightCancel').onclick();
    context.worldX=-240;context.worldY=-240;context.worldScale=3;
    element('worldCalculatedHeights').checked=true;element('worldHeight').checked=true;
    const pixelLabels=[];ui.drawHeightLabels(new Proxy({fillText:text=>pixelLabels.push(text)},{get:(o,k)=>o[k]||(()=>{})}));
    assert(pixelLabels.includes('48-111'));
    const imagesBefore=heightImages.length;ui.drawHeight(drawing);
    assert(heightImages.length>imagesBefore);assert(heightImages.at(-1)[0]<heightImages.at(-1)[63*4]);
    select([{x:10,y:10}]);
    // Bake/adjust use the base, not the minimum, maximum, or average pixel.
    const detailBefore=JSON.stringify(offsets.terrain_heights);
    await element('heightOffsetBake').onclick();assert.equal(offsets.offsets['light:10:10'],48);
    element('heightOffsetDelta').value='2';await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.offsets['light:10:10'],50);
    assert.equal(JSON.stringify(offsets.terrain_heights),detailBefore);
    // Gradient writes also accept detailed tiles without folding in detail.
    select([{x:10,y:10},{x:12,y:10}]);element('gradientA').onclick();
    select([{x:10,y:12},{x:12,y:12}]);element('gradientB').onclick();
    element('gradientMask').checked=false;
    element('gradientPreview').onclick();assert.match(element('gradientStatus').textContent,/9 offsets/);
    context.window.confirm=()=>true;await element('gradientSave').onclick();
    assert.equal(offsets.offsets['light:10:10'],48);
    assert.equal(JSON.stringify(offsets.terrain_heights),detailBefore);
    select([{x:10,y:10}]);const pixelBefore=JSON.stringify(offsets);
    context.window.confirm=()=>false;await element('heightTerrainRemove').onclick();assert.equal(JSON.stringify(offsets),pixelBefore);
    context.window.confirm=()=>true;await element('heightTerrainRemove').onclick();
    assert.equal(offsets.terrain_heights['light:10:10'],undefined);assert.equal(offsets.offsets['light:10:10'],48);
    // Authored-only adjustment includes explicit zero, skips calculated/default
    // tiles without creating offsets, and leaves other worlds/detail unchanged.
    assert.equal(!!element('heightOffsetAuthoredOnly').checked,false);
    select([{x:11,y:10}]);element('heightOffset').value='0';await element('heightOffsetSave').onclick();
    offsets.terrain_heights={'light:10:10':Array(64).fill(3)};offsets.terrain=['light:10:10'];
    select([{x:10,y:10},{x:11,y:10},{x:20,y:20},{x:21,y:20}]);
    const authoredDetail=JSON.stringify(offsets.terrain_heights),darkBefore=Object.entries(offsets.offsets).filter(([key])=>key.startsWith('dark:'));
    element('heightOffsetAuthoredOnly').checked=true;element('heightOffsetDelta').value='-16';
    await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.offsets['light:10:10'],32);assert.equal(offsets.offsets['light:11:10'],-16);
    assert(!Object.hasOwn(offsets.offsets,'light:20:20'));assert(!Object.hasOwn(offsets.offsets,'light:21:20'));
    assert.match(element('heightOffsetState').textContent,/Adjusted 2 authored heights by -16; 2 unauthored locations skipped/);
    assert.equal(JSON.stringify(offsets.terrain_heights),authoredDetail);
    assert.deepEqual(Object.entries(offsets.offsets).filter(([key])=>key.startsWith('dark:')),darkBefore);
    // Enter uses the same filter; repeated shifts need no recalculation.
    element('heightOffsetDelta').value='4';await element('heightOffsetDelta').onkeydown({key:'Enter',preventDefault(){}});
    assert.equal(offsets.offsets['light:10:10'],36);assert.equal(offsets.offsets['light:11:10'],-12);
    const authoredBefore=JSON.stringify(offsets);
    element('heightOffsetDelta').value='32767';await element('heightOffsetAdjust').onclick();
    assert.match(element('heightOffsetState').textContent,/Not adjusted:.*cannot be saved/);
    assert.equal(JSON.stringify(offsets),authoredBefore);
    select([{x:20,y:20},{x:21,y:20}]);element('heightOffsetDelta').value='-16';
    await element('heightOffsetAdjust').onclick();
    assert.match(element('heightOffsetState').textContent,/No authored scalar heights.*2 unauthored locations skipped/);
    assert.equal(JSON.stringify(offsets),authoredBefore);
    // Distinct-ID metadata changes issue one request, not one save per ID.
    const batchTiles=['batch-a','batch-b','batch-c'].map((content_id,i)=>({content_id,aliases:[content_id],annotation:{role:'floor',normals:[],note:`note ${i}`,context_dependent:false}}));
    for(const tile of batchTiles)context.byId.set(tile.content_id,tile);
    context.worldSelectedTiles=()=>batchTiles;
    context.roles=['floor','other'];context.labels={floor:'Floor',other:'Other'};
    context.detail={replaceChildren(){},append(){}};
    select([{x:1,y:1},{x:2,y:1},{x:3,y:1}]);
    const batchFetch=context.fetch;let batchRequests=0;
    context.fetch=async(url,options)=>{
        if(url==='/api/annotations'){
            batchRequests++;const {content_ids,edits}=JSON.parse(options.body);
            assert.deepEqual(content_ids,['batch-a','batch-b','batch-c']);
            assert.deepEqual(edits,{role:'other'});
        }
        assert(!url.startsWith('/api/annotation/'),'Batch must not send individual writes');
        return batchFetch(url,options);
    };
    await setRole(batchTiles.map(t=>t.content_id));await ui.selectionChanging();
    assert.equal(batchRequests,1);
    batchTiles.forEach((tile,i)=>{assert.equal(tile.annotation.role,'other');assert.equal(tile.annotation.note,`note ${i}`);});
    // A slow disk response must not block selection or another scalar edit.
    context.fetch=batchFetch;
    const queuedFetch=context.fetch;let releaseFirst,startedFirst;
    const firstStarted=new Promise(resolve=>{startedFirst=resolve;});
    const firstGate=new Promise(resolve=>{releaseFirst=resolve;});
    let inFlight=0,maxInFlight=0,writes=0;
    context.fetch=async(url,options)=>{
        if(url==='/api/height-offsets'&&options?.method==='PUT'){
            inFlight++;maxInFlight=Math.max(maxInFlight,inFlight);writes++;
            if(writes===1){startedFirst();await firstGate;}
            const response=await queuedFetch(url,options);inFlight--;return response;
        }
        return queuedFetch(url,options);
    };
    select([{x:30,y:30}]);element('heightOffset').value='16';
    const firstSave=element('heightOffset').onkeydown({key:'Enter',preventDefault(){}});await firstStarted;
    assert.equal(context.document.activeElement,element('heightOffset'));
    await ui.selectionChanging(); // Would deadlock here under the old behavior.
    select([{x:30,y:30},{x:31,y:30}]);element('heightOffset').value='32';
    const secondSave=element('heightOffsetSave').onclick();
    const pendingLabels=[];context.worldX=-30*24;context.worldY=-30*24;
    ui.drawHeightLabels(new Proxy({fillText:text=>pendingLabels.push(text)},{get:(o,k)=>o[k]||(()=>{})}));
    assert(pendingLabels.includes('32'),'Queued newer edit displays immediately');
    assert.equal(writes,1);assert.match(element('heightSaveQueueState').textContent,/2 height edits/);
    context.document.activeElement=element('heightOffsetDelta');
    releaseFirst();await Promise.all([firstSave,secondSave]);
    assert.equal(context.document.activeElement,element('heightOffsetDelta'),'Late saves must not steal focus');
    assert.equal(maxInFlight,1);assert.equal(writes,2);
    assert.equal(offsets.offsets['light:30:30'],32);assert.equal(offsets.offsets['light:31:30'],32);
    assert.match(element('heightSaveQueueState').textContent,/All height edits saved/);
    context.worldTileInk=()=>[0,1];
    select([{x:30,y:30}]);
    element('backdropFloorOffset').value='-22';
    await element('backdropFloorSave').onclick();
    assert.equal(offsets.backdrop_floors['light:30:30'],-22);
    assert.equal(offsets.offsets['light:30:30'],32);
    const paired=[];
    ui.drawHeightLabels(new Proxy({fillText:text=>paired.push(text)},{get:(o,k)=>o[k]||(()=>{})}));
    assert(paired.some((text,i)=>text==='32 /' && paired[i+1]==='-22'));
    await element('backdropFloorRemove').onclick();
    assert.equal(offsets.backdrop_floors['light:30:30'],undefined);
    const unassigned=[];
    ui.drawHeightLabels(new Proxy({fillText(text){unassigned.push([text,this.fillStyle]);}},{get:(o,k)=>o[k]||(()=>{})}));
    assert(unassigned.some(([text],i)=>text==='32 /' && unassigned[i+1]?.join(':')==='-:#ff5050'));
    context.worldTileInk=(x,y)=>y===30 && [30,32,33].includes(x)?[0,1]:[1];
    context.worldLayer='background';ui.layerChanged();
    assert.equal(element('heightOffsetLabel').textContent,'BG authored height');
    assert.equal(element('backdropFloorTools').hidden,true);
    assert.equal(element('heightTerrainRemove').hidden,true);
    assert.equal(element('heightRun').disabled,true);
    select([{x:30,y:30},{x:31,y:30}]);
    element('heightOffset').value='-22';await element('heightOffsetSave').onclick();
    assert.equal(offsets.backdrop_floors['light:30:30'],-22);
    assert.equal(offsets.backdrop_floors['light:31:30'],undefined);
    assert.equal(offsets.offsets['light:30:30'],32);
    element('heightOffsetDelta').value='3';await element('heightOffsetAdjust').onclick();
    assert.equal(offsets.backdrop_floors['light:30:30'],-19);
    await element('heightOffsetBake').onclick();
    assert.equal(offsets.backdrop_floors['light:30:30'],-19);
    const backgroundLabels=[];
    const priorBounds=context.vp.getBoundingClientRect;
    context.vp.getBoundingClientRect=()=>({width:48,height:16});
    ui.drawHeightLabels(new Proxy({fillText(text){backgroundLabels.push([text,this.fillStyle]);}},{get:(o,k)=>o[k]||(()=>{})}));
    context.vp.getBoundingClientRect=priorBounds;
    assert.deepEqual(backgroundLabels,[['-19','#ff5050'],['32','#d3d3d3']]);
    element('gradientA').onclick();
    select([{x:33,y:30}]);element('gradientB').onclick();
    element('gradientHeightA').value='-18';element('gradientHeightB').value='-6';
    element('gradientMask').checked=false;element('gradientPreview').onclick();
    assert.match(element('gradientStatus').textContent,/Preview: 3 offsets/);
    publishConfirmation=true;await element('gradientSave').onclick();
    assert.equal(offsets.backdrop_floors['light:30:30'],-18);
    assert.equal(offsets.backdrop_floors['light:31:30'],undefined);
    assert.equal(offsets.backdrop_floors['light:32:30'],-10);
    assert.equal(offsets.backdrop_floors['light:33:30'],-6);
    assert.equal(offsets.offsets['light:30:30'],32);
    assert.equal(offsets.offsets['light:32:30'],undefined);
    await element('heightOffsetRemove').onclick();
    assert.equal(offsets.backdrop_floors['light:33:30'],undefined);
    context.worldLayer='foreground';ui.layerChanged();
    assert.equal(element('heightOffsetLabel').textContent,'FG authored height');
    assert.equal(element('backdropFloorTools').hidden,true);
    assert.equal(element('heightRun').disabled,false);
    select([{x:30,y:30}]);element('heightOffset').value='31';await element('heightOffsetSave').onclick();
    assert.equal(offsets.offsets['light:30:30'],31);
    assert.equal(offsets.backdrop_floors['light:30:30'],-18);
    const foregroundLabels=[];
    ui.drawHeightLabels(new Proxy({fillText:text=>foregroundLabels.push(text)},{get:(o,k)=>o[k]||(()=>{})}));
    assert(foregroundLabels.includes('31') && !foregroundLabels.includes('-18') && !foregroundLabels.some(text=>text.endsWith(' /')));
    context.worldLayer='all';ui.layerChanged();
    assert.equal(element('backdropFloorTools').hidden,false);
    delete context.worldTileInk;
    context.fetch=async(url,options)=>url==='/api/height-offsets'&&options?.method==='PUT'?
        {ok:false,json:async()=>({error:'Profile changed externally'})}:queuedFetch(url,options);
    select([{x:32,y:30}]);element('heightOffset').value='48';await element('heightOffsetSave').onclick();
    assert.match(element('heightSaveQueueState').textContent,/NOT SAVED: Profile changed externally.*retained/);
    assert.equal(offsets.offsets['light:32:30'],undefined);
    assert.equal(context.window.heightOffsetsPending,true);
    console.log('Height UI mock: snapshot, stale rejection, explicit references and world isolation passed.');
}
main().catch(error => { console.error(error); process.exitCode = 1; });
