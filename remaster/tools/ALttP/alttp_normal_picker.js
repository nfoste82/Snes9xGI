// Float-space parity with macosx/remaster-normal-picker.h and EncodeRemasterNormal.
const RoomNormalMath = (()=>{
    const f=Math.fround, clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
    // Apple clang contracts the residual multiply/subtract (FMS). Compute
    // that residual with one rounding before sqrt, including near the rim.
    const zOf=(x,y)=>f(Math.sqrt(Math.max(0,f(f(1-x*x)-y*y))));
    return {
        encode(direction) {
            const v=direction.map(f), len=Math.hypot(Math.hypot(v[0],v[1]),v[2]);
            return Number.isFinite(len)&&len>=f(.0001) ? v.map(n=>Math.round((n/len*.5+.5)*255)) : null;
        },
        decode(rgb) {
            const n=rgb.map(v=>f(f(v/127.5)-1)), len=f(Math.sqrt(f(f(f(n[0]*n[0])+f(n[1]*n[1]))+f(n[2]*n[2]))));
            return n.map(x=>f(x/len));
        },
        orient(rgb,word,ignore) {
            return ignore ? rgb.slice() : [word&0x4000 ? 255-rgb[0] : rgb[0], word&0x8000 ? 255-rgb[1] : rgb[1],rgb[2]];
        },
        disk(x,y,back) {
            x=f(x);y=f(y);
            const r=f(Math.hypot(x,y));
            if(r>1){x=f(x/r);y=f(y/r);}
            return [x,y,zOf(x,y)*(back?-1:1)];
        },
        tilt(azimuth,vector,delta,back) {
            let [x,y]=azimuth.map(f);
            const len=f(Math.hypot(x,y));
            if(len>0){x=f(x/len);y=f(y/len);}else{x=1;y=0;}
            const z=clamp(f(Math.abs(f(vector[2]))+f(delta)),0,1), radius=zOf(z,0);
            return [f(x*radius),f(y*radius),back?-z:z];
        },
        axisLock(vector,dx,dy,lockX,lockY,back) {
            let [x,y]=vector.map(f);
            if(!lockX){const limit=zOf(y,0);x=clamp(f(x+f(dx)),-limit,limit);}
            if(!lockY){const limit=zOf(x,0);y=clamp(f(y+f(dy)),-limit,limit);}
            return [x,y,zOf(x,y)*(back?-1:1)];
        }
    };
})();

