// ROM-default room authoring. Offset edits never change shared local relief.
(() => {
    const el = id => document.getElementById(id);
    const key = 'alttp-map-room-editor-rooms-v1';
    let prefs = {};
    try { prefs = JSON.parse(localStorage.getItem(key) || '{}') || {}; } catch {}
    let active = false, data = null, busy = false, request = 0, image = null;
    let loading = null, heightsReady = false, profileStale = false;
    let metadataReady = false;
    const overlayTypes = {height:'Height (calculated)',normal:'Normal',occlusion:'Occlusion',emission:'Emission',material:'Material',doorframe:'Doorframe mask',none:'Artwork only'};
    const overlayText={normal:'Packed authored XYZ, as placed. Checker = unavailable.',occlusion:'Coverage bytes. Blue-white = implicit 255 (no authored layer).',
        emission:'Authored color × intensity. Checker = not authored.',material:'Name swatches. Gray = inherit tile/rule.',
        doorframe:'Cyan = frame, dark = opening. Checker = doorway without an authored mask; non-doorways unchanged.'};
    const overlayCache=new Map();
    let overlayKey=null, overlayRequest=null, overlayData=null;
    const currentHeights = () => !!(heightsReady && data?.revision === meta?.revision && data?.profile_path === meta?.profile_path);
    const conditional = c => c?.visual_claim?.publication === 'conditional' ? c.visual_claim : null;
    // Review-summary labels conflate unavailable scene modeling with mixed
    // geometry. A physical-only scalar may be safe despite that label.
    const mixedFloorPin = c => c.offset_pin_guard==='mixed_floor' || c.local_source==='mixed_floor';
    const unsafePin = c => !!(mixedFloorPin(c) || conditional(c) || c.visual_claim?.order_sensitive || c.active_per_pixel ||
        c.authoring_issues?.some(i => ['unresolved_base','stale_authored_identity'].includes(i)) || c.status==='unsupported');
    const canBake = c => !unsafePin(c) && Number.isInteger(c.base) && c.base !== 255;
    const noScalarEvidence = c => c.status==='conflict' || c.status==='calculated_boundary' ||
        c.authoring_issues?.includes('unresolved_base');
    function effectivePixel(c, k, placed=k) {
        const modeled=conditional(c)?.effective_height[k];
        if (Number.isInteger(modeled)) return modeled;
        if (c.active_per_pixel) return c.pixel_effective_height?.[k] ?? null;
        if (!c.authored_applied && noScalarEvidence(c)) return null;
        const local=c.local_height?.[c.local_height_transformed ? placed : k];
        return Number.isInteger(c.base) && Number.isInteger(local) ? c.base+local : null;
    }
    function applyHeightResult(result) {
        for (const key of ['cells','revision','limitations','boundary','visual_model','authoring_summary','profile_sha256','doorSeeds','unresolved_door_room_datums_by_bg']) data[key]=result[key];
    }
    const canEdit = () => currentHeights() && !busy;
    const canSelect = () => !!data && !busy;
    let room = Number.isInteger(prefs.room) && prefs.room >= 0 && prefs.room < 320 ? prefs.room : 0x61;
    let scale = 1, panX = 0, panY = 0, pointer = null;
    const selection = new Set();
    let offsetEntered = false;
    let pixelSelectionKey=null;
    let anchor = null;
    let expandedDetails=false;
    const pane = document.createElement('section');
    pane.style.cssText = 'display:none;height:100%;min-height:0;flex-direction:column;gap:8px';
    pane.innerHTML = `<div style="display:flex;gap:8px;align-items:center;flex-wrap:wrap">
        <button id="roomPrevious" aria-label="Previous room">←</button><label>Room <select id="roomChoice" style="width:180px" aria-label="Dungeon room"></select></label><button id="roomNext" aria-label="Next room">→</button>
        <label>Layer <select id="roomLayer" style="width:auto"><option value="all">All (BG2 over BG1 preview)</option><option value="0">BG1</option><option value="1">BG2</option></select></label>
        <label>Overlay type <select id="roomOverlay" style="width:auto"></select></label>
        <button id="roomFit">Fit room</button><button id="roomCalculate">Recalculate heights</button>
        </div><div id="roomStatus" class="hint" role="status" style="overflow-wrap:anywhere"></div>
        <div id="roomOverlayStatus" class="hint" role="status" hidden></div>
        <div id="roomViewport" style="position:relative;flex:1;min-height:240px;overflow:hidden;touch-action:none;background:#080a08"><canvas id="roomCanvas" style="width:100%;height:100%;image-rendering:pixelated"></canvas></div>
        <div class="hint">ROM default state · Wheel: zoom · Drag: pan or box-select · Click: select · ⌘/Ctrl-click: toggle · Shift-click: rectangle</div>`;
    mainPane.append(pane);
    const button = document.createElement('button');
    button.textContent = 'Rooms';
    document.querySelector('header').append(button);
    const sidebar = document.createElement('section');
    sidebar.style.cssText = 'display:none;margin-top:16px';
    sidebar.innerHTML = `<h3>Room heights</h3>
        <p class="hint">Full 64×64 tilemaps. Calculated by the runtime solver from ROM-default inputs; not a visited gameplay state.</p>
        <label><input type="checkbox" id="roomHeight" checked> Show overlay</label><br>
        <label><input type="checkbox" id="roomNumbers"> Tile heights</label><br>
        <label><input type="checkbox" id="roomGrid"> Tile grid</label>
        <p><label>Overlay opacity <input id="roomOpacity" type="range" min="0" max="1" step=".05" value=".65" style="width:100%"></label></p>
        <label>Drag <select id="roomDrag"><option value="pan">Pan</option><option value="add">Select rectangle</option><option value="remove">Deselect rectangle</option></select></label>
        <p><button id="roomSelectAll">Select layer</button> <button id="roomClearSelection">Deselect</button></p>
        <p id="roomSelectionCount" class="hint"></p>
        <label>Absolute base offset <input id="roomOffset" type="number" min="-32767" max="32767" step="1" aria-describedby="roomSplitWarning roomConditionalWarning" style="width:100%"></label>
        <p class="hint" id="roomSplitWarning" hidden>Saving an offset replaces the frame and opening with one base for the entire selected tile. Local relief is kept. Clear restores the calculated doorway. Bake is unavailable while any selected tile uses per-pixel doorway offsets.</p>
        <p class="hint" id="roomConditionalWarning" hidden>Bake is unavailable for this selection. Enter an explicit offset only if you intend to replace the calculated geometry with a whole-placement pin.</p>
        <p><button id="roomSet">Save offset</button></p><p><button id="roomBake">Bake selected current offsets</button></p>
        <p><button id="roomRemove">Clear authored offsets</button></p>
        <p class="hint">Save/Bake writes only selected placements to the open profile. Zero is an explicit override. Clear returns to automatic calculation. Local heightmaps and normals are preserved.</p>
        <p class="hint" id="roomHeightRange"></p><p class="hint">255 is reserved by the dungeon solver; choose another offset.</p>
        <p class="hint">Tile heights: gray = calculated, cyan = authored, * = modeled if selected, ? = unresolved. Live visibility/order unknown; “All” is an opaque BG2-over-BG1 preview, not PPU composition. Underline = per-pixel doorway (number is a frame reference). Shading includes local relief. Reload the profile in Snes9x after saving.</p>`;
    document.querySelector('.filters').append(sidebar);
    const pixels = createRoomPixelInspector(el('roomPixelHost'), {
        effective: at => currentHeights() && at.room===data.room_id && at.snapshot_key===data.snapshot_key &&
            (()=>{const c=data.cells[at.background*4096+at.y*64+at.x];return c.tile_hash===at.tileID&&c.word===at.word?c:null;})(),
        effectivePixel,
        revision: () => meta?.revision,
        profilePath: () => meta?.profile_path,
        diagnosticPalette: palette.map(color => color.slice(1).match(/../g).map(n=>parseInt(n,16))),
        isBusy: () => busy || openingProfile || saving || !!window.heightOffsetsPending || !!window.experimentalHeightUI?.placementBusy,
        setBusy(value) {busy=value;el('openProfile').disabled=value;controls();},
        flushMetadata: flushSharedMetadata,
        redraw: () => draw(),
        onSaved(result,layer) {
            meta.revision=result.revision;
            profileStale=false;
            for(const [id,annotation] of Object.entries(result.annotations||{}))if(byId.has(id))byId.get(id).annotation=annotation;
            if (Object.keys(result.annotations||{}).length) renderGrid();
            updateMetadataMirrorWarning(result);
            if (['height','normal','occlusion','doorframe'].includes(layer)) {
                metadataChanged(layer==='normal' ? 'Normal pixels saved. Normals participate in room surface classification; recalculate heights to refresh the solve.' :
                    'Room heights are stale after pixel authoring. Recalculate heights to see the new effective room.');
            } else {
                // The physical solve does not consume material or emission
                // pixel channels. Keep an existing result current; a pending
                // job still needs a fresh revision before it can publish.
                if (heightsReady && data?.revision===result.prior_revision) data.revision=result.revision;
                else if (loading) {cancelLoad();status('Pixels saved. Recalculate heights to refresh the pending room solve.');}
                controls();if(data)makeImage();draw();
            }
            showDetail();
            window.experimentalHeightUI?.metadataChanged?.();
        },
        sourceChanged() {
            profileStale=true;
            metadataChanged('Room heights are stale after a profile change. Review retained pixel drafts.');
        },
        async refreshCatalog(source,isCurrent) {
            if (pendingId) throw Error('Resolve pending semantic metadata before reviewing a changed profile revision.');
            const fresh=await roomJSON('/api/catalog',{cache:'no-store'});
            if (!isCurrent()) return;
            if (fresh.profile_path!==meta.profile_path || fresh.profile_path!==source.profile_path || fresh.revision!==source.revision || pendingId)
                throw Error('Profile changed during review. Draft retained; review again.');
            for(const t of fresh.tiles) if(byId.has(t.content_id)) byId.get(t.content_id).annotation=t.annotation;
            meta.revision=fresh.revision;profileStale=false;
            updateMetadataMirrorWarning(fresh);
            showDetail();controls();
        }
    });
    const obstaclePanel = document.createElement('section');
    obstaclePanel.innerHTML = `<h3>Obstacle Groups</h3>
        <label>Saved group <select id="roomObstacleGroups"><option value="">New group</option></select></label>
        <p><button id="roomObstacleLoad">Load at selection</button></p>
        <p><button id="roomObstacleDelete" disabled>Delete obstacle group</button></p>
        <label>Group name <input id="roomObstacleName" type="text" pattern="[A-Za-z0-9_-]+" style="width:100%"></label>
        <p><button id="roomObstacleNew">Use selected tiles as new group</button></p>
        <p class="hint">Select one BG footprint, then mark its supporting members below. Names use letters, numbers, _ or -. Groups are reusable artwork footprints, not room-only overrides. Z is relative to the group's support datum; it starts at zero, not the calculated room base.</p>
        <p class="hint">Members: support contact · artwork · room coordinates · relative Z</p>
        <div id="roomObstacleMembers" style="max-height:280px;overflow:auto"></div>
        <p><button id="roomObstacleSupports">Selected members: support</button> <button id="roomObstacleNoSupports">Selected members: not support</button></p>
        <p><button id="roomObstacleSave">Save obstacle group</button></p>
        <p id="roomObstacleStatus" class="hint" role="status"></p>`;
    sidebar.append(obstaclePanel);
    let obstacleDraft = null, obstacleExisting = null, obstacleRevision = null;
    function obstacleStatus(text) { el('roomObstacleStatus').textContent = text; }
    function obstacleChoices() {
        const choice = el('roomObstacleGroups'), previous = choice.value;
        choice.replaceChildren(new Option('New group', ''));
        for (const g of data?.obstacle_groups || []) if (!g.sprite_assembly) choice.add(new Option(g.name, g.name));
        choice.value = [...choice.options].some(o=>o.value===previous) ? previous : '';
        el('roomObstacleDelete').disabled=!canEdit()||!choice.value;
    }
    el('roomObstacleGroups').addEventListener('change',()=>controls());
    el('roomObstacleDelete').onclick=async()=>{
        const name=el('roomObstacleGroups').value;
        if(!canEdit()||!name)return;
        if(!confirm(`Delete obstacle group "${name}" from the open profile?\n\nThis removes its reusable footprint and support contacts everywhere it matches, not just in this room. Tile artwork, heightmaps and normals are preserved.\n\n${data.profile_path}`))return;
        const revision=data.revision;
        busy=true;controls();obstacleStatus('Validating and deleting '+name+'…');
        try{
            await flushSharedMetadata();
            const response=await fetch('/api/room-obstacle-groups/delete',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':revision},body:JSON.stringify({room,name})});
            const result=await response.json();if(!response.ok)throw Error(result.error);
            applyHeightResult(result);meta.revision=result.revision;data.obstacle_groups=result.obstacle_groups;
            if(obstacleExisting===name){
                obstacleDraft=null;obstacleExisting=null;obstacleRevision=null;
                el('roomObstacleName').value='';renderObstacleMembers();
            }
            obstacleChoices();makeImage();showDetail();draw();
            obstacleStatus('Deleted '+name+'. Reload the profile in Snes9x to apply in-game.');
        }catch(error){obstacleStatus('Not deleted: '+error.message);}finally{busy=false;controls();}
    };
    function renderObstacleMembers() {
        const box = el('roomObstacleMembers'); box.replaceChildren();
        for (const [i, m] of (obstacleDraft || []).entries()) {
            const row = document.createElement('div');
            row.style.cssText = 'display:flex;align-items:center;gap:4px;margin:4px 0';
            const support = document.createElement('input'); support.type='checkbox'; support.checked=m.support_contact;
            support.setAttribute('aria-label', `Support BG${m.background+1} (${m.x}, ${m.y})`);
            support.onchange=()=>{m.support_contact=support.checked;};
            const art=document.createElement('canvas');art.style.cssText='width:24px;height:24px;image-rendering:pixelated';
            drawTileMember(art,m);
            const label=document.createElement('span');label.textContent=`${i+1}: (${m.x},${m.y}) Z`;
            const z=document.createElement('input');z.type='number';z.min='-4095';z.max='4095';z.step='1';z.value=m.z;z.style.width='64px';
            z.setAttribute('aria-label', `Relative Z member ${i+1}`);
            z.oninput=()=>{m.z=z.value.trim()?Number(z.value):null;};
            row.append(support,art,label,z);box.append(row);
        }
    }
    function drawTileMember(art,m) {
        const ink=data?.assets[m.tile_hash];
        if(!ink)return;
        art.width=art.height=8;
        const ctx=art.getContext('2d'),pixels=ctx.createImageData(8,8);
        for(let i=0;i<64;i++){
            const index=ink[(m.vflip?7-(i>>3):i>>3)*8+(m.hflip?7-i%8:i%8)];
            const cell=data.cells[m.background*4096+m.y*64+m.x];
            pixels.data.set([...(data.palette[((cell.word>>10)&7)*16+index]||[0,0,0]),255],i*4);
        }
        ctx.putImageData(pixels,0,0);
    }
    el('roomObstacleNew').onclick=()=>{
        if(!canEdit())return;
        const cells=selectedCells();
        if(!cells.length||cells.length>4096||new Set(cells.map(c=>c.background)).size!==1){obstacleStatus('Select 1–4096 tiles from one BG layer.');return;}
        obstacleDraft=cells.map(c=>({background:c.background,x:c.x,y:c.y,tile_hash:c.tile_hash,hflip:!!(c.word&0x4000),vflip:!!(c.word&0x8000),z:0,support_contact:false}));
        obstacleDraft.sort((a,b)=>a.y-b.y||a.x-b.x);
        obstacleExisting=null;obstacleRevision=data.revision;el('roomObstacleGroups').value='';
        renderObstacleMembers();obstacleStatus('New footprint prepared. Name it and explicitly mark at least one support contact.');
    };
    el('roomObstacleLoad').onclick=()=>{
        if(!canEdit())return;
        const group=data.obstacle_groups?.find(g=>g.name===el('roomObstacleGroups').value&&!g.sprite_assembly);
        const selected=selectedCells();
        if(!group||!selected.length){obstacleStatus('Choose a saved group and select a tile in its room occurrence.');return;}
        const seed=selected[0],matches=new Map();
        for(const anchor of group.members)if(anchor.tile_hash===seed.tile_hash)for(let flip=0;flip<4;flip++){
            const hf=!!(flip&1),vf=!!(flip&2),ox=seed.x-(hf?-anchor.x:anchor.x),oy=seed.y-(vf?-anchor.y:anchor.y);
            const members=group.members.map(m=>({...m,background:seed.background,x:ox+(hf?-m.x:m.x),y:oy+(vf?-m.y:m.y),hflip:m.hflip!==hf,vflip:m.vflip!==vf}));
            if(!members.every(m=>m.x>=0&&m.x<64&&m.y>=0&&m.y<64&&(()=>{const c=data.cells[m.background*4096+m.y*64+m.x];return c.tile_hash===m.tile_hash&&!!(c.word&0x4000)===m.hflip&&!!(c.word&0x8000)===m.vflip;})()))continue;
            if(!selected.every(c=>members.some(m=>m.background===c.background&&m.x===c.x&&m.y===c.y)))continue;
            // Keep canonical member ordering to map contact/Z edits back to the saved definition.
            matches.set(JSON.stringify(members.map(m=>[m.x,m.y])),{members,hf,vf});
        }
        if(matches.size!==1){obstacleStatus(matches.size?'Ambiguous footprint. Select more distinguishing members.':'No complete matching footprint at the selection.');return;}
        const match=[...matches.values()][0];
        obstacleDraft=match.members;obstacleExisting=group.name;obstacleRevision=data.revision;
        el('roomObstacleName').value=group.name;
        renderObstacleMembers();obstacleStatus('Loaded '+group.name+'. Support/Z changes affect every matching occurrence.');
    };
    function setObstacleSupports(value){
        if(!canEdit()||!obstacleDraft)return;
        const selected=selectedCells();
        if(!selected.length||!selected.every(c=>obstacleDraft.some(m=>m.background===c.background&&m.x===c.x&&m.y===c.y))){obstacleStatus('Select only members of the prepared footprint.');return;}
        for(const m of obstacleDraft)if(selected.some(c=>m.background===c.background&&m.x===c.x&&m.y===c.y))m.support_contact=value;
        renderObstacleMembers();obstacleStatus('Support contacts updated in draft; Save obstacle group to apply.');
    }
    el('roomObstacleSupports').onclick=()=>setObstacleSupports(true);
    el('roomObstacleNoSupports').onclick=()=>setObstacleSupports(false);
    el('roomObstacleSave').onclick=async()=>{
        if(!canEdit()||!obstacleDraft)return;
        const name=el('roomObstacleName').value.trim();
        if(!/^[A-Za-z0-9_-]+$/.test(name)){obstacleStatus('Enter a group name using letters, numbers, _ or -.');return;}
        if(!obstacleDraft.some(m=>m.support_contact)||obstacleDraft.some(m=>!Number.isInteger(m.z)||Math.abs(m.z)>4095)){obstacleStatus('Mark at least one support contact and enter integer Z values from -4095 to 4095.');return;}
        const members=obstacleDraft;
        busy=true;controls();obstacleStatus('Validating and saving obstacle group…');
        try{
            await flushSharedMetadata();
            const response=await fetch('/api/room-obstacle-groups',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':obstacleRevision},body:JSON.stringify({room,name,existing:obstacleExisting,members})});
            const result=await response.json();if(!response.ok)throw Error(result.error);
            applyHeightResult(result);meta.revision=result.revision;data.obstacle_groups=result.obstacle_groups;
            obstacleRevision=result.revision;obstacleExisting=name;obstacleChoices();el('roomObstacleGroups').value=name;
            makeImage();showDetail();draw();obstacleStatus('Saved '+name+'. Reload the profile in Snes9x to apply in-game.');
        }catch(error){obstacleStatus('Not saved: '+error.message);}finally{busy=false;controls();}
    };
    const viewport = el('roomViewport'), canvas = el('roomCanvas'), choice = el('roomChoice');
    const overlayChoice=el('roomOverlay');
    for(const [id,name] of Object.entries(overlayTypes))overlayChoice.add(new Option(name,id));
    if(Object.hasOwn(overlayTypes,prefs.overlay))overlayChoice.value=prefs.overlay;
    for (let i = 0; i < 320; i++) {
        const option = document.createElement('option');
        option.value = i; option.textContent = 'Room 0x' + i.toString(16).padStart(3, '0');
        choice.append(option);
    }
    choice.value = room;
    if (['all', '0', '1'].includes(prefs.layer)) el('roomLayer').value = prefs.layer;
    for (const id of ['roomHeight', 'roomNumbers', 'roomGrid']) if (typeof prefs[id] === 'boolean') el(id).checked = prefs[id];
    function persist() {
        prefs = {room, layer: el('roomLayer').value, overlay:overlayChoice.value, tab: active};
        for (const id of ['roomHeight', 'roomNumbers', 'roomGrid']) prefs[id] = el(id).checked;
        try { localStorage.setItem(key, JSON.stringify(prefs)); } catch {}
    }
    function status(text) { el('roomStatus').textContent = text; }
    function selectedCells() { return data ? [...selection].map(i => data.cells[i]) : []; }
    const pixelGuard=c=>({room:data.room_id,background:c.background,x:c.x,y:c.y,tileID:c.tile_hash,
        word:c.word,snapshot_key:data.snapshot_key});
    function pixelFocus(selected) {
        if (!active || !data) return null;
        const c=selected.findLast(cell=>byId.has(cell.tile_hash));
        return c ? {at:pixelGuard(c),ink:data.assets[c.tile_hash],palette:data.palette,selected:pixelSelectionKey.placements} : null;
    }
    function chosenBG(x, y, local = null) {
        if (el('roomLayer').value !== 'all') return Number(el('roomLayer').value);
        // Opaque BG2 texels cover BG1; no "black tile is transparent" heuristic.
        const cell = data.cells[4096 + y*64 + x], ink = data.assets[cell.tile_hash];
        if (local && ink) {
            const px = cell.word & 0x4000 ? 7-local.x : local.x;
            const py = cell.word & 0x8000 ? 7-local.y : local.y;
            return ink[py*8+px] ? 1 : 0;
        }
        return ink?.some(v => v !== 0) ? 1 : 0;
    }
    function cellIndex(x, y) { return chosenBG(x, y)*4096 + y*64 + x; }
    function offsetLabel(cell, calculated = false) {
        const perPixel = calculated ? cell.calculated_per_pixel : cell.active_per_pixel;
        const offset = calculated ? cell.calculated_display_edit_reference : cell.display_edit_reference;
        return perPixel ? `${offset ?? '?'} (doorway frame reference; not a uniform base)` : offset ?? 'Unresolved';
    }
    function missingDoorwaySamples(cell) {
        const ink=data.assets[cell.tile_hash];
        return cell.active_per_pixel && ink && cell.pixel_effective_height?.some((h,i)=>h===null && ink[i]!==0);
    }
    function doorwayDetail(cell) {
        const regions = cell.doorway_regions?.map(r => `plane ${r.plane}, frame ${r.frame_base ?? '?'}, opening ${r.opening_base ?? '?'}`);
        return (regions?.length ? ` Doorway support: ${regions.join('; ')}.` : '') +
            (missingDoorwaySamples(cell) ? ' Shading may include unresolved opaque samples; transparent pixels have no height.' : '');
    }
    function placementHeightDetail(cell) {
        if(!currentHeights()) return 'Heights are not current for this placement.';
        return `Calculated offset: ${offsetLabel(cell, true)} · Authored: ${cell.authored_offset ?? 'none'}${cell.status === 'stale' ? ' (stale; not applied)' : ''} · Physical diagnostic: ${offsetLabel(cell)} (${cell.status}).` + visualDetail(cell) + doorwayDetail(cell);
    }
    function visualDetail(cell) {
        const v=conditional(cell);
        return v ? ` Modeled base ${v.base} if selected (read-only; live visibility/order unknown${v.order_sensitive?', competing owners depend on raster order':''}).` : '';
    }
    function placementWarning(cell) {
        const mixed = mixedFloorPin(cell) ? 'Mixed floor geometry: a whole-placement offset replaces automatic mixed floor height calculation.' : '';
        const warning = placementEvidenceWarning(cell);
        return [mixed,warning].filter(Boolean).join(' ');
    }
    function placementEvidenceWarning(cell) {
        if(conditional(cell)) {
            const warnings=['Modeled if selected; live visibility/order unknown. Not a manual-offset request.'];
            if(cell.status==='conflict') warnings.push('Physical placement still has conflicting evidence.');
            if(cell.status==='stale') warnings.push('Stored offset has a stale artwork identity and was not applied.');
            if(cell.authoring_issues?.includes('partial_mixed_or_unsupported')) warnings.push('Partial or mixed ownership; inspect individual pixels.');
            if(cell.authoring_issues?.includes('missing_local')) warnings.push('Some opaque pixels lack effective local height.');
            if(cell.authoring_issues?.includes('unresolved_base')) warnings.push('Some opaque pixels still lack a base.');
            return warnings.join(' ');
        }
        switch(cell.status) {
        case 'stale': return 'The stored placement offset has a stale identity and was not applied.';
        case 'conflict': return 'Placement height has conflicting evidence.';
        case 'unsupported': return 'Placement height is unsupported by this calculation.';
        case 'missing': case 'unknown': case 'unresolved': return 'Placement height is unresolved.';
        case 'transparent': return '';
        }
        // A split doorway need not have one base or a frame reference. Warn
        // only about missing effective samples on opaque artwork, not holes.
        if(cell.active_per_pixel) return missingDoorwaySamples(cell) ? 'Doorway height has unresolved opaque samples.' : '';
        if(cell.authoring_issues?.includes('missing_local')) return 'Effective local height is unavailable; an offset alone will not supply relief.';
        return Number.isInteger(cell.base) ? '' : 'No placement height reference is available.';
    }
    function updatePlacementWarning(cells=selectedCells(), warning=el('roomTileHeightWarning')) {
        if (!warning) return;
        let text='';
        if(cells.length && !currentHeights()) text=loading ? 'Calculating room heights; placement offsets are not current yet.' :
            'Heights are not current. Recalculate to review placement offsets.';
        else if(cells.length===1) text=placementWarning(cells[0]);
        else {
            const groups=new Map();
            for(const cell of cells) {
                const message=placementWarning(cell);
                if(!message) continue;
                const group=groups.get(message) || {count:0,example:`BG${cell.background+1} (${cell.x}, ${cell.y})`};
                ++group.count; groups.set(message,group);
            }
            text=[...groups].map(([message,{count,example}])=>`${count} of ${cells.length} selected (${count===1?'':'e.g. '}${example}): ${message}`).join(' ');
        }
        warning.textContent=text; warning.hidden=!text;
    }
    function addPlacementWarning(cells, after) {
        const warning=document.createElement('p');warning.className='hint';warning.id='roomTileHeightWarning';
        warning.setAttribute('role','status');after.after(warning);updatePlacementWarning(cells,warning);
    }
    function controls() {
        const cells = selectedCells();
        const editable = canEdit();
        el('roomSelectionCount').textContent = `${cells.length} placements selected`;
        const nextKey=JSON.stringify([active,data?.room_id,data?.snapshot_key,[...selection]]);
        if(pixelSelectionKey?.key!==nextKey)pixelSelectionKey={key:nextKey,placements:cells.map(pixelGuard)};
        pixels.sync(pixelFocus(cells),active&&data?{room:data.room_id,snapshot_key:data.snapshot_key}:null);
        for (const id of ['roomSet', 'roomRemove', 'roomOffset']) el(id).disabled = !editable || !cells.length || !data?.profile_path;
        const split = currentHeights() && cells.some(c => c.active_per_pixel);
        el('roomSplitWarning').hidden = !split;
        el('roomConditionalWarning').hidden = !currentHeights() || !cells.some(c=>unsafePin(c) && (!c.active_per_pixel || mixedFloorPin(c)));
        el('roomBake').disabled = !editable || !cells.length || !data?.profile_path || cells.some(c => !canBake(c));
        el('roomCalculate').disabled = busy || !!loading;
        el('roomPrevious').disabled = busy || room === 0;
        el('roomNext').disabled = busy || room === 319;
        el('roomSelectAll').disabled = !canSelect();
        el('roomClearSelection').disabled = !canSelect() || !selection.size;
        el('roomDrag').disabled = !canSelect();
        const height=overlayChoice.value==='height';
        el('roomNumbers').disabled=!height||!currentHeights();
        el('roomHeight').disabled=el('roomOpacity').disabled=!data||overlayChoice.value==='none';
        syncOverlay();
        el('roomLayer').disabled = busy;
        choice.disabled = button.disabled = busy;
        if (active) switcher.disabled = busy;
        for(const node of obstaclePanel.querySelectorAll('button,input,select'))node.disabled=!editable;
        el('roomObstacleDelete').disabled=!editable||!data?.profile_path||!el('roomObstacleGroups').value;
        window.updateReviewSelection?.();
    }
    function showDetail() {
        if (!active) return;
        const previous=detail.querySelector('.tile-details');
        if(previous)expandedDetails=previous.open;
        const cells = selectedCells(), picked = cells.findLast(cell=>byId.has(cell.tile_hash));
        offsetEntered = false;
        el('roomOffset').value = currentHeights() && selection.size === 1 && !unsafePin(cells[0]) ? cells[0]?.display_edit_reference ?? '' : '';
        if (picked && byId.has(picked.tile_hash)) {
            if (currentRoomNotes()) {
                const info=el('roomTileHeightDetails');
                if(info)info.textContent=placementHeightDetail(picked);
                updatePlacementWarning(cells);
            }
            void select(picked.tile_hash, {room, background:picked.background, x:picked.x, y:picked.y});
            return;
        }
        clearTileDetail(''); // Discard any tile-detail response from the previous selection.
        const title = document.createElement('h2');
        title.textContent = 'Room 0x' + room.toString(16).padStart(3, '0'); detail.append(title);
        if (cells.length) addPlacementWarning(cells,title);
        const note = document.createElement('p'); note.className = 'hint';
        note.textContent = 'ROM-default reconstruction. Doors, switches, graphics themes and scripted states may differ in gameplay. Unknowns are not validated coverage.';
        detail.append(note);
        if (cells.length) renderSharedMetadata(detail);
        if (!currentHeights()) return;
        const counts = document.createElement('p');
        counts.className='roomHeightSummary';
        const boundary = data.boundary?.base;
        const summary=data.authoring_summary?.filter(s=>el('roomLayer').value==='all'||Number(el('roomLayer').value)===s.background);
        const labels={missing_local:'missing local',unresolved_base:'unresolved base',partial_mixed_or_unsupported:'partial/mixed/unsupported',
            live_visibility_order_unknown:'live visibility/order unknown',stale_authored_identity:'stale authored identity'};
        counts.textContent = (summary?.map(s=>`BG${s.background+1}: ${s.effective_known.opaque_pixels} / ${s.opaque.opaque_pixels} opaque pixels with effective height ` +
            `(${s.conditional.opaque_pixels} modeled if selected); ${s.physical_conflicts.placements} opaque placements with physical conflict. ` +
            `Issue groups (${s.opaque.placements} / ${s.placements} placements have opaque art; groups can overlap): `+
            Object.entries(s.groups).map(([key,{placements,example}])=>`${labels[key]} ${placements}${example ? ` (e.g. ${example.x},${example.y})`:''}`).join('; ')+'.').join(' ') ?? '') +
            (Number.isInteger(boundary) ? ` Physical boundary diagnostic: ${boundary}.` : '');
        detail.append(counts);
        const cell = cells[cells.length-1];
        if (cell) {
            const fields = [['Placement', `BG${cell.background+1} (${cell.x}, ${cell.y})`],
                ['Artwork', cell.tile_hash], ['Calculated offset', offsetLabel(cell, true)],
                ['Authored base', cell.authored_offset ?? 'None'], ['Authored applied', cell.authored_applied ? 'Yes' : 'No'],
                ['Physical reference', offsetLabel(cell)], ['Calculated scene', visualDetail(cell).trim() || 'No usable conditional claim'], ['Local relief', `${cell.local_min ?? '?'} … ${cell.local_max ?? '?'}`],
                ['Local source', cell.local_source ?? 'None'], ['Status', cell.status], ['Gameplay plane', cell.plane ?? 'Unresolved']];
            for (const datum of data.unresolved_door_room_datums_by_bg?.[cell.background] ?? []) {
                if (datum.cell!==64*cell.y+cell.x) continue;
                for (const channel of ['floor','surface']) if (datum[channel])
                    fields.push([`Plane ${datum.plane} ${channel} datum`, `Room datum unresolved · local group ${datum[channel].group} · ${datum.conflict?'conflict':datum[channel].relative_base ?? 'unknown'} (relative only)`]);
            }
            const box = document.createElement('div'); box.className = 'meta'; box.style.overflowWrap = 'anywhere';
            for (const [name, value] of fields) {
                const label = document.createElement('span'), text = document.createElement('b');
                label.textContent = name; text.textContent = value; box.append(label, text);
            }
            detail.append(box);
            const door = doorwayDetail(cell);
            if (door) {
                const note = document.createElement('p'); note.className = 'hint'; note.textContent = door;
                detail.append(note);
            }
        }
        const provenance = document.createElement('pre');
        provenance.className = 'hint'; provenance.style.cssText = 'white-space:pre-wrap;overflow-wrap:anywhere';
        provenance.textContent = data.renderer_detail + '\n\nExperimental tile walls: ' + (data.experimental_tile_walls ? 'on' : 'off') + '\n\nProfile: ' + data.profile_path;
        detail.append(provenance);
        if (data.doorSeeds) {
            const {available,completeInventory,records}=data.doorSeeds;
            const info=document.createElement('details'), label=document.createElement('summary');
            const admitted=records.filter(r=>r.status==='admitted').length, aliases=records.filter(r=>r.status==='coalesced').length;
            label.textContent=available?`ROM-default door starts: ${admitted} admitted, ${aliases} aliases, ${records.length-admitted-aliases} unresolved${completeInventory?'':' (incomplete inventory)'}`:
                'ROM-default door starts unavailable';
            info.append(label);
            for (const r of records) {
                const row=document.createElement('div');
                row.textContent=`#${r.record} ${['north','south','west','east'][r.direction] ?? '?'} · type ${r.type} · plane ${r.plane<0?'?':r.plane} · landing ${r.landing[0]<0?'?':r.landing.join(', ')} · ${r.status.replaceAll('_',' ')}${r.alias<0?'':` (record ${r.alias})`}`;
                info.append(row);
            }
            detail.append(info);
        }
        if (data.limitations) {
            const limits = document.createElement('p'); limits.className = 'hint';
            limits.textContent = Array.isArray(data.limitations) ? data.limitations.join(' · ') : String(data.limitations);
            detail.append(limits);
        }
    }
    const renderSharedTileDetail = renderDetail;
    renderDetail = function() {
        // Capture the live state before the base renderer replaces the detail
        // subtree (toggle events are asynchronous).
        const previous=detail.querySelector('.tile-details');
        if(previous)expandedDetails=previous.open;
        renderSharedTileDetail();
        if (!active) return;
        detail.querySelector('.roomContext')?.remove();
        const cells=selectedCells(), cell=cells.findLast(cell=>byId.has(cell.tile_hash));
        if (!cell) return;
        const heading = document.createElement('h3');
        heading.textContent = `Room 0x${room.toString(16).padStart(3,'0')} · BG${cell.background+1} (${cell.x}, ${cell.y})`;
        const info = document.createElement('p'); info.className = 'hint';
        info.id='roomTileHeightDetails';
        info.textContent = placementHeightDetail(cell);
        detail.prepend(heading);
        addPlacementWarning(cells,heading);
        const extra=document.createElement('details'), summary=document.createElement('summary');
        extra.className='tile-details';extra.open=expandedDetails;summary.textContent='Details';
        extra.ontoggle=()=>{if(extra.isConnected)expandedDetails=extra.open;};
        extra.append(summary,info);
        for(const node of detail.querySelectorAll('.sharedMetadataScope, :scope > .meta, :scope > .sources'))extra.append(node);
        const footer=document.createElement('p');footer.className='hint';
        footer.textContent=`Authored tile layers · ${cell.tile_hash}. Excludes placement offsets and calculated heights. Height grayscale uses this source’s min/max. Recalculate room heights after editing.`;
        extra.append(footer);
        const notes=detail.querySelector(':scope > .sharedMetadataNotes');
        // Reorder siblings, never the live Notes subtree (moving it can blur
        // the textarea and end IME composition even in a synchronous render).
        if(notes) while(notes.nextSibling)detail.insertBefore(notes.nextSibling,notes);
        detail.append(extra);
    };
    function overlayStatus(message) {
        const node=el('roomOverlayStatus');
        node.hidden=!message;node.textContent=message;
    }
    function syncOverlay() {
        const layer=overlayChoice.value, revision=meta?.revision, path=meta?.profile_path;
        const at=active&&data&&layer in overlayText&&el('roomHeight').checked&&revision&&path ?
            {room:data.room_id,layer,snapshot_key:data.snapshot_key,revision}:null;
        const key=at?JSON.stringify([path,at]):null;
        if(key===overlayKey)return;
        overlayKey=key;overlayRequest?.abort();overlayRequest=null;overlayData=null;
        if(!at){overlayStatus('');return;}
        if(overlayCache.has(key)){overlayData=overlayCache.get(key);overlayStatus(overlayText[layer]);return;}
        const controller=new AbortController();overlayRequest=controller;
        overlayStatus(`Loading ${overlayTypes[layer].toLowerCase()} metadata…`);
        void (async()=>{
            try {
                const result=await roomJSON('/api/room-pixel-overlay?'+new URLSearchParams(at),{cache:'no-store',signal:controller.signal});
                if(overlayRequest!==controller||overlayKey!==key)return;
                if(result.revision!==revision||result.profile_path!==path||result.room_id!==at.room||result.snapshot_key!==at.snapshot_key||result.layer!==layer||
                    result.placements.length!==8192||!result.placements.every((n,i)=>result.sources[n]?.target.tileID===data?.cells[i]?.tile_hash))
                    throw Error('Wrong room overlay source response');
                if(overlayCache.size>=10)overlayCache.delete(overlayCache.keys().next().value);
                overlayCache.set(key,result);overlayData=result;overlayStatus(overlayText[layer]);
                makeImage();draw();
            } catch(error) {
                if(overlayRequest===controller&&overlayKey===key)overlayStatus(`Overlay unavailable: ${error.message}`);
            }
        })();
    }
    const checker=(x,y)=>((x+y)&1)?[45,48,60]:[80,84,100];
    function overlayColor(kind,source,k,word,rgb,x,y) {
        const s=source.samples;
        if(kind==='occlusion')return s?[s[k],s[k],s[k]]:[207,229,255];
        if(kind==='material') {
            const name=s?.[k];
            if(!name)return [130,130,130];
            return roomMaterialRGB(name);
        }
        if(kind==='doorframe')return source.target.scope==='not_doorway'?null:s?(s[k]?[60,220,245]:[45,55,70]):checker(x,y);
        if(!s)return checker(x,y);
        if(kind==='normal')return RoomNormalMath.orient(s.slice(k*3,k*3+3),word,source.normal_ignore_transform);
        if(kind==='emission') {
            const i=k*5;
            return (s[i+4]?s.slice(i,i+3):rgb??Array(3).fill(255)).map(n=>Math.round(n*s[i+3]/255));
        }
        return null;
    }
    function makeImage() {
        obstacleChoices();
        image = document.createElement('canvas'); image.width = image.height = 512;
        const ctx = image.getContext('2d'), pixels = ctx.createImageData(512,512), layer = el('roomLayer').value;
        const kind=overlayChoice.value, show=el('roomHeight').checked, shade=kind==='height'&&currentHeights()&&show, opacity=Number(el('roomOpacity').value);
        const authored=show&&overlayData?.layer===kind&&overlayData.room_id===data.room_id&&overlayData.snapshot_key===data.snapshot_key&&
            overlayData.revision===meta?.revision&&overlayData.profile_path===meta?.profile_path?overlayData:null;
        const stamps=new Map();
        let minimum = 0, maximum = 1;
        if (shade) for (const c of data.cells) {
            if (layer !== 'all' && c.background !== Number(layer)) continue;
            const ink=data.assets[c.tile_hash];
            if (!ink) continue;
            const flip=((c.word&0x4000)?7:0)^((c.word&0x8000)?56:0);
            for(let k=0;k<64;k++)if(ink[k]) {
                const height=effectivePixel(c,k,k^flip);
                if (Number.isFinite(height)) {
                    minimum = Math.min(minimum, height); maximum = Math.max(maximum, height);
                }
            }
        }
        el('roomHeightRange').textContent = shade ? `Height shading: black ${minimum} → white ${maximum}.` : '';
        for (let bg = 0; bg < 2; bg++) {
            if (layer !== 'all' && bg !== Number(layer)) continue;
            for (let i = 0; i < 4096; i++) {
                const cell = data.cells[bg*4096+i], ink = data.assets[cell.tile_hash];
                if (!ink) continue;
                const flipX = !!(cell.word & 0x4000), flipY = !!(cell.word & 0x8000);
                const paletteIndex=(cell.word>>10)&7, sourceIndex=authored?.placements[bg*4096+i];
                const stampKey=sourceIndex===undefined?null:(sourceIndex*32+(cell.word>>14)*8+paletteIndex);
                let stamp=stampKey===null?null:stamps.get(stampKey);
                if(stampKey!==null&&!stamp) {
                    const source=authored.sources[sourceIndex];
                    stamp=Array.from({length:64},(_,p)=>{
                        const x=p%8,y=p>>3,k=(flipY?7-y:y)*8+(flipX?7-x:x);
                        return overlayColor(kind,source,k,cell.word,data.palette[paletteIndex*16+ink[k]],x,y);
                    });
                    stamps.set(stampKey,stamp);
                }
                for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) {
                    const at = (flipY ? 7-y : y)*8 + (flipX ? 7-x : x), index = ink[at];
                    if (bg === 1 && layer === 'all' && !index) continue;
                    const target = ((cell.y*8+y)*512+cell.x*8+x)*4;
                    let color = data.palette[((cell.word >> 10)&7)*16 + index] || [0,0,0];
                    if (shade && index) {
                        const height = effectivePixel(cell,at,y*8+x);
                        if (Number.isFinite(height)) {
                            const h = Math.max(0,Math.min(255, (height-minimum)/(maximum-minimum)*255));
                            color = color.map(v => v*(1-opacity) + h*opacity);
                        } else color = color.map((v,n) => v*(1-opacity) + (n === 1 ? 0 : ((x+y)%4 < 2 ? 190 : 70))*opacity);
                    } else if(index&&stamp?.[y*8+x]) {
                        const sample=stamp[y*8+x];
                        color=color.map((v,n)=>v*(1-opacity)+sample[n]*opacity);
                    }
                    pixels.data.set([...color.map(Math.round),255], target);
                }
            }
        }
        ctx.putImageData(pixels,0,0);
    }
    function draw() {
        if (!active) return;
        const rect = viewport.getBoundingClientRect(); canvas.width = Math.max(1,Math.round(rect.width)); canvas.height = Math.max(1,Math.round(rect.height));
        const ctx = canvas.getContext('2d'); ctx.imageSmoothingEnabled = false;
        if (!data || !image) return;
        ctx.drawImage(image, panX, panY, 512*scale,512*scale);
        const kind=overlayChoice.value, opacity=Number(el('roomOpacity').value);
        const drafts=el('roomHeight').checked&&opacity>0?pixels.overlay(kind,opacity):[], layer=el('roomLayer').value;
        for (const draft of drafts) {
            const stamps = new Map(), flip=w=>((w&0x4000)?7:0)^((w&0x8000)?56:0);
            for (const at of draft.indices) {
                const c=data.cells[at];
                if (layer!=='all'&&c.background!==Number(layer)) continue;
                const px=panX+c.x*8*scale, py=panY+c.y*8*scale, size=8*scale;
                if (px+size<0||py+size<0||px>canvas.width||py>canvas.height) continue;
                const over=layer==='all'&&c.background===0?data.cells[at+4096]:null;
                const mask=flip(c.word), above=over?flip(over.word):0;
                const palette=(c.word>>10)&7, stampKey=`${mask}:${palette}:${over?.tile_hash??''}:${above}`;
                let stamp=stamps.get(stampKey);
                if(!stamp) {
                    stamp=document.createElement('canvas');stamp.width=stamp.height=8;
                     const paint=stamp.getContext('2d'), ink=data.assets[c.tile_hash], cover=over&&data.assets[over.tile_hash];
                     for (let i=0;i<64;i++) if (ink?.[i^mask]&&!cover?.[i^above]) {
                         const rgb=data.palette[palette*16+ink[i^mask]];
                         // A metadata draft replaces the stored metadata blend;
                         // don't add a second application of overlay opacity.
                         if(kind!=='height'&&rgb){paint.fillStyle=`rgb(${rgb.join(' ')})`;paint.fillRect(i%8,i>>3,1,1);}
                         const color=draft.colorAt(i^mask,c.word,rgb);
                         const absent=color?null:overlayColor(kind,{samples:null,target:{}},i^mask,c.word,rgb,i%8,i>>3);
                         if(!color&&!absent)continue;
                         paint.fillStyle=color??`rgb(${absent.join(' ')} / ${opacity})`;
                        paint.fillRect(i%8,i>>3,1,1);
                    }
                    stamps.set(stampKey,stamp);
                }
                ctx.drawImage(stamp,px,py,size,size);
            }
        }
        if(drafts.length){const {label}=drafts[0];ctx.font='13px system-ui';ctx.fillStyle='#092433';ctx.fillRect(7,7,ctx.measureText(label).width+12,23);
            ctx.fillStyle='#72eaff';ctx.fillText(label,12,23);}
        const size = 8*scale, numbers = overlayChoice.value==='height'&&currentHeights() && el('roomNumbers').checked;
        for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
            const id = cellIndex(x,y), cell = data.cells[id], px = panX+x*size, py = panY+y*size;
            if (px+size < 0 || py+size < 0 || px > canvas.width || py > canvas.height) continue;
            if (el('roomGrid').checked || currentHeights() && cell.authored_offset != null || selection.has(id)) {
                ctx.lineWidth = selection.has(id) ? 2 : 1;
                ctx.strokeStyle = selection.has(id) ? '#ffe56b' : cell.authored_applied ? '#44ffff' : cell.authored_offset != null ? '#ff9a30' : '#ffffff30';
                ctx.strokeRect(px+.5,py+.5,size-1,size-1);
            }
            if (selection.has(id)) { ctx.fillStyle = '#ffdd4433'; ctx.fillRect(px,py,size,size); }
            if (numbers) {
                ctx.font = `${Math.min(16,size*.45)}px monospace`; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
                const claim=conditional(cell), reference=!cell.authored_applied&&!cell.active_per_pixel&&noScalarEvidence(cell) ? '?' : cell.display_edit_reference ?? '?';
                // An underlined number is the physical frame reference. When
                // the model agrees, preserve that reference (not a tile pin).
                const modeled=claim && !(cell.active_per_pixel && claim.base===reference) ? claim : null;
                ctx.lineWidth = 3; ctx.strokeStyle = '#000'; ctx.fillStyle = cell.authored_applied ? '#66ffff' : modeled ? '#efcf8f' : '#aaa';
                const text = modeled ? `${modeled.base}*` : String(reference), cx = px+size/2, cy = py+size/2;
                ctx.strokeText(text,cx,cy); ctx.fillText(text,cx,cy);
                if (cell.active_per_pixel) {
                    const width = ctx.measureText(text).width, thickness = Math.max(1, Math.min(2, size*.045));
                    const baseline = cy+Math.min(16,size*.45)*.55;
                    const color = ctx.fillStyle;
                    ctx.fillStyle = '#000'; ctx.fillRect(cx-width/2-1,baseline-1,width+2,thickness+2);
                    ctx.fillStyle = color; ctx.fillRect(cx-width/2,baseline,width,thickness);
                }
            }
        }
        if (pointer?.box) {
            ctx.strokeStyle = '#ffe56b'; ctx.lineWidth = 2;
            ctx.strokeRect(pointer.x,pointer.y,pointer.lastX-pointer.x,pointer.lastY-pointer.y);
        }
    }
    function fit() {
        const rect = viewport.getBoundingClientRect(); scale = Math.max(.1,Math.min(rect.width,rect.height)/512*.96);
        panX = (rect.width-512*scale)/2; panY = (rect.height-512*scale)/2; draw();
    }
    const jobs = '/api/room-height-jobs';
    function cancelHeight(token, beacon = false) {
        if (!token) return;
        const url = `${jobs}/${token}/cancel`;
        if (beacon && navigator.sendBeacon?.(url, 'cancel')) return;
        void fetch(url, {method:'POST', keepalive:true}).catch(() => {});
    }
    function cancelLoad(beacon = false) {
        ++request;
        if (!loading) return;
        cancelHeight(loading.token, beacon);
        loading.abort.abort();
        loading = null;
    }
    function metadataChanged(message) {
        if (!data && !loading) return;
        cancelLoad();
        heightsReady = false;
        pixels.revisionChanged(meta?.revision);
        obstacleDraft=null; obstacleExisting=null; obstacleRevision=null;
        renderObstacleMembers(); obstacleStatus('');
        if (!active) return;
        if (!data && !metadataReady) {
            // No prior solved room to inspect: restart progressive loading at
            // the new revision, rather than leaving first use stranded.
            void load();
            return;
        }
        status(message || 'Room heights are stale after shared metadata changed. Recalculate heights to resume placement editing.');
        offsetEntered = false;
        el('roomOffset').value='';
        const info=el('roomTileHeightDetails');
        if (info) info.textContent='Room heights are stale. Shared metadata can still be edited.';
        else if (!detail.querySelector('.sharedMetadata')) showDetail();
        updatePlacementWarning();
        detail.querySelector('.roomHeightSummary')?.remove();
        if (data) makeImage();
        controls(); draw();
    }
    async function roomJSON(url, options) {
        const response = await fetch(url, options), result = await response.json();
        if (!response.ok) throw Object.assign(Error(result.error), {code:result.code});
        return result;
    }
    async function load() {
        if (!active || busy) return;
        cancelLoad();
        const current = {abort:new AbortController(), token:null};
        const ticket = request, selectedRoom = room;
        loading = current;
        // Drop stale heights immediately, but keep artwork/view on same-room recalc.
        const retained = data?.room_id === selectedRoom;
        const hadHeights = heightsReady;
        if (!retained) {
            data = image = null; metadataReady = false;
            selection.clear(); anchor = null;
        }
        heightsReady = false;
        obstacleDraft=null;obstacleExisting=null;obstacleRevision=null;renderObstacleMembers();obstacleStatus('');
        pointer = null;
        status('Loading ROM artwork…');
        if (retained && hadHeights) makeImage();
        el('roomHeightRange').textContent = '';
        controls(); showDetail(); draw();
        try {
            const options = {signal:current.abort.signal, cache:'no-store'};
            const art = await roomJSON(`/api/rooms/${selectedRoom}/preview`, options);
            if (ticket !== request) return;
            if (art.room_id !== selectedRoom || art.cells?.length !== 8192) throw Error('Incomplete or wrong ROM artwork response');
            const changedSnapshot=retained && data?.snapshot_key!==art.snapshot_key;
            if (changedSnapshot) {selection.clear();anchor=null;}
            data = art;
            if (changedSnapshot) showDetail();
            status('Calculating heights… First use may compile the runtime adapter.');
            makeImage(); if (retained) draw(); else fit();
            controls();
            // Give the unshaded canvas and live status a paint before starting native work.
            await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
            if (ticket !== request) return;
            const revision = meta.revision;
            // Reserve first, so a cancellation can never race ahead of token registration.
            // Do not abort the small reservation request: cancel a late token instead.
            const {token} = await roomJSON(jobs, {method:'POST', headers:{'Content-Type':'application/json'},
                body:JSON.stringify({room:selectedRoom, revision, snapshot_key:art.snapshot_key})});
            if (ticket !== request) { cancelHeight(token); return; }
            current.token = token;
            const result = await roomJSON(`${jobs}/${token}/run`, {...options, method:'POST'});
            if (ticket !== request) return;
            if (result.room_id !== selectedRoom || result.cells?.length !== 8192 || result.snapshot_key !== art.snapshot_key)
                throw Error('Incomplete or wrong room adapter response');
            if (result.revision !== revision || meta.revision !== revision)
                throw Object.assign(Error('Profile/metadata changed; recalculate room heights'), {code:'stale_room_inputs'});
            data = result; heightsReady = metadataReady = true; profileStale = false; makeImage(); draw();
            status('Calculated ROM default room · 8192 placements across both BGs · authored offsets preserved.');
        } catch (error) { if (ticket === request) {
            if (error.code === 'stale_room_inputs') profileStale = true;
            status((data ? 'Heights unavailable: ' : 'Room unavailable: ') + error.message);
            choice.options[selectedRoom].title = error.message;
        } }
        finally {
            if (ticket === request) { loading = null; controls(); showDetail(); }
        }
    }
    function leave() {
        if (!active) return;
        cancelLoad(); profileStale = false;
        active = false; pane.style.display = sidebar.style.display = 'none'; button.textContent = 'Rooms'; persist();
        pixels.sync(null);
        syncOverlay();
        pane.closest('.app').classList.remove('room-workspace');
        window.updateReviewSelection?.();
    }
    button.onclick = async () => {
        if (busy) return;
        await catalogReady;
        if (busy) return;
        if (!meta?.tiles) { status('Open a valid editor catalogue before choosing rooms.'); return; }
        if (active) { leave(); grid.style.display = ''; showGridSelection(); return; }
        ++selectionRequest; // A late tile-detail response must not replace room inspection.
        worldActive = false; worldWorkspace.tab = 'grid'; saveWorldWorkspace();
        worldPane.style.display = 'none'; el('worldHeightSidebar').style.display = 'none';
        switcher.textContent = 'World map'; grid.style.display = 'none'; active = true;
        pane.style.display = 'flex'; sidebar.style.display = 'block'; button.textContent = 'Tile grid';
        pane.closest('.app').classList.add('room-workspace');
        persist(); controls(); if (heightsReady && data.revision === meta?.revision) { showDetail(); draw(); } else load();
    };
    switcher.addEventListener('click', () => { if (active) leave(); });
    catalogReady.then(() => { if (active) { showDetail(); controls(); } });
    window.roomTileEditor = {get active() { return active; },
        get busy() { return busy || !!loading; },
        get writeBusy() { return busy; },
        get heightsReady() { return currentHeights(); },
        get metadataReady() { return metadataReady; },
        get pixelDraftsPending() { return pixels.hasDrafts; },
        metadataChanged,
        get deferProfileReload() { return active && (busy || !!loading || profileStale); },
        metadataSelection: () => selectedCells().map(({tile_hash}) => tile_hash),
        metadataViewKey: () => [room,data?.snapshot_key,[...selection].sort((a,b)=>a-b)],
        selection: () => selectedCells().map(({background,x,y}) => ({background,x,y})),
        get room() { return room; }};
    choice.onchange = () => { if (busy) { choice.value = room; return; } room = Number(choice.value); persist(); load(); };
    for (const [id, delta] of [['roomPrevious', -1], ['roomNext', 1]]) el(id).onclick = () => {
        if (busy || room+delta < 0 || room+delta >= 320) return;
        room += delta; choice.value = room; persist(); load();
    };
    el('roomLayer').onchange = () => { selection.clear(); persist(); if (data) makeImage(); controls(); showDetail(); draw(); };
    for (const id of ['roomHeight','roomNumbers','roomGrid','roomOpacity','roomOverlay']) el(id).oninput = () => { persist();controls(); if(data) makeImage(); draw(); };
    el('roomFit').onclick = fit;
    el('roomCalculate').onclick = async () => {
        if (busy || loading) return;
        if (profileStale && pixels.hasDrafts) { status('Review latest authored source before recalculating a changed profile.'); return; }
        if (profileStale && !pendingId) { location.reload(); return; }
        if (pendingId) {
            busy = true; controls();
            try { await flushSharedMetadata(); }
            catch(error) { status(error.message); return; }
            finally { busy = false; controls(); }
        }
        if (profileStale) { location.reload(); return; }
        void load();
    };
    window.addEventListener('pagehide', () => cancelLoad(true));
    window.addEventListener('pageshow', e => { if (e.persisted && active && !heightsReady) void load(); });
    el('roomClearSelection').onclick = () => { selection.clear(); controls(); showDetail(); draw(); };
    el('roomSelectAll').onclick = () => { if (!canSelect()) return; selection.clear(); for(let y=0;y<64;y++)for(let x=0;x<64;x++)selection.add(cellIndex(x,y)); controls();showDetail();draw(); };
    async function saveOffsets(mode, fromEnter=false) {
        if (!canEdit() || !selection.size) return;
        const cells = selectedCells();
        const guarded = mode==='set' ? cells.filter(unsafePin) : [];
        if (mode==='set' && (fromEnter || guarded.length) && !offsetEntered) {
            if (guarded.length) status('Enter an explicit whole-placement offset to override the calculated geometry.');
            return;
        }
        const offset = Number(el('roomOffset').value);
        if (mode === 'set' && (!el('roomOffset').value.trim() || !Number.isInteger(offset) || offset < -32767 || offset > 32767 || offset === 255)) { status('Enter an integer offset from -32767 to 32767 except reserved value 255.'); return; }
        if (mode === 'bake' && cells.some(c => !canBake(c))) { status('Cannot Bake conditional, per-pixel, mixed, or unresolved placement bases.'); return; }
        // Room pins still address the legacy intrinsic/preview datum. Bake
        // the equivalent pin, not the presented band coordinate (which would
        // count phase twice after the override supersedes the band pair).
        const bakeOffset = c => Number.isInteger(c.base) ? c.base-(c.diagonal_band_phase??0) : null;
        const values = cells.map(c => ({background:c.background,x:c.x,y:c.y,tile_hash:c.tile_hash,
            word:c.word,hflip:!!(c.word&0x4000),vflip:!!(c.word&0x8000),offset:mode==='clear'?null:mode==='bake'?bakeOffset(c):offset}));
        if (mode === 'bake' && values.some(c => !Number.isInteger(c.offset) || c.offset === 255)) { status('Bake requires an authorable numeric base on every selected placement.'); return; }
        if (mode === 'set' && guarded.length) {
            const effects = ['This pins the base and replaces automatic placement calculation.'];
            if (guarded.some(mixedFloorPin)) effects.push('Automatic mixed floor height calculation will be overridden on affected placements.');
            if (guarded.some(c=>c.active_per_pixel)) effects.push('Per-pixel doorway splits will be replaced on affected placements.');
            if (guarded.some(c=>conditional(c) || c.visual_claim?.order_sensitive)) effects.push('Conditional or order-dependent scene bases will not be preserved on affected placements.');
            if (!confirm(`Set ${offset} as a whole-placement offset for ${values.length} placement${values.length===1?'':'s'}? ${effects.join(' ')} Authored artwork is not edited.\n\n${data.profile_path}`)) return;
        }
        if (mode === 'clear' && !confirm(`Clear authored offsets for ${values.length} placements in room 0x${room.toString(16)}?\n\n${data.profile_path}`)) return;
        busy = true; controls(); status('Saving selected room offsets…');
        try {
            await flushSharedMetadata();
            if (!currentHeights()) throw Error('Shared metadata changed; recalculate room heights before saving offsets.');
            const response = await fetch('/api/room-offsets', {method:'PUT',headers:{'Content-Type':'application/json','If-Match':data.revision},body:JSON.stringify({room,values,snapshot_key:data.snapshot_key})});
            const result = await response.json(); if(!response.ok)throw Error(result.error);
            if (meta) meta.revision = result.revision;
            if (!Array.isArray(result.cells) || result.cells.length !== 8192) {
                status('Offsets saved. Restart the editor server and recalculate to refresh the preview.');
                return;
            }
            // The save already ran the native adapter to validate the new profile.
            // Reuse that result instead of requesting/reloading the whole room.
            applyHeightResult(result);
            makeImage(); showDetail(); draw();
            status('Saved '+result.saved+' placements. Reload the profile in Snes9x to apply these offsets in-game.');
        } catch (error) { status('Not saved: '+error.message); }
        finally { busy=false;controls(); }
    }
    el('roomSet').onclick = () => saveOffsets('set'); el('roomBake').onclick = () => saveOffsets('bake'); el('roomRemove').onclick = () => saveOffsets('clear');
    const offsetField = el('roomOffset');
    offsetField.addEventListener('input', () => { offsetEntered = true; });
    offsetField.addEventListener('focus', () => offsetField.select());
    offsetField.addEventListener('click', () => offsetField.select());
    offsetField.addEventListener('keydown', event => {
        if (event.key !== 'Enter' || event.isComposing || event.repeat) return;
        event.preventDefault();
        void saveOffsets('set', true);
    });
    function point(event) { const rect=canvas.getBoundingClientRect(); return {x:event.clientX-rect.left,y:event.clientY-rect.top}; }
    function tileAt(point) { return {x:Math.floor((point.x-panX)/scale/8),y:Math.floor((point.y-panY)/scale/8)}; }
    const inside = p => p.x>=0&&p.y>=0&&p.x<64&&p.y<64;
    canvas.onpointerdown = event => {
        if(event.button!==0||!data||busy)return;
        const p=point(event); pointer={...p,lastX:p.x,lastY:p.y,panX,panY,editable:canSelect(),box:canSelect()&&el('roomDrag').value!=='pan',moved:false};
        canvas.setPointerCapture(event.pointerId); event.preventDefault();
    };
    canvas.onpointermove = event => {
        if(!pointer)return;const p=point(event);pointer.lastX=p.x;pointer.lastY=p.y;
        if(Math.hypot(p.x-pointer.x,p.y-pointer.y)>3)pointer.moved=true;
        if(!pointer.box){panX=pointer.panX+p.x-pointer.x;panY=pointer.panY+p.y-pointer.y;}draw();
    };
    canvas.onpointerup = event => {
        if(!pointer)return;const p=point(event),at=tileAt(p),start=tileAt(pointer),old=pointer;pointer=null;
        if (!old.editable || !canSelect()) { draw(); return; }
        if(old.box&&old.moved){
            for(let y=Math.max(0,Math.min(start.y,at.y));y<=Math.min(63,Math.max(start.y,at.y));y++)
            for(let x=Math.max(0,Math.min(start.x,at.x));x<=Math.min(63,Math.max(start.x,at.x));x++){
                const i=cellIndex(x,y);if(el('roomDrag').value==='remove')selection.delete(i);else selection.add(i);
            }
        }else if(!old.moved&&inside(at)){
            if(event.shiftKey&&anchor){for(let y=Math.min(anchor.y,at.y);y<=Math.max(anchor.y,at.y);y++)for(let x=Math.min(anchor.x,at.x);x<=Math.max(anchor.x,at.x);x++)selection.add(cellIndex(x,y));}
            else{const local={x:Math.floor((p.x-panX)/scale)%8,y:Math.floor((p.y-panY)/scale)%8};const i=chosenBG(at.x,at.y,local)*4096+at.y*64+at.x;if(!event.metaKey&&!event.ctrlKey)selection.clear();if(selection.has(i))selection.delete(i);else selection.add(i);anchor=at;}
        }
        controls();showDetail();draw();
    };
    canvas.onpointercancel = () => {pointer=null;draw();};
    canvas.addEventListener('wheel',event=>{event.preventDefault();const p=point(event),next=Math.max(.15,Math.min(16,scale*Math.exp(-event.deltaY*.0015))),ratio=next/scale;panX=p.x-(p.x-panX)*ratio;panY=p.y-(p.y-panY)*ratio;scale=next;draw();},{passive:false});
    new ResizeObserver(()=>draw()).observe(viewport);
    fetch('/api/rooms').then(r=>r.json()).then(result=>{
        for(const entry of result.rooms||[]){const option=choice.options[entry.room_id];if(entry.status!=='indexed'){option.textContent+=' · '+entry.status;option.title=entry.detail;}}
    }).catch(error=>{if(active&&!loading&&!data)status('Room catalogue unavailable: '+error.message);});
    if(prefs.tab)catalogReady.then(()=>button.onclick());
})();
