// Shared artwork semantics. Placement/asset controls never use this queue.
const metadataDirections = ['north','north_east','east','south_east','south','south_west','west','north_west'];
const metadataCardinals = metadataDirections.filter(n=>!n.includes('_'));
const metadataFacingRoles = ['wall','wall_corner','door','doorway'];
const metadataQueue = [];
const noteEditors = new WeakMap();
let metadataFlight = null, metadataMessage = '';
const metadataStatus = document.createElement('div');
metadataStatus.className = 'saveState';
metadataStatus.setAttribute('role','status');
document.querySelector('.filters').prepend(metadataStatus);
const metadataMirrorStatus = document.createElement('div');
metadataMirrorStatus.id = 'metadataMirrorWarning';
metadataMirrorStatus.className = 'saveState';
metadataMirrorStatus.setAttribute('role','status');
metadataMirrorStatus.hidden = true;
document.querySelector('.filters').prepend(metadataMirrorStatus);
let metadataMirrorEpoch = 0;
function updateMetadataMirrorWarning(result) {
    // Missing property is not acknowledgement. A successful refresh/batch
    // explicitly returning null means the store has reconciled the mirror.
    if (!Object.hasOwn(result||{},'sidecar_warning')) return;
    ++metadataMirrorEpoch;
    metadataMirrorStatus.textContent=result.sidecar_warning || '';
    metadataMirrorStatus.hidden=!result.sidecar_warning;
}
if (typeof catalogReady !== 'undefined') catalogReady.then(()=>updateMetadataMirrorWarning(meta));
const metadataDialog = document.createElement('dialog');
metadataDialog.style.maxWidth = 'min(480px, 90vw)';
document.body.append(metadataDialog);

function emptyMetadata() { return {role:'unknown',normals:[],context_dependent:false,note:''}; }
function complete(a) {
    const count = a.role === 'wall_corner' ? 2 : metadataFacingRoles.includes(a.role) ? 1 : 0;
    const directions = a.role === 'wall' ? metadataDirections : metadataCardinals;
    return a.normals.length === count && a.normals.every(n=>directions.includes(n)) &&
        (a.role !== 'wall_corner' || ['inside','outside'].includes(a.corner_type));
}

function metadataScope() {
    const room = window.roomTileEditor;
    let ids, count, kind;
    if (room?.active) {
        if (!room.metadataReady) return null;
        const cells = room.metadataSelection();
        count = cells.length; ids = cells; kind = 'room placements';
    } else if (typeof worldActive !== 'undefined' && worldActive) {
        count = worldSelection.size; kind = worldLocationMode ? 'exact map locations' : 'map artwork samples';
        // Use actual IDs for counts; the server expands the same aliases as worldTarget.
        ids = [...worldSelection.values()].map(({x,y})=>worldManifest.content_ids[worldRecord(x,y).id]);
    } else {
        ids = [...gridReviewSelection]; count = ids.length; kind = 'grid selections';
    }
    const known = new Set(), aliases = new Set();
    let missing=0;
    for (const id of ids) {
        const tile=byId.get(id);
        if (!tile) { missing++; continue; }
        if (known.has(id)) continue;
        known.add(id);
        for (const alias of tile.aliases) aliases.add(alias);
    }
    const scope = {ids:[...known].sort(), aliases, count, kind, missing};
    scope.key = JSON.stringify(scope.ids);
    return scope;
}

// Notes edit artwork IDs/aliases, not the selected pixel source. Keep the live
// control only for the same room selection, snapshot, profile and write scope.
function roomNotesKey(scope) {
    const room=window.roomTileEditor;
    if (!room?.active || !scope?.count || scope.missing) return null;
    return JSON.stringify([meta.profile_path,room.metadataViewKey(),scope.ids,[...scope.aliases].sort()]);
}
function currentRoomNotes(scope=metadataScope()) {
    const key=roomNotesKey(scope), notes=detail.querySelector(':scope > .sharedMetadataNotes');
    return key !== null && notes?.dataset.scope === key ? notes : null;
}