function createRoomNormalPicker(host) {
    host.innerHTML=`<canvas id="roomNormalAxis" width="176" height="150" tabindex="0" aria-label="Normal direction brush hemisphere. Drag within the disk." style="display:block;max-width:100%;touch-action:none;cursor:crosshair"></canvas>
        <label><input id="roomNormalBack" type="checkbox"> Back (−Z)</label><br>
        <label><input id="roomNormalTilt" type="checkbox"> Tilt</label>
        <label><input id="roomNormalLockX" type="checkbox"> Lock X</label>
        <label><input id="roomNormalLockY" type="checkbox"> Lock Y</label>
        <p class="hint">Drag: hemisphere · ⌘: tilt · Shift: lock X · Option/Alt: lock Y. Use the checkboxes if your browser intercepts a gesture.</p>
        <div style="display:flex;gap:4px">${['X','Y','Z'].map(c=>`<label>${c}<input id="roomNormal${c}" type="text" size="4" style="display:block;width:100%"></label>`).join('')}</div>
        <p><button id="roomNormalUpdate" type="button">Set XYZ brush</button></p>
        <p id="roomNormalMessage" class="hint" role="status">Brush only; paint the grid to edit.</p>`;
    const el=name=>host.querySelector('#roomNormal'+name), axis=el('Axis'), ctx=axis.getContext('2d');
    const cx=88,cy=70,r=51;
    let direction=[0,0,1], encoded=RoomNormalMath.encode(direction), drag=null, enabled=true;
    function draw(writeFields=true) {
        if(writeFields){
            for(const [i,k] of ['X','Y','Z'].entries())el(k).value=String(Number(direction[i].toPrecision(7)));
            el('Back').checked=direction[2]<0||Object.is(direction[2],-0);
        }
        ctx.fillStyle='#101411';ctx.fillRect(0,0,176,150);
        ctx.strokeStyle='#929991';ctx.lineWidth=1;ctx.beginPath();ctx.arc(cx,cy,r,0,Math.PI*2);ctx.stroke();
        ctx.font='11px monospace';
        for(const [x,y,c,label] of [[cx+r,cy,'#ff8176','X'],[cx,cy-r,'#78ea99','Y']]){
            ctx.strokeStyle=c;ctx.fillStyle=c;ctx.beginPath();ctx.moveTo(cx,cy);ctx.lineTo(x,y);ctx.stroke();ctx.fillText(label,x+4,y+4);
        }
        ctx.fillStyle='#77bbff';ctx.fillText('Z',cx+5,cy+13);
        const x=cx+direction[0]*r,y=cy-direction[1]*r;
        ctx.strokeStyle=ctx.fillStyle='#ffe26a';ctx.lineWidth=2;ctx.beginPath();ctx.moveTo(cx,cy);ctx.lineTo(x,y);ctx.stroke();
        ctx.beginPath();ctx.arc(x,y,3,0,Math.PI*2);ctx.fill();
        ctx.fillText(`Normal brush  Z ${direction[2].toFixed(3)}`,9,140);
    }
    function commit(next=RoomNormalMath.encode(direction)) {
        if(next) {encoded=next;el('Message').textContent=`Brush bytes: ${next.join(', ')}. Paint the grid to edit.`;}
        draw();
    }
    const rectPoint=e=>{const b=axis.getBoundingClientRect();return [(e.clientX-b.left)*176/b.width,(e.clientY-b.top)*150/b.height];};
    const mode=e=>e.metaKey||el('Tilt').checked ? 4 : Number(e.shiftKey||el('LockX').checked)+2*Number(e.altKey||el('LockY').checked);
    function move(e) {
        const [x,y]=rectPoint(e), m=mode(e), dx=(x-drag.x)/r, dy=(drag.y-y)/r;
        if(m===4) {
            if(dy)direction=RoomNormalMath.tilt(drag.azimuth,direction,dy,el('Back').checked);
        } else if(m) {
            if(dx||dy)direction=RoomNormalMath.axisLock(direction,dx,dy,m&1,m&2,el('Back').checked);
        } else if(!drag.mode || dx || dy) {
            // Releasing a modifier without motion must not snap to the cursor.
            direction=RoomNormalMath.disk((x-cx)/r,(cy-y)/r,el('Back').checked);
        }
        if(m!==4&&Math.hypot(direction[0],direction[1])>0)drag.azimuth=direction.slice(0,2);
        Object.assign(drag,{x,y,mode:m});draw();
    }
    function cancel() {
        if(!drag)return;
        direction=drag.before;drag=null;draw();
    }
    axis.onpointerdown=e=>{
        if(!enabled||drag||e.button!==0)return;
        const [x,y]=rectPoint(e);
        if(Math.hypot(x-cx,y-cy)>r)return;
        drag={id:e.pointerId,x,y,azimuth:direction.slice(0,2),before:direction,mode:mode(e)};
        axis.focus({preventScroll:true});axis.setPointerCapture(e.pointerId);move(e);e.preventDefault();
    };
    axis.onpointermove=e=>{if(drag?.id===e.pointerId)move(e);};
    axis.onpointerup=e=>{if(drag?.id===e.pointerId){move(e);drag=null;commit();}};
    axis.onpointercancel=e=>{if(drag?.id===e.pointerId)cancel();};
    axis.addEventListener('lostpointercapture',e=>{if(drag?.id===e.pointerId)cancel();});
    axis.onblur=cancel;
    window.addEventListener('blur',cancel);
    el('Back').onchange=()=>{direction=[direction[0],direction[1],Math.abs(direction[2])*(el('Back').checked?-1:1)];commit();};
    el('Update').onclick=()=>{
        const v=['X','Y','Z'].map(n=>el(n).value.trim()).map(s=>/^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?$/i.test(s)?Math.fround(Number(s)):NaN);
        if(!RoomNormalMath.encode(v)){el('Message').textContent='Enter finite XYZ values with a nonzero direction.';return;}
        const len=Math.hypot(...v);direction=v.map(n=>Math.fround(n/len));commit();
    };
    for(const c of ['X','Y','Z'])el(c).onkeydown=e=>{if(e.key==='Enter'&&!e.isComposing){e.preventDefault();el('Update').click();}};
    draw();
    return {get bytes(){return encoded;},setBytes(bytes){direction=RoomNormalMath.decode(bytes);commit(bytes);},cancel,
        enable(value){enabled=value;if(!enabled)cancel();axis.tabIndex=enabled?0:-1;axis.setAttribute('aria-disabled',String(!enabled));
            for(const n of host.querySelectorAll('input,button'))n.disabled=!value;}};
}
