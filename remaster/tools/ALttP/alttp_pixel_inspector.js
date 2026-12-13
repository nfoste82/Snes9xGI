// Right-sidebar ROM Rooms pixel inspector. The room adapter provides effective
// read-only evidence; canonical authored arrays come only from /api/room-pixels.
function createRoomPixelInspector(host, hooks) {
    const layers = [
        {id:'height', label:'Height', width:1, min:-32768, max:32767, initial:[0]},
        {id:'normal',label:'Normal',width:3,initial:[128,128,255]},
        {id:'emission',label:'Emission',width:5,initial:[0,0,0,0,0],reset:true},
        {id:'occlusion',label:'Occlusion',width:1,initial:[255],reset:true},
        {id:'material',label:'Material',width:1,initial:[''],reset:true},
        {id:'doorframe',label:'Doorframe mask',width:1,initial:[false],reset:true}
    ];
    const panel = document.createElement('section');
    panel.id = 'roomPixelEditor';
    panel.innerHTML = `<h3>Tile layers</h3>
        <p id="roomPixelPlacement" class="hint" style="overflow-wrap:anywhere"></p>
        <div class="room-pixel-settings">
        <label>Layer <select id="roomPixelLayer"></select></label>
        <label>Orientation <select id="roomPixelOrientation"><option value="placed">As placed</option><option value="canonical">Canonical</option></select></label>
        </div>
        <p class="hint">Click any view to select a pixel. Click an inactive layer to activate it; only the active layer paints. Art is read-only. Arrow keys move the selection.</p>
        <div class="tile-layer-previews room-pixel-views" id="roomPixelViews"></div>
        <div id="roomPixelToolbar">
        <label>Authored source <select id="roomPixelSource"></select></label>
        <p id="roomPixelScope" class="hint"></p>
        <p id="roomPixelReadout" class="hint" aria-live="polite"></p>
        <div id="roomPixelHeightBrush"><label>Height brush <input id="roomPixelValue" type="text" inputmode="text" size="7" value="0" aria-describedby="roomPixelRange"></label>
        <span id="roomPixelRange" class="hint">−32768…32767. Local 255 is valid.</span></div>
        <div id="roomPixelNormalBrush" hidden></div>
        <div id="roomPixelChannelBrush" hidden>
            <label id="roomPixelByteLabel"><span id="roomPixelByteName"></span> <input id="roomPixelByte" type="text" inputmode="numeric" size="4" value="25"></label>
            <label id="roomPixelMaterialLabel">Material brush <select id="roomPixelMaterial"></select></label>
            <label id="roomPixelDoorLabel"><input id="roomPixelDoor" type="checkbox" checked> Frame pixel</label>
            <div id="roomPixelEmission" hidden>
                <label>Emission paint <select id="roomPixelEmissionMode"><option value="intensity">Intensity only</option><option value="rgb">RGB only</option><option value="both">RGB + intensity</option><option value="art">Use artwork color (keep intensity)</option></select></label>
                <label>Custom emission RGB <input id="roomPixelEmissionColor" type="color" value="#ffffff"></label>
            </div>
        </div>
        <p><button id="roomPixelApply">Set selected pixel</button> <button id="roomPixelDropper" aria-pressed="false">Eyedropper</button></p>
        <p><button id="roomPixelInit">Initialize (64 zeros)</button> <button id="roomPixelFill">Fill entire tile</button></p>
        <p id="roomPixelStep">Step tile <button data-pixel-step="-8">−8</button> <button data-pixel-step="-1">−1</button> <button data-pixel-step="1">+1</button> <button data-pixel-step="8">+8</button></p>
        <p><button id="roomPixelCopyLayer" aria-describedby="roomPixelClipboard">Copy layer</button> <button id="roomPixelPasteLayer" aria-describedby="roomPixelClipboard">Paste layer</button></p>
        <p id="roomPixelClipboard" class="hint" role="status" style="overflow-wrap:anywhere"></p>
        <p id="roomPixelBatchScope" class="hint" role="status" hidden></p>
        <p id="roomPixelHistory"><button id="roomPixelUndo">Undo</button> <button id="roomPixelRedo">Redo</button> <button id="roomPixelReset">Reset draft</button> <button id="roomPixelDismissBatch" hidden>Discard paste batch</button></p>
        <p id="roomPixelRemoval" hidden><button id="roomPixelRemoveLayer">Remove authored layer</button></p>
        <p id="roomPixelSaveRow"><button id="roomPixelSave">Save pixels</button> <button id="roomPixelRefresh">Review latest source</button> <button id="roomPixelCopy">Copy draft samples</button></p>
        <div id="roomPixelRetained" hidden><label>Retained draft <select id="roomPixelDraftList"></select></label>
        <button id="roomPixelCopyRetained">Copy retained</button> <button id="roomPixelDiscardRetained">Discard retained</button></div>
        <p id="roomPixelStatus" class="hint" role="status"></p></div>`;
    host.append(panel);
    const el = id => panel.querySelector('#roomPixel'+id);
    const drafts = new Map(), views = new Map(), previews = new Map(), placementChoices = new Map();
    let choices = new Map();
    const targetKey = t => t ? JSON.stringify([t.tileID,t.layer,t.scope,t.name??t.flip??null]) : null;
    const key = (path,target) => JSON.stringify([path,targetKey(target)]);
    const samePlacement = (a,b) => !!a && !!b && ['room','background','x','y','tileID','word','snapshot_key'].every(k=>a[k]===b[k]);
    const equal = (a,b) => a===b || !!a && !!b && a.length===b.length && a.every((v,i)=>v===b[i]);
    const dirty = d => !!d && !equal(d.base,d.values);
    const anyDirty = () => [...drafts.values()].some(dirty);
    const endpoint = '/api/room-pixels';
    let focus=null, source=null, binding=null, draft=null, conflict=false, flight=false;
    let batch=null, picked=0, stroke=null, dropper=false, note='', reading=false, doorway=false;
    let pasteBatch=null, roomView=null, pasteNote='';
    const clipboardType='alttp-room-pixel-layer';
    let layerClipboard=null, pasteRequest=null, clipboardNote='';
    const desc = () => layers.find(l=>l.id===el('Layer').value) ?? layers[0];
    for (const layer of layers) el('Layer').add(new Option(layer.label,layer.id));
    for (const {id,label} of [{id:'art',label:'Art'},...layers]) {
        const figure=document.createElement('figure'), caption=document.createElement('figcaption');
        const name=document.createElement('span'), state=document.createElement('small'), note=document.createElement('div');
        const surface=document.createElement('div'), canvas=document.createElement('canvas'), outline=document.createElement('span');
        name.textContent=label; note.className='hint'; canvas.width=canvas.height=8; canvas.tabIndex=0; canvas.dataset.layer=id;
        canvas.setAttribute('aria-label',`${label} 8 by 8 pixel view${id==='art'?' (read-only)':''}. Arrow keys select a pixel.`);
        surface.className='room-pixel-surface';outline.className='room-pixel-outline';outline.setAttribute('aria-hidden','true');
        surface.append(canvas,outline); caption.append(name,state); figure.append(caption,surface,note);el('Views').append(figure);
        const numbers=id==='height'?Array.from({length:64},()=>document.createElement('span')):null;
        if(numbers){const grid=document.createElement('div');grid.className='room-pixel-height-labels';grid.setAttribute('aria-hidden','true');grid.append(...numbers);surface.insertBefore(grid,outline);}
        views.set(id,{figure,state,canvas,note,outline,numbers,ctx:canvas.getContext('2d')});
    }
    const normalPicker=createRoomNormalPicker(el('NormalBrush'));
    const placed = () => el('Orientation').value==='placed';
    const flipBits = word => ((word&0x4000) ? 7 : 0) ^ ((word&0x8000) ? 56 : 0);
    const canonical = screen => screen ^ (placed()&&focus ? flipBits(focus.at.word) : 0);
    const px = p => `(${p%8}, ${p>>3})`;
    const num = x => Number.isInteger(x) ? String(x) : 'unknown';
    const samplesAt=(values,p,width=desc().width)=>values?.slice(p*width,(p+1)*width);
    // Spatial order is always canonical. Normal components additionally map
    // through gameplay orientation, except explicit ignore/flip geometry.
    const oriented=(sample,word=focus.at.word,option=binding)=>
        desc().id==='normal' ? RoomNormalMath.orient(sample,word,!placed()||option?.normal_ignore_transform) : sample;
    const normalText = sample => sample ? `[${sample.join(', ')}] (XYZ ${RoomNormalMath.decode(sample).map(n=>n.toFixed(3)).join(', ')})` : 'missing';
    const put=(values,p,sample)=>{for(let i=0;i<sample.length;i++)values[p*sample.length+i]=sample[i];};
    const byteValue=()=>/^\d+$/.test(el('Byte').value.trim())&&Number(el('Byte').value)<=255?Number(el('Byte').value):null;
    const emissionMode=()=>el('EmissionMode').value;
    const labelSample=(v,layer=desc().id)=>{
        if(!v)return layer==='occlusion'?'implicit 255':layer==='doorframe'?'unknown (no authored mask)':'missing';
        if(layer==='material')return v[0]||'inherit tile/rule';
        if(layer==='doorframe')return v[0]?'frame':'not frame';
        if(layer==='emission')return `intensity ${v[3]}, ${v[4]?`custom RGB ${v.slice(0,3).join(', ')}`:'artwork color'}`;
        return String(v[0]);
    };
    function brush() {
        const text = el('Value').value.trim();
        const value = /^-?\d+$/.test(text) ? Number(text) : NaN;
        return Number.isInteger(value) && value>=desc().min && value<=desc().max ? value : null;
    }
    function label(t) {
        if (t.scope==='context') return `Context: ${t.name}`;
        if (t.scope==='flip') return `Flip variant: ${['none','H','V','H+V'][t.flip]}`;
        return 'Shared default';
    }
    function optionLabel(result,option) {
        return label(option.target)+(option.can_initialize_variant?' (missing — initialize)':
            result.options.some(o=>o.can_initialize_variant)?' (active fallback)':
            targetKey(result.active)!==targetKey(option.target)?' (alternate)':'');
    }
    function readout() {
        if (!focus) { el('Readout').textContent=''; return; }
        const k=picked, ink=focus.ink?.[k], cell=hooks.effective(focus.at), isDoor=!!cell?.active_per_pixel;
        const placedPixel=k^flipBits(focus.at.word);
        const coords=`Pixel canonical ${px(k)} · as placed ${px(placedPixel)} · artwork index ${ink??'?'}. `;
        if(desc().id==='normal') {
            const stored=samplesAt(binding?.samples,k), local=samplesAt(draft?.values,k);
            el('Readout').textContent=coords+`Stored normal (canonical bytes): ${normalText(stored)}. `+
                (dirty(draft)?`Draft normal (canonical bytes): ${normalText(local)}. `:'')+
                (local?`In this orientation: ${normalText(oriented(local))}. `:'')+'Effective room normals are not exported by this view.';
            return;
        }
        if(desc().id!=='height'){
            el('Readout').textContent=coords+(binding?`Stored: ${labelSample(samplesAt(binding.samples,k))}. `:'')+
                (dirty(draft)?`Draft: ${labelSample(samplesAt(draft.values,k))}. `:'')+'Authored layer only; not a solved value.';
            return;
        }
        const claim=cell?.visual_claim, modeled=claim?.publication==='conditional' && Number.isInteger(claim.effective_height[k]);
        const local=modeled ? claim.effective_height[k]-claim.base : cell?.local_height?.[cell.local_height_transformed?placedPixel:k];
        const physical=isDoor ? cell.pixel_base?.[k] : cell?.base;
        const base=modeled?claim.base:physical;
        const effective=ink && cell ? hooks.effectivePixel?.(cell,k,placedPixel) : null;
        const stored=desc().id==='height' ? binding?.samples?.[k] : undefined;
        const edited=desc().id==='height' ? draft?.values?.[k] : undefined;
        const draftPresent=desc().id==='height'&&dirty(draft);
        el('Readout').textContent = coords+
            `Stored local: ${stored??(binding&&desc().id==='height'?'missing':'—')}${draftPresent?` · Draft local: ${edited??'missing'}`:''}. `+
            (cell ? `Current solve (read-only${dirty(draft)?', not the draft':''}): local ${num(local)} [${(modeled?claim.local_source:cell.local_source)??'missing'}], `+
                `${modeled?'modeled base if selected':isDoor?'pixel-specific doorway base':'placement base'} ${num(base)}, effective final ${num(effective)}${ink?'':' (transparent)'}.` +
                (modeled?` Live visibility/order unknown; physical base ${num(physical)} (${cell.status}).`:'') :
                'Effective room height unavailable until a current calculation.')+
            (draftPresent ? ' Effective final for the draft is not calculated.' : '');
    }
    function color(value, lo, hi, alpha) {
        const h=Math.round(215-(value-lo)*145/Math.max(hi-lo,1));
        return `hsl(${h} 88% 56% / ${alpha})`;
    }
    function pixelColor(layer,s,option,word,paletteColor,lo,hi,alpha) {
        if(layer==='normal')return `rgb(${RoomNormalMath.orient(s,word,option.normal_ignore_transform).join(' ')} / ${alpha})`;
        if(layer==='occlusion')return `rgb(${s[0]} ${s[0]} ${s[0]} / ${alpha})`;
        if(layer==='doorframe')return s[0]?`rgb(60 220 245 / ${alpha})`:`rgb(45 55 70 / ${alpha})`;
        if(layer==='material') {
            return `rgb(${(s[0]?roomMaterialRGB(s[0]):[130,130,130]).join(' ')} / ${alpha})`;
        }
        if(layer==='emission')return `rgb(${(s[4]?s.slice(0,3).map(n=>Math.round(n*s[3]/255)):
            paletteColor?paletteColor.map(n=>Math.round(n*s[3]/255)):Array(3).fill(s[3])).join(' ')} / ${alpha})`;
        if(alpha===1) { const g=lo===hi?128:Math.round(255*(s[0]-lo)/(hi-lo));return `rgb(${g} ${g} ${g})`; }
        return color(s[0],lo,hi,alpha);
    }
    const paletteAt = index => focus.palette?.[((focus.at.word>>10)&7)*16+index];
    function optionAt(result,layer) {
        return result?.options.find(o=>targetKey(o.target)===choices.get(layer)) ?? result?.options[0];
    }
    function paintGrid() {
        if (!focus) return;
        const screen=canonical(picked), word=placed()?focus.at.word:0;
        const artName=focus.palette?.length?'Room palette':'Diagnostic palette';
        for (const [layer,view] of views) {
            const art=layer==='art',active=layer===desc().id, record=previews.get(layer), result=record?.result;
            const option=optionAt(result,layer), selected=option&&drafts.get(key(result.profile_path,option.target));
            const edited=dirty(selected), values=edited?selected.values:option?.samples;
            const {ctx,figure,canvas,state,note,outline}=view;
            figure.hidden=layer==='doorframe'&&!doorway;
            figure.toggleAttribute('data-active',active);
            canvas.id=active?'roomPixelCanvas':'';
            if(figure.hidden)continue;
            setText(state,active?'Active':art?'Read-only':'');
            outline.style.left=`${(screen%8)*12.5}%`;outline.style.top=`${(screen>>3)*12.5}%`;
            const width=layers.find(l=>l.id===layer)?.width, height=layer==='height';
            const lo=values&&height?Math.min(...values):0, hi=values&&height?Math.max(...values):1;
            const selectedSample=samplesAt(values,picked,width);
            setText(note,art?artName:option?`${optionLabel(result,option)} · ${edited?'Draft · ':''}${values?
                (height?`${labelSample(selectedSample,layer)} local (${lo}…${hi})`:
                    layer==='normal'?`[${RoomNormalMath.orient(selectedSample,word,option.normal_ignore_transform).join(', ')}]`:
                    labelSample(selectedSample,layer)):
                `Not authored${layer==='occlusion'?' (implicit 255)':''}`}${result.revision!==hooks.revision()?' · review revision':''}`:
                record?.error||result?.reason||'Checking authored source…');
            note.title=note.textContent;
            if(view.rendered&&view.rendered.ink===focus.ink&&view.rendered.palette===focus.palette&&view.rendered.word===word&&view.rendered.ppu===focus.at.word&&
                view.rendered.option===option&&view.rendered.values===values&&!stroke)continue;
            // A captured stroke mutates its working array in place. Never
            // reuse that canvas after a dab just because the array is equal.
            view.rendered=stroke?null:{ink:focus.ink,palette:focus.palette,word,ppu:focus.at.word,option,values};
            for(let p=0;p<64;p++) {
                const k=canonical(p),x=p%8,y=p>>3,index=focus.ink?.[k];
                const rgb=paletteAt(index), artRGB=rgb??hooks.diagnosticPalette?.[index];
                ctx.fillStyle=art&&index&&artRGB?`rgb(${artRGB.join(',')})`:values?
                    pixelColor(layer,samplesAt(values,k,width),option,word,rgb,lo,hi,1):((x+y)&1)?'#303030':'#464646';
                ctx.fillRect(x,y,1,1);
                if(view.numbers) {
                    const text=values?String(values[k]):'', node=view.numbers[p];
                    setText(node,text);node.dataset.digits=text.length;
                }
            }
        }
    }
    function panelStatus() {
        const retained=[...drafts].filter(([,d])=>dirty(d));
        const n=retained.length;
        const list=el('DraftList'), prior=list.value;
        el('Retained').hidden=!n;
        const listKey=JSON.stringify(retained.map(([id,d])=>[id,d.anchor]));
        if (list.dataset.key!==listKey) {
            list.replaceChildren(...retained.map(([id,d])=>{
                const [path,t]=JSON.parse(id), [tileID,layer,scope,variant]=JSON.parse(t);
                const a=d.anchor;
                return new Option(`0x${a.room.toString(16)} BG${a.background+1} (${a.x}, ${a.y}) · ${layer} · ${tileID} ${label({scope,name:variant,flip:variant})} · ${path}`,id);
            }));
            list.dataset.key=listKey;
            if (retained.some(([id])=>id===prior)) list.value=prior;
        }
        el('CopyRetained').disabled=flight||!!stroke;
        el('DiscardRetained').disabled=flight||!!stroke||!!pasteBatch?.members.has(list.value);
        el('Status').textContent = [pasteNote||note, n ? `${n} unsaved pixel draft${n===1?'':'s'} retained across selections and rooms.` : ''].filter(Boolean).join(' ');
    }
    function editable() { return !!(draft && binding && !reading && !conflict && !flight && !hooks.isBusy() &&
        source.profile_path===hooks.profilePath() && source.revision===hooks.revision()); }
    const batchMember=()=>binding&&pasteBatch?.members.has(key(source.profile_path,binding.target));
    const paintable=()=>editable()&&!batchMember();
    const selectionCount=()=>focus?.selected.length??0;
    function layerTarget() {
        return editable() && !stroke && binding.target.layer===desc().id && binding.target.tileID===focus.at.tileID &&
            (desc().id!=='doorframe'||doorway);
    }
    function cancelPaste() {
        if(!pasteRequest)return;
        pasteRequest.abort.abort();
        pasteRequest=null;
        clipboardNote='Paste cancelled because the target or editor state changed. Try again.';
    }
    function clipboardStatus() {
        const layer=desc().label, target=layerTarget();
        if(!target)cancelPaste();
        el('CopyLayer').disabled=!target||!draft.values;
        const count=selectionCount();
        el('PasteLayer').textContent=count>1?`Paste to selected tile sources (${count} placements)`:'Paste layer';
        el('PasteLayer').disabled=!target||!!pasteRequest||!!pasteBatch||(!layerClipboard&&!navigator.clipboard?.readText);
        const saved=layerClipboard;
        const summary=saved?`Page clipboard: ${layers.find(l=>l.id===saved.layer).label} from ${saved.source.tileID} (${label(saved.source)}) · canonical order.`:
            'Page clipboard empty. Copy/paste uses canonical order, independent of the view.';
        const missing=target&&!draft.values?`No authored ${layer} samples to copy. Pasting a matching layer starts a draft.`:'';
        const mismatch=saved&&saved.layer!==desc().id?`Switch to ${layers.find(l=>l.id===saved.layer).label} to paste the page copy.`:'';
        const scope=count>1?'Paste uses the focused Authored source here and each other placement’s active source. Repeat uses of one source are merged.':'';
        setText(el('Clipboard'),[pasteRequest?pasteRequest.status:clipboardNote,summary,scope,missing,mismatch].filter(Boolean).join(' '));
    }
    function batchControls() {
        const b=pasteBatch;
        host.hidden=!roomView||!focus&&!b;
        panel.toggleAttribute('data-batch-only',!focus);
        el('BatchScope').hidden=!b;
        el('DismissBatch').hidden=!b;
        el('DismissBatch').disabled=flight||!!stroke;
        el('Reset').hidden=!!b&&(!focus||batchMember());
        if(!b)return;
        const at=b.input.placements[b.input.focus], count=b.members.size, name=layers.find(l=>l.id===b.input.target.layer).label;
        const locked=flight||!!stroke||hooks.isBusy(), current=b.revision===hooks.revision()&&b.input.profile_path===hooks.profilePath();
        setText(el('BatchScope'),`${b.applied?'Pending':'Undone'} ${name} paste · room 0x${at.room.toString(16).padStart(3,'0')} · `+
            `${b.input.placements.length} selected placements · ${b.ids} distinct tile IDs · ${count} tile sources. `+
            `Undo, Redo and Save pixels apply to this original batch, not the current selection. `+
            `${b.applied?'Member painting is locked until Save or Discard.':'Redo or discard to release the batch.'}`+
            `${current?'':' Profile revision changed; the batch is retained, not retargeted.'}`);
        el('Undo').disabled=locked||!b.applied;
        el('Redo').disabled=locked||b.applied;
        el('Save').disabled=locked||!b.applied||!current;
        el('Save').textContent=`Save pixels (${count} sources)`;
        el('Undo').textContent='Undo paste batch'; el('Redo').textContent='Redo paste batch';
    }
    function present() {
        el('Save').textContent='Save pixels'; el('Undo').textContent='Undo'; el('Redo').textContent='Redo';
        if (!focus) {batchControls();panelStatus();return;}
        el('Placement').textContent = focus ? `Room 0x${focus.at.room.toString(16).padStart(3,'0')} · BG${focus.at.background+1} `+
            `(${focus.at.x}, ${focus.at.y}) · ${focus.at.tileID} · flips ${['none','H','V','H+V'][focus.at.word>>14]}` : 'Select a room tile to inspect.';
        const height=desc().id==='height', normal=desc().id==='normal';
        el('Scope').textContent = (binding ?
            `${label(binding.target)}${binding.can_initialize_variant?' (missing variant; not yet active)':
                targetKey(source.active)===targetKey(binding.target)?'':' (intentional alternate; not this placement’s active source)'}. `+
            `Painting affects every use of this exact tile ID and source, not semantic aliases or the other selected tiles. `+
            (binding.can_initialize_variant ? `Saving will replace shared fallback at ${binding.occurrences.length} matching placements in this room and every equivalent use in other rooms. Shared samples are unchanged. ${normal?'Variant vectors use as-placed directions in either view. ':''}` :
                `${binding.occurrences.length} active placements in this room. `)+
            `${binding.samples?(height?'Sampling: '+binding.sampling+' (preserved).':''):
                `No stored layer. Initialize creates a draft for ${label(binding.target)}; it is not written until Save.`}` : source?.reason||'');
        const layer=desc().id, emission=layer==='emission', material=layer==='material', door=layer==='doorframe';
        const writable=paintable(), ready=writable&&!!draft.values, hasBrush=brushValue()!==null;
        el('HeightBrush').hidden=el('Step').hidden=!height;el('NormalBrush').hidden=!normal;
        el('ChannelBrush').hidden=height||normal;
        el('ByteLabel').hidden=!(layer==='occlusion'||emission&&['both','intensity'].includes(emissionMode()));
        el('ByteName').textContent=emission?'Intensity (0–255)':'Coverage (0–255)';
        el('MaterialLabel').hidden=!material;el('DoorLabel').hidden=!door;el('Emission').hidden=!emission;
        for(const id of ['Byte','Material','Door','EmissionMode','EmissionColor'])el(id).disabled=!writable||!!stroke;
        el('EmissionColor').disabled ||= !['rgb','both'].includes(emissionMode());
        const initial={height:'64 zeros',normal:'64 flat +Z normals',occlusion:'64 × 255',material:'all inherit',emission:'zero intensity, artwork color',doorframe:'empty frame mask'};
        el('Init').textContent=`Initialize (${initial[layer]})`;
        el('Removal').hidden=!desc().reset;
        el('RemoveLayer').disabled=!ready||!binding?.samples||!!stroke;
        normalPicker.enable(writable&&normal&&!stroke);
        el('Layer').disabled=el('Orientation').disabled=flight||!!stroke;
        el('Source').disabled=reading||flight||!!stroke||!desc().width||!binding||source.options.length<2;
        el('Value').disabled=!writable||!!stroke;
        el('Value').setAttribute('aria-invalid', String(!hasBrush));
        el('Init').disabled=!writable||!!draft.values;
        for (const id of ['Apply','Fill']) el(id).disabled=!ready||!hasBrush||!!stroke;
        el('Dropper').disabled=!ready;
        el('Dropper').setAttribute('aria-pressed', String(dropper));
        for (const node of panel.querySelectorAll('[data-pixel-step]')) node.disabled=!ready||!!stroke;
        el('Undo').disabled=reading||flight||!!stroke||!desc().width||!draft?.undo.length;
        el('Redo').disabled=reading||flight||!!stroke||!desc().width||!draft?.redo.length;
        el('Reset').disabled=reading||flight||!!stroke||!desc().width||!dirty(draft);
        el('Save').disabled=!writable||!!stroke||!dirty(draft);
        el('Refresh').disabled=!focus||!desc().width||reading||flight||!!stroke;
        el('Copy').disabled=!dirty(draft);
        el('Layer').querySelector('[value="doorframe"]').hidden=!doorway;
        clipboardStatus(); batchControls(); panelStatus(); readout(); paintGrid();
    }
    function bind(index, reviewing=false) {
        cancelPaste();
        const next=source?.options[index];
        if (!next) {binding=draft=null; conflict=false;return;}
        binding=next;
        choices.set(desc().id,targetKey(next.target));
        const k=key(source.profile_path,binding.target), old=drafts.get(k);
        if (old && (pasteBatch?.members.has(k)||dirty(old)||(equal(old.base,binding.samples)&&old.sampling===binding.sampling&&old.ignore===binding.normal_ignore_transform))) {
            draft=old;
            if ((reviewing || !dirty(old)) && equal(old.base,binding.samples) && old.sampling===binding.sampling && old.ignore===binding.normal_ignore_transform)
                old.revision=source.revision;
        } else {
            // Bound browsing-only state without sacrificing any dirty record.
            if (drafts.size>=256) {
                const clean=[...drafts].find(([id,d])=>!dirty(d)&&!pasteBatch?.members.has(id));
                if(clean) drafts.delete(clean[0]);
            }
            draft={base:binding.samples, values:binding.samples, sampling:binding.sampling, ignore:binding.normal_ignore_transform,
                revision:source.revision, undo:[], redo:[], anchor:focus.at};
            drafts.set(k,draft);
        }
        conflict=dirty(draft) && (draft.revision!==source.revision || !equal(draft.base,binding.samples) ||
            draft.sampling!==binding.sampling || draft.ignore!==binding.normal_ignore_transform);
        if (conflict) note='Profile changed. Draft retained. Review latest source; if its stored samples changed, copy your draft and reset it before editing again.';
    }
    async function getJSON(url, options) {
        const response=await fetch(url,options), result=await response.json();
        if (!response.ok) throw Object.assign(Error(result.error||response.statusText),{status:response.status});
        return result;
    }
    function updateSource(result, preferred, reviewing=false) {
        source=result;
        const material=el('Material'), old=material.value;
        material.replaceChildren(new Option('Inherit tile/rule',''),...(result.materials||[]).map(n=>new Option(n,n)));
        if ([...material.options].some(o=>o.value===old))material.value=old;
        el('Source').replaceChildren(...result.options.map((s,i)=>new Option(optionLabel(result,s),i)));
        const index=result.options.findIndex(s=>targetKey(s.target)===preferred);
        const lost=preferred&&index===-1&&drafts.get(JSON.stringify([result.profile_path,preferred]));
        if (dirty(lost)) {
            // Do not silently switch an unsaved orphan to the newly active
            // source, even if they share the same tile identity.
            draft=lost;binding=null;
            conflict=true; note='The prior source is no longer valid here. Copy or reset the retained draft; no different target will be saved.';
            el('Source').prepend(new Option('Retained source (no longer available)', '-1',true,true));
            return;
        }
        if(index===-1)choices.delete(desc().id);
        el('Source').value=String(Math.max(0,index));
        bind(Math.max(0,index),reviewing);
    }
    function activateSource(reviewing=false) {
        cancelPaste();
        const layer=desc().id, row=previews.get(layer);
        reading=!row; conflict=false; note=row?.error??(reading?'Checking authored source…':'');
        if (row?.result) updateSource(row.result,choices.get(layer),reviewing);
        else {
            source=binding=null;
            draft=drafts.get(JSON.stringify([hooks.profilePath(),choices.get(layer)]));
            el('Source').replaceChildren();
        }
    }
    function refresh(reviewing=false,keepCurrent=false) {
        if (!focus) return;
        cancelPaste();
        batch?.abort.abort();
        const current={abort:new AbortController(),at:focus.at,path:hooks.profilePath(),revision:hooks.revision(),stale:false}, reviewLayer=desc().id;
        batch=current;
        if(!keepCurrent){previews.clear();reading=true;note='Checking authored source…';}
        present();
        async function load(layer){
            const isCurrent=()=>batch===current;
            try {
                const result=await getJSON(endpoint+'?'+new URLSearchParams({...current.at,layer}),{cache:'no-store',signal:current.abort.signal});
                if(!isCurrent())return;
                if(!samePlacement(current.at,result.placement)||result.profile_path!==current.path||result.options.some(o=>o.target.layer!==layer||o.target.tileID!==current.at.tileID))
                    throw Error('The returned source is not for this tile, layer, or open profile.');
                if(result.revision!==hooks.revision()&&!current.stale){current.stale=true;hooks.sourceChanged();}
                if(reviewing&&layer===reviewLayer&&result.revision!==hooks.revision()) {
                    current.reconciling=true;
                    try {await hooks.refreshCatalog(result,isCurrent);}
                    finally {current.reconciling=false;}
                    if(!isCurrent())return;
                    current.revision=hooks.revision();
                }
                // Never combine different revisions from a burst of source reads.
                if(result.revision!==hooks.revision())throw Error('Profile changed. Review latest source.');
                previews.set(layer,{result});
                if(layer==='doorframe') {
                    doorway=!!result.options.length;
                    if(!doorway&&desc().id==='doorframe'&&!flight)activateLayer('height');
                }
                if(layer===desc().id&&!flight) {
                    activateSource(reviewing&&layer===reviewLayer);
                    if(reviewing&&layer===reviewLayer&&!conflict)note='Latest authored source reviewed.';
                }
            } catch(error) {
                if(!isCurrent())return;
                previews.set(layer,{error:error.message});
                // A stale read must not lose an open draft, including the
                // explicit review and Reset controls used to recover it.
                if(layer===desc().id&&!flight){reading=false;conflict=true;note=error.message;}
            }
            present();
            if(layer===desc().id)hooks.redraw();
        }
        const loadRest=()=>{
            if(batch!==current)return;
            for(const {id} of layers)if((!reviewing||id!==reviewLayer)&&(!keepCurrent||!previews.has(id)))void load(id);
        };
        if(reviewing)void load(reviewLayer).then(loadRest);
        else loadRest();
    }
    function sync(next, view=null) {
        roomView=view;
        if(focus?.selected!==next?.selected)cancelPaste();
        if (samePlacement(focus?.at,next?.at) && batch?.path===hooks.profilePath()) {
            focus=next;
            if(batch&&!flight&&!batch.reconciling&&batch.revision!==hooks.revision()&&!stroke)refresh();
            else present();
            return;
        }
        if(!focus&&!next){present();return;}
        cancelPaste();
        finish(true);normalPicker.cancel();
        batch?.abort.abort();batch=null;previews.clear();
        focus=next; source=binding=draft=null; reading=conflict=doorway=false; picked=0; dropper=false;
        if(!pasteBatch){note='';pasteNote='';}
        el('Source').replaceChildren();
        if (!focus){present();return;}
        if(desc().id==='doorframe')el('Layer').value='height';
        const k=JSON.stringify([hooks.profilePath(),focus.at]);
        if (!placementChoices.has(k)) {
            if(placementChoices.size>=256)placementChoices.delete(placementChoices.keys().next().value);
            placementChoices.set(k,new Map());
        }
        choices=placementChoices.get(k);refresh();
    }
    function advanceUnchangedDrafts(result,changed) {
        // The server checked the exact pinned revision and changed only the
        // listed records. Do not implicitly rebase across other writers.
        for(const [id,d] of drafts) if(!changed.has(id)&&d.revision===result.prior_revision)
            d.revision=result.revision;
    }
    function change(values) {
        if (batchMember()||equal(draft.values,values)) return;
        if(!pasteBatch)pasteNote='';
        cancelPaste();
        draft.anchor=focus.at;
        draft.undo.push(draft.values); draft.redo.length=0; draft.values=values;
        present(); hooks.redraw();
    }
    function history(from,to) {
        if (!draft?.[from].length) return;
        cancelPaste();
        draft[to].push(draft.values); draft.values=draft[from].pop();
        if (!dirty(draft) && binding && equal(draft.base,binding.samples) && !conflict) draft.revision=source.revision;
        present(); hooks.redraw();
    }
    function brushValue() {
        if(!binding)return null;
        const layer=desc().id;
        if(layer==='normal')return oriented(normalPicker.bytes);
        if(layer==='material')return [el('Material').value];
        if(layer==='doorframe')return [el('Door').checked];
        if(layer==='occlusion'){const n=byteValue();return n===null?null:[n];}
        if(layer==='emission'){
            const mode=emissionMode(), n=byteValue();
            if(['intensity','both'].includes(mode)&&n===null)return null;
            const rgb=el('EmissionColor').value.slice(1).match(/../g).map(s=>parseInt(s,16));
            return {mode,n,rgb};
        }
        const n=brush();return n===null?null:[n];
    }
    function paintSample(values,p,sample) {
        if(desc().id!=='emission'){put(values,p,sample);return;}
        const o=p*5;
        if(sample.mode==='art')values[o+4]=0;
        if(sample.mode==='rgb'||sample.mode==='both'){
            for(let i=0;i<3;i++)values[o+i]=sample.rgb[i];
            values[o+4]=1;
        }
        if(sample.mode==='intensity'||sample.mode==='both')values[o+3]=sample.n;
    }
    function pixelAt(canvas,event) {
        const r=canvas.getBoundingClientRect(), x=Math.floor(8*(event.clientX-r.left)/r.width), y=Math.floor(8*(event.clientY-r.top)/r.height);
        return x>=0&&x<8&&y>=0&&y<8 ? y*8+x : null;
    }
    function dab(event) {
        const p=pixelAt(stroke.canvas,event);
        if (p===null) {stroke.last=null;return;}
        const last=stroke.last??p;
        // Interpolate a fast diagonal drag in displayed grid space. Every
        // index is transformed to canonical exactly once at the write edge.
        const dx=p%8-last%8, dy=(p>>3)-(last>>3), steps=Math.max(1,Math.abs(dx),Math.abs(dy));
        for (let i=0;i<=steps;i++) {
            const sample=(Math.round((last>>3)+dy*i/steps)*8)+Math.round(last%8+dx*i/steps);
            paintSample(draft.values,canonical(sample),stroke.value);
        }
        picked=canonical(p); stroke.last=p; readout(); paintGrid(); hooks.redraw();
    }
    function finish(cancelled=false) {
        if (!stroke) return;
        const {before,pointer,canvas}=stroke;
        stroke=null;
        if (cancelled && canvas.hasPointerCapture(pointer)) canvas.releasePointerCapture(pointer);
        if (cancelled || equal(before,draft.values)) draft.values=before;
        else {draft.anchor=focus.at;draft.undo.push(before);draft.redo.length=0;}
        present(); hooks.redraw();
    }
    for (const [id,{canvas}] of views) {
    canvas.onpointerdown=event=>{
        const p=pixelAt(canvas,event);
        if (event.button!==0||p===null||!focus||stroke) return;
        canvas.focus({preventScroll:true});picked=canonical(p);
        if(id!==desc().id) {
            if(id!=='art'&&!flight)activateLayer(id);
            else present();
            event.preventDefault();return;
        }
        if (paintable()&&draft.values) {
            if (dropper||event.altKey) {
                const sample=oriented(samplesAt(draft.values,picked));
                const layer=desc().id;
                if(layer==='normal')normalPicker.setBytes(sample);
                else if(layer==='material')el('Material').value=sample[0];
                else if(layer==='doorframe')el('Door').checked=sample[0];
                else if(layer==='occlusion')el('Byte').value=sample[0];
                else if(layer==='emission'){
                    el('Byte').value=sample[3];
                    if(sample[4]){
                        el('EmissionColor').value='#'+sample.slice(0,3).map(n=>n.toString(16).padStart(2,'0')).join('');
                        if(emissionMode()==='art')el('EmissionMode').value='both';
                    } else el('EmissionMode').value='intensity';
                } else el('Value').value=sample[0];
                dropper=false;
            } else if (brushValue()!==null) {
                cancelPaste();
                stroke={pointer:event.pointerId,canvas,before:draft.values,value:brushValue(),last:null};
                draft.values=[...draft.values];
                canvas.setPointerCapture(event.pointerId); dab(event);
            }
        }
        present(); event.preventDefault();
    };
    canvas.addEventListener('pointermove',e=>{if(stroke?.pointer===e.pointerId)dab(e);});
    canvas.addEventListener('pointerup',e=>{if(stroke?.pointer===e.pointerId){dab(e);finish();}});
    canvas.addEventListener('pointercancel',e=>{if(stroke?.pointer===e.pointerId)finish(true);});
    canvas.addEventListener('lostpointercapture',e=>{if(stroke?.pointer===e.pointerId)finish(true);});
    canvas.onkeydown=e=>{
        const delta={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]}[e.key];
        if(!delta||!focus||stroke)return;
        const p=canonical(picked), clamp=n=>Math.max(0,Math.min(7,n));
        picked=canonical(clamp((p>>3)+delta[1])*8+clamp(p%8+delta[0]));
        present(); e.preventDefault();
    };
    }
    window.addEventListener('blur',()=>finish(true));
    el('Orientation').onchange=()=>{finish(true);normalPicker.cancel();present();};
    function activateLayer(id) {
        finish(true);normalPicker.cancel();dropper=false;el('Layer').value=id;
        activateSource();present();hooks.redraw();
    }
    el('Layer').onchange=()=>activateLayer(el('Layer').value);
    el('Source').onchange=()=>{finish(true);dropper=false;note='';bind(Number(el('Source').value));
        if(binding)choices.set(desc().id,targetKey(binding.target));present();hooks.redraw();};
    el('Value').oninput=present;
    el('Byte').oninput=el('EmissionMode').onchange=present;
    el('Value').onkeydown=e=>{if(e.key==='Enter'&&!e.isComposing){e.preventDefault();el('Apply').click();}};
    const repeated=sample=>Array.from({length:64},()=>sample).flat();
    function paintSelection(all) {
        const n=brushValue();if(!editable()||!draft.values||n===null)return;
        const v=[...draft.values];
        if(all){for(let i=0;i<64;i++)paintSample(v,i,n);}else paintSample(v,picked,n);
        change(v);
    }
    el('Apply').onclick=()=>paintSelection(false);
    el('Fill').onclick=()=>paintSelection(true);
    el('Init').onclick=()=>{if(editable()&&!draft.values)change(repeated(desc().initial));};
    el('RemoveLayer').onclick=()=>{if(editable()&&desc().reset&&draft.values&&binding.samples)change(null);};
    el('Dropper').onclick=()=>{dropper=!dropper;present();};
    for(const button of panel.querySelectorAll('[data-pixel-step]')) button.onclick=()=>{
        if(desc().id==='height'&&editable()&&draft.values)change(draft.values.map(n=>Math.max(desc().min,Math.min(desc().max,n+Number(button.dataset.pixelStep)))));
    };
    function setPasteBatch(applied) {
        if(!pasteBatch||flight||stroke||hooks.isBusy()||pasteBatch.applied===applied)return;
        for(const m of pasteBatch.members.values())m.draft.values=applied?pasteBatch.input.samples:m.before;
        pasteBatch.applied=applied;
        pasteNote=applied?'Redid the entire paste batch.':'Undid the entire paste batch; each preceding draft was restored.';
        present();hooks.redraw();
    }
    el('Undo').onclick=()=>pasteBatch?setPasteBatch(false):history('undo','redo');
    el('Redo').onclick=()=>pasteBatch?setPasteBatch(true):history('redo','undo');
    el('DismissBatch').onclick=()=>{
        if(!pasteBatch||flight||stroke)return;
        if(pasteBatch.applied&&!confirm('Discard this entire paste and restore each preceding draft?'))return;
        for(const m of pasteBatch.members.values())m.draft.values=m.before;
        pasteBatch=null; pasteNote='Paste batch discarded; preceding drafts retained.';
        present();hooks.redraw();
    };
    el('Reset').onclick=()=>{
        if (!dirty(draft)) return;
        change(draft.base);
        if(conflict) {draft.redo.length=0;void refresh(true);}
    };
    el('Refresh').onclick=()=>void refresh(true);
    el('CopyLayer').onclick=()=>{
        if(!layerTarget()||!draft.values)return;
        cancelPaste();
        const {tileID,scope,name,flip}=binding.target;
        layerClipboard=Object.freeze({type:clipboardType,version:1,order:'canonical',layer:desc().id,
            pixels:64,channels:desc().width,samples:Object.freeze([...draft.values]),
            source:Object.freeze({tileID,scope,name,flip})});
        clipboardNote=`Copied ${desc().label} to the page clipboard.`;
        clipboardStatus();
        // This is optional: denied OS access must never prevent tile-to-tile copy.
        void (async()=>{try {await navigator.clipboard?.writeText(JSON.stringify(layerClipboard));} catch { /* page copy remains available */ }})();
    };
    function pasteSamples(payload) {
        const {id,label,width,min,max}=desc();
        if(payload?.type!==clipboardType||payload.version!==1||payload.order!=='canonical')
            throw Error('Clipboard does not contain a Room pixel layer (version 1, canonical).');
        if(payload.layer!==id)throw Error(`Clipboard layer does not match ${label}.`);
        const {samples}=payload;
        if(payload.pixels!==64||payload.channels!==width||!Array.isArray(samples)||samples.length!==64*width)
            throw Error(`Invalid ${label} clipboard sample count.`);
        const materials=id==='material'?new Set(['',...source.materials]):null;
        const valid=(n,i)=>id==='material'?materials.has(n):id==='doorframe'?typeof n==='boolean':
            Number.isInteger(n)&&n>=(min??0)&&n<=(max??(id==='emission'&&i%5===4?1:255));
        if(!samples.every(valid))throw Error(id==='material'?'Clipboard contains material selectors not in this profile.':
            `Invalid ${label} clipboard samples.`);
        return [...samples];
    }
    function attestSelection(input,revision,signal) {
        return getJSON(endpoint+'/attest',{method:'POST',cache:'no-store',signal,
            headers:{'Content-Type':'application/json','If-Match':revision},body:JSON.stringify(input)});
    }
    function installPasteBatch(input,result,revision) {
        const members=new Map(), matched=new Set(), ids=new Set();
        if(result.profile_path!==input.profile_path||result.revision!==revision||!Array.isArray(result.sources))
            throw Error('Selection attestation is not for the pinned profile revision.');
        for(const option of result.sources) {
            const id=key(input.profile_path,option.target);
            if(members.has(id)||option.target.layer!==input.target.layer||!option.matched.length)
                throw Error('Invalid selection source attestation.');
            for(const i of option.matched) {
                if(matched.has(i)||input.placements[i]?.tileID!==option.target.tileID||i===input.focus&&targetKey(option.target)!==targetKey(input.target))
                    throw Error('Placement is not attested for the returned source.');
                matched.add(i);
            }
            ids.add(option.target.tileID);
            const at=input.placements[option.matched[0]], old=drafts.get(id);
            const sameBase=old&&equal(old.base,option.samples)&&old.sampling===option.sampling&&old.ignore===option.normal_ignore_transform;
            if(dirty(old)&&(!sameBase||old.revision!==revision))
                throw Error(`A retained draft conflicts at BG${at.background+1} (${at.x}, ${at.y}). Review that source first.`);
            const d=sameBase&&old.revision===revision?old:{base:option.samples,values:option.samples,sampling:option.sampling,
                ignore:option.normal_ignore_transform,revision,undo:[],redo:[],anchor:at};
            members.set(id,{draft:d,before:d.values,option});
        }
        if(matched.size!==input.placements.length)throw Error('Selection attestation did not cover every placement.');
        if([...members.values()].every(m=>equal(m.before,input.samples)&&!dirty(m.draft)))return null;
        for(const [id,m] of members){drafts.set(id,m.draft);m.draft.values=input.samples;}
        draft=drafts.get(key(source.profile_path,binding.target));
        return {input,members,ids:ids.size,revision,active:result.active,applied:true};
    }
    el('PasteLayer').onclick=async()=>{
        if(!layerTarget()||pasteRequest||pasteBatch)return;
        pasteNote='';
        // Pin both the exact attestation and the editor visit. Cancellation
        // invalidates even an A → B → A transition while permission is pending.
        const request=pasteRequest={at:focus.at,source,binding,draft,values:draft.values,layer:desc().id,
            selected:focus.selected,abort:new AbortController(),status:'Reading clipboard…'};
        const pageCopy=layerClipboard;
        const valid=()=>pasteRequest===request&&layerTarget()&&samePlacement(request.at,focus.at)&&request.source===source&&
            request.binding===binding&&request.draft===draft&&request.values===draft.values&&request.layer===desc().id&&request.selected===focus.selected;
        clipboardStatus();
        const timeout=setTimeout(()=>{
            if(pasteRequest!==request)return;
            cancelPaste();clipboardNote='Not pasted. Clipboard or source check timed out; try again.';clipboardStatus();
        },30000);
        try {
            let text;
            try {text=await navigator.clipboard?.readText();} catch { /* page copy only when read is unavailable */ }
            if(!valid())return;
            if(text===undefined&&!pageCopy)throw Error('No page copy and the system clipboard is unavailable. Copy a layer first.');
            let payload=pageCopy;
            if(text!==undefined) {
                try {payload=JSON.parse(text);} catch {throw Error('System clipboard does not contain a Room pixel layer.');}
            }
            const values=pasteSamples(payload);
            if(request.selected.length>1) {
                const input={placements:request.selected,focus:request.selected.findIndex(at=>samePlacement(at,request.at)),
                    profile_path:request.source.profile_path,target:request.binding.target,samples:values};
                request.status=`Checking ${request.selected.length} selected placements…`;clipboardStatus();
                const result=await attestSelection(input,request.source.revision,request.abort.signal);
                if(!valid())return;
                pasteBatch=installPasteBatch(input,result,request.source.revision);
                pasteRequest=null;
                clipboardNote=pasteBatch?`Pasted ${desc().label} to ${pasteBatch.members.size} tile sources as one draft batch.`:
                    `Selected ${desc().label} sources already match the clipboard.`;
                present();hooks.redraw();
            } else {
                pasteRequest=null;
                clipboardNote=equal(draft.values,values)?`${desc().label} already matches the clipboard.`:
                    `Pasted ${desc().label} as a draft. Undo or Save pixels when ready.`;
                change(values);
            }
        } catch(error) {if(pasteRequest===request)clipboardNote='Not pasted. '+error.message;}
        finally {
            clearTimeout(timeout);
            if(pasteRequest===request){if(!valid())cancelPaste();else pasteRequest=null;}
            clipboardStatus();
        }
    };
    async function copyDraft(d) {
        try {await navigator.clipboard.writeText(JSON.stringify(d.values));note='Copied canonical draft samples.';}
        catch {note='Clipboard unavailable; draft remains open.';}
        panelStatus();
    }
    el('Copy').onclick=()=>void copyDraft(draft);
    el('CopyRetained').onclick=()=>void copyDraft(drafts.get(el('DraftList').value));
    el('DiscardRetained').onclick=()=>{
        const id=el('DraftList').value, retained=drafts.get(id);
        if (!dirty(retained)||pasteBatch?.members.has(id)||flight||stroke||!confirm('Discard the selected unsaved pixel draft?')) return;
        drafts.delete(id); note='Discarded retained draft.';
        if(retained===draft) {draft=binding=null;void refresh(true);}
        present(); hooks.redraw();
    };
    async function savePasteBatch() {
        const b=pasteBatch, layer=b.input.target.layer;
        if(el('Save').disabled)return;
        cancelPaste();flight=true;hooks.setBusy(true);pasteNote='Checking and saving the original paste batch…';present();
        try {
            const before=hooks.revision();
            await hooks.flushMetadata();
            if(before!==hooks.revision()&&before===b.revision) {
                const latest=await attestSelection(b.input,hooks.revision());
                if(latest.profile_path!==b.input.profile_path||latest.revision!==hooks.revision()||targetKey(latest.active)!==targetKey(b.active)||
                    latest.sources.length!==b.members.size||latest.sources.some(o=>{
                        const old=b.members.get(key(latest.profile_path,o.target))?.option;
                        return !old||!equal(o.samples,old.samples)||o.sampling!==old.sampling||o.normal_ignore_transform!==old.normal_ignore_transform||
                            o.can_initialize_variant!==old.can_initialize_variant||!equal(o.matched,old.matched)||!equal(o.occurrences,old.occurrences);
                    }))throw Object.assign(Error('A paste source changed while saving metadata'),{status:409});
                b.revision=latest.revision;
            }
            const result=await getJSON(endpoint,{method:'PUT',headers:{'Content-Type':'application/json','If-Match':b.revision},body:JSON.stringify(b.input)});
            advanceUnchangedDrafts(result,b.members);
            for(const {draft:d} of b.members.values()) {
                // Save closes the group; don't expose its prior values as
                // independent per-source Undo operations after publication.
                d.undo.length=d.redo.length=0;
                d.base=d.values=b.input.samples;d.revision=result.revision;
            }
            pasteBatch=null;
            hooks.onSaved(result,layer);
            refresh();
            pasteNote=`Saved ${b.members.size} tile sources from the original paste batch.`+
                (['height','normal','occlusion','doorframe'].includes(layer)?' Recalculate heights to refresh the effective room.':'');
        } catch(error) {
            pasteNote='Not saved; entire paste batch retained. '+error.message;
            if(error.status===409)hooks.sourceChanged();
        } finally {flight=false;hooks.setBusy(false);present();hooks.redraw();}
    }
    el('Save').onclick=async()=>{
        if(pasteBatch)return savePasteBatch();
        if (!editable()||!dirty(draft)||stroke) return;
        pasteNote='';
        cancelPaste();
        flight=true; hooks.setBusy(true); note='Checking and saving authored pixels…'; present();
        const at=focus.at, target=binding.target, saved=draft, pinned=source;
        try {
            const before=hooks.revision();
            await hooks.flushMetadata();
            if (before!==hooks.revision() && before===saved.revision) {
                // Only a same-tab, just-flushed semantic write can advance
                // this revision implicitly, after exact storage re-attestation.
                const latest=await getJSON(endpoint+'?'+new URLSearchParams({...at,layer:target.layer}),{cache:'no-store'});
                const candidate=latest.options.find(s=>targetKey(s.target)===targetKey(target));
                if(latest.profile_path!==pinned.profile_path||latest.revision!==hooks.revision()||!candidate||
                    !equal(candidate.samples,saved.base)||candidate.sampling!==binding.sampling||candidate.normal_ignore_transform!==binding.normal_ignore_transform||
                    targetKey(latest.active)!==targetKey(pinned.active)) throw Object.assign(Error('Pixel source changed while saving metadata'),{status:409});
                saved.revision=latest.revision;
            }
            const result=await getJSON(endpoint,{method:'PUT',headers:{'Content-Type':'application/json','If-Match':saved.revision},
                body:JSON.stringify({placement:at,target,samples:saved.values})});
            advanceUnchangedDrafts(result,new Set([key(result.profile_path,target)]));
            saved.base=saved.values; saved.revision=result.revision;
            batch?.abort.abort();
            for (const [layer,row] of previews) if(layer!==target.layer) {
                // The typed write affects only its own channel. Reuse other
                // views only if attested AFTER any preceding metadata flush.
                if(row.result?.revision===result.prior_revision)previews.set(layer,{result:{...row.result,revision:result.revision}});
                else previews.delete(layer);
            }
            previews.set(target.layer,{result});
            choices.set(target.layer,targetKey(target));
            updateSource(result,targetKey(target));
            hooks.onSaved(result,target.layer);
            refresh(false,true);
            note=target.layer==='height'?'Saved authored pixels. Recalculate heights to inspect the new effective room.':
                target.layer==='normal'?'Saved authored normal pixels. No height samples changed.':
                `Saved ${desc().label.toLowerCase()} ${saved.values?'pixels':'layer removal'}.`;
        } catch(error) {
            note='Not saved; draft retained. '+error.message;
            if(error.status===409){conflict=true;hooks.sourceChanged();}
        } finally { flight=false; hooks.setBusy(false); present(); hooks.redraw(); }
    };
    window.addEventListener('beforeunload',event=>{if (anyDirty()||flight||stroke||pasteBatch?.applied){event.preventDefault();event.returnValue='';}});
    return {
        sync,
        get hasDrafts() { return anyDirty()||flight||!!pasteBatch; },
        revisionChanged(revision) {
            if (!focus || batch?.revision===revision || flight) {present();return;}
            if (stroke) finish(true);
            refresh();
        },
        overlay(layer,opacity) {
            const result=previews.get(layer)?.result, option=optionAt(result,layer);
            const current=option&&drafts.get(key(result.profile_path,option.target));
            if(!roomView)return [];
            const candidates=new Map();
            if(dirty(current)&&current.revision===hooks.revision()&&result.revision===hooks.revision())
                candidates.set(targetKey(option.target),{draft:current,option});
            const b=pasteBatch, at=b?.input.placements[0];
            if(b&&b.input.target.layer===layer&&at.room===roomView.room&&at.snapshot_key===roomView.snapshot_key&&
                b.input.profile_path===hooks.profilePath()&&b.revision===hooks.revision())
                for(const m of b.members.values())if(dirty(m.draft))candidates.set(targetKey(m.option.target),m);
            const descriptor=layers.find(l=>l.id===layer);
            const replaced=new Set([...candidates.values()].flatMap(m=>m.option.can_initialize_variant?m.option.occurrences:[]));
            return [...candidates.values()].map(({draft,option})=>{
                const values=draft.values, height=layer==='height',lo=height?Math.min(0,...values):0,hi=height?Math.max(1,...values):1;
                return {indices:option.can_initialize_variant?option.occurrences:option.occurrences.filter(i=>!replaced.has(i)),
                    label:option.can_initialize_variant?'Draft / proposed flip variant':height?'Draft / authored local only':
                        `Draft / ${descriptor.label.toLowerCase()}${values?'':' removal'}`,
                    colorAt:(p,w,rgb)=>values?pixelColor(layer,samplesAt(values,p,descriptor.width),option,w,rgb,lo,hi,opacity):null};
            });
        }
    };
}
function setText(node,text){if(node.textContent!==text)node.textContent=text;}
function roomMaterialHue(name){return [...name].reduce((h,c)=>(h*31+c.codePointAt(0))%360,0);}
function roomMaterialRGB(name){
    const h=roomMaterialHue(name)/60, c=.6, x=c*(1-Math.abs(h%2-1));
    return [[c,x,0],[x,c,0],[0,c,x],[0,x,c],[x,0,c],[c,0,x]][Math.floor(h)].map(n=>Math.round((n+.3)*255));
}