// Local preview of the server's field patch. Never mutate the committed catalog
// just to render a draft (especially when facing/corner data is incomplete).
function previewMetadata(base, edits) {
    const a = {...base};
    if (Object.hasOwn(edits,'role') && edits.role !== a.role) {
        a.role = edits.role; a.normals = [];
        delete a.corner_type;
        if (a.role !== 'floor') delete a.water;
        if (a.role !== 'doorway') {
            delete a.doorway_support; delete a.doorway_support_direction;
        }
    }
    for (const [field,value] of Object.entries(edits)) {
        if (field === 'doorway_support_direction') {
            a.doorway_support = !!value;
            if (value) a[field] = value; else delete a[field];
        } else a[field] = value;
    }
    return a;
}
function projectedMetadata(id, through = null) {
    let value = byId.get(id)?.annotation || emptyMetadata();
    for (const job of metadataQueue) {
        if (job.scope.aliases.has(id)) value = previewMetadata(value, job.edits);
        if (job === through) break;
    }
    return value;
}
function metadataIncomplete(job) {
    return [...job.scope.aliases].some(id=>!complete(projectedMetadata(id,job)));
}
function metadataScopeText(scope) {
    return `${scope.count} ${scope.kind} · ${scope.ids.length} distinct tile ${scope.ids.length===1?'ID':'IDs'} · ${scope.aliases.size} runtime ${scope.aliases.size===1?'ID':'IDs'} including aliases`;
}
function metadataButton(text, action) {
    const button = document.createElement('button'); button.type='button'; button.textContent=text; button.onclick=action;
    return button;
}
function updateMetadataStatus() {
    pendingId = metadataQueue[0]?.scope.ids[0] ?? null; // Existing room/height save guards.
    const head = metadataQueue[0];
    const state = metadataFlight ? 'Saving shared metadata…' : head?.error ? `Not saved: ${head.error}` :
        head && metadataIncomplete(head) ? 'Draft retained: choose required facing/corner values for the original tiles.' :
        head ? 'Unsaved shared metadata…' : metadataMessage;
    for (const id of ['saveState','draftSaveState']) {
        const line=document.getElementById(id);
        if (line) line.textContent=state;
    }
    metadataStatus.replaceChildren(document.createTextNode(state));
    if (head) {
        metadataStatus.append(document.createElement('br'), document.createTextNode(metadataScopeText(head.scope)));
        if (!metadataFlight) metadataStatus.append(document.createElement('br'),metadataButton('Review pending edit',()=>openMetadataDraft(head)));
    }
}

function applyMetadataEdit(scope, field, value, draft = null) {
    const room=window.roomTileEditor;
    // A room calculation is read-only and already invalidated by a metadata
    // save. Keep accepting live Notes (including IME commits) while it runs,
    // but never bypass the existing profile-write interlocks.
    const roomBusy=field==='note' && !draft && room?.active ? room.writeBusy : room?.busy;
    if (window.heightOffsetsPending || window.experimentalHeightUI?.placementBusy || roomBusy || saving) {
        updateMetadataStatus();
        metadataStatus.prepend('Wait for the current placement action before editing shared metadata. ');
        return false;
    }
    if (draft && (!metadataQueue.includes(draft) || draft === metadataFlight?.job)) return false;
    let job = draft || metadataQueue.at(-1);
    if (job === metadataFlight?.job || job?.scope.key !== scope.key) job = null;
    if (!job && metadataQueue.some(row=>row !== metadataFlight?.job &&
            [...scope.aliases].some(id=>row.scope.aliases.has(id)))) {
        metadataStatus.prepend('Review the pending edit before editing an overlapping selection. ');
        return false;
    }
    if (field === 'role' && value !== 'doorway' && [...scope.aliases].some(id=>Object.hasOwn(projectedMetadata(id),'doorframe_mask'))) {
        const line = document.getElementById('saveState');
        const message = 'Cannot change the role of a doorway with an authored pixel mask.';
        if (line) line.textContent=message;
        metadataStatus.prepend(message+' ');
        return false;
    }
    if (!job) {
        job = {scope, edits:{}, error:null, conflict:false};
        metadataQueue.push(job);
    }
    if (field === 'role' && job.edits.role !== value) {
        // A role button is only actionable when the projected role changes.
        for (const key of ['normals','corner_type','water','doorway_support_direction']) delete job.edits[key];
        delete job.cornerPair;
    }
    job.edits = {...job.edits,[field]:value};
    if (!job.conflict) job.error = null;
    window.experimentalHeightUI?.metadataChanged?.();
    updateMetadataStatus();
    scheduleSharedMetadata();
    return true;
}

