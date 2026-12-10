/* Editor-only controls. All expensive traversal happens in height-worker.js. */
'use strict';
// Pure viewport math is also exercised in Node; bounds are end-exclusive.
function heightVisibleBounds(x, y, scale, viewportWidth, viewportHeight) {
    if (![x, y, scale, viewportWidth, viewportHeight].every(Number.isFinite) || scale <= 0) return null;
    const clamp = n => Math.max(0, Math.min(512, n));
    const x0 = clamp(Math.floor(-x / (scale * 8))), y0 = clamp(Math.floor(-y / (scale * 8)));
    const x1 = clamp(Math.ceil((viewportWidth - x) / (scale * 8)));
    const y1 = clamp(Math.ceil((viewportHeight - y) / (scale * 8)));
    return {x0, y0, width: Math.max(0, x1 - x0), height: Math.max(0, y1 - y0)};
}
function heightSameBounds(a, b) {
    return a === b || !!a && !!b && ['x0', 'y0', 'width', 'height'].every(k => a[k] === b[k]);
}
if (typeof module !== 'undefined') module.exports = {heightVisibleBounds, heightSameBounds};
// Missing is never mapped to grayscale zero. Two-tone cells stay distinct from
// both artwork and valid grayscale at any zoom; conflicts use orange.
function heightPreviewColor(value, assigned, conflict, min, max, x, y) {
    if (!assigned) return (x + y) % 2 ? [255, 0, 220, 255] : [70, 0, 90, 255];
    if (conflict) return [255, 145, 0, 255];
    const gray = Math.round((value - min) / (max - min || 1) * 255);
    return [gray, gray, gray, 255];
}
if (typeof module !== 'undefined') module.exports.heightPreviewColor = heightPreviewColor;
// Ground-facing edges of the placed wall. Diagonal/corner walls can touch
// floor along either cardinal edge, not just at the diagonal tile's corner.
function heightGroundContactOffsets(annotation, flips) {
    if (!['wall','wall_corner','door','doorway'].includes(annotation?.role) ||
        annotation.context_dependent || !annotation.normals?.length) return [];
    const components={north:[0,-1],south:[0,1],east:[1,0],west:[-1,0]}, offsets=new Map();
    for (const normal of annotation.normals) {
        if (!/^(north|south|east|west|(?:north|south)_(?:east|west))$/.test(normal)) return [];
        for (const part of normal.split('_')) {
            let [dx,dy]=components[part];
            if (flips&1 && dx) dx=-dx;
            if (flips&2 && dy) dy=-dy;
            offsets.set(`${dx}:${dy}`,[dx,dy]);
        }
    }
    return [...offsets.values()];
}
if (typeof module !== 'undefined') module.exports.heightGroundContactOffsets = heightGroundContactOffsets;
const HEIGHT_ARRIVAL_OFFSETS = [[0,-1],[1,-1],[1,0],[1,1],[0,1],[-1,1],[-1,0],[-1,-1]];
const HEIGHT_ARRIVAL_NAMES = ['N','NE','E','SE','S','SW','W','NW'];
function heightArrivalLabels(mask) {
    return HEIGHT_ARRIVAL_NAMES.filter((_, bit) => mask & (1 << bit)).join('/') || 'none';
}
// Distinct categories can share a neighbor: e.g. the same edge was evaluated
// under different logical headings. Keep those arrows separately colored.
function heightArrivalEdges(first, accepted, conflicts) {
    const edges = [];
    for (let bit = 0; bit < 8; bit++) {
        const mask = 1 << bit, [dx,dy] = HEIGHT_ARRIVAL_OFFSETS[bit];
        if (accepted & mask) edges.push({dx,dy,kind:first & mask ? 'first' : 'agree'});
        if (conflicts & mask) edges.push({dx,dy,kind:'conflict'});
    }
    return edges;
}
if (typeof module !== 'undefined') Object.assign(module.exports, {heightArrivalEdges, heightArrivalLabels});
// Explicit authoring, not traversal: interpolate distances to two sampled
// boundaries clipped on scanlines, preserving bends rather than convexifying
// them. A separate selection can further restrict targets.
function heightBoundaryGradient(a, b, heightA, heightB, targets = null) {
    if (!a.length || !b.length) throw Error('Capture both boundaries first.');
    if (![heightA,heightB].every(v=>Number.isInteger(v)&&Math.abs(v)<=32767)) throw Error('Boundary heights must be integers in -32767…32767.');
    const valid=p=>Number.isInteger(p.x)&&Number.isInteger(p.y)&&p.x>=0&&p.x<512&&p.y>=0&&p.y<512;
    if (![...a,...b,...(targets||[])].every(valid)) throw Error('Invalid boundary/target coordinate.');
    const key=p=>`${p.x}:${p.y}`,ak=new Set(a.map(key)),bk=new Set(b.map(key));
    if (a.some(p=>bk.has(key(p)))) throw Error('Boundaries overlap; capture disjoint sets.');
    const points=[...new Map([...a,...b].map(p=>[key(p),p])).values()].sort((p,q)=>p.x-q.x||p.y-q.y);
    const center=ps=>ps.reduce((s,p)=>({x:s.x+p.x/ps.length,y:s.y+p.y/ps.length}),{x:0,y:0});
    const ca=center(a),cb=center(b),horizontal=Math.abs(cb.x-ca.x)>=Math.abs(cb.y-ca.y);
    const scan=horizontal?'y':'x',along=horizontal?'x':'y';
    function profile(samples){
        const rows=new Map();
        for(const p of samples){const row=rows.get(p[scan])||{min:Infinity,max:-Infinity};row.min=Math.min(row.min,p[along]);row.max=Math.max(row.max,p[along]);rows.set(p[scan],row);}
        const indices=[...rows.keys()].sort((x,y)=>x-y);
        for(let i=1;i<indices.length;i++){
            const start=indices[i-1],end=indices[i],lo=rows.get(start),hi=rows.get(end);
            for(let k=start+1;k<end;k++){const t=(k-start)/(end-start);rows.set(k,{min:lo.min+(hi.min-lo.min)*t,max:lo.max+(hi.max-lo.max)*t});}
        }
        return rows;
    }
    const pa=profile(a),pb=profile(b),positive=cb[along]>=ca[along];
    const ends=p=>{const indices=[...p.keys()];return {min:Math.min(...indices),max:Math.max(...indices)};};
    const ea=ends(pa),eb=ends(pb);
    // Close unequal spans with endpoint-to-endpoint caps, not extrapolated
    // boundary slopes or a convex hull that would bridge interior bends.
    function capped(p,extent,other,otherExtent,k,isA){
        if(p.has(k))return p.get(k);
        const end=k<extent.min?'min':'max',start=extent[end],finish=otherExtent[end];
        if(start===finish||k<Math.min(start,finish)||k>Math.max(start,finish))return null;
        const inward=isA===positive?'max':'min',opposite=isA===positive?'min':'max';
        const u=p.get(start)[inward],v=other.get(finish)[opposite];
        const value=u+(v-u)*(k-start)/(finish-start);
        return {min:value,max:value};
    }
    const singlePair=ak.size===1&&bk.size===1;
    const inside=p=>{
        // Two isolated endpoint tiles define a segment, not an area.
        if(singlePair){const u=a[0],v=b[0];return (p.x-u.x)*(v.y-u.y)===(p.y-u.y)*(v.x-u.x)&&p.x>=Math.min(u.x,v.x)&&p.x<=Math.max(u.x,v.x)&&p.y>=Math.min(u.y,v.y)&&p.y<=Math.max(u.y,v.y);}
        if(ak.has(key(p))||bk.has(key(p)))return true;
        const u=capped(pa,ea,pb,eb,p[scan],true),v=capped(pb,eb,pa,ea,p[scan],false);
        if(!u||!v)return false;
        const low=positive?u.max:v.max,high=positive?v.min:u.min;
        return p[along]>=low&&p[along]<=high;
    };
    // Multi-source Euclidean distance fields: O(world area + boundary samples),
    // not O(targets × samples). Exact separable squared-distance transform.
    function distances(samples) {
        const n=512,field=new Float64Array(n*n).fill(1e12);
        for(const p of samples)field[p.y*n+p.x]=0;
        function line(f) {
            const v=new Int32Array(n),z=new Float64Array(n+1),out=new Float64Array(n);let k=0;z[0]=-Infinity;z[1]=Infinity;
            for(let q=1;q<n;q++){let s;do{s=((f[q]+q*q)-(f[v[k]]+v[k]*v[k]))/(2*(q-v[k]));if(s<=z[k])k--;else break;}while(k>=0);k++;v[k]=q;z[k]=s;z[k+1]=Infinity;}
            k=0;for(let q=0;q<n;q++){while(z[k+1]<q)k++;out[q]=(q-v[k])**2+f[v[k]];}return out;
        }
        for(let y=0;y<n;y++)field.set(line(field.subarray(y*n,(y+1)*n)),y*n);
        for(let x=0;x<n;x++){const f=new Float64Array(n);for(let y=0;y<n;y++)f[y]=field[y*n+x];const out=line(f);for(let y=0;y<n;y++)field[y*n+x]=Math.sqrt(out[y]);}
        return field;
    }
    const da=distances(a),db=distances(b),values=[];
    const candidates=targets||(()=>{let y0=511,y1=0;for(const p of points){y0=Math.min(y0,p.y);y1=Math.max(y1,p.y);}const out=[];for(let y=y0;y<=y1;y++)for(let x=points[0].x;x<=points.at(-1).x;x++)out.push({x,y});return out;})();
    for(const p of new Map(candidates.map(p=>[key(p),p])).values())if(inside(p)){
        const i=p.y*512+p.x,t=da[i]/(da[i]+db[i]);
        values.push({x:p.x,y:p.y,height:ak.has(key(p))?heightA:bk.has(key(p))?heightB:Math.round(heightA+(heightB-heightA)*t)});
    }
    if(!values.length)throw Error('No target tiles between the boundaries.');
    return values;
}
if (typeof module !== 'undefined') module.exports.heightBoundaryGradient = heightBoundaryGradient;
if (typeof document !== 'undefined') (() => {
    const controls = document.createElement('div');
    controls.innerHTML = `<details id="heightViewControls" open><summary>Height controls</summary><div class="checks height-view-options">
      <label><input id="worldHeight" type="checkbox"><span>Heightmap (raw)</span></label>
      <label class="height-opacity"><span>Opacity</span><input id="heightOpacity" type="range" min="0" max="1" step=".05" value=".85"></label>
       <label title="Show wall weights at zoom 3× or higher"><input id="worldWeights" type="checkbox"><span>Wall weights (≥3×)</span></label>
       <label title="Show height labels at zoom 3× or higher"><input id="worldCalculatedHeights" type="checkbox"><span>Heights (≥3×)</span></label>
       <label title="Show physical tile bases instead of north-wall ramp controls"><input id="showNorthWallTileBases" type="checkbox"><span>Show north-wall tile bases</span></label>
       <label title="Show height traversal arrows at zoom 2× or higher"><input id="worldHeightArrows" type="checkbox"><span>Traversal arrows (≥2×)</span></label>
       <span>Scope: Visible area</span>
       <label for="heightAlgorithm"><span>Height algorithm</span></label>
        <select id="heightAlgorithm"><option value="directional">Directional walk</option><option value="ground-anchored">Ground-anchored (preview)</option><option value="ground-anchored-walk">Ground-anchored walk (preview)</option></select>
          <button id="heightRun">Recalculate heights</button><button id="heightRunPrevious" disabled>Recalc previous area</button><button id="heightCancel" disabled>Cancel</button>
         <button id="heightPublish" type="button" disabled title="Replace the selected profile's calculated layer in the preview area. Keeps baked offsets.">Publish calculated heights</button></div>
        <div id="heightActivity" role="status" aria-live="polite" style="height:1.4em;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;flex-shrink:0;font-weight:bold">Idle — no calculation yet</div>
       <div class="height-reference-controls"><button id="heightAnchor" title="Use the selected tile as the height calculation reference">Use selected reference</button>
        <label><span>Reference height</span><input id="heightReference" type="number" step="any" value="0"></label>
        <button id="heightFindWallMismatches" type="button" aria-pressed="false" title="Compare wall heights with adjacent dry floor on the placed facing side">Highlight wall–ground mismatches</button>
        <div id="heightWallMismatchStatus" class="hint" role="status"></div></div></details>
       <div style="display:flex;gap:8px;align-items:center;flex-wrap:wrap"><span id="heightOffsetCell">Select a map cell</span>
          <label><span id="heightOffsetLabel">FG authored height</span> <input id="heightOffset" type="number" min="-32767" max="32767" step="1" style="width:90px"></label>
        <label><input id="heightOffsetAll" type="checkbox"> Apply to all instances in this world</label>
          <button id="heightOffsetSave">Save offset</button><button id="heightOffsetRemove">Remove offset</button><button id="heightTerrainRemove">Remove per-pixel heights</button><button id="heightOffsetBake">Bake Current Offset</button>
         </div><div style="display:flex;gap:8px;align-items:center;flex-wrap:wrap">
          <label>Adjust offsets by <input id="heightOffsetDelta" type="number" step="1" value="0" style="width:80px"></label><label title="Adjust existing authored scalar offsets only; skip calculated and unauthored tiles. Applies only to adjustments."><input id="heightOffsetAuthoredOnly" type="checkbox"> Only authored heights</label><button id="heightOffsetAdjust">Apply adjustment</button>
        <span id="heightOffsetState" class="hint"></span><span id="heightSaveQueueState" class="hint" role="status"></span></div>
         <div id="backdropFloorTools"><label title="Floor height where the SNES backdrop is visible through BG2. Applies to exact selected coordinates.">BG authored height <input id="backdropFloorOffset" type="number" min="-32767" max="32767" step="1" style="width:90px"></label>
           <button id="backdropFloorSave">Save offset</button><button id="backdropFloorRemove">Remove offset</button><span id="backdropFloorStatus" class="hint" role="status"></span></div>
        <details><summary>Author gradient between two boundaries</summary>
        <div style="display:flex;gap:8px;flex-wrap:wrap">
        <button id="gradientA">Capture selection as A</button><label>A height <input id="gradientHeightA" type="number" step="1" value="48" style="width:70px"></label>
        <button id="gradientB">Capture selection as B</button><label>B height <input id="gradientHeightB" type="number" step="1" value="32" style="width:70px"></label>
        <label><input id="gradientMask" type="checkbox"> Fill current selection only</label>
        <button id="gradientPreview">Preview gradient</button><button id="gradientSave" disabled>Save preview</button><button id="gradientClear">Clear gradient</button></div>
        <div id="gradientStatus" class="hint" role="status">Capture two disjoint tile sets in the same world. Nothing is saved until confirmed.</div>
        <div class="hint">Rounded distance interpolation between sampled tiles, clipped between boundary shapes row by row for left/right boundaries or column by column for upper/lower boundaries (orientation inferred). Gaps in boundary samples are linearly connected. Unequal line lengths close with straight caps connecting corresponding endpoints, filling to both ends without extending beyond those caps or bridging boundary bends. Use a target selection for complex shapes. Saving replaces existing scalar offsets in the previewed area. Preview is purple, not traversal coverage; inspect before saving. Shared metadata and per-pixel terrain are unchanged.</div></details>
        <div id="heightStatus" class="hint" role="status" style="height:1.4em;white-space:nowrap;overflow:hidden;text-overflow:ellipsis">Not calculated.</div>
       <details id="heightHelp"><summary style="cursor:pointer">Help &amp; details</summary>
       <div style="height:180px;overflow:auto;padding:6px 0">
       <div id="heightAnchorInfo" class="hint"></div><div id="heightBounds" class="hint"></div>
          <div class="hint">All three algorithms work in both worlds and require an explicit reference in the calculation area.
           Ground-anchored calculations remain previews until you publish. Publish calculated heights replaces the calculated layer in the reviewed rectangle and world. Save offset and Bake Current Offset write the separate authored layer in the selected profile. Reload that profile in Snes9x after publishing.
           Ground-anchored walks ignore saved wall weights: dry ground and an adjoining wall share a base, cardinal south rises 8 per tile, north/east/west rise 16, and diagonal axes each contribute 8 south or 16 north. Water entry uses 0 for south/east/west, 8 for southeast/southwest and 16 for north/northeast/northwest. Supported wall fits use independent contacts; disagreements remain conflicts. No height transfers directly between diagonal and cardinal walls. Authored heights are preserved.
         The following weighted traversal rules describe Directional walk only:
        Authored BG2 placement offsets are absolute traversal heights: incoming heights reset to the authored value, then propagation continues. Only reached tiles reset; offsets do not launch independent seeds. A saved zero is an explicit reset. Remove offset restores automatic traversal.
         Saved offsets use native profile units (no scaling). Per-tile bases drive traversal; per-pixel terrain is independent additive detail and never blocks scalar propagation. Saving an offset enables the native authored-overworld-offsets mode.
           Adjust offsets by adds a signed integer to each selected location's scalar base. In Background mode, adjustments and baking use only authored background heights, and gradients skip cells without a background layer. Foreground calculations and per-pixel heights apply to FG only.
           For foreground adjustments, authored bases take precedence over calculated values; stale/conflicting numeric values and display-default zero are accepted just like baking. Missing scalar bases or unrepresentable results reject the whole adjustment. Per-pixel detail is preserved, not baked into the base.
      Outward directional wavefront; non-wall tiles launch perpendicular traversals toward unassigned neighbors.
       All walls and wall corners continue their crossing without launching perpendicular traversals; outward branching resumes on non-wall tiles.
       Travel along cardinal wall faces is straight-only: E/W on N/S-facing walls, N/S on E/W-facing walls. Branching resumes after leaving those faces.
        Climbing adds the destination wall's height contribution on entry; descending subtracts the source wall's on exit. Cardinal and diagonal walls use 2× the saved weight in both worlds. Authored bases and the reference height are used as entered.
       Direct cardinal-wall ↔ diagonal-wall transitions stop before transferring height; floor entry/exit remains allowed.
       Placed south/east/west doorways use the matching wall-plane rise (8/16/16), independent of saved tile weight.
      Magenta cross = reference; cyan dashed box = calculated bounds. Outside calculated bounds is unknown/transparent.
         Magenta/dark-purple checker = NO HEIGHT; orange = conflicting arrival (first height retained).
         Recalc heights (prev area) reuses the last successfully calculated bounds for this world with current saved inputs and reference, even after panning or zooming. Failed or cancelled calculations do not replace that area. The reference must be inside the calculation area.
           Heights and wall weights are mutually exclusive. Saved authored bases take priority and appear immediately in cyan, or magenta when the calculation did not reach that cell. Per-pixel terrain shows a blue integer min-max label and its 8×8 grayscale field, added to the authored or calculated base (display-default zero if unavailable). Pixel detail never changes scalar traversal. Per-pixel heights must be stored as integers; normal saves do not round or rewrite them. Remove per-pixel heights preserves scalar offsets and normals. Baking, adjusting and gradients edit only the scalar base, never the pixel detail. Unreached cells without authored bases still lack calculated heights; displaying authored detail is not traversal coverage. Conflicts are orange; stale calculated labels fade. Display-only default zeros are not assigned traversal heights.
       Agreeing arrivals continue in new directions; repeated coordinate/direction states and conflicts stop.
        East branches to NE SW/NE-facing and SE NW/SE-facing walls, plus E except diagonal-to-diagonal (placement flips applied).
        West branches to NW SE/NW-facing and SW NE/SW-facing walls, plus W with the same lateral restriction.
       Boundaries and unresolved metadata stop paths. No automatic filling of missed tiles.
       No smoothing, reconciliation or runtime geometry. Weight 0 disables a wall contribution.</div>
       <div id="heightArrowLegend" class="hint">Traversal arrows: cyan = first arrival; white = agreeing arrival; red = conflicting arrival. Arrowheads point toward the reached tile. Recalculate to record paths.</div>
        <div id="heightStatusDetail" class="hint"></div><div id="heightRuntimeStorage" class="hint" style="overflow-wrap:anywhere"></div><div id="heightStorage" class="hint" style="overflow-wrap:anywhere"></div>
       <div id="heightPlacement" class="hint"></div></div></details>`;
    worldPane.insertBefore(controls, document.getElementById('worldViewport'));
    const sidebar=document.getElementById('worldHeightSidebar');
    if(sidebar)sidebar.append(document.getElementById('heightViewControls'));
    const el = id => document.getElementById(id);
    const algorithmLabels = {'directional':'Current directional walk', 'ground-anchored':'Ground-anchored walls', 'ground-anchored-walk':'Ground-anchored walk'};
    // Dynamic text must not resize the viewport it describes: that would create
    // a ResizeObserver -> changed bounds -> stale text -> resize feedback loop.
    controls.style.flexShrink = '0';
    // The closed help panel takes only its summary row; open content has a
    // fixed scroll area so changing diagnostics cannot resize the map.
    let config = null, result = null, image = null, generation = 0, resultGeneration = -1;
    let wallMismatchAudit = null, resultEditGeneration = -1;
    let calculated = null;
    const calculatedImages = new Map();
    function installCalculated(value) {
        const raw = value.cells ? window.atob(value.cells) : null;
        if (raw && raw.length !== 2*512*512*3) throw Error('Invalid calculated height layer size');
        calculated = {...value, raw, northWalls:new Map((value.northWallRamps ?? []).map(row=>[`${row[0]}:${row[1]}`,row]))};
        calculatedImages.clear();
        terrainImages.clear();
        clearWallMismatchAudit();
        showRuntimeStorage();
    }
    async function readCalculated() {
        const response = await fetch('/api/calculated-heights', {cache:'no-store'}), value = await response.json();
        if (!response.ok) throw Error(value.error);
        return value;
    }
    function calculatedCell(world,x,y) {
        const raw = calculated?.raw;
        if (!raw || x<0 || x>=512 || y<0 || y>=512) return [0,0];
        const i = 3*((world==='dark'?512*512:0)+y*512+x);
        const bits = raw.charCodeAt(i+1) | raw.charCodeAt(i+2)<<8;
        return [raw.charCodeAt(i), (bits ^ 32768)-32768];
    }
    function publishedNorthWall(world,x,y) {
        if (world !== 'light' || world !== worldName || !worldGrid || !worldManifest || !offsetConfig) return null;
        const row = calculated?.northWalls.get(`${x}:${y}`);
        if (!row) return null;
        const cell = worldRecord(x,y);
        if (worldManifest.content_ids[cell.id] !== row[2] || cell.flips !== row[3]) return null;
        return row[5] === -16 || (offsetConfig.offsets[`light:${x}:${y}`] ?? null) === row[7] ? row : null;
    }
    // View/layout changes stale overlay scope, not explicit saves of captured numbers.
    let editGeneration = 0;
    let offsetConfig = null, offsetSelection = '', offsetBusy = false;
    function showRuntimeStorage() {
        const path = offsetConfig?.path;
        el('heightRuntimeStorage').textContent = path ?
            `Baked offsets: ${path} · Calculated heights: ${calculated?.path ?? 'no companion file selected'}${offsetConfig.enabled ? '' : ' · Runtime overworld offsets disabled'}` :
            'Select a profile to save runtime height layers.';
    }
    const pendingOffsets=[];
    let offsetSaveError=null;
    const layerMode=()=>typeof worldLayer==='undefined'?'all':worldLayer;
    const backgroundMode=()=>layerMode()==='background';
    const offsetEndpoint=background=>background?'/api/backdrop-floors':'/api/height-offsets';
    const authoredOffsets=background=>background?offsetConfig?.backdrop_floors:offsetConfig?.offsets;
    const hasBackdrop=(x,y)=>typeof worldHasBackdrop==='function' && worldHasBackdrop(x,y);
    function applyOffsetEdit(edit){
        const offsets=authoredOffsets(edit.background);
        for(const {x,y,offset} of edit.values){const key=`${edit.world}:${x}:${y}`;
            if(offset===null)delete offsets[key];else offsets[key]=offset;
            if(!edit.background){if(offset===null)delete offsetConfig.heights[key];else offsetConfig.heights[key]=offset;}
        }
    }
    function showOffsetQueue(){
        window.heightOffsetsPending=!!pendingOffsets.length;
        // The legacy revision poll uses this latch; keep it suspended while
        // a profile write could otherwise be mistaken for an external edit.
        saving=!!pendingOffsets.length;
        el('heightSaveQueueState').textContent=offsetSaveError?`NOT SAVED: ${offsetSaveError}. ${pendingOffsets.length} edits retained in this page; do not close or reload.`:
            pendingOffsets.length?`${pendingOffsets.length} height edits saving in background…`:'All height edits saved to disk';
    }
    window.addEventListener?.('beforeunload',event=>{
        if(pendingOffsets.length){event.preventDefault();event.returnValue='';}
    });
    const terrainImages=new Map();
    function terrainRange(key){
        const pixels=offsetConfig?.terrain_heights?.[key];
        if(!pixels)return null;
        const base=terrainBase(key);
        return {min:Math.min(...pixels)+base,max:Math.max(...pixels)+base};
    }
    function terrainBase(key){
        const [world,x,y]=key.split(':');
        if(world!==worldName)return offsetConfig.offsets[key]??0;
        const base=scalarHeight(Number(x),Number(y)).value;
        return Number.isFinite(base)?base:0;
    }
    function heightDisplayScale(stats,world){
        let min=stats?.min??Infinity,max=stats?.max??-Infinity;
        for(const key of Object.keys(offsetConfig?.terrain_heights||{}))if(key.startsWith(world+':')){const r=terrainRange(key);min=Math.min(min,r.min);max=Math.max(max,r.max);}
        return {min:Number.isFinite(min)?min:0,max:Number.isFinite(max)?max:0};
    }
    el('heightTerrainRemove').onclick=async()=>{
        if(backgroundMode()||offsetBusy||pendingOffsets.length||!offsetConfig?.path)return;
        const world=worldName,locations=offsetLocations().filter(p=>offsetConfig.terrain.includes(`${world}:${p.x}:${p.y}`));
        if(!locations.length){el('heightOffsetState').textContent='No selected locations have per-pixel terrain heights.';return;}
        if(!window.confirm(`Remove per-pixel height arrays from ${locations.length} selected locations in ${world} world?\n\nScalar offsets, per-pixel normals, shared artwork and other locations are preserved. This cannot be undone in the editor.`))return;
        const revision=meta.revision;offsetBusy=true;showOffset();
        const job=async()=>{
            try{
                await flushSemantics();
                if(meta.revision!==revision)throw Error('Profile changed; reload and review the selection.');
                saving=true;
                const response=await fetch('/api/height-offsets',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':revision},body:JSON.stringify({world,locations,action:'remove-terrain-heights'})});
                const value=await response.json();if(!response.ok)throw Error(value.error);
                offsetConfig=value;meta.revision=value.revision;terrainImages.clear();invalidate();refreshHeightImage();await readConfig();drawWorld();
                showOffset(true);el('heightOffsetState').textContent=`Removed per-pixel heights from ${locations.length} locations; scalar offsets and normals preserved. Recalculate heights.`;
            }catch(error){el('heightOffsetState').textContent='Not removed: '+error.message;}
            finally{saving=false;offsetBusy=false;showOffset();}
        };
        saveQueue=saveQueue.catch(()=>{}).then(job);await saveQueue;
    };
    let gradientA=null,gradientB=null,gradientPreview=null;
    function clearGradientPreview(){gradientPreview=null;el('gradientSave').disabled=true;}
    for(const [id,side] of [['gradientA','A'],['gradientB','B']])el(id).onclick=()=>{
        const points=offsetLocations();
        if(!points.length)return;
        if(side==='A')gradientA={world:worldName,points};else gradientB={world:worldName,points};
        clearGradientPreview();el('gradientStatus').textContent=`Captured ${side}: ${points.length} locations in ${worldName}. A: ${gradientA?.points.length||0}; B: ${gradientB?.points.length||0}.`;drawWorld();
    };
    for(const id of ['gradientHeightA','gradientHeightB','gradientMask'])el(id).oninput=()=>{clearGradientPreview();drawWorld();};
    el('gradientClear').onclick=()=>{gradientA=gradientB=null;clearGradientPreview();el('gradientStatus').textContent='Gradient cleared; profile unchanged.';drawWorld();};
    el('gradientPreview').onclick=()=>{
        clearGradientPreview();
        try{
            const background=backgroundMode(), offsets=authoredOffsets(background);
            if(!offsetConfig?.path||!offsets||running||offsetBusy||pendingOffsets.length)throw Error('Load a compatible profile and finish pending height operations first.');
            if(gradientA?.world!==worldName||gradientB?.world!==worldName)throw Error('Capture both boundaries in the current world.');
            const ta=el('gradientHeightA').value.trim(),tb=el('gradientHeightB').value.trim();
            if(!ta||!tb)throw Error('Enter both boundary heights.');
            const candidates=heightBoundaryGradient(gradientA.points,gradientB.points,Number(ta),Number(tb),el('gradientMask').checked?offsetLocations():null);
            const values=[],heights=new Map();let replaced=0;
            for(const p of candidates){
                if(background && !hasBackdrop(p.x,p.y))continue;
                const key=`${worldName}:${p.x}:${p.y}`;
                if(Object.hasOwn(offsets,key))replaced++;
                const scalar=p.height;
                if(!Number.isInteger(scalar)||Math.abs(scalar)>32767)throw Error(`Cell (${p.x}, ${p.y}) cannot represent this height as a scalar offset.`);
                values.push({x:p.x,y:p.y,offset:scalar});heights.set(`${p.x}:${p.y}`,p.height);
            }
            if(!values.length)throw Error('No writable targets.');
            gradientPreview={world:worldName,background,values,heights,replaced,revision:meta.revision,generation:editGeneration};
            el('gradientSave').disabled=false;
            el('gradientStatus').textContent=`Preview: ${values.length} offsets; ${replaced} existing offsets will be overwritten. Review purple cells; nothing changes until you save and confirm.`;
        }catch(error){el('gradientStatus').textContent='No preview: '+error.message;}
        drawWorld();
    };
    el('gradientSave').onclick=async()=>{
        const preview=gradientPreview;
        if(!preview||offsetBusy||running||pendingOffsets.length)return;
        const fresh=()=>gradientPreview===preview&&preview.world===worldName&&preview.background===backgroundMode()&&preview.revision===meta.revision&&preview.generation===editGeneration;
        if(!fresh()){clearGradientPreview();el('gradientStatus').textContent='Preview stale; preview again before saving.';return;}
        if(!window.confirm(`Save ${preview.values.length} ${preview.background?'background':'foreground'} gradient placement offsets in ${preview.world} world?\n\n${preview.replaced} existing scalar offsets will be overwritten. Only purple preview cells are written. Shared tile metadata and per-pixel terrain are unchanged.`))return;
        offsetBusy=true;showOffset();
        const job=async()=>{
            try{
                await flushSemantics();
                if(!fresh())throw Error('Inputs changed; preview again before saving.');
                saving=true;
                const response=await fetch(offsetEndpoint(preview.background),{method:'PUT',headers:{'Content-Type':'application/json','If-Match':preview.revision},body:JSON.stringify({world:preview.world,values:preview.values})});
                const value=await response.json();if(!response.ok)throw Error(value.error);
                offsetConfig=value;meta.revision=value.revision;clearGradientPreview();invalidate();refreshHeightImage();await readConfig();drawWorld();
                el('gradientStatus').textContent=`Saved ${preview.values.length} gradient offsets. ${preview.background?'Only background heights changed.':'Recalculate heights to check arrivals; authored values do not imply traversal coverage.'}`;
            }catch(error){clearGradientPreview();el('gradientStatus').textContent='Gradient not saved: '+error.message;}
            finally{saving=false;offsetBusy=false;showOffset();}
        };
        saveQueue=saveQueue.catch(()=>{}).then(job);await saveQueue;
    };
    const offsetKey = () => worldCell ? `${worldName}:${worldCell.x}:${worldCell.y}` : '';
    const selectedLocations = () => typeof worldSelection !== 'undefined' && worldActive && worldSelection.size ?
        [...worldSelection.values()].map(({x,y})=>({x,y})) : worldCell ? [{...worldCell}] : [];
    const offsetLocations = () => backgroundMode()?selectedLocations().filter(({x,y})=>hasBackdrop(x,y)):selectedLocations();
    const offsetSelectionKey = () => `${layerMode()}:${worldName}:` + offsetLocations().map(({x,y})=>`${x}:${y}`).sort().join(',');
    function backdropLocations() {
        return offsetLocations().filter(({x,y})=>{
            const saved=offsetConfig?.backdrop_floors?.[`${worldName}:${x}:${y}`];
            return saved!==undefined || (typeof worldTileInk==='function' && worldTileInk(x,y)?.includes(0));
        });
    }
    async function saveBackdropFloor(remove) {
        const world=worldName,locations=backdropLocations();
        if (layerMode()!=='all' || !locations.length || !offsetConfig?.path || !offsetConfig.backdrop_floors || offsetBusy || pendingOffsets.length) return;
        const text=el('backdropFloorOffset').value.trim(), offset=remove?null:Number(text);
        if (!remove && (!text || !Number.isInteger(offset) || Math.abs(offset)>32767)) {
            el('backdropFloorStatus').textContent='Enter an integer from -32767 to 32767.';
            return;
        }
        const revision=offsetConfig.revision;
        offsetBusy=true; showOffset();
        const job=async()=>{
            try {
                await flushSemantics();
                if (meta.revision!==revision) throw Error('Profile changed; reload and review the selection.');
                saving=true;
                const response=await fetch(offsetEndpoint(true),{method:'PUT',headers:{'Content-Type':'application/json','If-Match':revision},
                    body:JSON.stringify({world,values:locations.map(at=>({...at,offset}))})});
                const value=await response.json();
                if (!response.ok) throw Error(value.error);
                offsetConfig=value;meta.revision=value.revision;
                invalidate();await readConfig();refreshHeightImage();drawWorld();showOffset(true);
                el('backdropFloorStatus').textContent=remove?'Backdrop floor removed.':'Backdrop floor saved.';
            } catch(error) { el('backdropFloorStatus').textContent=error.message; }
            finally { saving=false;offsetBusy=false;showOffset(); }
        };
        saveQueue=saveQueue.catch(()=>{}).then(job);await saveQueue;
    }
    el('backdropFloorSave').onclick=()=>saveBackdropFloor(false);
    el('backdropFloorRemove').onclick=()=>saveBackdropFloor(true);
    el('backdropFloorOffset').onkeydown=e=>{if(e.key==='Enter'){e.preventDefault();return saveBackdropFloor(false);}};
    function showOffset(force = false) {
        const key = offsetKey(), locations = offsetLocations(), selectionKey = offsetSelectionKey();
        const background=backgroundMode(), offsets=authoredOffsets(background);
        const available = !!locations.length && !!offsetConfig?.path && !!offsets && !offsetBusy;
        el('heightOffsetLabel').textContent=background?'BG authored height':'FG authored height';
        el('backdropFloorTools').hidden=layerMode()!=='all';
        el('heightTerrainRemove').hidden=background;
        el('heightOffsetSave').disabled = !available;
        el('heightOffsetRemove').disabled = !available;
        el('heightTerrainRemove').disabled = !available || !!pendingOffsets.length || !locations.some(p=>offsetConfig?.terrain.includes(`${worldName}:${p.x}:${p.y}`));
        el('heightOffsetBake').disabled = !available || running || !!pendingOffsets.length;
        el('heightOffsetAdjust').disabled = !available || running || !!pendingOffsets.length;
        el('heightOffsetDelta').disabled = !available || running;
        el('heightOffsetAuthoredOnly').disabled = !available || running;
        el('heightOffsetBake').title = 'Save selected scalar bases, including conflicting or stale results you accept. Pixel detail is preserved separately; a min-max label is not baked into the base.';
        el('heightOffset').disabled = !available;
        el('heightOffsetAll').disabled = !available;
        const backdrop=backdropLocations(), floors=backdrop.map(({x,y})=>offsetConfig?.backdrop_floors?.[`${worldName}:${x}:${y}`]);
        const backdropUnsupported=offsetConfig && !offsetConfig.backdrop_floors;
        el('backdropFloorOffset').disabled=el('backdropFloorSave').disabled=!available || backdropUnsupported || !backdrop.length || !!pendingOffsets.length;
        el('backdropFloorRemove').disabled=el('backdropFloorSave').disabled || !floors.some(v=>v!==undefined);
        if (!force && selectionKey === offsetSelection) return;
        offsetSelection = selectionKey;
        el('heightOffsetCell').textContent = locations.length > 1 ? `${worldName} · ${locations.length} selected locations · BG2` : key ? `${worldName} cell (${worldCell.x}, ${worldCell.y}) · BG2` : 'Select a map cell';
        const values = locations.map(({x,y})=>offsets?.[`${worldName}:${x}:${y}`]);
        const ramp = locations.length === 1 ? publishedNorthWall(worldName,locations[0].x,locations[0].y) : null;
        const mixed = values.some(value=>value!==values[0]);
        const value = mixed ? undefined : values[0];
        el('heightOffset').placeholder = mixed ? '–' : '';
        el('heightOffset').value = value === undefined ? '' : String(value);
        const sameFloor=floors.every(v=>v===floors[0]);
        el('backdropFloorOffset').value=sameFloor && floors[0]!==undefined?String(floors[0]):'';
        el('backdropFloorOffset').placeholder=!sameFloor?'Mixed':backdrop.length?'Not authored':'Unavailable';
        el('backdropFloorStatus').textContent=backdropUnsupported?'Restart the Tile Semantics server to enable backdrop-floor editing.':
            backdrop.length?`${backdrop.length} selected backdrop cell(s). Without a floor override, the runtime may borrow the BG2 height.`:'';
        if (background) {
            el('heightOffsetCell').textContent=locations.length>1?`${worldName} · ${locations.length} selected locations`:
                locations.length?`${worldName} cell (${locations[0].x}, ${locations[0].y})`:'Select a tile with a background layer';
            el('heightOffsetState').textContent=backdropUnsupported?'Restart the Tile Semantics server to edit background heights.':
                mixed?'Mixed background heights.':value===undefined?'No authored background height.':'Only background offsets are edited in this mode.';
            return;
        }
        el('heightOffsetState').textContent = !offsetConfig?.path ? 'Requires a loaded profile' :
            locations.length > 1 ? `${mixed ? 'Mixed scalar offsets' : value === undefined ? 'No authored scalar offsets' : `Authored scalar offset ${value}`} · Save/remove applies to all ${locations.length} locations; per-pixel terrain preserved` :
            ramp && ramp[5] !== -16 ? `Published ramp control ${ramp[6]} · physical base ${Number((ramp[4]/3).toFixed(3))}. The scalar field edits the separate placement offset.` :
            terrainRange(key) ? `Per-pixel heights: ${terrainRange(key).min}-${terrainRange(key).max}; scalar base ${scalarHeight(worldCell.x,worldCell.y).value} (authored, calculated or display-default). Pixel detail does not affect traversal. Remove per-pixel heights preserves normals and scalar.` :
            Object.hasOwn(offsetConfig.heights, key) ? `Authored traversal height ${offsetConfig.heights[key]}${offsetConfig.enabled ? '' : ' (native offset mode disabled)'}` : 'Automatic traversal (no authored height)';
    }
    async function readOffsets() {
        const response = await fetch('/api/height-offsets', {cache:'no-store'}), value = await response.json();
        if (!response.ok) throw Error(value.error);
        if (meta && value.revision !== meta.revision) throw Error('Profile/metadata changed elsewhere; reload before editing or calculating.');
        offsetConfig = value; showRuntimeStorage(); terrainImages.clear(); refreshHeightImage(); showOffset(true); drawWorld();
        return value;
    }
    async function saveOffset(remove, bake = false, adjust = false) {
        if (!worldCell || !offsetConfig?.path || offsetBusy || offsetSaveError || (bake&&pendingOffsets.length)) return;
        const background=backgroundMode(), offsets=authoredOffsets(background);
        let locations = offsetLocations();
        if (!locations.length || !offsets) return;
        const world = worldName, key = offsetSelectionKey(), allInstances=el('heightOffsetAll').checked;
        const authoredOnly=adjust&&el('heightOffsetAuthoredOnly').checked;
        let skipped=0;
        const text = el('heightOffset').value.trim(), offset = remove ? null : Number(text);
        if (!bake && !remove && (!text || !Number.isInteger(offset) || Math.abs(offset) > 32767)) {
            el('heightOffsetState').textContent = 'Not saved: enter an integer from -32767 to 32767.'; return;
        }
        if(allInstances) {
            const aliases=new Set();
            for(const {x,y} of locations) {
                const id=worldManifest.content_ids[worldRecord(x,y).id],tile=worldTarget(id);
                if(!tile){el('heightOffsetState').textContent='Not saved: a selected location has no editable tile type.';return;}
                for(const alias of tile.aliases||[tile.content_id])aliases.add(alias);
            }
            locations=[];
            for(let y=0;y<512;y++)for(let x=0;x<512;x++)
                if(aliases.has(worldManifest.content_ids[worldRecord(x,y).id])&&(!background||hasBackdrop(x,y)))locations.push({x,y});
        }
        let values;
        let delta=0;
        if(bake) {
            try {
                if(running)throw Error('Wait for the calculation to finish before baking or adjusting.');
                if(adjust) {
                    const text=el('heightOffsetDelta').value.trim();
                    delta=Number(text);
                    if(!text||!Number.isSafeInteger(delta))throw Error('Enter a signed integer adjustment.');
                }
                if(authoredOnly){
                    const count=locations.length;
                    locations=locations.filter(({x,y})=>Object.hasOwn(offsets,`${world}:${x}:${y}`));
                    skipped=count-locations.length;
                    if(!locations.length)throw Error(`No authored scalar heights in the target area; ${skipped} unauthored locations skipped. Nothing changed.`);
                }
                values=locations.map(({x,y})=>{
                    const ramp = background?null:publishedNorthWall(world,x,y);
                    if (!authoredOnly && ramp && ramp[5] !== -16)
                        throw Error(`Cell (${x}, ${y}) uses a published ramp. Its control height is not a scalar offset.`);
                    const height=background||authoredOnly?offsets[`${world}:${x}:${y}`]:scalarHeight(x,y).value;
                    if(!Number.isFinite(height))throw Error(background?`Cell (${x}, ${y}) has no authored background height to ${adjust?'adjust':'bake'}.`:`Cell (${x}, ${y}) shows ?; there is no numeric height to ${adjust?'adjust':'bake'}.`);
                    const scalar=height+delta;
                    if(!Number.isInteger(scalar)||Math.abs(scalar)>32767)throw Error(`Cell (${x}, ${y}) cannot be saved as an integer offset in -32767…32767.`);
                    return {x,y,offset:scalar};
                });
            } catch(error){el('heightOffsetState').textContent=(adjust?'Not adjusted: ':'Not baked: ')+error.message;return;}
        }
        if(allInstances) {
            const action=adjust?`Adjust each ${authoredOnly?'authored scalar':'displayed'} height by ${delta>=0?'+':''}${delta}${authoredOnly?` (${skipped} unauthored locations skipped)`:''}`:bake?'Bake each displayed height':remove?'Remove authored scalar offsets':`Set authored scalar offset to ${offset}`;
            if(!window.confirm(`${action} for ALL ${locations.length} matching tile locations in the ${world==='light'?'Light':'Dark'} World?\n\nThis includes matching artwork aliases outside your selection and visible area, even where the artwork is used in a different context. Existing ${background?'background':'foreground'} offsets will be replaced${remove?' or removed':''}. The other layer, other world and per-pixel terrain are unchanged.\n\nConfirm to save, or Cancel to leave the profile unchanged.`)) {
                el('heightOffsetState').textContent='Cancelled — no offsets saved.';return;
            }
        }
        if(!bake){
            const edit={background,world,values:locations.map(({x,y})=>({x,y,offset}))};
            pendingOffsets.push(edit);applyOffsetEdit(edit);invalidate();refreshHeightImage();showOffset(true);showOffsetQueue();
            const job=async()=>{
                if(offsetSaveError)return;
                try{
                    await flushSemantics();
                    const response=await fetch(offsetEndpoint(edit.background),{method:'PUT',headers:{'Content-Type':'application/json','If-Match':meta.revision},body:JSON.stringify({world:edit.world,values:edit.values})});
                    const value=await response.json();if(!response.ok)throw Error(value.error);
                    pendingOffsets.splice(pendingOffsets.indexOf(edit),1);
                    offsetConfig=value;meta.revision=value.revision;
                    for(const pending of pendingOffsets)applyOffsetEdit(pending);
                    terrainImages.clear();
                    if(!pendingOffsets.length)await readConfig();
                    refreshHeightImage();showOffset(true);drawWorld();
                }catch(error){offsetSaveError=error.message;}
                finally{showOffsetQueue();showOffset();}
            };
            saveQueue=saveQueue.catch(()=>{}).then(job);
            await saveQueue;
            return;
        }
        const bakeRevision=meta.revision, bakeWeights=config?.revision;
        offsetBusy = true; invalidate(); showOffset();
        const bakeGeneration=editGeneration;
        el('heightOffsetState').textContent = 'Saving placement offset…';
        const job = async () => {
            try {
                await flushSemantics();
                if(!background) {
                    const response=await fetch('/api/weights',{cache:'no-store'}),current=await response.json();
                    const operation=adjust?'adjustment':'bake';
                    if(!response.ok)throw Error(current.error||`Cannot verify saved inputs for the ${operation}.`);
                    if(current.revision!==bakeWeights||meta.revision!==bakeRevision)
                        throw Error(`Saved profile, metadata or weights changed while preparing the ${operation}; review the displayed heights and try again.`);
                }
                if(editGeneration!==bakeGeneration||worldName!==world||backgroundMode()!==background||meta.revision!==bakeRevision)
                    throw Error(`Editing inputs changed while preparing the ${adjust?'adjustment':'bake'}; review the displayed heights and try again.`);
                saving = true;
                const response = await fetch(offsetEndpoint(background), {method:'PUT',
                    headers:{'Content-Type':'application/json','If-Match':meta.revision},
                    body:JSON.stringify({world,values})});
                const value = await response.json();
                if (!response.ok) throw Error(value.error);
                offsetConfig = value; meta.revision = value.revision; terrainImages.clear();
                refreshHeightImage();
                await readConfig();
                drawWorld();
                if (key === offsetSelectionKey()) { showOffset(true); el('heightOffsetState').textContent += adjust ? ` · Adjusted ${locations.length} ${authoredOnly?'authored':'displayed'} heights by ${delta>=0?'+':''}${delta}${authoredOnly?`; ${skipped} unauthored locations skipped`:''}` : bake ? ` · Baked ${locations.length} displayed heights` : remove ? locations.length > 1 ? ' · Offsets removed' : ' · Offset removed' : allInstances ? ` · Saved to profile for all ${locations.length} matching locations in ${world} world` : ' · Saved to profile'; }
            } catch (error) {
                el('heightOffsetState').textContent = 'Not saved: ' + error.message; throw error;
            } finally { saving = false; offsetBusy = false; showOffset(); }
        };
        saveQueue = saveQueue.catch(() => {}).then(job); saveQueue.catch(() => {});
        await saveQueue.catch(() => {});
    }
    el('heightOffsetSave').onclick = () => saveOffset(false);
    el('heightOffset').onkeydown = event => {
        if (event.key === 'Enter' && !event.isComposing) {
            event.preventDefault();
            const saved=saveOffset(false);
            // Restore synchronously, never after a disk response: a late save
            // must not steal focus back from another control the user chose.
            el('heightOffset').focus({preventScroll:true});
            return saved;
        }
    };
    el('heightOffsetRemove').onclick = () => saveOffset(true);
    el('heightOffsetBake').onclick = () => saveOffset(false, true);
    el('heightOffsetAdjust').onclick = () => saveOffset(false, true, true);
    el('heightOffsetDelta').onkeydown = event => {
        if(event.key==='Enter'&&!event.isComposing){event.preventDefault();return saveOffset(false,true,true);}
    };
    let running = false, worker = null, saveQueue = Promise.resolve(), semanticQueue = Promise.resolve();
    let runID = 0, runTimer = null, started = 0, phase = '';
    const workspace=window.tileSemanticWorkspace;
    const heightView=workspace?.getHeightView() ?? {};
    const checkboxes=['worldHeight','worldWeights','worldCalculatedHeights','worldHeightArrows','showNorthWallTileBases'];
    for(const id of checkboxes)if(heightView[id]!==undefined)el(id).checked=heightView[id];
    if(heightView.heightOpacity!==undefined)el('heightOpacity').value=String(heightView.heightOpacity);
    if(heightView.heightAlgorithm!==undefined)el('heightAlgorithm').value=heightView.heightAlgorithm;
    if(heightView.heightViewControls!==undefined)el('heightViewControls').open=heightView.heightViewControls;
    const previousAreas = Object.fromEntries(['light','dark'].map(name=>[name,workspace?.getWorld(name)?.previousArea||null]));
    let restoreWorld = worldActive && previousAreas[worldName] ? worldName : null;
    let restoreInputsReady = false;
    function restoreCalculation() {
        if (backgroundMode() || !restoreWorld || !restoreInputsReady || !worldActive || !worldGrid || !worldManifest ||
            worldName !== restoreWorld || el('worldChoice').value !== restoreWorld) return;
        restoreWorld = null;
        if (!runID) void recalculate(true, {restoring: true});
    }
    function showPreviousArea() {
        el('heightRunPrevious').disabled = backgroundMode() || running || !previousAreas[worldName];
    }
    function publishable() {
        return !backgroundMode() && !running && worldActive && result?.world === worldName && el('worldChoice').value === worldName &&
            resultGeneration === generation && result.stats.algorithm === (el('heightAlgorithm').value || 'directional') &&
            !result.persisted && !!result.publication;
    }
    function updatePublishButton() { el('heightPublish').disabled = !publishable(); }
    showPreviousArea();
    function setPhase(text) { phase = text; el('heightActivity').textContent = `${text} · ${((Date.now() - started) / 1000).toFixed(1)}s`; }
    function finishRun(text) {
        if (runTimer !== null) clearInterval(runTimer);
        runTimer = null; running = false;
        showOffset();
        el('heightRun').disabled = backgroundMode(); el('heightRun').textContent = 'Recalculate heights';
        el('heightAlgorithm').disabled = backgroundMode();
        showPreviousArea();
        el('heightCancel').disabled = true;
        updatePublishButton();
        setPhase(text);
    }
    el('heightCancel').onclick = () => {
        runID++; worker?.terminate(); worker = null;
        finishRun('Cancelled'); status('Calculation cancelled. Previous overlay, if any, is unchanged.');
    };
    let semanticError = null;
    const batchPending = new Set();
    let batchFlush = null;
    const multiSelection = () => typeof worldSelection !== 'undefined' && worldActive && worldSelection.size > 1;
    const selectionTiles = () => multiSelection() ? worldSelectedTiles() : [byId.get(selected)].filter(Boolean);
    function renderBatchPanel() {
        const targets = selectionTiles(), annotations = targets.map(t => t.annotation || {role:'unknown',normals:[]});
        detail.replaceChildren();
        const heading=document.createElement('label');heading.className='cap';heading.textContent='Selected locations';detail.append(heading);
        const hint=document.createElement('div');hint.className='hint';
        hint.textContent=`${worldSelection.size} locations · ${targets.length} tile types. Role/weight edits affect all copies of these tile types. Authored offsets above apply to all selected locations only.`;detail.append(hint);
        const commonRole=annotations.every(a=>a.role===annotations[0]?.role)?annotations[0]?.role:null;
        const cap=document.createElement('label');cap.className='cap';cap.textContent='Tile role';detail.append(cap);
        const buttons=document.createElement('div');buttons.className='roleButtons';
        for(const role of roles){const b=document.createElement('button');b.textContent=labels[role];b.className=role===commonRole?'on':'';b.onclick=()=>batchEdit('role',role);buttons.append(b);}detail.append(buttons);
        if(['wall','wall_corner','door','doorway'].includes(commonRole)) {
            const normals=annotations.every(a=>JSON.stringify(a.normals)===JSON.stringify(annotations[0].normals))?annotations[0].normals:[];
            const corner=annotations.every(a=>a.corner_type===annotations[0].corner_type)?annotations[0].corner_type:'unknown';
            renderNormals({role:commonRole,normals});
            if(commonRole==='wall_corner')renderCornerType({role:commonRole,normals,corner_type:corner});
        }
        const state=document.createElement('div');state.id='saveState';state.className='saveState';
        state.textContent=batchPending.size?'Choose required facing/corner metadata to save all selected tiles.':'';detail.append(state);
    }
    function batchEdit(field,value) {
        if(pendingOffsets.length){el('saveState').textContent='Wait for background height saves before editing shared metadata.';return;}
        const targets=selectionTiles();
        for(const tile of targets) {
            const a={...(tile.annotation||{role:'unknown',normals:[],note:'',context_dependent:false})};
            if(field==='role') {
                if(a.role!==value){a.role=value;a.normals=[];delete a.corner_type;
                    if(value==='wall_corner')a.corner_type='unknown';
                    if(value!=='floor')delete a.water;
                    if(value!=='doorway'){delete a.doorframe_mask;delete a.doorway_support;delete a.doorway_support_direction;}}
            } else if(field==='normal') {
                const count=a.role==='wall_corner'?2:1;
                a.normals=a.normals.includes(value)?a.normals.filter(n=>n!==value):[...a.normals,value].slice(-count);
            } else a.corner_type=value;
            tile.annotation=a;batchPending.add(tile.content_id);
        }
        invalidate();renderDetail();
        if([...batchPending].every(id=>complete(byId.get(id).annotation))) {
            flushBatch().then(()=>{if(multiSelection())renderDetail();}).catch(error=>{el('saveState').textContent=error.message;});
        }
    }
    async function flushBatch() {
        if(batchFlush)return batchFlush;
        if([...batchPending].some(id=>!complete(byId.get(id).annotation)))throw Error('Complete facing/corner metadata for all selected tiles first.');
        batchFlush=(async()=>{
            while(batchPending.size){
                const job=async()=>{
                    const entries=[...batchPending].map(id=>({content_id:id,annotation:byId.get(id).annotation}));
                    if(entries.some(entry=>!complete(entry.annotation)))throw Error('Complete facing/corner metadata for all selected tiles first.');
                    const snapshots=new Map(entries.map(entry=>[entry.content_id,entry.annotation]));
                    saving=true;
                    try{
                        const response=await fetch('/api/annotations',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':meta.revision},body:JSON.stringify({entries})});
                        const value=await response.json();if(!response.ok)throw Error(value.error);
                        meta.revision=value.revision;
                        for(const [id,annotation] of Object.entries(value.annotations)){
                            const tile=byId.get(id);if(!tile)continue;
                            if(!snapshots.has(id)||tile.annotation===snapshots.get(id))tile.annotation=annotation;
                        }
                        for(const [id,sent] of snapshots){
                            if(byId.get(id).annotation===sent||JSON.stringify(byId.get(id).annotation)===JSON.stringify(value.annotations[id]))batchPending.delete(id);
                            if(pendingId===id&&!batchPending.has(id))pendingId=null;
                        }
                        semanticError=null;renderGrid();drawWorld();
                    }catch(error){semanticError='Semantic edits not saved: '+error.message;throw error;}
                    finally{saving=false;}
                };
                semanticQueue=semanticQueue.then(job,job);semanticQueue.catch(()=>{});
                await semanticQueue;
            }
        })();
        try{await batchFlush;}finally{batchFlush=null;}
    }
    const references = Object.fromEntries(['light','dark'].map(name=>[name,workspace?.getWorld(name)?.reference||null]));
    const referenceValues = Object.fromEntries(['light','dark'].map(name=>[name,workspace?.getWorld(name)?.referenceHeight||'0']));
    let viewBounds = null, viewWorld = null;
    const status = text => {
        el('heightStatus').textContent = text; el('heightStatus').title = text;
        el('heightStatusDetail').textContent = text;
    };
    const weight = tile => config?.weights[tile?.content_id] ?? 8;
    function visibleBounds() {
        const r = vp.getBoundingClientRect();
        return heightVisibleBounds(worldX, worldY, worldScale, Math.max(1, Math.round(r.width)), Math.max(1, Math.round(r.height)));
    }
    const describeBounds = b => b ? `cells x[${b.x0}, ${b.x0 + b.width}), y[${b.y0}, ${b.y0 + b.height}) · ${b.width}×${b.height}` : 'no visible bounds';
    function showReference() {
        const ref = references[worldName];
        let warning = '';
        if (ref && worldGrid && worldManifest) {
            const cell = worldRecord(ref.x, ref.y), tile = worldTarget(worldManifest.content_ids[cell.id]);
            if (tile?.annotation?.role !== 'floor') warning = ' Warning: not classified as floor (may be wall/mixed/unresolved); reference is still allowed.';
        }
        el('heightAnchorInfo').textContent = ref ? `${worldName} reference: cell (${ref.x}, ${ref.y}), pixel (${ref.x * 8}, ${ref.y * 8}), height ${referenceValues[worldName]}.${warning}` : `${worldName}: no reference. Select a visible tile, then use it as reference (height defaults to 0).`;
    }
    function viewChanged() {
        restoreCalculation();
        showPreviousArea();
        const next = visibleBounds();
        if (worldName === viewWorld && heightSameBounds(next, viewBounds)) return;
        if (worldName !== viewWorld) el('heightReference').value = referenceValues[worldName];
        viewWorld = worldName; viewBounds = next;
        generation++;
        updatePublishButton();
        el('heightBounds').textContent = `Visible ${worldName}: ${describeBounds(next)} (end-exclusive).${result ? ` Last calculated ${result.world}: ${describeBounds(result.bounds)}.` : ''}`;
        showReference();
        if (result || running) status('STALE — view/world changed; result covers previous bounds. Recalculate for this view.');
    }
    function invalidate() {
        clearGradientPreview();
        clearWallMismatchAudit();
        generation++;
        editGeneration++;
        updatePublishButton();
        if (result || running) status('STALE — semantics/weights/reference/world changed; recalculate to update raw heights.');
        showReference();
        drawWorld();
    }
    el('heightAnchor').onclick = () => {
        if(backgroundMode())return;
        if (!worldCell || !worldGrid || el('worldChoice').value !== worldName) {
            status('Select a visible tile on the loaded world map, then use it as reference.'); return;
        }
        references[worldName] = {...worldCell, world: worldName};
        workspace?.updateWorld(worldName,{reference:{...references[worldName]}});
        invalidate(); showReference();
    };
    el('heightReference').oninput = () => {
        referenceValues[worldName] = el('heightReference').value;
        workspace?.updateWorld(worldName,{referenceHeight:referenceValues[worldName]});
        invalidate();
    };
    async function readConfig() {
        const response = await fetch('/api/weights', {cache: 'no-store'});
        const value = await response.json();
        if (!response.ok) throw Error(value.error);
        if (config && config.revision !== value.revision) invalidate();
        config = value;
        el('heightStorage').textContent = `Experimental weights save separately to: ${value.path} (not runtime profile geometry)`;
        return value;
    }
    // Serialize semantic writes and retain newer local edits if a response arrives late.
    save = id => {
        const job = async () => {
            if (!id) return;
            if(pendingOffsets.length)throw Error('Wait for background height saves before saving shared metadata.');
            const tile = byId.get(id), sent = tile.annotation;
            if (!sent || !complete(sent)) { semanticError = 'Complete the pending semantic annotation first.'; return; }
            saving = true;
            try {
                const response = await fetch('/api/annotation/' + encodeURIComponent(id), {
                    method: 'PUT', headers: {'Content-Type': 'application/json', 'If-Match': meta.revision},
                    body: JSON.stringify(sent)
                });
                const value = await response.json();
                if (!response.ok) throw Error(value.error);
                meta.revision = value.revision;
                const newer = tile.annotation !== sent;
                for (const alias of value.content_ids) {
                    if (byId.has(alias) && !(alias === id && newer)) byId.get(alias).annotation = value.annotation;
                }
                if (pendingId === id && !newer) pendingId = null;
                semanticError = null;
                const state = id === selected ? el('saveState') : null;
                if (state) state.textContent = newer ? 'Unsaved newer edits…' : `Saved to ${value.content_ids.length} runtime identities`;
                renderGrid(); drawWorld();
            } catch (error) {
                semanticError = 'Semantic edits not saved: ' + error.message;
                const state = id === selected ? el('saveState') : null;
                if (state) state.textContent = 'Not saved: ' + error.message;
                throw error;
            } finally { saving = false; }
        };
        semanticQueue = semanticQueue.then(job, job);
        semanticQueue.catch(() => {});
        return semanticQueue;
    };
    async function flushSemantics() {
        clearTimeout(saveTimer);
        await semanticQueue.catch(() => {});
        if (pendingId) await save(pendingId);
        await flushBatch();
        if (semanticError || pendingId || selected && !complete(annotation())) {
            throw Error(semanticError || 'Complete and save the pending semantic annotation first.');
        }
    }
    function renderWeightPanel() {
        if (!selected || !detailData) return;
        el('experimentalWeightPanel')?.remove();
        const targets = selectionTiles(), tile = targets[0], box = document.createElement('div');
        box.id = 'experimentalWeightPanel'; box.className = 'normalBox';
        const cap = document.createElement('label'); cap.className = 'cap';
        cap.textContent = 'Experimental wall height weight'; box.append(cap);
        const input = document.createElement('input');
        input.type = 'number'; input.min = '0'; input.max = '32'; input.step = '1';
        const mixed=targets.some(t=>weight(t)!==weight(tile));
        input.value = mixed?'':weight(tile);input.placeholder=mixed?'–':''; input.style.width = '90px';
        input.disabled = !config || !targets.length || !multiSelection() && targets.some(t=>!['wall', 'wall_corner', 'door', 'doorway'].includes(t.annotation?.role));
        const message = document.createElement('div'); message.className = 'hint';
        message.textContent = 'Integer weight (0–32), shared by aliases. Default 8; three confirmed half-slope families default 4.';
        const ids = targets.map(t=>t.content_id);
        function submit(value) {
            if (!Number.isInteger(value) || value < 0 || value > 32) {
                message.textContent = 'Not saved: enter an integer weight from 0 to 32.'; return;
            }
            invalidate();
            message.textContent = 'Saving experimental weight…';
            const job = async () => {
                try {
                    await flushSemantics();
                    // Semantic saves alter the weight revision. Refresh only when the
                    // previous binding/weight file remains unchanged, never adopt external edits.
                    const old = config;
                    const response = await fetch('/api/weights', {cache: 'no-store'});
                    const current = await response.json();
                    if (!response.ok) throw Error(current.error);
                    if (!old || JSON.stringify(old.binding) !== JSON.stringify(current.binding) ||
                        old.file_revision !== current.file_revision || current.semantic_revision !== meta.revision) {
                        throw Error('Weights/profile changed elsewhere; reload before saving.');
                    }
                    config = current;
                    for(const id of ids) {
                    const saved = await fetch('/api/weights/' + encodeURIComponent(id), {
                        method: 'PUT', headers: {'Content-Type': 'application/json', 'If-Match': config.revision},
                        body: JSON.stringify({weight: value})
                    });
                    const updated = await saved.json();
                    if (!saved.ok) throw Error(updated.error);
                    config = updated;
                    }
                    message.textContent = `Saved experimental weight ${value} to ${config.path}`;
                    input.value = value; drawWorld();
                } catch (error) { message.textContent = 'Not saved: ' + error.message; throw error; }
            };
            saveQueue = saveQueue.catch(() => {}).then(job);
            // Keep rejection visible to recalculate, without an unhandled rejection.
            saveQueue.catch(() => {});
        }
        input.oninput = invalidate;
        input.onchange = () => { if(input.value.trim())submit(Number(input.value)); };
        box.append(input);
        for (const [label, value] of [['Half / 4', 4], ['Full / reset to 8', 8]]) {
            const button = document.createElement('button'); button.textContent = label;
            button.disabled = input.disabled; button.onclick = () => submit(value); box.append(button);
        }
        box.append(message); detail.append(box);
    }
    const originalRender = renderDetail;
    renderDetail = function () { if(multiSelection())renderBatchPanel();else originalRender(); renderWeightPanel(); showReference(); drawWorld(); };
    const originalChangeRole=changeRole,originalToggleNormal=toggleNormal,originalUpdate=update;
    changeRole=role=>multiSelection()?batchEdit('role',role):originalChangeRole(role);
    toggleNormal=normal=>multiSelection()?batchEdit('normal',normal):originalToggleNormal(normal);
    update=a=>multiSelection()?batchEdit('corner_type',a.corner_type):originalUpdate(a);
    // These hooks cover incomplete role/normal changes too, not just saved edits.
    for (const name of ['changeRole', 'toggleNormal', 'update', 'scheduleSave']) {
        const original = {changeRole, toggleNormal, update, scheduleSave}[name];
        const wrapped = (...args) => { invalidate(); return original(...args); };
        if (name === 'changeRole') changeRole = wrapped;
        if (name === 'toggleNormal') toggleNormal = wrapped;
        if (name === 'update') update = wrapped;
        if (name === 'scheduleSave') scheduleSave = wrapped;
    }
    function showPlacement() {
        if(backgroundMode()) {
            showOffset();
            el('heightPlacement').textContent='Background mode: light-gray tile heights are read-only reference. Only backdrop offsets are editable.';
            return;
        }
        showOffset();
        if (!worldCell || !worldGrid || !worldManifest) { el('heightPlacement').textContent = ''; return; }
        const {x, y} = worldCell, cell = worldRecord(x, y);
        const tile = worldTarget(worldManifest.content_ids[cell.id]);
        let fx = 0, fy = 0;
        for (const n of tile?.annotation?.normals || []) for (const d of flippedFacing(n, cell.flips).split('_')) {
            fx += d === 'east' ? 1 : d === 'west' ? -1 : 0;
            fy += d === 'south' ? 1 : d === 'north' ? -1 : 0;
        }
        const wall = ['wall', 'wall_corner', 'door', 'doorway'].includes(tile?.annotation?.role), w = weight(tile);
        const scale = 2;
        const doorwayRise = tile?.annotation?.role === 'doorway' && !tile.annotation.context_dependent &&
            tile.annotation.normals?.length === 1 && (fy === 1 && fx === 0 ? 8 : fy === 0 && Math.abs(fx) === 1 ? 16 : 0);
        const contribution = doorwayRise || w * scale;
        const weightInfo = doorwayRise ? `doorway wall-plane rise ${doorwayRise} (saved weight ${w} not used)` : `weight ${w} × ${scale}`;
        const n = wall ? (fy > 0 ? 1 : fy < 0 ? -1 : 0) * contribution : 0;
        const e = wall ? (fx > 0 ? -1 : fx < 0 ? 1 : 0) * contribution : 0;
        const s = result?.stats;
        const inBounds = result?.world === worldName && x >= s.x0 && x < s.x0 + s.width && y >= s.y0 && y < s.y0 + s.height;
        const i = inBounds ? (y - s.y0) * s.width + x - s.x0 : -1;
        const [flag, saved] = calculatedCell(worldName,x,y);
        const raw = inBounds ? (result.assigned[i] ? `${result.heights[i]}${result.adjacentWallFilled?.[i]?' (phase 2 adjacent same-ID wall copy)':''}` : result.adjacentWallConflicts?.[i]?'UNSET — adjacent wall donors disagree':'UNSET — no path assigned a height') : flag===1 || flag===2 ? `${saved} (saved calculation${flag===2?', conflicting first arrival':''})` : flag===3 ? 'UNSET — saved calculation did not reach this tile; runtime defaults to 0' : 'unknown / outside calculated bounds';
        const current = inBounds && resultGeneration === generation;
        const face = inBounds ? result.faceStatus?.[i] : 0;
        const fitNote = ['',' · Ground-anchored face fit',' · Generic-walk fallback: no independent ground contact',' · Generic-walk fallback: ground or authored heights disagree'][face || 0];
        const source = inBounds ? ` · ${algorithmLabels[s.algorithm]}` : '';
        const actual = source + fitNote + (current && result.conflicts[i] ? ' · CONFLICT: another path disagreed; first arrival retained' : '');
        let diagnostics = '';
        if (inBounds && face !== 1) {
            const directions = [[1,'N'],[2,'S'],[4,'E'],[8,'W']].filter(([bit]) => result.processed[i] & bit).map(([,name]) => name);
            const reasons = [[1,'view boundary'],[2,'direction already processed'],[4,'unresolved metadata'],[8,'conflicting height'],[16,'lateral diagonal-to-diagonal step blocked; no matching diagonal continuation'],[32,'cardinal/diagonal wall boundary; outgoing step stopped before height transfer'],[64,'sideways step from obstacle to wall blocked'],[128,'traversal ends at cardinal wall corner']].filter(([bit]) => result.stopReasons[i] & bit).map(([,name]) => name);
            diagnostics = ` · processed directions: ${directions.join('/') || 'none'} · stops here: ${reasons.join(', ') || 'none recorded (an unset tile may never have been reached)'}`;
            diagnostics += ` · arrivals FROM: first ${heightArrivalLabels(result.firstArrival[i])}; agreeing ${heightArrivalLabels(result.acceptedArrivals[i] & ~result.firstArrival[i])}; conflicting ${heightArrivalLabels(result.conflictArrivals[i])}`;
        }
        const ramp = publishedNorthWall(worldName,x,y);
        const format = h => Number(h.toFixed(3));
        const rampInfo = !ramp ? '' : ramp[5] === -16 ? (isShortNorthShoreControl(ramp) ?
            ' · Two-row north shore: crest control = cap base' : ' · Two-row north wall: crest control = cap base + 16') :
            ` · Published north wall: control height ${ramp[6]} · physical base ${format(ramp[4]/3)}${ramp[5] ? ` · span ${format(ramp[4]/3)} → ${format((ramp[4]+ramp[5])/3)} · ramp ×4/3` : wall ? ' · unstretched cap' : ' · crest ground'}${ramp[7] !== null && 3*ramp[7] !== ramp[4] ? ` · supersedes saved base ${ramp[7]} (authored value retained)` : ''}`;
        el('heightPlacement').textContent = `Selected placement: ${weightInfo} · cardinal-axis ΔN ${n} · ΔE ${e} ${s?.algorithm && s.algorithm!=='directional' ? '(directional diagnostics only; preview ignores weights)' : face === 1 ? '(directional baseline only)' : '(diagonal crossings use one signed contribution)'} · raw height ${raw}${actual}${diagnostics}${resultGeneration !== generation ? ' (STALE/not calculated)' : ''}${rampInfo}`;
    }
    function drawTraversal(c) {
        if(backgroundMode())return;
        if (!el('worldHeightArrows').checked) return;
        const s = result?.world === worldName ? result.stats : null;
        const stale = resultGeneration !== generation;
        el('heightArrowLegend').textContent = `Traversal arrows: cyan = first arrival; white = agreeing arrival; red = conflicting arrival. Arrowheads point into the reached tile. ${!s ? 'Recalculate heights for this world first.' : worldScale < 2 ? 'Zoom to ≥2× to see arrows.' : stale ? 'STALE — paths belong to the previous calculation.' : 'Showing recorded arrivals (repeated arrivals from the same neighbor are merged).'}`;
        if (!s || worldScale < 2) return;
        const visible = visibleBounds();
        const x0 = Math.max(s.x0, visible.x0 - 1), y0 = Math.max(s.y0, visible.y0 - 1);
        const x1 = Math.min(s.x0 + s.width, visible.x0 + visible.width + 1);
        const y1 = Math.min(s.y0 + s.height, visible.y0 + visible.height + 1);
        const size = 8 * worldScale, colors = {first:'#00ffff', agree:'#ffffff', conflict:'#ff4040'};
        c.save(); c.globalAlpha = stale ? .45 : 1; c.setLineDash([]);
        // First black outlines, then colored arrows. Conflict layer is last.
        for (const outline of [true,false]) for (const kind of ['agree','first','conflict']) {
            c.beginPath(); c.strokeStyle = outline ? '#000000' : colors[kind]; c.lineWidth = outline ? 3.5 : 1.5;
            for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
                const i = (y - s.y0) * s.width + x - s.x0;
                for (const edge of heightArrivalEdges(result.firstArrival[i], result.acceptedArrivals[i], result.conflictArrivals[i])) {
                    if (edge.kind !== kind) continue;
                    const sourceX = x + edge.dx, sourceY = y + edge.dy;
                    if (sourceX < s.x0 || sourceX >= s.x0+s.width || sourceY < s.y0 || sourceY >= s.y0+s.height) continue;
                    const length = Math.hypot(edge.dx, edge.dy), ux = -edge.dx/length, uy = -edge.dy/length;
                    // Opposite-direction arrows run on opposite sides of their
                    // shared edge, so their heads remain distinguishable.
                    const shift = edge.kind === 'conflict' ? 2.3 : 1;
                    const ox = -uy*shift, oy = ux*shift;
                    const tx = worldX+(x+.5)*size+ox, ty = worldY+(y+.5)*size+oy;
                    const sx = worldX+(sourceX+.5)*size+ox, sy = worldY+(sourceY+.5)*size+oy;
                    const ax=sx+ux*size*.15, ay=sy+uy*size*.15;
                    const bx=tx-ux*size*.18, by=ty-uy*size*.18, head=Math.min(6,size*.23);
                    c.moveTo(ax,ay);c.lineTo(bx,by);
                    c.moveTo(bx-ux*head-uy*head*.55,by-uy*head+ux*head*.55);c.lineTo(bx,by);
                    c.lineTo(bx-ux*head+uy*head*.55,by-uy*head-ux*head*.55);
                }
            }
            c.stroke();
        }
        c.restore();
    }
    // One source of truth for label display and explicit user-approved baking.
    function authoredDisplayHeight(world,x,y) {
        const key=`${world}:${x}:${y}`;
        return offsetConfig?.heights[key];
    }
    const wallMismatchLabel = 'Highlight wall–ground mismatches';
    function clearWallMismatchAudit() {
        wallMismatchAudit = null;
        const button = el('heightFindWallMismatches');
        button.textContent = wallMismatchLabel;
        button.setAttribute('aria-pressed', 'false');
        el('heightWallMismatchStatus').textContent = '';
    }
    el('heightFindWallMismatches').onclick = () => {
        if (wallMismatchAudit?.world === worldName) { clearWallMismatchAudit(); drawWorld(); return; }
        const note = el('heightWallMismatchStatus');
        if (running || !worldActive || !worldGrid || !worldManifest || !offsetConfig || !calculated || el('worldChoice').value !== worldName) {
            note.textContent = 'Wait for the map and height data to finish loading or calculating.';
            return;
        }
        // Panning changes the visible bounds, but not the height inputs for
        // the cells already calculated. Keep using that snapshot as we pan.
        const world = worldName;
        // Compare underlying scalar bases, including an in-memory calculation
        // even if stale. Display-only labels do not enter the comparison.
        const active = result?.world === world ? result : null;
        const placement = new Map();
        const annotationAt = (x,y) => {
            const id = worldRecord(x,y).id;
            if (!placement.has(id)) placement.set(id,worldTarget(worldManifest.content_ids[id])?.annotation);
            return placement.get(id);
        };
        const matches = new Set();
        let compared = 0;
        for (let y=0; y<512; y++) for (let x=0; x<512; x++) {
            const offsets=heightGroundContactOffsets(annotationAt(x,y),worldRecord(x,y).flips);
            if (!offsets.length) continue;
            const wall=scalarHeight(x,y);
            if (!wall.known || !Number.isFinite(wall.value)) continue;
            for (const [dx,dy] of offsets) {
                const gx=x+dx,gy=y+dy;
                if (gx<0 || gx>=512 || gy<0 || gy>=512) continue;
                const neighbor=annotationAt(gx,gy);
                if (neighbor?.role !== 'floor' || neighbor.water || neighbor.context_dependent) continue;
                const ground=scalarHeight(gx,gy);
                if (ground.conflict || !ground.known || !Number.isFinite(ground.value)) continue;
                compared++;
                if (Math.abs(wall.value-ground.value)>1e-9) matches.add(y*512+x);
            }
        }
        wallMismatchAudit = {world,matches};
        el('heightFindWallMismatches').textContent = 'Clear wall–ground highlights';
        el('heightFindWallMismatches').setAttribute('aria-pressed', 'true');
        const stale = active && (resultEditGeneration !== editGeneration || active.stats.algorithm !== (el('heightAlgorithm').value || 'directional'));
        note.textContent = `${matches.size} green highlights / ${compared} contacts checked · ${active ? `${stale ? 'STALE ' : ''}${algorithmLabels[active.stats.algorithm]} in calculated area; saved heights elsewhere` : 'Saved heights'}.` +
            (compared ? '' : ' Recalculate an area with wall–floor contacts to check for mismatches.');
        drawWorld();
    };
    function drawWallMismatches(c) {
        if(backgroundMode())return;
        if (wallMismatchAudit?.world !== worldName || !wallMismatchAudit.matches.size) return;
        const {matches} = wallMismatchAudit, v = visibleBounds(), size = 8*worldScale;
        c.save(); c.fillStyle = '#70ff36'; c.globalAlpha = .65;
        for (let y=v.y0; y<v.y0+v.height; y++) for (let x=v.x0; x<v.x0+v.width; x++) {
            if (matches.has(y*512+x)) c.fillRect(worldX+x*size,worldY+y*size,size,size);
        }
        c.restore();
    }
    function makeHeightImage(data) {
        const s=data.stats,canvas=document.createElement('canvas');
        const scale=heightDisplayScale(s,data.world);
        canvas.width=s.width;canvas.height=s.height;
        const context=canvas.getContext('2d'),pixels=context.createImageData(s.width,s.height);
        for(let i=0;i<data.heights.length;i++) {
            const x=i%s.width,y=Math.floor(i/s.width);
            const ramp = s.algorithm !== 'directional' ? publishedNorthWall(data.world,x+s.x0,y+s.y0) : null;
            if (ramp && ramp[5] !== -16) {
                pixels.data.set(heightPreviewColor(ramp[4]/3,true,data.conflicts[i],scale.min,scale.max,x,y),i*4);
                continue;
            }
            const authored=authoredDisplayHeight(data.world,x+s.x0,y+s.y0);
             // Shade unreached authored heights on the same scale, without
             // claiming traversal coverage (their numeric label stays magenta).
            const assigned = data.assigned[i] && !data.authoredKeys?.has(`${x+s.x0}:${y+s.y0}`);
            const explicit = Number.isFinite(authored);
            pixels.data.set(heightPreviewColor(explicit?authored:data.heights[i],explicit||assigned,
                !explicit&&data.conflicts[i],scale.min,scale.max,x,y),i*4);
        }
        context.putImageData(pixels,0,0);
        return canvas;
    }
    function refreshHeightImage(){calculatedImages.clear();if(result)image=makeHeightImage(result);}
    function scalarHeight(x,y) {
        const key=`${worldName}:${x}:${y}`,authored=offsetConfig?.heights[key];
        const s=result?.world===worldName?result.stats:null;
        const i=s&&x>=s.x0&&x<s.x0+s.width&&y>=s.y0&&y<s.y0+s.height?(y-s.y0)*s.width+x-s.x0:-1;
        const [flag,value] = calculatedCell(worldName,x,y);
        const conflict=i>=0 ? !!result.conflicts[i] || result.faceStatus?.[i]===3 : flag===2;
        const ramp=publishedNorthWall(worldName,x,y);
        if (ramp && ramp[5] !== -16 && (i<0 || s.algorithm!=='directional')) {
            return {value:ramp[4]/3,color:conflict?'#ff9100':'#fff',alpha:1,known:true,conflict};
        }
        if(Number.isFinite(authored))return {value:authored,color:(i>=0?!result.assigned[i]:flag===3)?'#ff66ee':'#66ffff',alpha:1,known:true,conflict};
        if(i>=0){
            if (!result.authoredKeys?.has(`${x}:${y}`)) return {value:result.assigned[i]?result.heights[i]:NaN,
                color:!result.assigned[i]?'#ff66ee':result.conflicts[i]?'#ff9100':'#fff',alpha:resultGeneration===generation?1:.45,known:!!result.assigned[i],conflict};
        }
        if(flag===1 || flag===2) return {value,color:flag===2?'#ff9100':'#fff',alpha:1,known:true,conflict:flag===2};
        if(flag===3) return {value:NaN,color:'#ff66ee',alpha:1,known:false,conflict:false};
        return {value:0,color:'#aaa',alpha:1,known:false,conflict:false};
    }
    function savedHeightImage(world) {
        if (calculatedImages.has(world)) return calculatedImages.get(world);
        if (!calculated?.raw && !Object.keys(offsetConfig?.heights||{}).length) {calculatedImages.set(world,null);return null;}
        const canvas=document.createElement('canvas');canvas.width=canvas.height=512;
        const context=canvas.getContext('2d'),pixels=context.createImageData(512,512);
        const values=new Float64Array(512*512), flags=new Uint8Array(512*512);
        let min=Infinity,max=-Infinity;
        for(let i=0;i<values.length;i++){
            const x=i%512,y=i>>9,[flag,height]=calculatedCell(world,x,y),authored=authoredDisplayHeight(world,x,y);
            const ramp=publishedNorthWall(world,x,y);
            flags[i]=ramp && ramp[5] !== -16 || authored!==undefined ? 1 : flag;
            values[i]=ramp && ramp[5] !== -16 ? ramp[4]/3 : authored??height;
            if(flags[i]===1||flags[i]===2){min=Math.min(min,values[i]);max=Math.max(max,values[i]);}
        }
        for(let i=0;i<values.length;i++)if(flags[i])pixels.data.set(heightPreviewColor(values[i],flags[i]!==3,flags[i]===2,min,max,i%512,i>>9),i*4);
        context.putImageData(pixels,0,0);
        const overlay={canvas,min:Number.isFinite(min)?min:0,max:Number.isFinite(max)?max:0};
        calculatedImages.set(world,overlay);return overlay;
    }
    function isShortNorthShoreControl(ramp) {
        const [x,y,id,flips] = ramp;
        if (ramp[5]!==-16 || y<2 || flips>1 || id!=='v1:4bpp:b5feff4c50e80514') return false;
        const cap=worldRecord(x,y), foot=worldRecord(x,y-1), edge=worldRecord(x,y-2), ids=worldManifest.content_ids;
        return ids[cap.id]===id && cap.flips===flips &&
            ids[foot.id]==='v1:4bpp:2fd949479cbccda8' && foot.flips===flips &&
            ids[edge.id]==='v1:4bpp:f27f1b88ca1911bf' && edge.flips===(flips^3);
    }
    function northWallControlHeight(ramp, base) {
        if (ramp[5] !== -16) return ramp[6];
        return Number.isFinite(base) ? base+(isShortNorthShoreControl(ramp) ? 0 : 16) : undefined;
    }
    function displayedHeight(x,y) {
        const label=scalarHeight(x,y);
        const ramp=publishedNorthWall(worldName,x,y);
        if (ramp) {
            const base = ramp[5] === -16 ? label.value : ramp[4]/3;
            const showBase = el('showNorthWallTileBases').checked;
            const value = showBase ? base : northWallControlHeight(ramp,base);
            const text = Number.isFinite(value) ? String(Number(value.toFixed(3))) : '?';
            return {...label,text,color:showBase && Number.isFinite(value) ? '#ffdf45' : label.color};
        }
        const range=terrainRange(`${worldName}:${x}:${y}`);
        return range?{...label,text:`${range.min}-${range.max}`,color:'#99bbff'}:label;
    }
    function drawHeightLabels(c) {
        if (!el('worldCalculatedHeights').checked || worldScale < 3) return;
        const visible = visibleBounds(), size = 8 * worldScale;
        c.save();
        const font = Math.min(16, size * .4);
        c.font = `${font}px sans-serif`;
        c.textAlign = 'center'; c.textBaseline = 'middle';
        c.lineWidth = 3; c.strokeStyle = '#000';
        const mode=layerMode();
        const backgroundColor='#ff5050';
        for (let y = visible.y0; y < visible.y0 + visible.height; y++) for (let x = visible.x0; x < visible.x0 + visible.width; x++) {
            const proposed=gradientPreview?.world===worldName?gradientPreview.heights.get(`${x}:${y}`):undefined;
            const saved=offsetConfig?.backdrop_floors?.[`${worldName}:${x}:${y}`];
            const px = worldX + (x + .5) * size, py = worldY + (y + .5) * size;
            if(mode==='background') {
                const mixed=hasBackdrop(x,y);
                const reference=mixed?null:displayedHeight(x,y);
                const text=reference ? reference.text??(Number.isFinite(reference.value)?String(reference.value):'?') : String(proposed??saved??'-');
                c.globalAlpha=reference?.alpha??1;
                c.fillStyle=mixed?backgroundColor:'#d3d3d3';
                c.strokeText(text,px,py,size-2);c.fillText(text,px,py,size-2);
                continue;
            }
            const label=proposed===undefined?displayedHeight(x,y):{value:proposed,color:'#dd99ff',alpha:1},text=label.text??(Number.isFinite(label.value)?String(label.value):'?');
            c.globalAlpha=label.alpha;c.fillStyle=label.color;
            const ink=mode==='all' && typeof worldTileInk==='function'?worldTileInk(x,y):undefined;
            const mixed=mode==='all' && (ink ? ink.includes(0) && ink.some(v=>v!==0) : saved!==undefined);
            if (mixed) {
                const scalar=proposed ?? scalarHeight(x,y).value;
                const foreground=Number.isFinite(scalar)?String(scalar):'?';
                c.strokeText(`${foreground} /`,px,py-font*.5,size-2); c.fillText(`${foreground} /`,px,py-font*.5,size-2);
                c.fillStyle=backgroundColor;
                const background=String(saved??'-');
                c.strokeText(background,px,py+font*.5,size-2); c.fillText(background,px,py+font*.5,size-2);
            } else {
                const backdropOnly=ink?.every(v=>v===0);
                if(backdropOnly)c.fillStyle=backgroundColor;
                const value=backdropOnly?String(saved??'-'):text;
                c.strokeText(value, px, py, size - 2); c.fillText(value, px, py, size - 2);
            }
        }
        c.restore();
    }
    function drawHeight(c) {
        if(backgroundMode()) {
            const showHeight=el('worldHeight').checked;
            const preview=gradientPreview?.world===worldName?gradientPreview.values:[];
            if(!showHeight&&!preview.length)return;
            const visible=visibleBounds(),size=8*worldScale;
            const inView=(x,y)=>x>=visible.x0&&y>=visible.y0&&x<visible.x0+visible.width&&y<visible.y0+visible.height;
            const fill=(x,y)=>c.fillRect(worldX+x*size,worldY+y*size,size,size);
            c.save();
            if(showHeight){
                const floors=[];
                for(const [key,height] of Object.entries(authoredOffsets(true)||{})){
                    const [world,tx,ty]=key.split(':'), x=Number(tx), y=Number(ty);
                    if(world===worldName&&inView(x,y)&&hasBackdrop(x,y))floors.push({x,y,height});
                }
                let min=Infinity,max=-Infinity;
                for(const {height} of floors){min=Math.min(min,height);max=Math.max(max,height);}
                c.globalAlpha=Number(el('heightOpacity').value);
                for(const {x,y,height} of floors){
                    const color=heightPreviewColor(height,true,false,min,max,x,y);
                    c.fillStyle=`rgb(${color.slice(0,3).join(',')})`;
                    fill(x,y);
                }
            }
            c.fillStyle='#b060ff';c.globalAlpha=.35;
            for(const {x,y} of preview)if(inView(x,y))fill(x,y);
            c.restore();return;
        }
        const s = result?.world === worldName ? result.stats : null;
        const saved = el('worldHeight').checked ? savedHeightImage(worldName) : null;
        const localImage = image && s && !result.persisted;
        if (saved) {
            c.save();c.imageSmoothingEnabled=false;c.globalAlpha=Number(el('heightOpacity').value);
            const size=8*worldScale;
            const draw=(x,y,w,h)=>{if(w&&h)c.drawImage(saved.canvas,x,y,w,h,worldX+x*size,worldY+y*size,w*size,h*size);};
            if (localImage) {
                const right=s.x0+s.width,bottom=s.y0+s.height;
                draw(0,0,512,s.y0);draw(0,bottom,512,512-bottom);
                draw(0,s.y0,s.x0,s.height);draw(right,s.y0,512-right,s.height);
            } else draw(0,0,512,512);
            c.restore();
        }
        if (localImage && el('worldHeight').checked) {
            c.globalAlpha = Number(el('heightOpacity').value);
            c.drawImage(image, worldX + s.x0 * 8 * worldScale, worldY + s.y0 * 8 * worldScale,
                s.width * 8 * worldScale, s.height * 8 * worldScale);
            c.globalAlpha = 1;
        }
        if(el('worldHeight').checked&&offsetConfig?.terrain_heights){
            const visible=visibleBounds(),size=8*worldScale;
            const {min,max}=heightDisplayScale(localImage?s:saved,worldName);
            for(let y=visible.y0;y<visible.y0+visible.height;y++)for(let x=visible.x0;x<visible.x0+visible.width;x++){
                const key=`${worldName}:${x}:${y}`,pixels=offsetConfig.terrain_heights[key];if(!pixels)continue;
                const base=terrainBase(key),cacheKey=`${offsetConfig.revision}:${key}:${base}:${min}:${max}`;
                let tile=terrainImages.get(cacheKey);
                if(!tile){tile=document.createElement('canvas');tile.width=tile.height=8;const ctx=tile.getContext('2d'),data=ctx.createImageData(8,8);
                    pixels.forEach((h,i)=>data.data.set(heightPreviewColor(h+base,true,false,min,max,i%8,Math.floor(i/8)),i*4));ctx.putImageData(data,0,0);terrainImages.set(cacheKey,tile);}
                c.save();c.imageSmoothingEnabled=false;c.globalAlpha=Number(el('heightOpacity').value);c.drawImage(tile,worldX+x*size,worldY+y*size,size,size);c.restore();
            }
        }
        if(gradientPreview&&gradientPreview.world===worldName){
            const size=8*worldScale;c.save();c.fillStyle='#b060ff';c.globalAlpha=.35;
            const v=visibleBounds();for(const p of gradientPreview.values)if(p.x>=v.x0&&p.x<v.x0+v.width&&p.y>=v.y0&&p.y<v.y0+v.height)c.fillRect(worldX+p.x*size,worldY+p.y*size,size,size);
            c.restore();
        }
        if (s) {
            c.strokeStyle = '#00ffff'; c.lineWidth = 2; c.setLineDash([6, 4]);
            c.strokeRect(worldX + s.x0 * 8 * worldScale, worldY + s.y0 * 8 * worldScale, s.width * 8 * worldScale, s.height * 8 * worldScale);
            c.setLineDash([]);
        }
        const ref = references[worldName];
        if (ref) {
            const size = 8 * worldScale, x = worldX + (ref.x + .5) * size, y = worldY + (ref.y + .5) * size;
            c.strokeStyle = '#ff66ff'; c.lineWidth = 3;
            c.strokeRect(x - size / 2, y - size / 2, size, size);
            c.beginPath(); c.moveTo(x - 9, y); c.lineTo(x + 9, y); c.moveTo(x, y - 9); c.lineTo(x, y + 9); c.stroke();
        }
    }
    function calculatedCells(data, keepPublishedRamps) {
        const {x0,y0,width} = data.bounds;
        return Array.from(data.heights, (height,i) => {
            const x = x0+i%width, y = y0+Math.floor(i/width);
            const ramp = keepPublishedRamps ? publishedNorthWall(data.world,x,y) : null;
            // A live ramp already supplies its physical base (including thirds).
            // Keep its fallback too, for live placements that fail the ramp guard.
            if (ramp && ramp[5] !== -16) {
                const previous = calculatedCell(data.world,x,y);
                return previous[0] ? previous : null;
            }
            if (!data.assigned[i]) return [3,0];
            if (data.authoredKeys.has(`${x}:${y}`)) return null;
            if (!Number.isInteger(height) || Math.abs(height)>32767)
                throw Error(`Calculated base at (${x}, ${y}) must be an integer in −32767…32767 to save (got ${height}).`);
            return [data.conflicts[i] || data.faceStatus?.[i] === 3 ? 2 : 1,height];
        });
    }
    async function saveCalculated(data, cells, snapshot) {
        const response = await fetch('/api/calculated-heights', {method:'PUT',
            headers:{'Content-Type':'application/json','If-Match':snapshot.layerRevision},
            body:JSON.stringify({world:data.world,bounds:data.bounds,cells,input_revision:snapshot.inputRevision,
                ramp_revision:snapshot.rampRevision})});
        const value = await response.json();
        if (!response.ok) throw Error(value.error);
        installCalculated(value);
        data.persisted = true;
    }
    el('heightPublish').onclick = async () => {
        viewChanged();
        if (!publishable()) return;
        const data = result, snapshot = data.publication;
        const scope = `${data.world} ${describeBounds(data.bounds)}`;
        let cells;
        try {
            cells = calculatedCells(data, data.stats.algorithm !== 'directional');
        } catch (error) {
            status(`Calculated layer not published: ${error.message}`);
            return;
        }
        const conflicts = cells.filter(cell => cell?.[0] === 2).length;
        const missing = cells.filter(cell => cell?.[0] === 3).length;
        if (!window.confirm(`Publish ${algorithmLabels[data.stats.algorithm]} for ${scope}?\n\n` +
            `This replaces calculated values in that rectangle in ${snapshot.path}. Baked offsets and other areas stay intact.\n` +
            `${conflicts} conflicting cells retain their displayed height; ${missing} unreached cells supply no calculated base.`)) return;
        running = true;
        started = Date.now();
        el('heightRun').disabled = el('heightAlgorithm').disabled = true;
        showPreviousArea();
        updatePublishButton();
        setPhase('Publishing calculated heights');
        try {
            await saveCalculated(data, cells, snapshot);
            drawWorld();
            status(`Published calculated heights for ${scope}. Reload the selected profile in Snes9x.`);
            finishRun('Published — reload profile in Snes9x');
        } catch (error) {
            status(`Calculated layer not published: ${error.message}`);
            finishRun('Publish failed — see details below');
        }
    };
    async function recalculate(usePreviousArea = false, {restoring = false} = {}) {
        if(backgroundMode())return;
        if (running) return;
        const algorithm = el('heightAlgorithm').value || 'directional';
        const previousArea = usePreviousArea ? previousAreas[worldName] : null;
        if (usePreviousArea && !previousArea) return;
        const requestID = ++runID;
        running = true; el('heightRun').disabled = true;
        el('heightAlgorithm').disabled = true;
        showPreviousArea();
        updatePublishButton();
        started = Date.now(); el('heightCancel').disabled = false;
        el('heightRun').textContent = 'Calculating…';
        setPhase('Preparing — waiting for saved edits');
        status(restoring ? 'Recalculating the previous area after refresh…' : 'Preparing calculation; waiting for pending saves…');
        runTimer = setInterval(() => { if (requestID === runID && running) setPhase(phase); }, 250);
        try {
            if (!worldActive || !worldGrid || el('worldChoice').value !== worldName) throw Error('Wait for the selected world map to load.');
            await flushSemantics(); await saveQueue;
            if(offsetSaveError)throw Error('Height edits not saved: '+offsetSaveError);
            await readConfig();
            const offsets = await readOffsets();
            const persisted = await readCalculated();
            if (requestID !== runID) return;
            installCalculated(persisted);
            const authoredHeights = Object.entries(offsets.heights).filter(([key]) => key.startsWith(worldName + ':'))
                .map(([key,height]) => { const [,x,y] = key.split(':'); return {x:Number(x),y:Number(y),height}; });
            if (requestID !== runID) return;
            if (pendingId || saving || selected && !complete(annotation())) throw Error('Semantic edits changed while preparing the snapshot. Finish saving, then recalculate.');
            if (config.semantic_revision !== meta.revision) throw Error('Semantics/profile changed externally; reload the page.');
            if (!worldActive || el('worldChoice').value !== worldName) throw Error('Wait for the selected world map to load.');
            viewChanged();
            const token = generation, editToken = editGeneration, name = worldName;
            const snapshotView = visibleBounds();
            const bounds = previousArea ? {...previousArea} : snapshotView, ref = references[name];
            referenceValues[name] = el('heightReference').value;
            const reference = ref && {...ref, height: referenceValues[name].trim() ? Number(referenceValues[name]) : NaN};
            if (!bounds || !bounds.width || !bounds.height) throw Error('No world cells in view. Pan to the world map.');
            if (!reference || !Number.isFinite(reference.height)) throw Error('Select a visible tile, use it as reference, and enter a finite reference height.');
            if (ref.x < bounds.x0 || ref.x >= bounds.x0 + bounds.width || ref.y < bounds.y0 || ref.y >= bounds.y0 + bounds.height) throw Error(previousArea ? 'Reference is outside the previous calculation area. Choose a reference inside that area.' : 'Reference is outside visible bounds. Select a visible tile and use it as reference.');
            const revision = config.revision;
            const tiles = [], ids = new Map();
            const buffer = new ArrayBuffer(bounds.width * bounds.height * 8), compact = new DataView(buffer);
            for (let y = 0; y < bounds.height; y++) for (let x = 0; x < bounds.width; x++) {
                const cell = worldRecord(x + bounds.x0, y + bounds.y0), key = worldManifest.content_ids[cell.id];
                if (!ids.has(key)) {
                    ids.set(key, tiles.length);
                    const t = worldTarget(key);
                    tiles.push(t ? {placedId:key, annotation: t.annotation, weight: weight(t)} : null);
                }
                const offset = (y * bounds.width + x) * 8;
                compact.setUint32(offset, ids.get(key), true); compact.setUint8(offset + 7, cell.flips);
            }
            setPhase('Starting height worker');
            worker = new Worker('/height-worker.js?v=ground-anchored-preview-93');
            worker.onmessage = async event => {
                if (requestID !== runID) return;
                try {
                const data = event.data;
                if (data.status) { setPhase(data.status); if (token === generation) status(data.status); return; }
                worker.terminate(); worker = null;
                if (data.error) throw Error(data.error);
                setPhase('Worker finished — verifying saved inputs');
                if (data.stats?.version !== 'diagonal-propagation-v37-3' || data.stats.algorithm !== algorithm ||
                    (algorithm !== 'directional' && data.faceStatus?.length !== bounds.width * bounds.height) ||
                    (algorithm === 'ground-anchored-walk' && !data.stats.fittedWalk) ||
                    !data.assigned || !data.conflicts ||
                    data.traceFormat !== 'incoming-neighbors-v1' || data.firstArrival?.length !== data.heights?.length ||
                    data.acceptedArrivals?.length !== data.heights?.length || data.conflictArrivals?.length !== data.heights?.length ||
                    data.processed?.length !== data.heights?.length || data.stopReasons?.length !== data.heights?.length ||
                    data.heights?.length !== bounds.width * bounds.height || data.assigned.length !== data.heights.length || data.conflicts.length !== data.heights.length) {
                    throw Error('Editor/worker version mismatch or incomplete result. Reload the page to load matching scripts.');
                }
                try {
                    const check = await fetch('/api/weights', {cache: 'no-store'});
                    const current = await check.json();
                    if (!check.ok || current.revision !== revision) {
                        invalidate(); status('STALE — weights/profile/semantics changed during calculation. Reload/recalculate.'); return;
                    }
                } catch (error) { status('Cannot verify result snapshot: ' + error.message); return; }
                if (requestID !== runID) return;
                const currentBounds = visibleBounds();
                if (token !== generation || name !== worldName || name !== el('worldChoice').value || !heightSameBounds(snapshotView, currentBounds)) {
                    const reason = name !== worldName || name !== el('worldChoice').value ? 'world changed' :
                        !heightSameBounds(snapshotView, currentBounds) ? `visible bounds changed from ${describeBounds(snapshotView)} to ${describeBounds(currentBounds)}` :
                        'edits, reference, or view changed during calculation';
                    status(`STALE — calculation discarded: ${reason}. Recalculate.`); return;
                }
                const authoredKeys = new Set(authoredHeights.map(({x,y})=>`${x}:${y}`));
                data.authoredKeys = authoredKeys;
                const snapshot = {path:persisted.path, layerRevision:persisted.revision, inputRevision:revision,
                    rampRevision:persisted.ramp_revision};
                if (snapshot.path && offsets.enabled) data.publication = snapshot;
                let persistence = ' · Preview only (no selected profile)';
                if (algorithm !== 'directional') {
                    persistence = ' · Preview only — saved heights unchanged' +
                        (data.publication ? ' until published' : snapshot.path ? ' (runtime placement offsets disabled)' : ' (no selected profile)');
                } else if (restoring) {
                    persistence = ' · Restored preview — saved heights unchanged';
                } else if (persisted.path) {
                    let cells;
                    try { cells = calculatedCells(data, false); }
                    catch (error) { persistence = ' · Preview only: '+error.message; }
                    if (cells) {
                        setPhase('Saving calculated heights');
                        el('heightCancel').disabled = true; // atomic commit has started
                        try {
                            await saveCalculated(data, cells, snapshot);
                            persistence = ' · Calculated layer saved';
                        } catch (error) { persistence = ' · CALCULATED LAYER NOT SAVED: '+error.message; }
                    }
                }
                setPhase('Rendering heightmap');
                const nextImage = makeHeightImage(data), s = data.stats;
                result = data; resultGeneration = token; resultEditGeneration = editToken; image = nextImage;
                clearWallMismatchAudit();
                if (!restoring) {
                    el('worldHeight').checked = true;
                    workspace?.updateHeightView({worldHeight:true});
                }
                const scale=heightDisplayScale(data.persisted?savedHeightImage(name):s,name);
                const f = s.faceFit;
                const walk = s.fittedWalk;
                status(`${name} calculated · ${algorithmLabels[algorithm]}${persistence} · ${describeBounds(bounds)} · reference (${ref.x}, ${ref.y}) = ${reference.height} · raw grayscale black ${scale.min} → white ${scale.max} · ${s.computed} assigned, ${s.missing} NO HEIGHT (magenta checker), ${s.conflictCount} conflicts, ${s.authoredResets} authored arrival resets.${f ? ` Face fit: ${f.solvedFaces} full faces${f.solvedSections ? ` and ${f.solvedSections} independently pinned sections` : ''} (${f.solvedTiles} tiles); full-face fit unavailable for ${f.noGroundFaces} without ground and ${f.disagreementFaces} with disagreement.` : ''} Phase 2: ${s.adjacentWallFills??0} adjacent wall copies, ${s.adjacentWallConflictCount??0} donor disagreements left unresolved. NOT validated geometry. Warnings: ${s.unknownRoles} unknown roles, ${s.missingSources} missing sources, ${s.missingFacings} missing wall facings, ${s.contextDependent} context-dependent placements.`);
                if (walk) status(`${el('heightStatus').textContent} Traversal seeds: ${walk.contacts} verified contacts; ${walk.conflictingContacts} conflicting contacts not used.`);
                drawWorld();
                previousAreas[name] = {...bounds};
                workspace?.updateWorld(name,{previousArea:{...bounds},reference:{...ref},referenceHeight:referenceValues[name]});
                finishRun(persistence.includes('NOT SAVED')?'Preview shown — calculated layer not saved':'Complete — heightmap shown');
                } catch (error) {
                    status('Calculation/display failed: ' + error.message);
                    finishRun('Failed — see details below');
                } finally {
                    if (requestID === runID && running && !worker) finishRun('Result not displayed — see details below');
                }
            };
            worker.onerror = event => {
                if (requestID !== runID) return;
                status('Worker failed: ' + event.message); worker.terminate(); worker = null;
                finishRun('Worker failed — see details below');
            };
            worker.onmessageerror = () => {
                if (requestID !== runID) return;
                worker.terminate(); worker = null;
                status('Worker result could not be decoded. Reload the page and recalculate.');
                finishRun('Worker communication failed');
            };
            status('Calculating raw heights in worker…');
            // Use the full placement map for old short-shore controls, even
            // when the calculation crop starts below the waterline.
            const northWallRamps = name === 'light' && algorithm !== 'directional' ?
                persisted.northWallRamps?.filter(row=>!isShortNorthShoreControl(row)) : undefined;
            worker.postMessage({id: token, input: {world: name, bounds, mode: 'manual', algorithm, reference, grid: buffer, tiles, authoredHeights, northWallRamps}}, [buffer]);
        } catch (error) {
            if (requestID !== runID) return;
            worker?.terminate(); worker = null;
            status(error.message); finishRun('Not calculated — see details below');
        }
    }
    el('heightRun').onclick = () => recalculate();
    el('heightRunPrevious').onclick = () => recalculate(true);
    for (const id of ['worldHeight', 'worldHeightArrows', 'showNorthWallTileBases']) el(id).oninput = () => {
        workspace?.updateHeightView({[id]:el(id).checked});
        drawWorld();
    };
    for (const [id, other] of [['worldWeights', 'worldCalculatedHeights'], ['worldCalculatedHeights', 'worldWeights']]) {
        el(id).oninput = () => {
            if (el(id).checked) el(other).checked = false;
            workspace?.updateHeightView({[id]:el(id).checked,[other]:el(other).checked});
            drawWorld();
        };
    }
    el('heightOpacity').oninput = () => {
        workspace?.updateHeightView({heightOpacity:Number(el('heightOpacity').value)});
        drawWorld();
    };
    el('heightAlgorithm').onchange = () => {
        const algorithm = el('heightAlgorithm').value;
        workspace?.updateHeightView({heightAlgorithm:algorithm});
        const wasHighlighting = !!wallMismatchAudit;
        clearWallMismatchAudit();
        updatePublishButton();
        if (result?.world !== worldName || result.stats.algorithm === algorithm) {
            if (wasHighlighting) drawWorld();
            return;
        }
        generation++;
        updatePublishButton();
        status(`STALE — showing ${algorithmLabels[result.stats.algorithm]}. Use Recalc previous area to apply ${algorithmLabels[algorithm]} to the same tiles.`);
        drawWorld();
    };
    el('heightViewControls').ontoggle = () => workspace?.updateHeightView({heightViewControls:el('heightViewControls').open});
    el('worldChoice').addEventListener('change', () => {
        restoreWorld = null;
        invalidate();
    });
    window.experimentalHeightUI = {drawHeight, drawHeightLabels, drawWallMismatches, drawTraversal, showPlacement, weight, viewChanged,
        layerChanged:()=>{
            gradientA=gradientB=null;clearGradientPreview();editGeneration++;
            el('gradientStatus').textContent='Capture two disjoint tile sets for this layer.';
            const background=backgroundMode();
            for(const id of ['worldWeights','showNorthWallTileBases','worldHeightArrows','heightReference','heightAnchor','heightFindWallMismatches'])el(id).disabled=background;
            el('heightRun').disabled=el('heightAlgorithm').disabled=background||running;
            showPreviousArea();updatePublishButton();showOffset(true);
        },
        prepareProfileSwitch:async()=>{
            if(running)throw Error('Finish or cancel the height calculation before opening another profile.');
            await saveQueue;
            if(pendingOffsets.length)throw Error('Finish saving the pending height edits first.');
            await flushSemantics();
        },
        selectionChanging:async()=>{
            clearTimeout(saveTimer);await semanticQueue;await flushBatch();
            if(pendingId)await save(pendingId);
            if(pendingId||semanticError)throw Error(semanticError||'Complete pending metadata before changing selection.');
            if(!pendingOffsets.length)await saveQueue;
        },
        selectionChanged:()=>{offsetSelection='';}};
    viewChanged();
    if (restoreWorld) status('Waiting for editor data to recalculate the previous area…');
    const initialWeights = readConfig().then(renderWeightPanel).catch(error => { if (!runID) status(error.message); });
    const initialOffsets = readOffsets().catch(error => { if (!runID) status(error.message); });
    const initialCalculated = readCalculated().then(value=>{
        if(runID)return;
        installCalculated(value);
        if(value.cells){
            // Preserve the old default only until the user has a preference,
            // including changes made while the saved layer was loading.
            if(heightView.worldHeight===undefined)el('worldHeight').checked=true;
            if (!restoreWorld) status('Saved calculated heights restored. Recalculate to refresh heights and traversal arrows.');
            drawWorld();
        }
    }).catch(error=>{if(!runID)status(error.message);});
    if (restoreWorld) {
        Promise.all([catalogReady, initialWeights, initialOffsets, initialCalculated]).then(() => {
            if (!restoreWorld || runID) return;
            if (!meta) {
                restoreWorld = null;
                status('Could not recalculate the previous area: tile catalog is unavailable.');
                return;
            }
            restoreInputsReady = true;
            restoreCalculation();
        });
    }
    // External weight-only edits do not change the semantic revision polled by
    // the original editor. Mark stale but never overwrite local unsaved controls.
    setInterval(async () => {
        if (!config || running || saving || pendingId || pendingOffsets.length) return;
        try {
            const response = await fetch('/api/weights', {cache: 'no-store'});
            const value = await response.json();
            if (!response.ok || value.revision !== config.revision) {
                if (resultGeneration === generation || resultEditGeneration === editGeneration || wallMismatchAudit) invalidate();
                status('STALE — weights/profile/semantics changed elsewhere. Reload before editing; recalculate to use current data.');
            }
        } catch (error) { /* A transient connection failure must not erase edits. */ }
    }, 2500);
})();