function scheduleSharedMetadata() {
    clearTimeout(saveTimer);
    if (!metadataQueue.length || metadataQueue[0].error || metadataIncomplete(metadataQueue[0])) return;
    saveTimer = setTimeout(()=>void save(pendingId),350);
}

// Compatibility with callers that flush pending semantic writes before a
// profile/geometry operation. The argument is a guard, never a write target.
async function save(id) {
    if (!id) return;
    clearTimeout(saveTimer);
    if (metadataFlight) return metadataFlight.promise;
    const job = metadataQueue[0];
    if (!job || job.error || metadataIncomplete(job)) return;
    if (window.heightOffsetsPending || saving) {
        job.error='Wait for other profile writes to finish, then retry.'; updateMetadataStatus(); return;
    }
    const revision = job.revision ??= meta.revision;
    const body = JSON.stringify({content_ids:job.scope.ids, edits:job.edits});
    job.base ??= new Map([...job.scope.aliases].map(key=>[key,byId.get(key)?.annotation ?? null]));
    const flight = {job}; metadataFlight = flight;
    updateMetadataStatus();
    flight.promise = Promise.resolve().then(async()=>{
        try {
            const response=await fetch('/api/annotations',{method:'PUT',headers:{'Content-Type':'application/json','If-Match':revision},body});
            const result=await response.json();
            if (!response.ok) { job.conflict=response.status===409; throw Error(result.error || response.statusText); }
            meta.revision=result.revision;
            for (const [key,a] of Object.entries(result.annotations)) if (byId.has(key))
                byId.get(key).annotation=a.role==='unknown'&&!a.context_dependent&&!a.note ? null : a;
            metadataQueue.shift();
            metadataMessage=`Saved to ${Object.keys(result.annotations).length} runtime ID(s).`;
            updateMetadataMirrorWarning(result);
            window.roomTileEditor?.metadataChanged?.();
            renderGrid();
            window.experimentalHeightUI?.metadataChanged?.();
            if (metadataDialog.open) metadataDialog.close();
        } catch (error) {
            job.error=error.message;
        } finally {
            metadataFlight=null; updateMetadataStatus(); scheduleSharedMetadata();
        }
    });
    return flight.promise;
}

async function flushSharedMetadata() {
    while (pendingId) {
        const head = metadataQueue[0];
        await save(pendingId);
        if (metadataQueue[0] === head) throw Error(head.error || 'Complete or discard the pending facing/corner draft first.');
    }
}

async function retryMetadata(job) {
    if (metadataQueue[0] !== job || metadataFlight) return;
    if (job.conflict) {
        try {
            const result=await fetch('/api/catalog',{cache:'no-store'}).then(async response=>{
                const body=await response.json(); if (!response.ok) throw Error(body.error); return body;
            });
            if (metadataQueue[0] !== job) return;
            const current=new Map(result.tiles.map(t=>[t.content_id,t.annotation]));
            if (result.profile_path!==meta.profile_path || [...job.base].some(([id,a])=>JSON.stringify(a)!==JSON.stringify(current.get(id))))
                throw Error('The target artwork or profile changed. Review current data before reapplying; your draft is retained here.');
            for (const [id,a] of current) if (byId.has(id)) byId.get(id).annotation=a;
            meta.revision=result.revision; job.revision=result.revision; job.conflict=false;
            updateMetadataMirrorWarning(result);
            window.roomTileEditor?.metadataChanged?.();
            renderGrid(); window.experimentalHeightUI?.metadataChanged?.();
        } catch (error) { job.error=error.message; updateMetadataStatus(); return; }
    }
    job.error=null; await save(pendingId);
}

function openMetadataDraft(job) {
    metadataDialog.replaceChildren();
    renderSharedMetadata(metadataDialog,job.scope,job);
    metadataDialog.append(metadataButton('Copy edit and target IDs',()=>{
        const text=JSON.stringify({content_ids:job.scope.ids,edits:job.edits},null,2);
        const area=document.createElement('textarea'); area.readOnly=true; area.value=text;
        metadataDialog.append(area); area.select();
        void navigator.clipboard?.writeText(text).catch(()=>{});
    }), metadataButton('Discard this edit',()=>{
        if (metadataFlight || metadataQueue[0]!==job) return;
        if (!confirm('Discard the unsaved edit for the original tiles?')) return;
        metadataQueue.shift(); metadataMessage='Unsaved edit discarded.';
        metadataDialog.close(); updateMetadataStatus(); scheduleSharedMetadata();
        if (selected && detailData) renderDetail();
    }),metadataButton('Close',()=>metadataDialog.close()));
    if (job.error) metadataDialog.append(metadataButton('Retry save',()=>void retryMetadata(job)));
    if (!metadataDialog.open) metadataDialog.showModal();
}

function renderSharedMetadata(parent, scope=metadataScope(), draft=null) {
    if (!scope || !scope.count) return;
    const panel=document.createElement('section'); panel.className='sharedMetadata'; parent.append(panel);
    const cap=(text, where=panel)=>{
        const label=document.createElement('label'); label.className='cap'; label.textContent=text; where.append(label); return label;
    };
    const hint=(text,where=panel)=>{
        const node=document.createElement('p'); node.className='hint'; node.textContent=text; where.append(node); return node;
    };
    const scopeInfo=document.createElement('div');scopeInfo.className='sharedMetadataScope';panel.append(scopeInfo);
    cap('Shared tile metadata',scopeInfo);
    hint(metadataScopeText(scope)+'. Changes affect all occurrences of these IDs and aliases, not placement offsets or pixel layers.',scopeInfo);
    if(!draft && parent===detail && window.roomTileEditor?.active) hint('Shared edits affect all uses of the selected artwork and aliases.');
    if (scope.missing) {
        hint(`${scope.missing} selected placement(s) have no editable tile ID. Deselect them before editing metadata.`); return;
    }
    const values=[...scope.aliases].map(id=>projectedMetadata(id,draft));
    const common = getter => {
        const first=getter(values[0]);
        return values.every(a=>JSON.stringify(getter(a))===JSON.stringify(first)) ? first : null;
    };
    const role=common(a=>a.role);
    const redrawPanel=()=>{
        if (draft) openMetadataDraft(draft);
        else if(parent===detail && window.roomTileEditor?.active && detailData)renderDetail();
        else { const replacement=renderSharedMetadata(parent,scope); if(replacement)panel.replaceWith(replacement); }
    };
    const edit=(field,value,redraw=true)=>{
        if (!applyMetadataEdit(scope,field,value,draft)) return false;
        if (redraw) redrawPanel();
        return true;
    };
    function buttons(where,css,options,active,choose) {
        const row=document.createElement('div'); row.className=css;
        for (const [value,text] of options) {
            const button=metadataButton(text,()=>choose(value)); button.classList.toggle('on',active(value));
            button.setAttribute('aria-pressed',String(active(value))); row.append(button);
        }
        where.append(row);
    }
    cap(role===null?'Tile role · Mixed':'Tile role');
    buttons(panel,'roleButtons',roles.map(r=>[r,labels[r]]),r=>r===role,r=>{
        if (r!==role) edit('role',r);
    });
    if (role===null) hint('Role-dependent fields are available when all selected artwork has the same compatible role.');
    if (metadataFacingRoles.includes(role)) {
        const box=document.createElement('div'); box.className='normalBox'; panel.append(box);
        const normals=common(a=>a.normals);
        cap(`Canonical facing${normals===null?' · Mixed':''}`,box);
        const dirs=role==='wall'?metadataDirections:metadataCardinals;
        const options=dirs.map(n=>[n,n.split('_').map(part=>part[0].toUpperCase()).join('')]);
        if (role==='wall_corner') {
            // Editing an explicit ordered pair avoids per-tile toggles that can
            // yield different pairs or incomplete rows on a mixed selection.
            const stagedPair=(draft || metadataQueue.findLast(job=>job.scope.key===scope.key))?.cornerPair;
            for (let i=0;i<2;i++) {
                const selectedDirection=stagedPair ? stagedPair[i] : common(a=>a.normals[i]);
                cap(i===0?'First direction':'Second direction',box);
                buttons(box,'normalButtons',options,n=>n===selectedDirection,n=>{
                    const other=stagedPair ? stagedPair[1-i] : common(a=>a.normals[1-i]);
                    const pair=i===0?[n,other]:[other,n];
                    if (pair[0]===pair[1]) pair[1-i]=null;
                    if (applyMetadataEdit(scope,'normals',pair.filter(Boolean),draft)) {
                        (draft || metadataQueue.at(-1)).cornerPair=pair;
                        redrawPanel();
                    }
                });
            }
            const type=common(a=>a.corner_type);
            cap(type===null?'Corner type · Mixed':'Corner type',box);
            buttons(box,'cornerButtons',[['inside','Inside'],['outside','Outside']],t=>type===t,t=>edit('corner_type',t));
        } else buttons(box,'normalButtons',options,n=>normals?.[0]===n,n=>edit('normals',[n]));
    }
    if (role==='doorway') {
        const box=document.createElement('div'); box.className='normalBox'; panel.append(box);
        const label=cap('Doorway support direction',box);
        const choice=document.createElement('select'); choice.id=draft?'draftDoorwaySupportDirection':'doorwaySupportDirection'; label.htmlFor=choice.id;
        const direction=common(a=>a.doorway_support?a.doorway_support_direction:'');
        if (direction===null) { const option=new Option('Mixed — choose to set for all','mixed',true,true); option.disabled=true; choice.add(option); }
        choice.add(new Option('None (not a support contact)',''));
        for (const d of metadataCardinals) choice.add(new Option(d[0].toUpperCase()+d.slice(1),d));
        choice.value=direction??'mixed';
        choice.onchange=()=>{ if (!edit('doorway_support_direction',choice.value)) choice.value=direction??'mixed'; };
        box.append(choice); hint('Canonical (unflipped) direction toward the supporting floor, independent of facing. Placement flips transform it.',box);
    }
    function checkbox(field,text) {
        const label=document.createElement('label'); label.className='context';
        const input=document.createElement('input'); input.type='checkbox';
        const value=common(a=>!!a[field]); input.checked=value===true; input.indeterminate=value===null;
        input.onchange=()=>{
            if (!edit(field,input.checked)) { input.checked=value===true; input.indeterminate=value===null; }
        };
        label.append(input,document.createTextNode(text+(value===null?' (Mixed)':''))); panel.append(label);
    }
    checkbox('context_dependent','Context-dependent use: this artwork has incompatible meanings in different placements.');
    if (role==='floor') checkbox('water','Water (still treated as floor)');
    const key=!draft && parent===detail ? roomNotesKey(scope) : null;
    let notes=key===null ? null : currentRoomNotes(scope);
    if (!notes) {
        notes=document.createElement('div'); notes.className='sharedMetadataNotes';
        if (key!==null) notes.dataset.scope=key;
        (key===null ? panel : parent).append(notes);
        const noteCap=cap('Notes',notes); noteCap.style.marginTop='16px';
        const note=document.createElement('textarea');
        note.id=draft?'draftTileMetadataNote':'tileMetadataNote'; noteCap.htmlFor=note.id; note.maxLength=4000;
        const editor={composing:false,commit:null};
        noteEditors.set(note,editor);
        note.addEventListener('compositionstart',()=>{editor.composing=true;});
        note.addEventListener('compositionend',()=>{editor.composing=false;editor.commit();});
        note.oninput=event=>{if (!event.isComposing && !editor.composing) editor.commit();};
        notes.append(note);
    }
    const note=notes.querySelector('textarea'), editor=noteEditors.get(note), text=common(a=>a.note);
    let lastNote=text??'';
    if (!editor.composing && note.value!==lastNote) {
        const [start,end,direction,top,left]=[note.selectionStart,note.selectionEnd,note.selectionDirection,note.scrollTop,note.scrollLeft];
        note.value=lastNote;
        if (document.activeElement===note) {
            note.setSelectionRange(start,end,direction); note.scrollTop=top; note.scrollLeft=left;
        }
    }
    note.placeholder=text===null?'Mixed notes — typing replaces them on all selected tiles':'Optional evidence or usage caveat';
    editor.commit=()=>{
        if (!note.isConnected || (key!==null && currentRoomNotes()?.querySelector('textarea')!==note) || note.value===lastNote) return;
        if (edit('note',note.value,false)) lastNote=note.value;
        else note.value=lastNote;
    };
    notes.querySelector('button')?.remove();
    if (text===null) notes.append(metadataButton('Clear notes for selection',()=>edit('note','')));
    const state=document.createElement('div'); state.className='saveState'; state.id=draft?'draftSaveState':'saveState'; panel.append(state);
    if (values.some(a=>!complete(a))) hint('Choose the required facing directions and corner type before saving.');
    updateMetadataStatus();
    return panel;
}

window.addEventListener('beforeunload',event=>{
    if (pendingId) { event.preventDefault(); event.returnValue=''; }
});
