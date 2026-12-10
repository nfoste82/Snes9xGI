'use strict';
const assert = require('node:assert/strict');
const {calculateHeights, crossingFacing, eastwardSteps, westwardSteps, traversalDelta, groundAnchoredDelta, diagonalWalk, wallPlaneRise} = require('./alttp_tile_height_worker.js');
const {heightPreviewColor,heightArrivalEdges,heightArrivalLabels} = require('./alttp_tile_height_ui.js');
const floor = () => ({resolved:true,facing:null,north:0,east:0,weight:1});
// A tall south bank can use a paired stone rim in place of the usual cap.
// The lower body row still rises eight units from the independently pinned foot.
for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
    const rows = [
        ['caa7ae7d5137d3a4','north'], ['a17916435c3822e6','south'],
        ['2603a210d0b621ac','south'], ['83925106af5bba01','south'], ['dfeb451b1999a076','south'],
        ['1c3ad3ebef625776','south'], ['2603a210d0b621ac','south'], ['83925106af5bba01','south'],
        ['dfeb451b1999a076','south'], ['7bcdc9d5b7243306','south'], [null,null],
    ];
    const tiles = rows.map(([id,normal]) => id ?
        {placedId:`v1:4bpp:${id}`,annotation:{role:'wall',normals:[normal]}} : {annotation:{role:'floor'}});
    const grid = new ArrayBuffer(rows.length*8), view = new DataView(grid);
    for (let y=0; y<rows.length; y++) view.setUint32(y*8,y,true);
    const input = {world:'light',algorithm,mode:'manual',grid,tiles,
        bounds:{x0:0,y0:0,width:1,height:rows.length},reference:{world:'light',x:0,y:10,height:32},
        authoredHeights:[{x:0,y:1,height:96},{x:0,y:9,height:32}]};
    const result = calculateHeights(input);
    assert.equal(result.heights[8],40);
    assert.equal(result.conflicts[8],0);
    const incompatible = calculateHeights({...input,authoredHeights:[{x:0,y:1,height:104},{x:0,y:9,height:32}]});
    assert.equal(incompatible.heights[1],104);
    assert.notEqual(incompatible.faceStatus[8],1);
}
// A pinned tread cannot establish the lower terrace's flat-floor height.
// The same artwork without its paired rails remains ordinary floor.
{
    const width=6, height=4, grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
    const tiles=[null,
        {placedId:'v1:4bpp:0f6b3286621fb511',annotation:{role:'floor'}},
        {placedId:'v1:4bpp:ba65ff095c61d062',annotation:{role:'floor'}},
        {placedId:'v1:4bpp:88cd234aa3f911b7',annotation:{role:'obstacle'}},
        {annotation:{role:'floor'}},
    ];
    const set=(x,y,tile)=>view.setUint32((y*width+x)*8,tile,true);
    set(2,0,4);
    set(2,3,4);
    for (const y of [1,2]) [3,3,1,2,3,3].forEach((tile,x)=>set(x,y,tile));
    const input={world:'light',mode:'manual',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:2,y:0,height:64},authoredHeights:[{x:2,y:1,height:64}]};
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const r=calculateHeights({...input,algorithm});
        assert.equal(r.heights[width+2],64);
        assert.equal(r.assigned[3*width+2],0);
        const lower=calculateHeights({...input,algorithm,reference:{world:'light',x:2,y:3,height:32}});
        assert.equal(lower.assigned[2],0);
        assert.equal(lower.heights[3*width+2],32);
    }
    assert.equal(calculateHeights({...input,algorithm:'directional'}).heights[3*width+2],64);
    set(0,1,0);
    set(0,2,0);
    assert.equal(calculateHeights({...input,algorithm:'ground-anchored-walk'}).heights[3*width+2],64);
}
// A corner uses the pitch of its matching cardinal face and ends the walk.
{
    const normals=['east','south'];
    const tiles=[null,{annotation:{role:'wall',normals:['east']}},
        {annotation:{role:'wall',normals:['south']}},
        {annotation:{role:'wall_corner',normals}}, {annotation:{role:'floor'}}];
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        for (const [wall,dx,dy,flips,rise] of [[1,-1,0,0,16],[1,1,0,0,-16],
            [1,1,0,1,16],[2,0,-1,0,8],[2,0,1,0,-8],[2,0,1,2,16]]) {
            const grid=new ArrayBuffer(25*8), view=new DataView(grid);
            const step=dx+5*dy, source=12, corner=source+step, beyond=corner+step;
            view.setUint32(source*8,wall,true);
            view.setUint32(corner*8,3,true);
            view.setUint32(beyond*8,4,true);
            view.setUint8(source*8+7,flips);
            view.setUint8(corner*8+7,flips);
            const input={world:'light',mode:'manual',algorithm,grid,tiles,
                bounds:{x0:0,y0:0,width:5,height:5},reference:{world:'light',x:2,y:2,height:32}};
            const result=calculateHeights(input);
            assert.equal(result.heights[corner],32+rise);
            assert.equal(result.stopReasons[corner]&128,128);
            assert.equal(result.processed[corner],0);
            assert.equal(result.assigned[beyond],0);
            const pinned=calculateHeights({...input,authoredHeights:[{x:2+dx,y:2+dy,height:64}]});
            assert.equal(pinned.heights[corner],64);
            assert.equal(pinned.assigned[beyond],0);
            view.setUint8(corner*8+7,flips^(dx ? 1 : 2));
            assert.equal(calculateHeights(input).assigned[corner],0);
        }
    }
}
// The obstacle restriction is directional and uses the placed wall normal.
// With every other tile blocked, the target can only receive a direct step.
{
    const bounds = {x0:0,y0:0,width:3,height:3};
    const obstacle = {annotation:{role:'obstacle'}};
    const probe = (normal, flips, dx, dy, algorithm, reverse=false) => {
        const grid = new ArrayBuffer(9*8), view = new DataView(grid);
        const wall = {annotation:{role:normal.length===1 ? 'wall' : 'wall_corner',normals:normal}};
        const wallIndex=4+dx+3*dy;
        view.setUint32(4*8,1,true);
        view.setUint32(wallIndex*8,2,true);
        view.setUint8(wallIndex*8+7,flips);
        const source=reverse ? wallIndex : 4, target=reverse ? 4 : wallIndex;
        const result=calculateHeights({world:'light',mode:'manual',algorithm,bounds,grid,tiles:[null,obstacle,wall],
            reference:{world:'light',x:source%3,y:Math.floor(source/3),height:32}});
        return {assigned:!!result.assigned[target], blocked:!!(result.stopReasons[source]&64)};
    };
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        for (const normal of ['north','south','east','west']) {
            for (const [dx,dy] of [[0,-1],[0,1],[-1,0],[1,0]]) {
                const tangent=normal==='north'||normal==='south' ? dy===0 : dx===0;
                assert.deepEqual(probe([normal],3,dx,dy,algorithm),{assigned:!tangent,blocked:tangent});
                assert.deepEqual(probe([normal],3,dx,dy,algorithm,true),{assigned:true,blocked:false});
            }
        }
        assert.deepEqual(probe(['north_east'],0,1,-1,algorithm),{assigned:true,blocked:false});
        assert.deepEqual(probe(['north_east'],1,1,1,algorithm),{assigned:true,blocked:false});
        assert.deepEqual(probe(['south','east'],0,1,0,algorithm),{assigned:true,blocked:false});
    }
    assert.deepEqual(probe(['south'],0,1,0,'directional'),{assigned:true,blocked:false});
}
for (const [fx,fy,step] of [[0,1,8],[1,0,16],[-1,0,16],[0,-1,16],[1,1,8],[-1,1,8],[1,-1,16],[-1,-1,16]]) {
    assert.equal(wallPlaneRise(fx,fy,0,0),0);
    assert.equal(wallPlaneRise(fx,fy,-fx,-fy),step*(Math.abs(fx)+Math.abs(fy)));
    if (fx && fy) {
        assert.equal(wallPlaneRise(fx,fy,-fx,0),step);
        assert.equal(wallPlaneRise(fx,fy,0,-fy),step);
        assert.equal(wallPlaneRise(fx,fy,-fx,fy),0);
    }
}
for (const [fx,fy,step] of [[1,1,8],[-1,1,8],[1,-1,16],[-1,-1,16]]) {
    const cell={wall:true,planeFacing:[fx,fy]};
    assert.equal(groundAnchoredDelta(cell,cell,-fx,-fy),2*step);
    assert.equal(groundAnchoredDelta(cell,cell,-fx,fy),0);
    assert.equal(groundAnchoredDelta(cell,cell,fx,fy),-2*step);
    assert.equal(groundAnchoredDelta({wall:false},cell,-fx,0),0);
    assert.equal(groundAnchoredDelta(cell,{wall:false},fx,0),0);
}
// Phase two is radius-two, exact-ID, noncascading and conflict preserving.
{
    const {fillAdjacentWallHeights:fill}=require('./alttp_tile_height_worker.js');
    const cells=Array.from({length:9},()=>({...floor(),wall:true,tileId:1,straightAxes:1}));
    const result=()=>({heights:new Float64Array(9),assigned:new Uint8Array(9),conflicts:new Uint8Array(9)});
    let r=result();r.assigned[3]=1;r.heights[3]=16;
    let out=fill(3,3,cells,r);assert.equal(r.heights[4],16);assert.equal(out.filled[4],1);
    assert.equal(r.heights[5],16); // Direct distance-two donor, not a cascade.
    r=result();cells[3].authoredHeight=0;out=fill(3,3,cells,r);assert.equal(out.filled[4],1);assert.equal(r.heights[4],0);
    cells[5].authoredHeight=32;r=result();out=fill(3,3,cells,r);
    assert.equal(out.rejected[4],1);assert.equal(r.assigned[4],0);
    delete cells[3].authoredHeight;delete cells[5].authoredHeight;
    cells[4].diagonal=true;cells[4].facing=[1,-1];r=result();r.assigned[0]=1;r.heights[0]=48;
    out=fill(3,3,cells,r);assert.equal(out.filled[4],1);assert.equal(r.heights[4],48);
    cells[0].tileId=2;r=result();r.assigned[0]=1;out=fill(3,3,cells,r);assert.equal(out.filled[4],0);
    cells[0].tileId=1;r=result();r.assigned[0]=1;r.conflicts[0]=1;out=fill(3,3,cells,r);assert.equal(out.filled[4],0);
    cells[4].diagonal=false;cells[4].straightAxes=2;r=result();r.assigned[1]=1;r.heights[1]=-16;
    out=fill(3,3,cells,r);assert.equal(r.heights[4],-16);assert.equal(out.filled[4],1);
    cells[4].authoredHeight=7;r=result();r.assigned[1]=1;out=fill(3,3,cells,r);assert.equal(out.filled[4],0);
    delete cells[4].authoredHeight;cells[4].resolved=false;r=result();r.assigned[1]=1;out=fill(3,3,cells,r);assert.equal(out.filled[4],0);
}
{
    const {fillAdjacentWallHeights:fill}=require('./alttp_tile_height_worker.js');
    for(const [dx,dy,diagonal,straightAxes] of [[1,0,false,1],[0,1,false,2],[1,1,true,0],[1,-1,true,0]]){
        const n=7,center=3*n+3;
        const cells=Array.from({length:n*n},()=>({...floor(),wall:true,tileId:2,diagonal,straightAxes,facing:diagonal?[dy,-dx]:null}));
        cells[center].tileId=1;
        const donor=(3+2*dy)*n+3+2*dx;cells[donor].tileId=1;
        const make=()=>({heights:new Float64Array(n*n),assigned:new Uint8Array(n*n),conflicts:new Uint8Array(n*n)});
        let r=make();r.assigned[donor]=1;r.heights[donor]=24;
        let out=fill(n,n,cells,r);assert.equal(out.filled[center],1);assert.equal(r.heights[center],24);
        // A closer differing-ID tile doesn't block the alternating pattern.
        assert.equal(cells[(3+dy)*n+3+dx].tileId,2);
        const opposite=(3-dy)*n+3-dx;cells[opposite].tileId=1;
        r=make();r.assigned[donor]=r.assigned[opposite]=1;r.heights[donor]=24;r.heights[opposite]=16;
        out=fill(n,n,cells,r);assert.equal(out.rejected[center],1);assert.equal(r.assigned[center],0);
        cells[opposite].tileId=2;cells[donor].tileId=2;
        const far=(3+3*dy)*n+3+3*dx;cells[far].tileId=1;
        r=make();r.assigned[far]=1;r.heights[far]=48;
        out=fill(n,n,cells,r);assert.equal(out.filled[center],0); // No radius-three lookup or cascade.
    }
}
// Phase two must stay along the wall, using flipped semantic normals even at
// zero weight. Test both tangent directions and both forbidden slope directions.
for(const normal of ['south_east','north_west','north_east','south_west'])for(const flips of [0,1,2,3]){
    const annotation={role:'wall',normals:[normal]},facing=crossingFacing(annotation,flips);
    for(const [dx,dy] of [[1,1],[1,-1],[-1,1],[-1,-1]])for(const distance of [1,2]){
        const n=7,center=3*n+3,grid=new ArrayBuffer(n*n*8),view=new DataView(grid);
        const donor=(3+dy*distance)*n+3+dx*distance;
        for(const i of [center,donor]){view.setUint32(i*8,1,true);view.setUint8(i*8+7,flips);}
        view.setUint32(0,2,true);
        const r=calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:n,height:n},grid,
            tiles:[{annotation:{role:'unknown'}},{annotation,weight:0},{annotation:{role:'floor'}}],
            reference:{world:'light',x:0,y:0,height:0},
            authoredHeights:[{x:donor%n,y:Math.floor(donor/n),height:24}]});
        const tangent=dx*facing[0]+dy*facing[1]===0;
        assert.equal(r.assigned[center],Number(tangent),`${normal} flips=${flips} direction=${dx},${dy} distance=${distance}`);
        if(tangent)assert.equal(r.heights[center],24);
    }
}
// Authored placement heights reset incoming paths, not wall weights or geometry.
{
    // Disconnected diagonal artwork chain grows two cells per synchronous pass.
    // An authored donor is allowed without becoming a phase-one traversal seed.
    const n=12,grid=new ArrayBuffer(n*n*8),view=new DataView(grid);
    for(let i=0;i<n*n;i++)view.setUint32(i*8,1,true);
    for(let i=0;i<n;i++)view.setUint32((i*n+i)*8,2,true);
    view.setUint32((n-1)*8,0,true);
    const r=calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:n,height:n},grid,
        tiles:[{annotation:{role:'floor'}},{annotation:{role:'unknown'}},{annotation:{role:'wall',normals:['north_east']}}],
        reference:{world:'light',x:n-1,y:0,height:0},authoredHeights:[{x:0,y:0,height:32}]});
    assert.equal(r.stats.adjacentWallPasses,4);
    assert.equal(r.stats.adjacentWallFills,8);
    for(let i=1;i<=8;i++){assert.equal(r.assigned[i*n+i],1);assert.equal(r.heights[i*n+i],32);}
    assert.equal(r.assigned[9*n+9],0); // Fifth pass would be needed.
    assert.equal(r.assigned[0],0); // Authored donor is not a traversal seed.
}
{
    const cells = [floor(), {...floor(), authoredHeight:10}, floor(), floor()];
    let r = diagonalWalk(4,1,cells,[1,0,0,0],0);
    assert.deepEqual([...r.heights],[0,10,10,10]);
    assert.equal(r.conflicts[1],0);assert(r.authoredResets>0);
    cells[1].authoredHeight=0;
    r=diagonalWalk(4,1,cells,[1,0,0,0],7);
    assert.deepEqual([...r.heights],[7,0,0,0]);
    // Authored values override reference only at the same exact coordinate.
    r=diagonalWalk(4,1,cells,[0,1,0,0],7);
    assert.deepEqual([...r.heights],[0,0,0,0]);
    // Offsets beyond an unresolved tile are not independent seeds.
    cells[1].resolved=false;cells[3].authoredHeight=99;
    r=diagonalWalk(4,1,cells,[1,0,0,0],0);
    assert.equal(r.assigned[3],0);
    function calc(world, authoredHeights, nonuniformHeights=[]) {
        return calculateHeights({world,mode:'manual',bounds:{x0:20,y0:30,width:3,height:1},
            grid:new ArrayBuffer(3*8),tiles:[{annotation:{role:'floor'}}],
            reference:{world,x:20,y:30,height:0},authoredHeights,nonuniformHeights});
    }
    assert.deepEqual([...calc('dark',[{x:21,y:30,height:-4}]).heights],[0,-4,-4]);
    assert.deepEqual([...calc('light',[{x:22,y:30,height:0}]).heights],[0,0,0]);
    // Pixel detail never blocks or modifies scalar traversal, even for callers
    // still sending the former nonuniformHeights field.
    assert.deepEqual([...calc('light',[],[{x:21,y:30}]).heights],[0,0,0]);
    assert.equal(calc('light',[],[{x:21,y:30}]).assigned[2],1);
    assert.deepEqual([...calc('light',[{x:21,y:30,height:16}],[{x:21,y:30}]).heights],[0,16,16]);
    // Multiple disagreeing arrivals at the authored tile all adopt its datum.
    const square=Array.from({length:9},floor);square[4].authoredHeight=20;
    r=diagonalWalk(3,3,square,[1,0,0,0,0,0,0,0,0],0);
    assert.equal(r.heights[4],20);assert.equal(r.conflicts[4],0);
    assert(r.acceptedArrivals[4]);assert(r.authoredResets>0);
    // Wall entry is replaced, but wall exit still contributes normally.
    const wall={...floor(),wall:true,north:2,east:0,weight:2,authoredHeight:30};
    r=diagonalWalk(1,3,[floor(),wall,floor()],[0,0,1],0);
    assert.deepEqual([...r.heights],[30,30,0]);
    r=diagonalWalk(1,3,[floor(),wall,floor()],[1,0,0],40);
    assert.deepEqual([...r.heights],[40,30,28]);
}
// Water remains ordinary floor when no wall is crossed.
{
    const grid=new ArrayBuffer(3*3*8);
    function calc(water){return calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:3,height:3},grid,
        tiles:[{annotation:{role:'floor',water},weight:1}],reference:{world:'light',x:1,y:1,height:4}});}
    const dry=calc(false),wet=calc(true);
    for(const key of ['heights','assigned','conflicts','processed','stopReasons'])assert.deepEqual(wet[key],dry[key]);
}
// A lower-side water crossing uses the placed facing's entry rise in either direction,
// regardless of the raw wall weight or the placement's flip.
for (const world of ['light','dark']) for (const algorithm of ['directional','ground-anchored','ground-anchored-walk']) {
    for (const [normal,flips,dx,dy,rise] of [['north',0,0,1,16],['north',2,0,-1,0],
        ['east',0,-1,0,0],['east',1,1,0,0],['north_east',0,-1,0,16],['north_east',1,1,0,16],
        ['north_east',2,-1,0,8],['north_east',3,1,0,8]]) {
        const width=dx?2:1,height=dy?2:1,wall=dx+dy>0?1:0,water=1-wall;
        const grid=new ArrayBuffer(16),view=new DataView(grid);
        view.setUint32(wall*8,1,true); view.setUint8(wall*8+7,flips);
        const input={world,algorithm,mode:'manual',grid,bounds:{x0:0,y0:0,width,height},
            tiles:[{annotation:{role:'floor',water:true}},{annotation:{role:'wall',normals:[normal]},weight:3}]};
        const r=calculateHeights({...input,reference:{world,x:water%width,y:Math.floor(water/width),height:-32}});
        assert.equal(r.heights[wall],-32+rise);
        if (dx===0 || !normal.includes('_')) {
            const reverse=calculateHeights({...input,reference:{world,x:wall%width,y:Math.floor(wall/width),height:-32+rise}});
            assert.equal(reverse.heights[water],-32);
        }
    }
}
// Preview traversal is independent of saved weights in both worlds, from
// either end, with dry contacts at the foot and directional wall pitches.
for (const world of ['light','dark']) for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
    for (const [normal,flips,low,rise] of [
        ['south',0,4,8],['south',2,0,16],['north',0,0,16],['north',2,4,8],
        ['east',0,4,16],['east',1,0,16],['west',0,0,16],['west',1,4,16]]) {
        const horizontal=normal==='east'||normal==='west',width=horizontal?5:1,height=horizontal?1:5;
        const grid=new ArrayBuffer(40),view=new DataView(grid);
        for(let i=1;i<=3;i++){view.setUint32(i*8,i,true);view.setUint8(i*8+7,flips);}
        const run=(weights,reverse=false)=>calculateHeights({world,algorithm,mode:'manual',grid,bounds:{x0:0,y0:0,width,height},
            tiles:[{annotation:{role:'floor'}},...weights.map(weight=>({placedId:'generic-test',annotation:{role:'wall',normals:[normal]},weight}))],
            reference:{world,x:(reverse?4-low:low)%width,y:Math.floor((reverse?4-low:low)/width),height:reverse?2*rise:0}});
        for (const weights of [[0,4,32],[16,0,1]]) for (const reverse of [false,true]) {
            const r=run(weights,reverse),step=low===0?1:-1;
            assert.deepEqual([0,1,2,3,4].map(j=>r.heights[low+j*step]),[0,0,rise,2*rise,2*rise]);
        }
    }
    const normal='east',grid=new ArrayBuffer(40),view=new DataView(grid);
    for(let i=1;i<=3;i++)view.setUint32(i*8,i,true);
    const pinned=calculateHeights({world,algorithm,mode:'manual',grid,bounds:{x0:0,y0:0,width:5,height:1},
        tiles:[{annotation:{role:'floor'}},...[4,8,4].map(weight=>({annotation:{role:'wall',normals:[normal]},weight}))],
        reference:{world,x:4,y:0,height:0},authoredHeights:[{x:2,y:0,height:25}]});
    assert.equal(pinned.heights[2],25);
}
// Published Light World controls are not physical offsets. Both passes use
// the fractional tile bases, including a reversible step onto the landing.
for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
    const foot='v1:4bpp:412326bd8a38e2e5', body='v1:4bpp:6bf486568c0399ca', cap='v1:4bpp:b5feff4c50e80514';
    const floor={placedId:'floor',annotation:{role:'floor'}};
    const wall=placedId=>({placedId,annotation:{role:'wall',normals:['north']}});
    const grid=new ArrayBuffer(5*8),view=new DataView(grid);
    [1,2,3].forEach((id,i)=>view.setUint32((i+1)*8,id,true));
    const northWallRamps=[[0,1,foot,0,0,64,0,null],[0,2,body,0,64,64,32,null],
        [0,3,cap,0,128,64,64,null],[0,4,'floor',0,192,0,64,null]];
    const input={world:'light',algorithm,mode:'manual',grid,tiles:[floor,wall(foot),wall(body),wall(cap)],
        bounds:{x0:0,y0:0,width:1,height:5},northWallRamps};
    const run=(y,height,more={})=>calculateHeights({...input,reference:{world:'light',x:0,y,height},...more});
    for (const [y,h] of [[0,0],[4,64]]) {
        const r=run(y,h);
        [0,0,64/3,128/3,64].forEach((value,i)=>assert(Math.abs(r.heights[i]-value)<1e-9));
        assert.equal(r.stats.conflictCount,0);
    }
    const pin=run(0,0,{authoredHeights:[{x:0,y:2,height:27}]});
    assert.equal(pin.heights[2],27,'a changed pin invalidates the published row');
    const wrongIdentity = northWallRamps.map((row,i)=>i===1 ? [0,2,cap,0,64,64,32,null] : row);
    assert.equal(run(0,0,{northWallRamps:wrongIdentity}).heights[2],16);
    const dark={world:'dark',reference:{world:'dark',x:0,y:0,height:0}};
    assert.deepEqual(run(0,0,dark).heights,run(0,0,{...dark,northWallRamps:[]}).heights);
    const mismatch=run(0,8);
    assert.equal(mismatch.heights[1],0);
    assert.equal(mismatch.conflicts[1],1,'publication does not hide an incompatible lower contact');
    const legacy=run(0,0,{algorithm:'directional'});
    assert.deepEqual(legacy.heights,run(0,0,{algorithm:'directional',northWallRamps:[]}).heights);

    // A published cap can join its landing vertically. Its exact thirds
    // must not leak sideways into an unpublished copy of the same artwork,
    // either through the walk or the nearby-wall fill.
    const clippedGrid=new ArrayBuffer(2*5*8), clippedView=new DataView(clippedGrid);
    for (let y=0; y<5; y++) {
        clippedView.setUint32(y*16,y>0 && y<4 ? y : 0,true);
        clippedView.setUint32(y*16+8,y===3 ? 3 : 4,true);
    }
    const clipped=run(0,0,{grid:clippedGrid,tiles:[...input.tiles,null],bounds:{x0:0,y0:0,width:2,height:5}});
    assert.equal(clipped.heights[6],128/3);
    assert.equal(clipped.heights[8],64);
    assert.equal(clipped.assigned[7],0);

    // At a published waterline ramp the foot is flush with the water, but
    // the same artwork without publication keeps the normal north entry.
    const waterFoot='v1:4bpp:2fd949479cbccda8';
    const waterGrid=grid.slice(0);
    new DataView(waterGrid).setUint8(7,2);
    const wetRamp={grid:waterGrid,
        tiles:[{placedId:'v1:4bpp:f27f1b88ca1911bf',annotation:{role:'floor',water:true}},wall(waterFoot),wall(body),wall(cap),floor],
        northWallRamps:[[0,1,waterFoot,0,-96,64,-32,-16],[0,2,body,0,-32,64,0,null],
            [0,3,cap,0,32,64,32,null],[0,4,'floor',0,96,0,32,null]],
        authoredHeights:[{x:0,y:1,height:-16}]};
    new DataView(waterGrid).setUint32(32,4,true);
    for (const [y,h] of [[0,-32],[4,32]]) {
        const r=run(y,h,wetRamp);
        assert.deepEqual(Array.from(r.heights),[-32,-32,-32/3,32/3,32]);
        assert.equal(r.stats.conflictCount,0);
    }
    const wetMismatch=run(0,-48,wetRamp);
    assert.equal(wetMismatch.heights[0],-48);
    assert.equal(wetMismatch.conflicts[1],1);
    const unpublished=run(0,-32,{...wetRamp,northWallRamps:[],authoredHeights:[]});
    assert.equal(unpublished.heights[1],-16);

    const shortGrid=new ArrayBuffer(4*8),shortView=new DataView(shortGrid);
    shortView.setUint32(8,1,true);shortView.setUint32(16,3,true);
    const short={grid:shortGrid,bounds:{x0:0,y0:0,width:1,height:4},
        northWallRamps:[[0,2,cap,0,0,-16,16,null]]};
    for (const [y,h] of [[0,0],[3,32]]) {
        const r=run(y,h,short);
        assert.deepEqual(Array.from(r.heights),[0,0,16,32]);
        assert.equal(r.stats.conflictCount,0);
    }

    // The matching wet profile puts the grass at the cap's base. Older
    // sidecars also label these caps as short ramps, but the dry rule would
    // introduce a spurious +16 crossing in each direction.
    const shortWaterGrid=shortGrid.slice(0);
    new DataView(shortWaterGrid).setUint8(7,3);
    for (const landingId of ['v1:4bpp:c6f437bf9945c543','v1:4bpp:e2feef1e682d8ac0']) {
        new DataView(shortWaterGrid).setUint32(24,4,true);
        const shortWater={...short,grid:shortWaterGrid,
            tiles:[wetRamp.tiles[0],wall(waterFoot),wall(body),wall(cap),{...floor,placedId:landingId}]};
        for (const northWallRamps of [short.northWallRamps,[]]) {
            for (const [y,h] of [[0,-32],[3,0]]) {
                const r=run(y,h,{...shortWater,northWallRamps});
                assert.deepEqual(Array.from(r.heights),[-32,-16,0,0]);
                assert.equal(r.stats.conflictCount,0);
            }
        }
        const disagreeing=run(0,-32,{...shortWater,authoredHeights:[{x:0,y:3,height:8}]});
        assert.equal(disagreeing.heights[3],8);
        assert.equal(disagreeing.conflicts[3],1);
    }
}
// A matched north rail rises 32 from the foot, even when approached from
// the pinned rail. Unrelated artwork in the trim slot keeps the normal pitch.
for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
    const grid=new ArrayBuffer(4*8), view=new DataView(grid);
    for (let i=0;i<4;i++) view.setUint32(i*8,i,true);
    const wall=(id,normal)=>({placedId:'v1:4bpp:'+id,annotation:{role:'wall',normals:[normal]}});
    const tiles=[{annotation:{role:'floor'}}, wall('412326bd8a38e2e5','north'),
        wall('30029981baa773cd','north'),wall('cf668c7525b21b47','south')];
    const input={world:'light',algorithm,mode:'manual',grid,tiles,
        bounds:{x0:0,y0:0,width:1,height:4},reference:{world:'light',x:0,y:2,height:96},
        authoredHeights:[{x:0,y:2,height:96}]};
    assert.equal(calculateHeights(input).heights[1],64);
    assert.equal(calculateHeights({...input,tiles:[...tiles.slice(0,3),wall('other','south')]}).heights[1],80);
}
// Doors and north-facing doorways keep their weight. Other doorways use the
// wall-plane rate for their placed facing, with the same traversal rules.
for(const normal of ['north','south','east','west'])for(const flips of [0,1,2,3]) {
    function doorRun(role,normals=[normal],weight=2) {
        const grid=new ArrayBuffer(5*5*8),view=new DataView(grid);
        view.setUint32(12*8,1,true);view.setUint8(12*8+7,flips);
        return calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:5,height:5},grid,
            tiles:[{annotation:{role:'floor'},weight:1},{annotation:{role,normals},weight}],
            reference:{world:'light',x:0,y:0,height:0}});
    }
    const wallWeight = normal==='east' || normal==='west' ? 8 : normal===(flips&2?'north':'south') ? 4 : 2;
    for(const role of ['door','doorway']) {
        const door=doorRun(role);
        const wall=doorRun('wall',[normal],role==='doorway'?wallWeight:2);
        for(const key of ['heights','assigned','conflicts','processed','stopReasons'])assert.deepEqual(door[key],wall[key]);
        for(const normals of [[],['north_east'],['north','east']]) {
            const unresolved=doorRun(role,normals);
            assert.equal(unresolved.assigned[12],0);
            assert(unresolved.stopReasons[12]&4);
            assert.equal(unresolved.stats.missingFacings,normals.length?0:1);
        }
    }
}
// A mixed two-tile run climbs and descends at the same rate through the
// doorway as through the wall, even with a zero saved doorway weight.
for (const world of ['light','dark']) for (const algorithm of ['directional','ground-anchored','ground-anchored-walk']) {
    for (const [normal,dx,dy,rise] of [['south',0,-1,8],['east',-1,0,16],['west',1,0,16]]) {
        const width=dx?4:1,height=dy?4:1,start=dx+dy<0?3:0,step=dx+dy;
        const grid=new ArrayBuffer(32),view=new DataView(grid);
        view.setUint32(8*(start+step),1,true);
        view.setUint32(8*(start+2*step),2,true);
        const expected=algorithm==='directional'?[0,rise,2*rise,2*rise]:[0,0,rise,rise];
        for (const reverse of [false,true]) {
            const ref=reverse?start+3*step:start;
            const r=calculateHeights({world,algorithm,mode:'manual',grid,bounds:{x0:0,y0:0,width,height},
                tiles:[{annotation:{role:'floor'}},{annotation:{role:'wall',normals:[normal]},weight:rise/2},
                    {annotation:{role:'doorway',normals:[normal]},weight:0}],
                reference:{world,x:ref%width,y:Math.floor(ref/width),height:reverse?expected[3]:0}});
            assert.deepEqual([0,1,2,3].map(j=>r.heights[start+j*step]),expected);
        }
    }
}
// Every edge is reversible, including floor/wall transitions, changing weights
// and opposing facings. Diagonal movement still uses the logical heading axis.
const edgeCells=[floor()];
for(const weight of [0,.5,1,2]) {
    for(const facing of [[1,1],[1,-1],[-1,1],[-1,-1]])edgeCells.push({...floor(),facing,weight});
    for(const [north,east] of [[1,0],[-1,0],[0,1],[0,-1]])edgeCells.push({...floor(),north:north*weight,east:east*weight,wall:true,weight});
}
for(const axis of ['north','east'])for(const sign of [1,-1]) {
    for(const source of edgeCells)for(const target of edgeCells) {
        assert.equal(traversalDelta(source,target,axis,sign)+traversalDelta(target,source,axis,-sign),0);
    }
}
// A 1/2/1 diagonal sequence has identical placement heights when the same
// crossing is reversed, for every logical axis and diagonal facing.
for(const axis of ['north','east'])for(const facing of [[1,1],[1,-1],[-1,1],[-1,-1]]) {
    const sign=(axis==='east' ? -facing[0] : facing[1]);
    const path=[floor(),...[1,2,1].map(weight=>({...floor(),facing,weight})),floor()];
    const up=[0],down=Array(5);down[4]=4;
    for(let i=1;i<5;i++)up[i]=up[i-1]+traversalDelta(path[i-1],path[i],axis,sign);
    for(let i=3;i>=0;i--)down[i]=down[i+1]+traversalDelta(path[i+1],path[i],axis,-sign);
    assert.deepEqual(up,[0,1,3,4,4]);assert.deepEqual(down,up);
}
// User's 1/2/1 cardinal wall produces identical placement heights from either
// end, in all orientations and after placement flips.
for(const normal of ['north','south','east','west'])for(const flips of [0,1,2,3])for(const world of ['light','dark']) {
    const horizontal=['east','west'].includes(normal),w=horizontal?5:1,h=horizontal?1:5;
    const grid=new ArrayBuffer(w*h*8),view=new DataView(grid);
    const tiles=[{annotation:{role:'floor'},weight:1},...[1,2,1].map(weight=>({annotation:{role:'wall',normals:[normal]},weight}))];
    for(let i=1;i<=3;i++){view.setUint32(i*8,i,true);view.setUint8(i*8+7,flips);}
    const positive=horizontal ? (normal==='west')!==(!!(flips&1)) : (normal==='north')!==(!!(flips&2));
    const low=positive?0:4,high=4-low;
    const scale=2;
    function calc(index,height){return calculateHeights({world,mode:'manual',bounds:{x0:0,y0:0,width:w,height:h},grid,tiles,
        reference:{world,x:horizontal?index:0,y:horizontal?0:index,height}});}
    const up=calc(low,-7),down=calc(high,-7+4*scale);
    const expected=[0,1,3,4,4].map(delta=>-7+delta*scale);
    assert.deepEqual([...up.heights],positive?expected:expected.reverse());
    assert.deepEqual(down.heights,up.heights);
    assert.equal(up.conflicts.some(Boolean),false);assert.equal(down.conflicts.some(Boolean),false);
}
// When a path reaches authored ground, use the saved height verbatim and
// continue from it with new-scale deltas. Explicit zero overrides count too.
for (const authored of [0, -16]) {
    const grid = new ArrayBuffer(5*8), view = new DataView(grid);
    view.setUint32(8, 1, true); view.setUint32(24, 2, true);
    const result = calculateHeights({world:'light',mode:'manual',bounds:{x0:40,y0:230,width:5,height:1},grid,
        tiles:[{annotation:{role:'floor'}}, {annotation:{role:'wall',normals:['west']}},
            {annotation:{role:'wall',normals:['east']},weight:4}],
        reference:{world:'light',x:40,y:230,height:3},authoredHeights:[{x:42,y:230,height:authored}]});
    assert.deepEqual([...result.heights],[3,19,authored,authored,authored-8]);
}
function run(w,h,ref,placements=[],world='light') {
    const grid=new ArrayBuffer(w*h*8), view=new DataView(grid);
    const tiles=[{annotation:{role:'floor'},weight:1}];
    for(const [x,y,normal,weight=1,flips=0] of placements) {
        tiles.push(normal===null ? null : {annotation:{role:'wall',normals:[normal]},weight});
        view.setUint32((y*w+x)*8,tiles.length-1,true);view.setUint8((y*w+x)*8+7,flips);
    }
    const bytes=Buffer.from(grid).toString('hex'), json=JSON.stringify(tiles);
    const result=calculateHeights({world,mode:'manual',bounds:{x0:107,y0:464,width:w,height:h},
        reference:{world,x:107+ref[0],y:464+ref[1],height:ref[2]??0},grid,tiles});
    assert.equal(Buffer.from(grid).toString('hex'),bytes);assert.equal(JSON.stringify(tiles),json);
    assert.equal(result.stats.computed+result.stats.missing,w*h);
    assert.equal([...result.assigned].reduce((a,b)=>a+b),result.stats.computed);
    assert(result.stats.expandedStates<=w*h*4);
    assert.equal(result.traceFormat,'incoming-neighbors-v1');
    for(let i=0;i<w*h;i++) {
        assert.equal(result.firstArrival[i] & result.acceptedArrivals[i],result.firstArrival[i]);
        assert.equal(!!result.conflictArrivals[i],!!result.conflicts[i]);
        for(const edge of heightArrivalEdges(result.firstArrival[i],result.acceptedArrivals[i],result.conflictArrivals[i])) {
            const x=i%w+edge.dx,y=Math.floor(i/w)+edge.dy;
            assert(x>=0&&x<w&&y>=0&&y<h);assert(result.assigned[y*w+x]);
        }
    }
    for(let i=0;i<w*h;i++)assert.equal(Number.isFinite(result.heights[i]),!!result.assigned[i]);
    return result;
}
// Symmetric destination checks: both signs on each crossing orientation.
const probes=Array.from({length:9},floor);
assert.deepEqual(eastwardSteps(3,3,probes,4),[[1,0]]);
for(const ne of [[-1,1],[1,-1]])for(const se of [[-1,-1],[1,1]]) {
    probes[2].facing=ne;probes[8].facing=se;
    assert.deepEqual(eastwardSteps(3,3,probes,4),[[1,-1],[1,1],[1,0]]);
}
probes[2].facing=[1,1];probes[8].facing=[1,-1];
assert.deepEqual(eastwardSteps(3,3,probes,4),[[1,0]]);
probes[4].facing=[-1,1];probes[5].facing=[-1,1];
assert.deepEqual(eastwardSteps(3,3,probes,4),[]); // No horizontal diagonal-to-diagonal.
probes[2].facing=[1,-1];probes[8].facing=[1,1];
assert.deepEqual(eastwardSteps(3,3,probes,4),[[1,-1],[1,1]]);
probes[5].facing=null;
assert.deepEqual(eastwardSteps(3,3,probes,4),[[1,-1],[1,1],[1,0]]);
assert.deepEqual(eastwardSteps(3,3,probes,5),[[1,0]]); // Caller handles boundary.
const westProbes=Array.from({length:9},floor);
assert.deepEqual(westwardSteps(3,3,westProbes,4),[[-1,0]]);
for(const nw of [[1,1],[-1,-1]])for(const sw of [[1,-1],[-1,1]]) {
    westProbes[0].facing=nw;westProbes[6].facing=sw;
    assert.deepEqual(westwardSteps(3,3,westProbes,4),[[-1,-1],[-1,1],[-1,0]]);
}
westProbes[4].facing=[1,1];westProbes[3].facing=[1,1];
assert.deepEqual(westwardSteps(3,3,westProbes,4),[[-1,-1],[-1,1]]);
westProbes[0].facing=[1,-1];westProbes[6].facing=[1,1];
assert.deepEqual(westwardSteps(3,3,westProbes,4),[]);
westProbes[3].facing=null;
assert.deepEqual(westwardSteps(3,3,westProbes,4),[[-1,0]]);
assert.deepEqual(westwardSteps(3,3,westProbes,3),[[-1,0]]); // Left boundary, no wrap.
assert.deepEqual(crossingFacing({role:'wall',normals:['south_east']},3),[-1,-1]);
assert.equal(crossingFacing({role:'wall',normals:['north','east']}),null);

// Isolated corridors test exact crossing sums without unrelated shorter routes
// claiming the same coordinates first under the new breadth-first propagation.
function corridor(w,h,ref,entries) {
    const cells=Array.from({length:w*h},()=>({...floor(),resolved:false}));
    const anchors=new Uint8Array(w*h);anchors[ref[1]*w+ref[0]]=1;
    for(const [x,y,facing,weight=0] of entries)cells[y*w+x]={...floor(),facing,weight};
    return diagonalWalk(w,h,cells,anchors);
}
const crossing=corridor(6,5,[0,1],[[0,1,null],[1,1,[-1,-1],1],
    [2,2,[-1,-1],2],[3,3,[-1,-1],1],[4,3,null],[5,3,null]]);
assert.equal(crossing.heights[1*6+1],1);
assert.equal(crossing.heights[2*6+2],3);
assert.equal(crossing.heights[3*6+3],4);
assert.equal(crossing.heights[3*6+5],4);
assert.equal(crossing.firstArrival[2*6+2],128); // Actual source NW, not logical W.
assert.equal(crossing.firstArrival[1*6+1],64); // Actual source W.
assert.deepEqual(heightArrivalEdges(128,128|64,16),[
    {dx:0,dy:1,kind:'conflict'},{dx:-1,dy:0,kind:'agree'},
    {dx:-1,dy:-1,kind:'first'}]);
assert.equal(heightArrivalLabels(128|64),'W/NW');
assert.deepEqual(heightArrivalEdges(0,0,0),[]);
assert.equal(heightArrivalLabels(0),'none');
for(const [facing,dy,rise] of [[[-1,1],-1,1],[[1,-1],-1,-1],
    [[-1,-1],1,1],[[1,1],1,-1]]) {
    const y=2;
    const r=corridor(5,5,[0,y],[[0,y,null],[1,y,facing,.5],[2,y+dy,facing,1],[3,y+dy,null]]);
    assert.equal(r.heights[y*5+1],rise>0 ? .5 : 0);
    assert.equal(r.heights[(y+dy)*5+2],rise>0 ? 1.5 : -.5);
    assert.equal(r.heights[(y+dy)*5+3],rise*1.5);
}
// Westward climbs on entry and descends on exit, including the final floor step.
for(const facing of [[1,1],[1,-1],[-1,1],[-1,-1]]) {
    const dy=-facing[0]*facing[1],rise=facing[0];
    const r=corridor(5,5,[4,2],[[4,2,null],[3,2,facing,.5],
        [2,2+dy,facing,1],[1,2+dy,null],[0,2+dy,null]]);
    assert.equal(r.heights[2*5+3],rise>0 ? .5 : 0);
    assert.equal(r.heights[(2+dy)*5+2],rise>0 ? 1.5 : -.5);
    assert.equal(r.heights[(2+dy)*5+1],rise*1.5);
    assert.equal(r.heights[(2+dy)*5],rise*1.5);
}
// From floor, branch to NW and SW diagonal candidates AND directly west.
// This includes the reported (15,475)->(14,474) SE-facing destination shape.
for(const [nw,sw] of [[[1,1],[1,-1]],[[-1,-1],[-1,1]]]) {
    const r=corridor(3,3,[2,1],[[2,1,null],[1,0,nw,1],[1,2,sw,.5],[1,1,null]]);
    for(const [x,y,expected] of [[1,0,Math.max(0,nw[0])],[1,2,Math.max(0,sw[0]*.5)],[1,1,0]]) {
        const i=y*3+x;
        assert.equal(r.heights[i],expected);
        assert(r.processed[i]&8);
    }
    assert.equal(r.firstArrival[1],8); // Actual source SE for NW candidate.
    assert.equal(r.firstArrival[7],2); // Actual source NE for SW candidate.
}
// Cardinal E/W walls use the same destination convention; N/S-facing walls
// have no horizontal contribution. Placement flips still transform facing.
for(const [normal,rise] of [['east',1],['west',-1],['north',0],['south',0]]) {
    for(const flips of [0,1]) {
        const expected=rise===0 ? 0 : rise*(flips ? -1 : 1);
        const west=run(3,1,[2,0],[[1,0,normal,.5,flips]]);
        const east=run(3,1,[0,0],[[1,0,normal,.5,flips]]);
        assert.equal(west.heights[1],Math.max(0,expected));
        assert.equal(west.heights[0],expected);
        assert.equal(east.heights[1],Math.max(0,-expected));
        assert.equal(east.heights[2],expected===0 ? 0 : -expected);
    }
}
// Local (17,472) shape: westward and northward arrivals from zero floor now
// agree at the weight-.5 SE wall; no perpendicular turn at that wall.
const corner=run(3,3,[2,2],[[1,1,'south_east',.5]]);
assert.equal(corner.heights[4],1);
assert.equal(corner.conflicts[4],0);
assert(corner.acceptedArrivals[4]&4); // From E.
// Earlier diagonal assignment can now suppress the optional perpendicular
// launch from S. Verify that entry independently of wavefront arrival order.
const fromSouth=corridor(3,3,[1,2],[[1,2,null],[1,1,[1,1],.5]]);
assert.equal(fromSouth.heights[4],.5);
assert(fromSouth.acceptedArrivals[4]&16);
// Northward source-facing crossing still applies through propagation.
for(const [facing,dx,rise] of [[[-1,1],1,1],[[-1,-1],-1,-1],
    [[1,1],-1,1],[[1,-1],1,-1]]) {
    const r=corridor(7,5,[3,4],[[3,4,null],[3,3,facing,1],
        [3+dx,2,facing,2],[3+2*dx,1,facing,1]]);
    assert.equal(r.heights[3*7+3],rise>0 ? 1 : 0);
    assert.equal(r.heights[2*7+3+dx],rise>0 ? 3 : -1);
    assert.equal(r.heights[7+3+2*dx],rise>0 ? 4 : -3);
}
// N/S climb on entry and descend on exit, including unequal successive diagonal
// walls and exits to floor. Exercise all diagonal facings in both directions.
for(const sign of [1,-1])for(const facing of [[1,1],[1,-1],[-1,1],[-1,-1]]) {
    const dx=-sign*facing[0]*facing[1],dy=-sign,y=sign>0?4:0,rise=sign*facing[1];
    const r=corridor(9,5,[4,y],[[4,y,null],[4,y+dy,facing,.5],
        [4+dx,y+2*dy,facing,2],[4+2*dx,y+3*dy,null],[4+2*dx,y+4*dy,null]]);
    assert.equal(r.heights[(y+dy)*9+4],rise>0 ? .5 : 0);
    assert.equal(r.heights[(y+2*dy)*9+4+dx],rise>0 ? 2.5 : -.5);
    assert.equal(r.heights[(y+3*dy)*9+4+2*dx],rise*2.5);
    assert.equal(r.heights[(y+4*dy)*9+4+2*dx],rise*2.5);
}
// Verify destination entry with real placement flips in both vertical directions.
for(const normal of ['north_east','north_west','south_east','south_west']) {
    for(const flips of [0,1,2,3])for(const sign of [1,-1]) {
        const facing=crossingFacing({role:'wall',normals:[normal]},flips);
        const r=run(3,3,[1,sign>0?2:0],[[1,1,normal,.5,flips]]);
        assert.equal(r.heights[4],Math.max(0,sign*facing[1]));
    }
}
// Cardinal faces apply the scaled saved weight once in either direction,
// including after vertical placement flips.
// Neither direction charges the wall a second time when leaving it.
for(const [normal,northDelta] of [['north',-1],['south',1],['east',0],['west',0]]) {
    for(const sign of [1,-1])for(const weight of [.5,1,2])for(const flips of [0,2]) {
        const r=run(1,3,[0,sign>0?2:0],[[0,1,normal,weight,flips]]);
        const expected=northDelta===0?0:sign*northDelta*weight*2*(flips ? -1 : 1);
        assert.equal(r.heights[1],Math.max(0,expected));
        assert.equal(r.heights[sign>0?0:2],expected);
    }
}
// (47,502) local shape: flipped NE (=NW) wall agrees for incoming NW/W/N.
const southCorner=run(3,3,[0,0],[[1,1,'north_east',1,1]]);
assert.equal(southCorner.heights[4],2);
assert.equal(southCorner.conflicts[4],0);
// Adjacent cardinal north wall is still reachable from floor, but direct entry
// from the diagonal corner is now intentionally blocked.
const cardinalCorner=run(4,3,[0,0],[[1,1,'north_east',1,1],[2,1,'north',1]]);
assert.equal(cardinalCorner.heights[6],2);
assert.equal(cardinalCorner.conflicts[6],0);
assert.equal(cardinalCorner.acceptedArrivals[6]&64,0);
assert(cardinalCorner.stopReasons[5]&32);
// Check southward entry separately: optional perpendicular launches may skip
// an already assigned target in the combined scene above.
const cardinalCells=Array.from({length:9},()=>({...floor(),resolved:false}));
cardinalCells[1]=floor();
cardinalCells[4]={...floor(),north:-1};
const cardinalAnchors=new Uint8Array(9);cardinalAnchors[1]=1;
const cardinalEntry=diagonalWalk(3,3,cardinalCells,cardinalAnchors);
assert.equal(cardinalEntry.heights[4],1);
assert(cardinalEntry.acceptedArrivals[4]&1);
const cornerCells=Array.from({length:9},()=>({...floor(),resolved:false}));
for(const i of [0,1,3])cornerCells[i]=floor();
cornerCells[4]={...floor(),facing:[-1,-1],weight:1};
const threeArrivals=diagonalWalk(3,3,cornerCells,Uint8Array.from([1,1,0,1,0,0,0,0,0]));
assert.equal(threeArrivals.heights[4],1);
assert.equal(threeArrivals.conflicts[4],0);
assert.equal(threeArrivals.acceptedArrivals[4]&(128|64|1),128|64|1);
// A diagonal wall continues only the incoming logical heading, never launches
// perpendicular turns. Cover E/W/N/S, including the (17,472)->(16,471) return
// loop shape: westward SE walls must not spawn a southward step back to entry.
for (const {ref, walls, heading, exit, onward, branch} of [
    {ref:[4,4],walls:[[3,4],[2,3]],heading:8,exit:[1,3],onward:[0,3],branch:[1,2]},
    {ref:[0,0],walls:[[1,0],[2,1]],heading:4,exit:[3,1],onward:[4,1],branch:[3,2]},
    {ref:[3,4],walls:[[3,3],[2,2]],heading:1,exit:[1,1],onward:[1,0],branch:[0,1]},
    {ref:[0,0],walls:[[0,1],[1,2]],heading:2,exit:[2,3],onward:[2,4],branch:[3,3]}
]) {
    const entries=[ [...ref,null], ...walls.map(p=>[...p,[1,1],0]) ];
    const locked=corridor(5,5,ref,entries);
    for(const [x,y] of walls) {
        assert.equal(locked.assigned[y*5+x],1);
        assert.equal(locked.processed[y*5+x],heading,'diagonal wall launched a perpendicular traversal');
    }
    assert.equal(locked.conflicts.some(Boolean),false);
    const resumed=corridor(5,5,ref,[...entries,[...exit,null],[...onward,null],[...branch,null]]);
    for(const [x,y] of [exit,onward,branch]) assert.equal(resumed.assigned[y*5+x],1,
        'cardinal continuation and perpendicular propagation must resume after the diagonal');
}
// Stop cardinal/diagonal boundaries before assignment in either direction and
// every logical heading, including zero-weight walls and wall corners.
for(const [dx,dy,heading] of [[1,0,4],[-1,0,8],[0,-1,1],[0,1,2]]) {
    for(const sourceDiagonal of [false,true])for(const role of ['wall','wall_corner'])for(const weight of [0,1]) {
        const w=7,grid=new ArrayBuffer(w*w*8),view=new DataView(grid),tiles=[null];
        const start=[3-2*dx,3-2*dy];
        // NE makes both vertical source detours point right. Horizontal target
        // selection also accepts the reciprocal NE crossing at this offset.
        const sx=start[0]+dx,sy=start[1]+dy;
        const tx=sx+dx+(dy&&sourceDiagonal ? -dy : 0);
        const ty=sy+dy+(dx ? (sourceDiagonal ? 0 : -dx) : 0);
        function put(x,y,annotation){tiles.push({annotation,weight});view.setUint32((y*w+x)*8,tiles.length-1,true);}
        put(...start,{role:'floor'});
        const cardinal=dx ? 'east' : 'north';
        put(sx,sy,{role,normals:[sourceDiagonal?'north_east':cardinal]});
        put(tx,ty,{role,normals:[sourceDiagonal?cardinal:'north_east']});
        const out=calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:w,height:w},grid,tiles,
            reference:{world:'light',x:start[0],y:start[1],height:0}});
        const source=sy*w+sx,target=ty*w+tx;
        assert(out.processed[source]&heading);
        assert(out.stopReasons[source]&32,'wall-type transition must record its stop at source');
        assert.equal(out.assigned[target],0);
        assert.equal(out.acceptedArrivals[target]|out.conflictArrivals[target]|out.firstArrival[target],0);
        assert.equal(out.conflicts[target],0);
        assert(out.stats.stops.wallTypeBoundary>0);
    }
}
// Crossing any wall must not launch a perpendicular heading. Test cardinal
// cross-wall entry, parallel travel, mixed-axis corners and zero weights; after
// exiting onto floor, perpendicular propagation must resume.
for(const [dx,dy,heading] of [[1,0,4],[-1,0,8],[0,-1,1],[0,1,2]]) {
    for(const normals of [['north'],['south'],['east'],['west'],['north','east']]) {
        for(const weight of [0,1]) {
            const w=7,grid=new ArrayBuffer(w*w*8),view=new DataView(grid),tiles=[null];
            const start=[3-2*dx,3-2*dy],px=-dy,py=dx;
            function put(k,side,annotation) {
                const i=(start[1]+k*dy+side*py)*w+start[0]+k*dx+side*px;
                tiles.push({annotation,weight});view.setUint32(i*8,tiles.length-1,true);return i;
            }
            put(0,0,{role:'floor'});
            const wall=put(1,0,{role:normals.length>1?'wall_corner':'wall',normals});
            const side=put(1,1,{role:'floor'});
            const exit=put(2,0,{role:'floor'}),branch=put(2,-1,{role:'floor'});
            const out=calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:w,height:w},
                reference:{world:'light',x:start[0],y:start[1],height:0},grid,tiles});
            assert.equal(out.processed[wall],heading,'wall must not launch perpendicular headings');
            assert.equal(out.assigned[side],0,'side floor must not be reached by turning on a wall');
            assert.equal(out.assigned[exit],1);
            assert.equal(out.assigned[branch],1,'turning must resume on floor');
        }
    }
}
// Parallel cardinal wall travel is straight-only in all four directions, even
// at weight zero. Nearby matching diagonal destinations must not be checked.
for(const [dx,dy,normals] of [[1,0,['north','south']],[-1,0,['north','south']],
    [0,-1,['east','west']],[0,1,['east','west']]]) {
    for(const normal of normals)for(const weight of [0,1])for(const flips of [0,3]) {
        function parallelCase(withExit) {
            const w=7,grid=new ArrayBuffer(w*w*8),view=new DataView(grid);
            const tiles=[null];
            const start=[3-2*dx,3-2*dy],px=-dy,py=dx;
            function put(k,side,annotation) {
                const x=start[0]+k*dx+side*px,y=start[1]+k*dy+side*py;
                tiles.push({annotation,weight});
                view.setUint32((y*w+x)*8,tiles.length-1,true);
                view.setUint8((y*w+x)*8+7,flips);
                return y*w+x;
            }
            put(0,0,{role:'floor'});
            const wall1=put(1,0,{role:'wall',normals:[normal]});
            const wall2=put(2,0,{role:'wall',normals:[normal]});
            // Matching diagonal candidates alongside the second wall; floor
            // neighbors also catch accidental perpendicular launches.
            const side1=put(1,1,{role:'floor'});
            const side2=put(2,-1,dx ? {role:'wall',normals:[dx>0?'north_east':'south_east']} : {role:'floor'});
            let exit,branch;
            if(withExit) {
                exit=put(3,0,{role:'floor'});
                branch=put(3,1,{role:'floor'});
            }
            const result=calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:w,height:w},
                reference:{world:'light',x:start[0],y:start[1],height:0},tiles,grid});
            const heading=dx ? (dx>0?4:8) : (dy<0?1:2);
            assert.equal(result.processed[wall1],heading);
            assert.equal(result.processed[wall2],heading);
            if(!withExit) {
                assert.equal(result.assigned[side1],0);
                assert.equal(result.assigned[side2],0);
            } else {
                assert.equal(result.assigned[exit],1);
                assert.equal(result.assigned[branch],1,'branching must resume after leaving parallel walls');
            }
        }
        parallelCase(false);parallelCase(true);
    }
}
// Unknown obstruction on the initial column must not leave all rows beyond it
// unset: perpendicular paths go around it using real zero-delta floor steps.
const around=run(7,7,[3,6],[[3,3,null]]);
assert.equal(around.stats.computed,48);assert.equal(around.stats.missing,1);
assert.equal(around.assigned[3*7+3],0);assert(around.stopReasons[3*7+3]&4);
assert.equal(around.heights[0],0);assert.equal(around.heights[3],0);
assert.equal(around.stats.conflictCount,0);
assert.equal(around.acceptedArrivals[3*7+3],0); // Blocked targets have no arrival arrows.
// N/S detour around an obstruction in the same row, not only horizontal paths.
const aroundHorizontal=run(7,7,[0,3],[[3,3,null]]);
assert.equal(aroundHorizontal.stats.computed,48);
assert.equal(aroundHorizontal.heights[3*7+6],0);
// An entire unresolved barrier really blocks propagation. No backfilling.
const barrier=run(7,7,[0,3],Array.from({length:7},(_,y)=>[3,y,null]));
assert.equal(barrier.stats.computed,21);assert.equal(barrier.stats.missing,28);
assert(Number.isNaN(barrier.heights[3*7+6]));
const flat=run(6,5,[2,2,7]);assert.equal(flat.stats.missing,0);
assert.equal(flat.firstArrival[2*6+2],0); // Reference has no invented parent edge.
assert.deepEqual([...flat.heights],Array(30).fill(7));assert.equal(flat.stats.conflictCount,0);
// Arrival order changes with the wavefront; competing routes stay explicit,
// never smoothed or overwritten. Both worlds run identical compact inputs.
const scene=[[1,1,'north_west',1],[2,2,'north_west',2],[3,3,'north_west',1]];
const light=run(7,6,[0,5],scene),dark=run(7,6,[0,5],scene,'dark');
assert.deepEqual(light.heights,dark.heights);assert.deepEqual(light.conflicts,dark.conflicts);
assert(light.stats.conflictCount>0);assert(light.stopReasons.some(b=>b&8));
// Independently exercise repeated-heading stopping without depending on turns
// at diagonal walls in the mixed scene above.
const repeated=diagonalWalk(3,1,Array.from({length:3},floor),Uint8Array.from([1,1,1]));
assert(repeated.stops.repeated>0);
assert.deepEqual(light.heights,run(7,6,[0,5],scene).heights); // Deterministic.
assert.deepEqual(heightPreviewColor(NaN,0,0,0,4,0,0),[70,0,90,255]);
assert.deepEqual(heightPreviewColor(NaN,0,0,0,4,1,0),[255,0,220,255]);
assert.deepEqual(heightPreviewColor(0,1,0,0,4,0,0),[0,0,0,255]);
assert.deepEqual(heightPreviewColor(4,1,1,0,4,0,0),[255,145,0,255]);
// A stepped foot and mixed ramp IDs must form one plane, not independent
// directional chains. Exercise mirrored placements and both overworld modes.
{
    const width=5,height=5,bounds={x0:0,y0:0,width,height};
    const tiles=[{annotation:{role:'floor'}},
        {placedId:'v1:4bpp:f448b79fc3a7048e',annotation:{role:'wall',normals:['south_east']},weight:4},
        {placedId:'v1:4bpp:64daa9c9f0e46711',annotation:{role:'wall',normals:['south_east']},weight:8},
        {placedId:'v1:4bpp:2e33ab61cc3dd0b6',annotation:{role:'wall',normals:['south_east']},weight:8}];
    const face=[[1,3,1,0],[1,2,2,8],[2,3,3,8],[2,2,2,16],[2,4,1,0],[3,4,3,8]];
    for(const world of ['light','dark']) for(const flip of [0,1]) {
        const mx=x=>flip?x:width-1-x;
        const grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
        for(const [x,y,id] of face){const at=(y*width+mx(x))*8;view.setUint32(at,id,true);view.setUint8(at+7,flip);}
        const reference={world,x:mx(1),y:4,height:32};
        const input={world,mode:'manual',bounds,grid,tiles,reference};
        const baseline=calculateHeights(input),algorithm='ground-anchored';
        assert.equal(baseline.heights[3*width+mx(1)],40);
        const fit=calculateHeights({...input,algorithm});
        assert.equal(fit.stats.faceFit.solvedTiles,face.length);
        for(const [x,y,,relative] of face) {
            const i=y*width+mx(x);
            assert.equal(fit.heights[i],32+relative);assert.equal(fit.faceStatus[i],1);
            assert.equal(fit.firstArrival[i],0);
        }
        // A conflicting pin farther along the face must not erase earlier
        // floor-to-wall NE arrivals or their assigned heights.
        const authoredHeights=[{x:mx(3),y:4,height:0}];
        const pinned={...input,authoredHeights};
        const disagree=calculateHeights({...pinned,algorithm});
        assert.equal(disagree.stats.faceFit.disagreementFaces,1);
        const target=3*width+mx(2);
        assert.equal(disagree.assigned[target],1);
        assert(disagree.acceptedArrivals[target] & (flip ? 32 : 8)); // diagonal arrival from lower ground
        assert.equal(disagree.faceStatus[2*width+mx(1)],3);
        const withoutGround={...input,reference:{world,x:mx(1),y:3,height:32}};
        const noContact=calculateHeights({...withoutGround,algorithm});
        assert.equal(noContact.stats.faceFit.noGroundFaces,1);
        assert.equal(noContact.faceStatus[2*width+mx(1)],2);
        // Unsolved preview faces retain their generic-walk arrivals rather
        // than reverting to the separate weight-based directional algorithm.
    }
    assert.throws(()=>calculateHeights({world:'light',algorithm:'not-an-algorithm'}),/Invalid height algorithm/);
}
// A southeast end piece can join a foot through a diagonal-only contact.
// Neither the cardinal wall nor a diagonal-only floor contact is an anchor.
{
    const width=5,height=5, grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
    const ramp={role:'wall',normals:['south_east']};
    const tiles=[{annotation:{role:'floor'}},
        {placedId:'v1:4bpp:f448b79fc3a7048e',annotation:ramp,weight:4},
        {placedId:'v1:4bpp:08d637f997c398c7',annotation:ramp},
        {annotation:{role:'wall',normals:['south']}},null];
    const at=(x,y)=>y*width+x;
    for(const [x,y,id] of [[3,3,1],[2,2,2],[2,1,2],[1,2,3]])view.setUint32(8*at(x,y),id,true);
    const input={world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:3,y:4,height:0}};
    const result=calculateHeights({...input,algorithm:'ground-anchored'});
    assert.deepEqual([at(3,3),at(2,2),at(2,1)].map(i=>result.heights[i]),[0,16,24]);
    assert.equal(result.stats.faceFit.solvedTiles,3);
    assert.equal(result.faceStatus[at(1,2)],0);
    // Corner-only floor contact cannot set the datum, even if it's the seed.
    for (const [x,y] of [[3,4],[4,3]]) view.setUint32(8*at(x,y),4,true);
    const cornerOnly=calculateHeights({...input,algorithm:'ground-anchored',reference:{world:'light',x:4,y:4,height:3}});
    assert.equal(cornerOnly.faceStatus[at(2,2)],2);
}
// Ground-anchored preview reproduces the five authored tiers even when
// adjacent columns use different artwork and directional weights.
{
    const rows=[['7bcdc9d5b7243306','7e4ed6121945fb1d'],['dfeb451b1999a076','2e8256ffe7c20016'],
        ['83925106af5bba01','efcff172dbcd3719'],['2603a210d0b621ac','f061aa03f7444669'],
        ['2efc39498638ed87','2efc39498638ed87']];
    const width=2,height=7,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=[{annotation:{role:'floor'}}];
    const at=(x,y)=>y*width+x;
    rows.forEach((ids,row)=>ids.forEach((id,x)=>{
        const o=8*at(x,5-row);
        view.setUint32(o,tiles.length,true);
        view.setUint8(o+7,row===4?x:0);
        tiles.push({placedId:'v1:4bpp:'+id,annotation:{role:'wall',normals:['south']},
            weight:[[8,8],[4,8],[4,4],[4,4],[2,2]][row][x]});
    }));
    const input={world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:1,y:6,height:0},authoredHeights:[]};
    const algorithm='ground-anchored';
    const baseline=calculateHeights(input),preview=calculateHeights({...input,algorithm});
    assert.equal(preview.stats.algorithm,algorithm);
    assert.equal(preview.stats.faceFit.solvedTiles,10);
    assert.equal(baseline.heights[at(1,5)],16);
    for(let row=0;row<5;row++)for(let x=0;x<2;x++) {
        assert.equal(preview.heights[at(x,5-row)],8*row);
        assert.equal(preview.faceStatus[at(x,5-row)],1);
    }
    assert.equal(preview.heights[at(1,0)],32); // Generic baseline, not weighted directional.
    // The dry crest rim shares the crest's base, but is not a flood-fill
    // seed for unrelated ground on the inland side.
    view.setUint32(8*at(1,0),tiles.length,true);
    tiles.push({placedId:'v1:4bpp:333c379178286bd3',annotation:{role:'floor'}});
    const rim=calculateHeights({...input,algorithm});
    assert.equal(rim.heights[at(1,0)],32);
    assert.equal(rim.heights[at(0,0)],preview.heights[at(0,0)]);
    const rimPin=calculateHeights({...input,algorithm,authoredHeights:[{x:1,y:0,height:48}]});
    assert.equal(rimPin.heights[at(1,0)],48);
    view.setUint32(8*at(1,0),tiles.length,true);
    tiles.push({placedId:'v1:4bpp:e2feef1e682d8ac0',annotation:{role:'floor'}});
    const plateau=calculateHeights({...input,algorithm});
    assert.notEqual(baseline.heights[at(1,0)],32);
    assert.equal(plateau.heights[at(1,0)],32);
    assert.equal(plateau.heights[at(0,0)],32); // Same floor, beyond the immediate contact.
    const pin={x:1,y:0,height:48};
    const disagreement=calculateHeights({...input,algorithm,authoredHeights:[pin]});
    const directional=calculateHeights({...input,authoredHeights:[pin]});
    assert.equal(disagreement.heights[at(0,0)],directional.heights[at(0,0)]);
    assert.equal(disagreement.heights[at(1,0)],48);
    assert.equal(disagreement.heights[at(1,1)],32);
    view.setUint32(8*at(1,1),0,true); // An incomplete run is not a match.
    const incomplete=calculateHeights({...input,algorithm});
    assert.equal(incomplete.faceStatus[at(1,5)],0);
    assert.equal(incomplete.stats.faceFit.solvedTiles,5);
}
// Either diagonal rim flip can fit through its exact cap/body arrangement.
// A rim of unrelated artwork or a different flip is not adjusted.
for (const flip of [0,1]) {
    const width=6,height=3,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+(flip ? width-1-x : x);
    const wall={role:'wall',normals:['south_east']};
    const tiles=[{annotation:{role:'floor'}},
        {placedId:'v1:4bpp:6231ed813d9645ff',annotation:{role:'floor'}},
        {placedId:flip ? 'v1:4bpp:e72874d8f7f650dd' : 'v1:4bpp:4f671d5585dfd329',
            annotation:{role:'wall',normals:[flip ? 'south_west' : 'south_east']}},
        ...['810e488de1dc27cb','80431d942160a300','e015e2b9b61ccc83','f448b79fc3a7048e'].map(id=>
            ({placedId:'v1:4bpp:'+id,annotation:wall,weight:8}))];
    for(const [x,y,id,f] of [[0,0,1,1-flip],[1,0,2,0],[2,0,3,flip],[3,0,4,flip],[4,0,5,flip],[4,1,6,flip]]) {
        view.setUint32(8*at(x,y),id,true);
        view.setUint8(8*at(x,y)+7,f);
    }
    const input={world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:flip?0:5,y:1,height:0}};
    const r=calculateHeights({...input,algorithm:'ground-anchored'});
    assert.equal(r.heights[at(2,0)],24);
    assert.equal(r.heights[at(0,0)],32);
    view.setUint8(8*at(0,0)+7,flip);
    assert.notEqual(calculateHeights({...input,algorithm:'ground-anchored'}).heights[at(0,0)],32);
    // A matching dry border can join the same crest without a separate
    // plateau fit. The dry cap joins its own body, not a directional arrival.
    tiles[1].placedId='v1:4bpp:9c9b80f3ad126755';
    view.setUint8(8*at(0,0)+7,1-flip);
    const hybrid={...input,algorithm:'ground-anchored-walk'};
    const dry=calculateHeights(hybrid);
    assert.equal(dry.faceStatus[at(1,0)],1);
    assert.equal(dry.heights[at(1,0)],32);
    assert.equal(dry.heights[at(0,0)],32);
    assert.ok(dry.stats.fittedWalk.contacts>0);
    const raised=calculateHeights({...hybrid,reference:{...hybrid.reference,height:64}});
    assert.equal(raised.faceStatus[at(1,0)],1);
    assert.equal(raised.heights[at(1,0)],96);
    assert.equal(raised.heights[at(0,0)],96);
    const pinned=calculateHeights({...hybrid,authoredHeights:[{x:at(0,0),y:0,height:40}]});
    assert.equal(pinned.faceStatus[at(1,0)],0);
    assert.equal(pinned.heights[at(0,0)],40);
    view.setUint8(8*at(0,0)+7,flip);
    assert.equal(calculateHeights(hybrid).faceStatus[at(1,0)],0);
    // The rim also occurs on dry faces below the world datum. Its exact
    // contact with a fitted dry body gives the same relative rise.
    tiles[1].placedId='v1:4bpp:6231ed813d9645ff';
    view.setUint8(8*at(0,0)+7,1-flip);
    const lowInput={...hybrid,reference:{...hybrid.reference,height:-64}};
    const low=calculateHeights(lowInput);
    assert.equal(low.faceStatus[at(1,0)],1);
    assert.equal(low.heights[at(2,0)],-40);
    assert.equal(low.heights[at(1,0)],-32);
    assert.equal(low.heights[at(0,0)],-32);
    assert.ok(low.stats.fittedWalk.contacts>0);
    const lowPinned=calculateHeights({...lowInput,authoredHeights:[{x:at(0,0),y:0,height:-24}]});
    assert.equal(lowPinned.faceStatus[at(1,0)],0);
    assert.equal(lowPinned.heights[at(0,0)],-24);
}
// The horizontally flipped cap can finish its own dry diagonal at a rim
// pair or at a clipped ledge. The adjoining straight wall is not a donor.
{
    const width=7,height=5,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const tiles=[{annotation:{role:'floor'}}];
    const put=(x,y,id,role,normal,flip=0)=>{
        view.setUint32(8*at(x,y),tiles.length,true);
        view.setUint8(8*at(x,y)+7,flip);
        tiles.push({placedId:'v1:4bpp:'+id,annotation:{role,normals:normal?[normal]:[]},weight:8});
    };
    for(const [x,y,id] of [[1,3,'f448b79fc3a7048e'],[1,2,'e015e2b9b61ccc83'],
        [2,2,'80431d942160a300'],[3,2,'810e488de1dc27cb'],[4,2,'4f671d5585dfd329']]) {
        put(x,y,id,'wall','south_east',1);
    }
    put(5,2,'2e89b99a1ee08731','obstacle');
    put(6,2,'b92ce34e395b778b','obstacle');
    const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:0,y:3,height:-32}};
    const check=()=>{
        const r=calculateHeights(input);
        assert.equal(r.heights[at(3,2)],-8);
        assert.equal(r.heights[at(4,2)],0);
        assert.equal(r.faceStatus[at(4,2)],1);
    };
    check();
    view.setUint8(8*at(6,2)+7,1); // Rim with the wrong flip.
    assert.equal(calculateHeights(input).faceStatus[at(4,2)],0);
    put(6,3,'2efc39498638ed87','wall','south');
    put(6,2,'ff8abdc5daf53061','obstacle');
    put(6,1,'af56718cf657f54f','floor');
    check();
    const pinned=calculateHeights({...input,authoredHeights:[{x:4,y:2,height:-8}]});
    assert.equal(pinned.heights[at(4,2)],-8);
    assert.equal(pinned.faceStatus[at(4,2)],0);
}
// A pinned floor border bounds the crest proposal even when another floor
// height is reachable on its far side. Conflicting pins at the border still
// prevent the preview from applying the proposal.
{
    const width=2,height=9,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const rows=['2efc39498638ed87','2603a210d0b621ac','83925106af5bba01',
        'dfeb451b1999a076','7bcdc9d5b7243306'];
    const at=(x,y)=>y*width+x;
    const tiles=Array.from({length:width*height},(_,i)=>{
        const y=Math.floor(i/width), id=rows[y-3];
        view.setUint32(i*8,i,true);
        return {placedId:'v1:4bpp:'+(id ?? 'e2feef1e682d8ac0'),
            annotation:id ? {role:'wall',normals:['south']} : {role:'floor'},weight:8};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:0,y:8,height:0},authoredHeights:[
            {x:0,y:0,height:0},{x:0,y:1,height:32},{x:1,y:1,height:32}]};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights.slice(at(0,1),at(0,3))),[32,32,32,32]);
    assert.equal(r.heights[at(0,0)],0);
    const conflict={...input,authoredHeights:[...input.authoredHeights.slice(0,2),{x:1,y:1,height:40}]};
    const preview=calculateHeights(conflict);
    assert.equal(preview.heights[at(0,1)],32);
    assert.equal(preview.heights[at(1,1)],40);
}
// Tall dry south walls repeat the body after a splice. The depth (not the
// repeated artwork's row index) determines connectivity and the 8-unit rise.
for (const repeats of [2,3]) {
    const width=2, height=2+4*repeats, grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
    const tiles=[{annotation:{role:'floor'}}];
    const body=[['dfeb451b1999a076','2e8256ffe7c20016'],['83925106af5bba01','efcff172dbcd3719'],
        ['2603a210d0b621ac','f061aa03f7444669']];
    const rows=[['7bcdc9d5b7243306','7e4ed6121945fb1d']];
    for (let i=0;i<repeats;i++) rows.push(...body,i===repeats-1 ?
        ['2efc39498638ed87','2efc39498638ed87'] : ['1c3ad3ebef625776','a0441951deff0ee4']);
    const at=(x,depth)=>(height-2-depth)*width+x;
    rows.forEach((ids,depth)=>ids.forEach((id,x)=>{
        view.setUint32(8*at(x,depth),tiles.length,true);
        view.setUint8(8*at(x,depth)+7,x);
        tiles.push({placedId:'v1:4bpp:'+id,annotation:{role:'wall',normals:['south']},weight:4});
    }));
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:0,y:height-1,height:0}};
    const r=calculateHeights(input);
    assert.equal(r.stats.faceFit.solvedFaces,1);
    assert.equal(r.stats.faceFit.solvedTiles,2*rows.length);
    rows.forEach((_,depth)=>{
        for (let x=0;x<2;x++) assert.equal(r.heights[at(x,depth)],8*depth);
    });
    // A viewport that ends above the foot but below the crest still has
    // enough evidence to fit the visible prefix from the dry ground.
    for (const visibleDepth of [1,2,3,4,5]) {
        const croppedHeight=visibleDepth+2, top=height-croppedHeight;
        const cropped=calculateHeights({...input,grid:grid.slice(8*width*top),
            bounds:{x0:0,y0:top,width,height:croppedHeight}});
        const foot=(croppedHeight-2)*width;
        assert.equal(cropped.stats.faceFit.solvedTiles,2*(visibleDepth+1));
        for (let depth=0;depth<=visibleDepth;depth++) {
            assert.equal(cropped.heights[foot-depth*width],8*depth);
            assert.equal(cropped.faceStatus[foot-depth*width],1);
        }
    }
    view.setUint32(8*at(1,4),view.getUint32(8*at(1,3),true),true); // Wrong splice.
    const malformed=calculateHeights(input);
    assert.equal(malformed.faceStatus[at(1,0)],0);
    assert.equal(malformed.stats.faceFit.solvedTiles,rows.length);
}
// The alternate dry feet and lower body rows can anchor their own wall,
// even when no standard columns are visible. Keep the artwork phases paired.
for (const repeats of [1,2,3]) {
    const rows=[['8907b690fa6d3b15','88754868d1552538'],
        ['8f4d581626fc17ee','1db4f1b52af51cfe'],['20cf60022a499c85','93bad0acca33600d']];
    const body=[['f061aa03f7444669','2603a210d0b621ac'],['2e8256ffe7c20016','dfeb451b1999a076'],
        ['83925106af5bba01','efcff172dbcd3719']];
    for (let i=0;i<repeats;i++) {
        if (i>0) rows.push(...body.slice(1));
        rows.push(body[0],i===repeats-1 ? ['2efc39498638ed87','2efc39498638ed87'] :
            ['a0441951deff0ee4','1c3ad3ebef625776']);
    }
    const width=2,height=rows.length+1,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=[{annotation:{role:'floor'}}];
    const at=(x,depth)=>(height-2-depth)*width+x;
    rows.forEach((ids,depth)=>ids.forEach((id,x)=>{
        const i=at(x,depth);
        view.setUint32(i*8,tiles.length,true);
        view.setUint8(i*8+7,depth%4===2 && depth>2 ? 1 : 0);
        tiles.push({placedId:'v1:4bpp:'+id,annotation:{role:'wall',normals:['south']},weight:x ? 8 : 4});
    }));
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:0,y:height-1,height:0}};
    const fitted=calculateHeights(input);
    rows.forEach((_,depth)=>{
        for (let x=0;x<width;x++) {
            assert.equal(fitted.heights[at(x,depth)],8*depth);
            assert.equal(fitted.faceStatus[at(x,depth)],1);
        }
    });
    const conflict=calculateHeights({...input,authoredHeights:[{x:0,y:height-2,height:8}]});
    assert.equal(conflict.faceStatus[at(0,0)],3);
    view.setUint32(at(1,1)*8,view.getUint32(at(0,1)*8,true),true);
    assert.equal(calculateHeights(input).faceStatus[at(1,0)],0);
    tiles[0].annotation.water=true;
    assert.equal(calculateHeights(input).faceStatus[at(0,0)],0);
}
// A southeast foot interrupts the cap row of an otherwise continuous dry
// south wall. The straight body fits at 8 per row without joining the turn.
{
    const width=3,height=6,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const rows=['2efc39498638ed87','2603a210d0b621ac','83925106af5bba01',
        'dfeb451b1999a076','7bcdc9d5b7243306','e2feef1e682d8ac0'];
    const tiles=Array.from({length:width*height},(_,i)=>{
        const x=i%width,y=Math.floor(i/width),turn=x===1 && y===0;
        view.setUint32(8*i,i,true);
        return {placedId:'v1:4bpp:'+(turn ? 'f448b79fc3a7048e' : rows[y]),
            annotation:y===5 ? {role:'floor'} : {role:'wall',normals:[turn ? 'south_east' : 'south']},weight:8};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:1,y:5,height:64},authoredHeights:[{x:1,y:0,height:120}]};
    const r=calculateHeights(input);
    for (let y=1;y<=4;y++) for (let x=0;x<width;x++) {
        assert.equal(r.faceStatus[at(x,y)],1);
        assert.equal(r.heights[at(x,y)],64+(4-y)*8);
    }
    const directional=calculateHeights({...input,algorithm:'directional'});
    assert.equal(r.heights[at(1,0)],directional.heights[at(1,0)]);
    assert.notEqual(r.faceStatus[at(1,0)],1);
    const pinned=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:1,y:3,height:80}]});
    assert.equal(pinned.faceStatus[at(1,3)],3);
    assert.equal(pinned.heights[at(1,3)],80);
    // A generic diagonal tile in the cap slot must not activate the rule.
    tiles[at(1,0)].placedId='unverified';
    assert.equal(calculateHeights(input).faceStatus[at(1,4)],0);
}
// North-bank fit: waterline, alternating wall artwork, and both types of
// immediate land contact. The authored reference is not needed from water.
{
    const width=2,height=7,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const water={role:'floor',water:true},wall={role:'wall',normals:['north']};
    const tiles=[{annotation:water},{annotation:{role:'floor'}}];
    const rows=[['f27f1b88ca1911bf','f27f1b88ca1911bf'],['2fd949479cbccda8','2fd949479cbccda8'],
        ['e637c1c99bcd2d65','6bf486568c0399ca'],['b5feff4c50e80514','b5feff4c50e80514'],
        ['a963ae72ef42d1f3','c6f437bf9945c543']];
    rows.forEach((ids,row)=>ids.forEach((id,x)=>{
        const o=8*((row+1)*width+x);
        view.setUint32(o,tiles.length,true);
        view.setUint8(o+7,row===0?2+x:x);
        tiles.push({placedId:'v1:4bpp:'+id,annotation:row===0?water:row<4?wall:{role:x?'floor':'obstacle'},
            weight:row===2&&!x?16:8});
    }));
    for(let x=0;x<width;x++)view.setUint32(8*(6*width+x),1,true);
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',bounds:{x0:0,y0:0,width,height},grid,tiles};
    const expected=[-32,-16,0,16,32];
    for (const [reference,authoredHeights] of [
        [{world:'light',x:0,y:0,height:-32},[]],
        [{world:'light',x:0,y:6,height:32},expected.slice(1).map((height,i)=>({x:0,y:i+2,height}))],
    ]) {
        const r=calculateHeights({...input,reference,authoredHeights});
        assert.equal(r.stats.faceFit.solvedTiles,10);
        for(let row=0;row<5;row++)for(let x=0;x<2;x++)assert.equal(r.heights[(row+1)*width+x],expected[row]);
    }
    const disagreement=calculateHeights({...input,reference:{world:'light',x:0,y:0,height:-32},
        authoredHeights:[{x:0,y:4,height:12}]});
    assert.equal(disagreement.stats.faceFit.disagreementFaces,1);
    assert.equal(disagreement.heights[4*width],12);
}
// Short east bank: both alternating artwork phases, reversible contacts,
// and an older authored profile that must fall back rather than be overwritten.
{
    const width=6,height=2,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const land={role:'floor'}, water={role:'floor',water:true}, wall={role:'wall',normals:['east']};
    const tiles=[];
    for(let y=0;y<height;y++) {
        const ids=['34977fe3048c9303','243048c6e737fd58',y?'54830d0346150f1b':'a638767899667c89',
            'a5070b125238a5f8','76bdd079dd46c60f','db6660d766f076f1'];
        ids.forEach((id,x)=>{
            const o=8*(y*width+x);
            view.setUint32(o,tiles.length,true);
            view.setUint8(o+7,x===0||x===2?0:y*2);
            tiles.push({placedId:'v1:4bpp:'+id,annotation:x===0?land:x>=4?water:wall});
        });
    }
    const input={world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles};
    const algorithm='ground-anchored';
    for (const [x,h] of [[0,0],[5,-32],[5,16]]) {
        const r=calculateHeights({...input,algorithm,reference:{world:'light',x,y:0,height:h}});
        const datum=x===0?h-32:h;
        assert.equal(r.stats.faceFit.solvedTiles,8);
        for(let y=0;y<height;y++)for(let col=1;col<=4;col++) {
            assert.equal(r.faceStatus[y*width+col],1);
            assert.equal(r.heights[y*width+col],datum+[32,16,0,0][col-1]);
        }
    }
    const conflict={...input,reference:{world:'light',x:5,y:0,height:-32},authoredHeights:[{x:3,y:0,height:-24}]};
    const r=calculateHeights({...conflict,algorithm});
    assert.equal(r.stats.faceFit.disagreementFaces,1);
    assert.deepEqual(r.heights.slice(0,width),calculateHeights(conflict).heights.slice(0,width));
    assert.deepEqual(Array.from(r.heights.slice(width+1,width+5)),[0,-16,-32,-32]);
    assert.equal(r.faceStatus[width+3],1);
    assert.equal(r.heights[3],-24);

    view.setUint8((width+3)*8+7,0); // Wrong foot flip for this row phase.
    view.setUint32(width*8,tiles.length,true); // Block the unmatched row's alternate route onto land.
    const incomplete=calculateHeights({...input,algorithm,reference:{world:'light',x:5,y:0,height:-32}});
    assert.equal(incomplete.stats.faceFit.solvedTiles,4);
    assert.equal(incomplete.faceStatus[width+3],0);
}
// A clipped cardinal contour continues sideways from an independently
// fitted face. Exercise both preview entry points and all placed facings.
{
    const floor = ['8b4910f87dcaa021','floor'];
    const water = ['f27f1b88ca1911bf','water',2];
    const turn = ['turn','wall','south'];
    const side = (id, normal, flip=0) => [id,'wall',normal,flip];
    const build = (rows, ref, pins=[]) => {
        const width=rows[0].length, height=rows.length;
        const grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
        const tiles=rows.flat().map(([id,role,normal,flip=0],i)=>{
            view.setUint32(i*8,i,true);
            view.setUint8(i*8+7,role==='water' ? normal : flip);
            return {placedId:'v1:4bpp:'+id, annotation:{role:role==='water' ? 'floor' : role,
                water:role==='water', normals:role==='wall' ? [normal] : []}};
        });
        const [x,y,heightAtRef]=ref;
        return {world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles,
            reference:{world:'light',x,y,height:heightAtRef},authoredHeights:pins};
    };
    const north = build([
        [water,water], [side('2fd949479cbccda8','north'),side('side','east')],
        [side('e637c1c99bcd2d65','north'),side('6bf486568c0399ca','north',1)],
        [side('b5feff4c50e80514','north'),floor], [['c6f437bf9945c543','floor'],floor],
    ],[0,0,-32]);
    const southBody = side('83925106af5bba01','south');
    const south = build([
        [floor,floor],
        [side('2efc39498638ed87','south'),floor],
        [side('2603a210d0b621ac','south'),side('side','east')],
        [southBody,side('efcff172dbcd3719','south')],
        [side('dfeb451b1999a076','south'),floor], [side('7bcdc9d5b7243306','south'),floor],
        [floor,floor],
    ],[0,6,0]);
    for (const west of [false,true]) {
        const flip=Number(west);
        const facing=west ? 'west' : 'east';
        const crest=side(west?'007992cecbf383de':'243048c6e737fd58',facing);
        const row=[floor,crest,side('a638767899667c89','east',flip),side('69272a8645efaafa','east',flip),floor];
        const clipped=[floor,turn,side('54830d0346150f1b','east',flip),floor,floor];
        const orient = rows => west ? rows.map(r=>r.slice().reverse()) : rows;
        const input=build(orient([row,clipped]),[west?0:4,0,0]);
        // Opposing fitted donors on a graded bank disagree about the
        // intervening strip. The contour pass must leave it unresolved.
        const graded=build(orient([row,clipped,row]),[west?0:4,0,0],
            [{x:west?0:4,y:2,height:8},{x:west?4:0,y:2,height:40}]);
        for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
            for (const [fixture,i,base] of [[north,5,0],[south,7,16],[input,7,16]]) {
                const r=calculateHeights({...fixture,algorithm});
                assert.equal(r.faceStatus[i],1,`${algorithm}: tile ${i}`);
                assert.equal(r.heights[i],base);
                assert.equal(r.conflicts[i],0);
            }
            const ambiguous=calculateHeights({...graded,algorithm});
            assert.equal(ambiguous.heights[2],16);
            assert.equal(ambiguous.heights[12],24);
            assert.notEqual(ambiguous.faceStatus[7],1);
            const baked=calculateHeights({...input,algorithm,authoredHeights:[{x:2,y:1,height:72}]});
            assert.notEqual(baked.faceStatus[7],1);
        }
    }
}
// Open water replaces the narrow edge strip beside an alternating east bank.
// The turn retains two cardinal toes, not the diagonal pitch of the return.
{
    const width=5,height=4,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const art = ['SCBFR','sCbFR','..MFR','..DFR'];
    const ids = {S:'bf195744703b8e49',s:'6102f8503f4bb989',C:'243048c6e737fd58',
        B:'54830d0346150f1b',b:'a638767899667c89',F:'a5070b125238a5f8',R:'69734eda678d3c61',
        M:'0864d183c817164c',D:'64daa9c9f0e46711'};
    const tiles=[];
    art.forEach((row,y)=>Array.from(row).forEach((key,x)=>{
        const i=y*width+x;
        view.setUint32(8*i,tiles.length,true);
        view.setUint8(8*i+7,(key==='C'||key==='F') && y%2===0 ? 2 : 0);
        tiles.push(key==='.' ? null : {placedId:'v1:4bpp:'+ids[key],weight:key==='C'?4:8,
            annotation: /[Ss]/.test(key) ? {role:'obstacle'} : key==='R' ? {role:'floor',water:false} :
                key==='M' ? {role:'wall_corner',normals:['south','east']} :
                    {role:'wall',normals:[key==='D'?'south_east':'east']}});
    }));
    const input={world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:4,y:0,height:-64},
        authoredHeights:[1,2,3].map(y=>({x:4,y,height:-64}))};
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const r=calculateHeights({...input,algorithm});
        for (let y=0;y<height;y++) {
            assert.equal(r.heights[y*width+4],-64);
            for (let x=y<2?1:3;x<=3;x++) {
                assert.equal(r.heights[y*width+x],-64+16*(3-x));
                assert.equal(r.faceStatus[y*width+x],1);
            }
        }
        const missing=calculateHeights({...input,algorithm,authoredHeights:[]});
        assert.notEqual(missing.faceStatus[width+3],1);
        const pinned=calculateHeights({...input,algorithm,
            authoredHeights:[...input.authoredHeights,{x:2,y:1,height:-40}]});
        assert.equal(pinned.faceStatus[width+2],3);
        assert.equal(pinned.heights[width+2],-40);
    }
}
// The same endpoints and step size work for any number of body tiles.
for (const count of [2,3,5,7,10,20]) {
    const width=count+3,height=2,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const wall={role:'wall',normals:['east']},water={role:'floor',water:true},tiles=[];
    for(let y=0;y<height;y++) {
        const body=y?['54830d0346150f1b','cb1154375e3956f0']:['a638767899667c89','2246afa6b07ea180'];
        const ids=['e2feef1e682d8ac0','243048c6e737fd58',...Array.from({length:count-2},(_,j)=>body[j%2]),
            'a5070b125238a5f8','76bdd079dd46c60f','db6660d766f076f1'];
        ids.forEach((id,x)=>{
            const o=8*(y*width+x);
            view.setUint32(o,tiles.length,true);
            view.setUint8(o+7,x===1||x>=count?y*2:0);
            tiles.push({placedId:'v1:4bpp:'+id,annotation:x===0?{role:'floor'}:x>count?water:wall});
        });
    }
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',bounds:{x0:0,y0:0,width,height},grid,tiles};
    for(const [x,h] of [[0,-32+16*(count-1)],[width-1,-32]]) {
        const r=calculateHeights({...input,reference:{world:'light',x,y:0,height:h}});
        assert.equal(r.stats.faceFit.solvedTiles,2*(count+1));
        for(let y=0;y<height;y++)for(let col=1;col<=count+1;col++) {
            assert.equal(r.faceStatus[y*width+col],1);
            assert.equal(r.heights[y*width+col],-32+16*Math.max(0,count-col));
        }
    }
    const partial=calculateHeights({...input,algorithm:'ground-anchored-walk',
        reference:{world:'light',x:width-1,y:0,height:-32},authoredHeights:[{x:count,y:0,height:-24}]});
    assert.equal(partial.faceStatus[count],3);
    assert.equal(partial.heights[count],-24);
    assert.equal(partial.faceStatus[width+count],1);
    assert.equal(partial.heights[width+count],-32);
    if (count===3) {
        // The same slope applies with or without a matching crest pin.
        for (const waterHeight of [-48,16]) {
            const reference={world:'light',x:width-1,y:0,height:waterHeight};
            const preview={...input,algorithm:'ground-anchored-walk',reference};
            const fitted=calculateHeights({...preview,authoredHeights:[{x:1,y:1,height:waterHeight+32}]});
            for (let y=0;y<height;y++) {
                assert.deepEqual(Array.from(fitted.heights.slice(y*width,y*width+5)),
                    [32,32,16,0,0].map(rise=>waterHeight+rise));
                assert.deepEqual(Array.from(fitted.faceStatus.slice(y*width+1,y*width+5)),[1,1,1,1]);
            }
            assert.equal(calculateHeights(preview).heights[1],waterHeight+32);
            const conflicting=calculateHeights({...preview,authoredHeights:[
                {x:1,y:1,height:waterHeight+16},{x:2,y:0,height:waterHeight+8},
            ]});
            assert.equal(conflicting.faceStatus[1],3);
            assert.equal(conflicting.heights[2],waterHeight+8);
            assert.equal(conflicting.heights[width+1],waterHeight+16);
        }
        // A phased rim may separate the crest from the nearest land pin.
        const rimWidth=width+1, rimGrid=new ArrayBuffer(rimWidth*height*8), rimView=new DataView(rimGrid);
        const rimTiles=tiles.slice();
        for (let y=0;y<height;y++) {
            const start=y*rimWidth;
            new Uint8Array(rimGrid,8*(start+1),width*8).set(new Uint8Array(grid,8*y*width,width*8));
            rimView.setUint32(8*start,y*width,true);
            rimView.setUint32(8*(start+1),rimTiles.length,true);
            rimTiles.push({placedId:'v1:4bpp:'+['6102f8503f4bb989','bf195744703b8e49'][y],annotation:{role:'obstacle'}});
        }
        const rimmed={...input,grid:rimGrid,tiles:rimTiles,bounds:{...input.bounds,width:rimWidth},
            reference:{world:'light',x:rimWidth-1,y:0,height:-48},authoredHeights:[{x:0,y:0,height:-16}]};
        const fitted=calculateHeights(rimmed);
        assert.deepEqual(Array.from(fitted.heights.slice(2,5)),[-16,-32,-48]);
        const graded={...rimmed,authoredHeights:[{x:0,y:0,height:-27},{x:0,y:1,height:-29},
            {x:1,y:0,height:-16},{x:1,y:1,height:-16}]};
        const cropped={...graded,bounds:{...graded.bounds,x0:1,width},grid:new ArrayBuffer(width*height*8)};
        for (let y=0;y<height;y++) new Uint8Array(cropped.grid,8*y*width,width*8)
            .set(new Uint8Array(rimGrid,8*(y*rimWidth+1),width*8));
        for (const [fixture,crestX] of [[graded,2],[cropped,1]]) {
            const result=calculateHeights(fixture);
            assert.deepEqual(Array.from(result.heights.slice(crestX,crestX+3)),[-16,-32,-48]);
            assert.equal(result.faceStatus[crestX],1);
        }
        const incompatible=calculateHeights({...graded,authoredHeights:graded.authoredHeights.map(p=>
            p.x===1 && p.y===1 ? {...p,height:-24} : p)});
        assert.equal(incompatible.heights[2],-16);
        assert.equal(incompatible.heights[rimWidth+1],-24);
        rimView.setUint8(8+7,1); // Wrong flip: this is not the same contact.
        rimView.setUint8(8*(rimWidth+1)+7,1);
        assert.equal(calculateHeights(rimmed).heights[2],-16);
    }
    tiles[0].annotation={role:'obstacle'};
    tiles[width].annotation={role:'obstacle'};
    const blocked=calculateHeights({...input,reference:{world:'light',x:0,y:0,height:0}});
    assert.equal(blocked.stats.faceFit.noGroundFaces,1);
}
// Ledged river bend: the straight bank, staggered diagonal feet and side
// splice each use water, not the ledge or a neighboring wall, as their datum.
{
    const art=[
        'A0A0A0A0A0B1C0C1C0C1C0C1C0C1B0A0A0A0D0D1',
        'A0A0A0A0B1E1F0F1F0F1F0F1F0F1E0B0A0A0A0A0',
        'A0A0A0B1E1G1H0H1H0H1H0H1H0H1G0E0B0A0A0A0',
        'A0A0B1E1G1I0J0K0J0K0J0K0J0K0I1G0E0B0A0A0',
        'A0B1E1G1I0L0M0N0M0N0M0N0M0N0L1I1G0E0B0A0',
        'B1E1G1I0O0P0Q0R0Q0R0Q0R0Q0R0P1O1I1G0E0B0',
        'E1G1I0L0S0T0U0U1U0U1U0U1U0U1T1S1L1I1G0E0',
        'V0W2X0P0Y0Z0a0a1a0a1a0a1a0a1Z1Y1S1X1b2V1',
        'c0W0d0T0Z0e0f0f1f0f1f0f1f0f1e1Z1T1d1b0c1',
        'V0W2g0h2i2j2k0k0k0k0k0k0k0k0j3i3h3g1b2l1',
        'c0W0d0h0i0j0k0k0k0k0k0k0m0m1j1i1h1d1b0n1',
    ];
    const labels='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmn';
    const ids=(`8b4910f87dcaa021 4268d7ec116fde1e af56718cf657f54f 0169757dfac0ee6c b92ce34e395b778b
        ff8abdc5daf53061 2e89b99a1ee08731 2efc39498638ed87 4f671d5585dfd329 2603a210d0b621ac
        f061aa03f7444669 2e33ab61cc3dd0b6 83925106af5bba01 efcff172dbcd3719 810e488de1dc27cb
        80431d942160a300 dfeb451b1999a076 2e8256ffe7c20016 64daa9c9f0e46711 90f8e1170ad1de20
        1d7b4127520356bc bf195744703b8e49 243048c6e737fd58 af519825aac784d4 e015e2b9b61ccc83
        913d0774333ea503 f27f1b88ca1911bf 007992cecbf383de 6102f8503f4bb989 a638767899667c89
        2b9251914af32089 cfe1778d8f477d09 54830d0346150f1b a5070b125238a5f8 76bdd079dd46c60f
        db6660d766f076f1 69734eda678d3c61 8fc3bdc80b8313b6 82f084159d4510f5 34977fe3048c9303`).split(/\s+/);
    const tiles=ids.map((id,i)=>{
        const c=labels[i], normal='HJKMNQRU'.includes(c) ? 'south' : 'ILOPSTXY'.includes(c) ? 'south_east' :
            'Wdgh'.includes(c) ? 'east' : c==='b' ? 'west' : null;
        return {placedId:'v1:4bpp:'+id,annotation:normal ? {role:'wall',normals:[normal]} :
            'EFGVcl'.includes(c) ? {role:'obstacle'} : {role:'floor',water:'Zaefijm'.includes(c)}};
    });
    const width=art[0].length/2,height=art.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    for (const [y,row] of art.entries()) for (let x=0;x<width;x++) {
        view.setUint32(8*at(x,y),labels.indexOf(row[2*x]),true);
        view.setUint8(8*at(x,y)+7,Number(row[2*x+1]));
    }
    const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',bounds:{x0:0,y0:0,width,height},grid,tiles};
    for (const h of [-32,16]) {
        const r=calculateHeights({...input,reference:{world:'light',x:9,y:8,height:h}});
        for (const [x,y] of [...Array.from({length:10},(_,j)=>[5+j,6]),[4,7],[15,7],[3,8],[16,8],[16,9]]) {
            assert.equal(r.faceStatus[at(x,y)],1,`foot ${x},${y}`);
            assert.equal(r.heights[at(x,y)],h+(y===9 || y===6 && x>5 && x<14 ? 0 : 8));
        }
        // Check both mirrored grass edges and their attached trim.
        for (let y=0;y<=6;y++) for (const x of y<2 ? [5,6] : [7-y,8-y]) {
            assert.equal(r.heights[at(x,y)],h+32,`west ledge ${x},${y}`);
            assert.equal(r.heights[at(19-x,y)],h+32,`east ledge ${19-x},${y}`);
        }
        for (let y=1;y<=6;y++) assert.equal(r.heights[at(5,y)],h+[32,32,32,24,16,8][y-1]);
        assert.equal(r.faceStatus[at(17,7)],0); // The diagonal splice isn't a datum.
        assert.equal(r.faceStatus[at(19,9)],0); // Neither is the shelf.
    }
    const conflict=calculateHeights({...input,reference:{world:'light',x:9,y:8,height:-32},
        authoredHeights:[{x:16,y:9,height:-24}]});
    assert.equal(conflict.faceStatus[at(16,9)],3);
    assert.equal(conflict.heights[at(16,9)],-24);

    // The crest is three steps above water, not level with the shelf
    // one step farther inland. The outer rim at the clipped end is separate.
    const paddedWidth=width+1, paddedGrid=new ArrayBuffer(paddedWidth*height*8);
    for (let y=0;y<height;y++) new Uint8Array(paddedGrid,8*(y*paddedWidth+1),width*8)
        .set(new Uint8Array(grid,8*y*width,width*8));
    const padded={...input,grid:paddedGrid,bounds:{...input.bounds,width:paddedWidth},
        reference:{world:'light',x:10,y:8,height:-48}};
    const gradedEnd={x:1,y:6,height:-20}, inlandEdge={x:1,y:5,height:-8};
    const full=calculateHeights({...padded,authoredHeights:[gradedEnd,inlandEdge]});
    const paddedAt=(x,y)=>y*paddedWidth+x;
    for (const [x,y,h] of [[3,6,-16],[4,5,-16],[4,6,-24],[5,6,-32],[5,7,-40],[4,8,-40]]) {
        assert.equal(full.faceStatus[paddedAt(x,y)],1);
        assert.equal(full.heights[paddedAt(x,y)],h);
    }
    assert.equal(full.heights[paddedAt(1,6)],-20);
    assert.equal(full.heights[paddedAt(1,5)],-8);
    assert.equal(calculateHeights({...padded,authoredHeights:[gradedEnd]}).heights[paddedAt(3,6)],-16);
    assert.equal(calculateHeights({...padded,authoredHeights:[gradedEnd,inlandEdge,{x:2,y:5,height:-20}]})
        .faceStatus[paddedAt(3,6)],3);

    // A complete architectural inset interrupts the straight crest only.
    const insetTiles=tiles.concat(['437cfc05c8db2f5d','33dcd51f89d2c8ce'].map(id=>({placedId:'v1:4bpp:'+id,annotation:null})));
    for (let k=0;k<4;k++) {
        const j=8*at(7+k,2);
        view.setUint32(j,tiles.length+(k===1 || k===2 ? 1 : 0),true);
        view.setUint8(j+7,k>>1);
    }
    const insetInput={...input,tiles:insetTiles,reference:{world:'light',x:9,y:8,height:-48}};
    const inset=calculateHeights(insetInput);
    for (let x=7;x<=10;x++) {
        assert.equal(inset.heights[at(x,6)],-48);
        assert.equal(inset.faceStatus[at(x,6)],1);
        assert.equal(inset.faceStatus[at(x,2)],0);
    }
    view.setUint8(8*at(7,2)+7,1);
    assert.equal(calculateHeights(insetInput).faceStatus[at(7,6)],0);
}
// Mirrored staggered rim: the straight wall clips successively more of the
// diagonal, but its wall heights do not set the diagonal datum.
{
    const art = [
        'A1A0A1B0C0D0E0E0E0E0E0F0',
        'G0H0G0I1B0C0D0E0E0E0E0E0',
        'J0K0J0L1I1B0C0D0E0E0E0E0',
        'M0N0M0O1P1I1B0C0D0E0E0E0',
        'Q1Q0Q1R1S1L1I1B0C0D0E0E0',
        'T1T0T1U1V1O1P1I1B0C0D0E0',
        'W1W0W1X1U1R1S1L1I1B0C0E0',
        'Y0Y0Y0Z1X1U1V1S1a1b2c1E0',
        'Y0Y0Y0Y0Z1X1U1R1d1b0e1E0',
        'Y0Y0Y0Y0Y0f3g3h3i1b2c1E0',
    ];
    const ids = (`2efc39498638ed87 2e89b99a1ee08731 b92ce34e395b778b 4268d7ec116fde1e
        8b4910f87dcaa021 3cb06643371c3579 f061aa03f7444669 2603a210d0b621ac 4f671d5585dfd329
        efcff172dbcd3719 83925106af5bba01 2e33ab61cc3dd0b6 2e8256ffe7c20016 dfeb451b1999a076
        80431d942160a300 810e488de1dc27cb 1d7b4127520356bc 90f8e1170ad1de20 64daa9c9f0e46711
        f27f1b88ca1911bf 913d0774333ea503 e015e2b9b61ccc83 cfe1778d8f477d09 2b9251914af32089
        69734eda678d3c61 843ab9a2e64c0ff3 af519825aac784d4 007992cecbf383de bf195744703b8e49
        a638767899667c89 6102f8503f4bb989 db6660d766f076f1 76bdd079dd46c60f a5070b125238a5f8
        54830d0346150f1b`).split(/\s+/);
    const labels='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghi', width=12, height=art.length;
    const tiles=ids.map((id,i)=>{
        const k=labels[i], normal='AGHJKMNQ'.includes(k) ? 'south' : 'ILOPRSVa'.includes(k) ? 'south_east' :
            k==='b' ? 'west' : 'dhi'.includes(k) ? 'east' : null;
        return {placedId:'v1:4bpp:'+id,annotation:normal ? {role:'wall',normals:[normal]} :
            'BCFce'.includes(k) ? {role:'obstacle'} : {role:'floor',water:'TUWXZfg'.includes(k)}};
    });
    const grid=new ArrayBuffer(width*height*8), view=new DataView(grid), at=(x,y)=>y*width+x;
    art.forEach((row,y)=>row.match(/../g).forEach(([k,f],x)=>{
        view.setUint32(8*at(x,y),labels.indexOf(k),true);
        view.setUint8(8*at(x,y)+7,Number(f));
    }));
    for (const h of [-48,16]) {
        const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',grid,tiles,
            bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:5,y:7,height:h},
            authoredHeights:[{x:9,y:5,height:h+40},{x:11,y:7,height:h+24}]};
        const r=calculateHeights(input);
        for (let y=0;y<=6;y++) {
            const x=y+3;
            assert.equal(r.heights[at(x,y)],h+40,`inner rim row ${y}`);
            assert.equal(r.heights[at(x+1,y)],h+40,`outer rim row ${y}`);
            if (y) {
                assert.equal(r.faceStatus[at(x-1,y)],1);
                assert.equal(r.heights[at(x-1,y)],h+32);
            }
        }
        // The diagonal body still rises by 8 per axis; the west crest
        // and its rim rise by 16 per tile from their own contact.
        for (const [x,rise] of [[6,8],[7,16],[8,24],[9,32],[10,32]]) assert.equal(r.heights[at(x,7)],h+rise);
        assert.equal(r.heights[at(11,7)],h+24); // Keep the grade beyond the west rim.
    }
}
// ROM crop (360,428)–(379,436): all three faces share contacts, not wall edges.
{
    const art = [
        'A3B1C0D0E0F0F0F0F0F0F0F0F0F0F0E1D1G0B0A2',
        'A1H1I1C0D0E0J0J1F0F0F0F0F0F0E1D1G0I0H0A0',
        'K1L1M1N1C0D0O0O0O0O0O0O0O0O0D1G0N0M0L0K0',
        'P1K1Q1H1I1C0R0R1R0R1R0R1R0R1G0I0H0Q0K0P0',
        'S1P1K1L1M1N1T0U0T0U0T0U0T0U0N0M0L0K0P0S0',
        'V0S1P1K1Q1H1W0X0W0X0W0X0W0X0H0Q0K0P0S0V0',
        'V0V0S1P1K1L1Y0Z0Y0Z0Y0Z0Y0Z0L0K0P0S0V0V0',
        'V0V0V0S1P1K1a0a1a0a1a0a1a0a1K0P0S0V0V0V0',
        'V0V0V0V0S1P1b0b1b0b1b0b1b0b1P0S0V0V0V0V0',
    ];
    const labels = 'ABCDEFGHIJKLMNOPQRSTUVWXYZab';
    const ids = (`a5070b125238a5f8 0864d183c817164c e72874d8f7f650dd 6231ed813d9645ff 75f83d6e3bc41a88
        8b4910f87dcaa021 4f671d5585dfd329 64daa9c9f0e46711 2e33ab61cc3dd0b6 0169757dfac0ee6c
        913d0774333ea503 e015e2b9b61ccc83 80431d942160a300 810e488de1dc27cb 333c379178286bd3
        2b9251914af32089 90f8e1170ad1de20 2efc39498638ed87 843ab9a2e64c0ff3 2603a210d0b621ac
        f061aa03f7444669 69734eda678d3c61 83925106af5bba01 efcff172dbcd3719 dfeb451b1999a076
        2e8256ffe7c20016 1d7b4127520356bc f27f1b88ca1911bf`).split(/\s+/);
    const tiles = ids.map((id,i) => {
        const k = labels[i];
        const normals = k === 'A' ? ['east'] : k === 'B' ? ['south','east'] : k === 'C' ? ['south_west'] :
            'GHILMNQ'.includes(k) ? ['south_east'] : 'RTUWXYZa'.includes(k) ? ['south'] : [];
        return {placedId:'v1:4bpp:'+id, annotation:{role:k === 'B' ? 'wall_corner' : normals.length ? 'wall' : 'floor',
            normals, water:'KPSb'.includes(k)}};
    });
    const width = 20, height = art.length, grid = new ArrayBuffer(width*height*8), view = new DataView(grid);
    art.forEach((row,y) => row.match(/../g).forEach(([k,f],x) => {
        view.setUint32(8*(y*width+x),labels.indexOf(k),true);
        view.setUint8(8*(y*width+x)+7,Number(f));
    }));
    const input = {world:'light',mode:'manual',grid,tiles,bounds:{x0:360,y0:428,width,height}};
    const west = [[2,-8],[1,-24,-16,-8],[1,-32,-24,-16,-8],[2,-32,-24,-16,-8],
        [3,-32,-24,-16],[4,-32,-24],[5,-32]];
    const east = [[17,-8],[16,-8,-16,-24],[15,-8,-16,-24,-32],[14,-8,-16,-24,-32],
        [14,-16,-24,-32],[14,-24,-32],[14,-32]];
    const baked = [[362,428,-8],[363,429,-8],[364,430,-8],[365,431,-8],[365,432,-16],
        [365,433,-24],[365,434,-32],[366,432,-8],[366,433,-16],[366,434,-24],[366,435,-32],
        [374,431,0],[374,432,-8],[374,433,-16],[374,434,-24]].map(([x,y,height]) =>
        ({x,y,height:height+(x<366?8:0)}));
    for (const [y,h] of [[436,-32],[428,0]]) for (const authoredHeights of [baked,[]]) {
        const r = calculateHeights({...input,authoredHeights,algorithm:'ground-anchored',reference:{world:'light',x:370,y,height:h}});
        assert.equal(r.stats.faceFit.solvedFaces,3);
        assert.equal(r.stats.faceFit.solvedTiles,76);
        function matchRow(y,x,expected) {
            expected.forEach((value,dx) => {
                const i = y*width+x+dx;
                assert.equal(r.faceStatus[i],1);
                assert.equal(r.heights[i],value);
            });
        }
        for (const side of [west,east]) side.forEach(([x,...expected],y) => matchRow(y,x,expected.map(h=>h+8)));
        [0,-8,-16,-24,-32].forEach((h,y) => matchRow(y+3,6,Array(8).fill(h)));
        assert.equal(r.heights[2*width+10],0); // Shared upper plateau.
        assert.equal(r.heights[8*width+10],-32); // Lower water.
        assert.equal(r.faceStatus[1],0); // Mixed corner is only a pattern marker.
    }
    const reference = {world:'light',x:370,y:436,height:-32};
    const older = calculateHeights({...input,algorithm:'ground-anchored',reference,
        authoredHeights:[{x:362,y:428,height:-16},{x:366,y:435,height:-24}]});
    assert.equal(older.faceStatus[2],3);
    assert.equal(older.faceStatus[7*width+6],3);
    assert.equal(older.heights[2],-16);
    assert.equal(older.heights[7*width+6],-24);

    const pin = {x:370,y:434,height:-20}; // Neither complete profile agrees.
    const conflict = {...input,reference,authoredHeights:[pin]};
    const fallback = calculateHeights({...conflict,algorithm:'ground-anchored'});
    for (let y=3;y<=7;y++) for (let x=6;x<=13;x++) {
        const i = y*width+x;
        assert.equal(fallback.faceStatus[i],3);
    }
    assert.equal(fallback.stats.faceFit.solvedTiles,36); // Both diagonals still fit independently.
}
// A grass-backed diagonal bank is a distinct face from the dry wall above.
// Its toe starts eight units above the water, and the rim meets grass at 0.
for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
    const tiles = [
        ['913d0774333ea503', 'floor', [], true],
        ...['e015e2b9b61ccc83','80431d942160a300','810e488de1dc27cb','4f671d5585dfd329']
            .map(id => [id,'wall',['south_east']]),
        ['9c9b80f3ad126755', 'floor', []],
    ].map(([id,role,normals,water])=>({placedId:'v1:4bpp:'+id,annotation:{role,normals,water}}));
    const grid=new ArrayBuffer(6*8), view=new DataView(grid);
    for (let x=0; x<6; x++) view.setUint32(x*8,5-x,true);
    view.setUint8(7,1);
    const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width:6,height:1},
        reference:{world:'light',x:5,y:0,height:-32},authoredHeights:[{x:0,y:0,height:0}]};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights.slice(1)),[0,-8,-16,-24,-32]);
    assert.deepEqual(Array.from(r.faceStatus.slice(1,5)),[1,1,1,1]);
    assert.equal(r.stats.conflictCount,0);
}
// A shelf-backed north turn: two mirrored returns and the staggered end
// feet meet a short straight bank. None of the walls has a saved offset.
{
    const art=[
        'A1B1C0D0E0F0G2H0H0G3F1E1D1C1B0A0',
        'I0A1B1C0D0E0F0J2J3F1E1K1C1B0A0I1',
        'L0I0A1B1C0D0E0M2M3E1D1C1B0A0I1L0',
        'L0L0I0A1B1C0D0N1N0D1C1B0A0I1L0L0',
        'L0L0L0I0A1B1O0O1O0O1B0A0I1L0L0L0',
        'L0L0L0L0I0A1P0P1P0P1A0I1L0L0L0L0',
        'L0L0L0L0L0I0Q0Q1Q0Q1I1L0L0L0L0L0',
    ];
    const ids=(`825361d10ca5f741 98974d5f414292ce ced284ea84bcb160 7a0f2426248a0c4d
        3135d1216d41e1a3 8c8f752965e1f695 843ab9a2e64c0ff3 69734eda678d3c61
        abd91849c1d4d925 cfe1778d8f477d09 0b1ce67e241f42cf 8b4910f87dcaa021
        f27f1b88ca1911bf 2fd949479cbccda8 b5feff4c50e80514 a963ae72ef42d1f3 48b68b106e93c159`).split(/\s+/);
    const labels='ABCDEFGHIJKLMNOPQ', width=16,height=art.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const tiles=ids.map((id,i)=>{
        const c=labels[i], facing='CDK'.includes(c) ? 'north_east' : 'NO'.includes(c) ? 'north' : null;
        return {placedId:'v1:4bpp:'+id,annotation:facing ? {role:'wall',normals:[facing]} :
            'ABPQ'.includes(c) ? {role:'obstacle'} : {role:'floor',water:'EFGJM'.includes(c)}};
    });
    for (const [y,row] of art.entries()) for (let x=0;x<width;x++) {
        view.setUint32(8*at(x,y),labels.indexOf(row[2*x]),true);
        view.setUint8(8*at(x,y)+7,Number(row[2*x+1]));
    }
    const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',bounds:{x0:0,y0:0,width,height},grid,tiles};
    for (const h of [-64,-32]) {
        const r=calculateHeights({...input,reference:{world:'light',x:7,y:2,height:h}});
        for (const [y,row] of art.entries()) for (let x=0;x<width;x++) {
            const c=row[2*x];
            if (!'BCDKNO'.includes(c)) continue;
            const rise='BCO'.includes(c) ? 32 : 16;
            assert.equal(r.heights[at(x,y)],h+rise,`north shelf ${x},${y}`);
            if (c!=='B') assert.equal(r.faceStatus[at(x,y)],1);
        }
    }
}
// The waterline is the submerged tier of a full-height diagonal. The
// reflected flank may alternate artwork without changing the slope.
for (const mirror of [false,true]) {
    const ids=['8c8f752965e1f695','3135d1216d41e1a3','7a0f2426248a0c4d',
        'ad64dab80ecb8749','0b1ce67e241f42cf','ced284ea84bcb160',
        mirror?'2cc57778466aeb43':'25aad320871faf37'];
    const width=ids.length,grid=new ArrayBuffer(8*width),view=new DataView(grid);
    const x=i=>mirror?width-1-i:i;
    const tiles=ids.map((id,i)=>{
        view.setUint32(8*x(i),i,true);
        view.setUint8(8*x(i)+7,Number(!mirror && i<6));
        return {placedId:'v1:4bpp:'+id,annotation:i<2?{role:'floor',water:true}:
            i===6?{role:'floor'}:{role:'wall',normals:['north_east']}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',algorithm,mode:'manual',grid,tiles,bounds:{x0:0,y0:0,width,height:1},
            reference:{world:'light',x:x(1),y:0,height:-32},authoredHeights:[{x:x(6),y:0,height:32}]};
        const r=calculateHeights(input);
        assert.deepEqual(ids.slice(0,6).map((_,i)=>r.heights[x(i)]),[-32,-32,-16,0,16,32]);
        if (algorithm==='ground-anchored-walk') assert.equal(r.heights[x(6)],32);
        assert.deepEqual([2,3,4,5].map(i=>r.faceStatus[x(i)]),[1,1,1,1]);
        const conflict=calculateHeights({...input,authoredHeights:[{x:x(6),y:0,height:16}]});
        assert.equal(conflict.faceStatus[x(2)],3);
    }
}
// Short north shore ROM crop: both mirrored returns, including the clipped
// left outer-water tile and both straight-wall endpoints at the turns.
{
    const art = [
        'A0B3C2D3E1F2F3F2F3F2F3F2F3F2F3E0D2C0C0C0C0',
        'B3C0D3E1G1H1H0H1H0H1H0H1H0H1H0G0E0D2C0C0C0',
        'C2D3E1G1I1J1K0K1K0K1K0K1K0K1J0I0G0E0D2C0C0',
        'D3E1G1L1J1M0N0N0N0N0N0N0N0N0O0J0I0G0E0D2C0',
        'E1G1I1J1M0A0A0A0A0A0A0A0A0A0A0O0J0I0G0E0D2',
        'G1L1J1M0A0A0A0A0A0A0A0A0A0A0A0A0O0J0I0G0E0',
    ];
    const ids = (`8b4910f87dcaa021 67277f8c6f159fd5 69734eda678d3c61 843ab9a2e64c0ff3 8c8f752965e1f695
        f27f1b88ca1911bf 3135d1216d41e1a3 2fd949479cbccda8 7a0f2426248a0c4d ced284ea84bcb160
        b5feff4c50e80514 0b1ce67e241f42cf 93b68e730b76789f c6f437bf9945c543 206b2283a355a7f3`).split(/\s+/);
    const labels = 'ABCDEFGHIJKLMNO', width = 21, height = art.length;
    const tiles = ids.map((id,i) => {
        const k = labels[i], normal = 'HK'.includes(k) ? 'north' : 'IJL'.includes(k) ? 'north_east' : undefined;
        return {placedId:'v1:4bpp:'+id, annotation:{role:normal ? 'wall' : 'floor',
            normals:normal ? [normal] : [], water:'DEFG'.includes(k)}};
    });
    const grid = new ArrayBuffer(width*height*8), view = new DataView(grid), wallPins = [];
    art.forEach((row,y) => row.match(/../g).forEach(([k,f],x) => {
        view.setUint32(8*(y*width+x),labels.indexOf(k),true);
        view.setUint8(8*(y*width+x)+7,Number(f));
        if ('HIJKL'.includes(k)) wallPins.push({x:x+360,y:y+418,height:'JK'.includes(k) ? 0 : -16});
    }));
    const input = {world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:360,y0:418,width,height}};
    for (const [y,h] of [[418,-32],[421,0]]) for (const authoredHeights of [[],wallPins]) {
        const r = calculateHeights({...input,authoredHeights,reference:{world:'light',x:370,y,height:h}});
        assert.equal(r.stats.faceFit.solvedFaces,3);
        assert.equal(r.stats.faceFit.solvedTiles,34);
        for (const p of wallPins) {
            const i = (p.y-418)*width+p.x-360;
            assert.equal(r.faceStatus[i],1,`${p.x},${p.y}`);
            assert.equal(r.heights[i],p.height);
        }
        assert.equal(r.heights[5*width+10],0);
        assert.equal(r.heights[2*width+2],-32);
    }
    const conflict = calculateHeights({...input,reference:{world:'light',x:370,y:418,height:-32},
        authoredHeights:[{x:362,y:423,height:-8}]});
    assert.equal(conflict.stats.faceFit.solvedFaces,2);
    assert.equal(conflict.stats.faceFit.disagreementFaces,1);
    assert.equal(conflict.faceStatus[5*width+2],3);
}
// Short west bank uses a dedicated crest and two mirrored body phases.
{
    const width = 5, height = 2, grid = new ArrayBuffer(width*height*8), view = new DataView(grid);
    const tiles = [];
    for (let y = 0; y < height; y++) {
        const ids = ['76bdd079dd46c60f','a5070b125238a5f8',y ? '54830d0346150f1b' : 'a638767899667c89',
            '007992cecbf383de','3134345677f00370'];
        ids.forEach((id,x) => {
            const offset = 8*(y*width+x);
            view.setUint32(offset,tiles.length,true);
            view.setUint8(offset+7,[1+2*y,1+2*y,1,2*y,0][x]);
            const normals = x === 3 ? ['west'] : x === 1 || x === 2 ? ['east'] : [];
            tiles.push({placedId:'v1:4bpp:'+id, annotation:{role:normals.length ? 'wall' : 'floor', normals, water:x === 0}});
        });
    }
    const input = {world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height}};
    for (const [x,h] of [[0,-32],[4,0]]) {
        const r = calculateHeights({...input,reference:{world:'light',x,y:0,height:h}});
        assert.equal(r.stats.faceFit.solvedTiles,6);
        for (let y = 0; y < height; y++) {
            assert.deepEqual(Array.from(r.heights.slice(y*width,y*width+4)),[-32,-32,-16,0]);
        }
    }
    const reference = {world:'light',x:0,y:0,height:-32};
    const conflict = calculateHeights({...input,reference,authoredHeights:[{x:1,y:1,height:-24}]});
    assert.equal(conflict.stats.faceFit.disagreementFaces,1);
    assert.equal(conflict.stats.faceFit.solvedTiles,0);
    // An 8-per-step crest pin stays saved, but does not select another slope.
    const oldCrest = calculateHeights({...input,reference,authoredHeights:[{x:3,y:1,height:-16}]});
    assert.equal(oldCrest.faceStatus[width+3],3);
    assert.equal(oldCrest.heights[width+3],-16);
    view.setUint8((width+2)*8+7,0); // Unverified body flip.
    assert.equal(calculateHeights({...input,reference}).stats.faceFit.solvedTiles,3);
}
// A dry west bank can follow explicitly graded support without flattening it
// or using stale wall offsets as datums. Both artwork phases are supported.
{
    const width = 5, height = 2, grid = new ArrayBuffer(width*height*8), view = new DataView(grid);
    const tiles = [];
    for (let y = 0; y < height; y++) {
        const ids = ['8b4910f87dcaa021', y ? '34a2dd0fc9330d92' : '69272a8645efaafa',
            y ? '54830d0346150f1b' : 'a638767899667c89','007992cecbf383de','e2feef1e682d8ac0'];
        ids.forEach((id,x) => {
            const o = 8*(y*width+x);
            view.setUint32(o,tiles.length,true);
            view.setUint8(o+7,[0,1,1,2*y,0][x]);
            const normal = x === 3 ? 'west' : x === 1 || x === 2 ? 'east' : null;
            tiles.push({placedId:'v1:4bpp:'+id,annotation:normal ? {role:'wall',normals:[normal]} : {role:'floor'}});
        });
    }
    const input = {world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:0,y:0,height:0},authoredHeights:[{x:0,y:1,height:4}]};
    const r = calculateHeights(input);
    assert.equal(r.stats.faceFit.solvedSections,2);
    assert.deepEqual(Array.from(r.heights.slice(1,4)),[0,16,32]);
    assert.deepEqual(Array.from(r.heights.slice(6,9)),[4,20,36]);
    assert.equal(r.heights[5],4);
    const stale = calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:1,y:1,height:20}]});
    assert.equal(stale.faceStatus[6],3);
    assert.equal(stale.faceStatus[1],1);
    // A pinned crest that disagrees with the foot must not be ignored in the section fit.
    const upper = calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:4,y:1,height:90}]});
    assert.equal(upper.faceStatus[6],3);
    assert.equal(upper.faceStatus[1],1);
}
// Opposing side crests join only the verified plateau between them. A
// platform edge can interrupt one foot contact without becoming a datum.
{
    const width=9,height=3, grid=new ArrayBuffer(width*height*8), view=new DataView(grid), tiles=[];
    const put=(x,y,id,role,normal,flip=0)=>{
        const o=8*(y*width+x);
        view.setUint32(o,tiles.length,true);
        view.setUint8(o+7,flip);
        tiles.push({placedId:'v1:4bpp:'+id,annotation:{role,normals:normal?[normal]:[]}});
        return tiles.at(-1);
    };
    let prop;
    for (let y=0;y<height;y++) {
        const phase=y%2, foot=phase?'34a2dd0fc9330d92':'69272a8645efaafa';
        const body=phase?'54830d0346150f1b':'a638767899667c89';
        for (const [x,id,normal,flip] of [[1,foot,'east',1],[2,body,'east',1],
            [3,'007992cecbf383de','west',2*phase],[5,'243048c6e737fd58','east',2*phase],
            [6,body,'east',0],[7,foot,'east',0]]) put(x,y,id,'wall',normal,flip);
        put(4,y,'e2feef1e682d8ac0','floor');
        put(8,y,'8b4910f87dcaa021','floor');
        if (y===1) prop=put(0,y,'830a582d91ee37b9','obstacle');
        else put(0,y,'8b4910f87dcaa021','floor');
    }
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:0,y:0,height:64},
        authoredHeights:[{x:0,y:2,height:64},{x:8,y:0,height:64}]};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights.slice(width+1,2*width-1)),[64,80,96,96,96,80,64]);
    assert.equal(r.faceStatus[width],0);
    const pinned=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:4,y:1,height:88}]});
    assert.equal(pinned.heights[width+4],88);
    prop.placedId='unverified-obstacle';
    assert.equal(calculateHeights(input).faceStatus[width+1],0);
}
// A straight north bank can meet ordinary grass beside foliage, with the
// plateau level with the final wall row. The foliage is not a datum.
{
    const width=2,height=5,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const ids=['a7320c2f2656375e','8b4910f87dcaa021','412326bd8a38e2e5','b9de4310e8207ed5',
        'e637c1c99bcd2d65','6bf486568c0399ca','b5feff4c50e80514','b5feff4c50e80514',
        'e2feef1e682d8ac0','e2feef1e682d8ac0'];
    const tiles=ids.map((id,i)=>{
        view.setUint32(8*i,i,true);
        return {placedId:'v1:4bpp:'+id,annotation:i===0 ? {role:'obstacle'} :
            i===1 || i>=8 ? {role:'floor'} : {role:'wall',normals:['north']}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:1,y:0,height:-32},
        authoredHeights:[{x:0,y:4,height:0}]};
    const result=calculateHeights(input);
    assert.deepEqual(Array.from(result.heights.slice(2,8)),[-32,-32,-16,-16,0,0]);
    assert.deepEqual(Array.from(result.faceStatus.slice(0,8)),[0,0,1,1,1,1,1,1]);
    const conflict=calculateHeights({...input,authoredHeights:[{x:0,y:4,height:16}]});
    assert.equal(conflict.faceStatus[2],3);
    assert.equal(conflict.heights[8],16);
    tiles[0].placedId='unverified-obstacle';
    assert.equal(calculateHeights(input).faceStatus[2],0);
}
// A fitted short north bank can anchor the next bank through a dry terrace,
// but the retry cannot seed a third bank or borrow an unfitted crest.
{
    const width=1,height=12,grid=new ArrayBuffer(height*8),view=new DataView(grid);
    const ids=['59b4550f7d1390a3','412326bd8a38e2e5','b5feff4c50e80514','c6f437bf9945c543'];
    const tiles=ids.map((id,i)=>({placedId:'v1:4bpp:'+id,annotation:i===1 || i===2 ?
        {role:'wall',normals:['north']} : {role:'floor'}}));
    for (let y=0;y<height;y++) view.setUint32(8*y,y%4,true);
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:0,height:0}};
        const r=calculateHeights(input);
        assert.deepEqual(Array.from(r.heights.slice(5,7)),[32,48]);
        assert.deepEqual(Array.from(r.faceStatus.slice(5,7)),[1,1]);
        assert.equal(r.faceStatus[9],2);
        const conflict=calculateHeights({...input,authoredHeights:[{x:0,y:2,height:24}]});
        assert.equal(conflict.heights[2],24);
        assert.equal(conflict.faceStatus[2],3);
        assert.equal(conflict.faceStatus[5],2);
    }
}
// The outdoor north shelf requires exact artwork. Its matching outer
// floor edge can supply a datum, but a wall pin alone cannot.
{
    const width=1,height=6,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const ids=['59b4550f7d1390a3','ac442a5e11290261','b9de4310e8207ed5','6bf486568c0399ca',
        'b5feff4c50e80514','e2feef1e682d8ac0'];
    const tiles=ids.map((id,y)=>{
        view.setUint32(y*8,y,true);
        return {placedId:'v1:4bpp:'+id,annotation:y===1 ? {role:'obstacle',context_dependent:true} :
            y>1 && y<5 ? {role:'wall',normals:['north']} : {role:'floor'}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:0,y:0,height:-32}};
    const r=calculateHeights({...input,authoredHeights:[{x:0,y:1,height:-32},{x:0,y:5,height:16}]});
    assert.deepEqual(Array.from(r.faceStatus),[0,0,1,1,1,0]);
    assert.deepEqual(Array.from(r.heights.slice(1,6)),[-32,-32,-16,0,16]);
    const fromFloor=calculateHeights(input);
    assert.equal(fromFloor.faceStatus[2],1);
    assert.deepEqual(Array.from(fromFloor.heights.slice(2,5)),[-32,-16,0]);
    const conflictingShelf=calculateHeights({...input,authoredHeights:[{x:0,y:1,height:-24}]});
    assert.equal(conflictingShelf.faceStatus[2],3);
    tiles[3].placedId='v1:4bpp:3a37cd12d9e22dff';
    assert.deepEqual(Array.from(calculateHeights(input).heights.slice(2,5)),[-32,-16,0]);
    tiles[0].placedId='unverified-floor';
    assert.equal(calculateHeights({...input,authoredHeights:[{x:0,y:2,height:-32}]}).faceStatus[2],0);
}
// The shorter dry northeast return has two rises and a cap at the inland
// floor base, not a third rise inferred from the longer return.
{
    const ids=['2cc57778466aeb43','ced284ea84bcb160','7a0f2426248a0c4d',
        '413d14c7a8246310','a47421515e3c6c8d'];
    const width=ids.length,grid=new ArrayBuffer(width*8),view=new DataView(grid);
    const tiles=ids.map((id,x)=>{
        view.setUint32(8*x,x,true);
        return {placedId:'v1:4bpp:'+id,annotation:x===0||x===4 ? {role:'floor'} :
            {role:'wall',normals:['north_east']}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,
        bounds:{x0:0,y0:0,width,height:1},reference:{world:'light',x:4,y:0,height:0},
        authoredHeights:[{x:0,y:0,height:32}]};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights.slice(1,4)),[32,16,0]);
    assert.deepEqual(Array.from(r.faceStatus.slice(1,4)),[1,1,1]);
    const conflict=calculateHeights({...input,authoredHeights:[{x:0,y:0,height:48}]});
    assert.equal(conflict.faceStatus[3],3);
}
// Full-height northwest return: shelf texture phase is independent of the
// mirrored wall, and the fifth wall tile meets the plateau at its own base.
{
    const ids=['ac442a5e11290261','413d14c7a8246310','7a0f2426248a0c4d','9a89aeddb7be8cba',
        '7a0f2426248a0c4d','ced284ea84bcb160','25aad320871faf37'];
    const width=ids.length, height=1, grid=new ArrayBuffer(width*8), view=new DataView(grid);
    const tiles=ids.map((id,x)=>{
        const wall=x>0 && x<width-1;
        view.setUint32(x*8,x,true);
        view.setUint8(x*8+7,wall ? 1 : 0);
        return {placedId:'v1:4bpp:'+id,annotation:wall ? {role:'wall',normals:['north_east']} :
            x===0 ? {role:'obstacle',context_dependent:true} : {role:'floor'}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:6,y:0,height:64},authoredHeights:[{x:0,y:0,height:0}]};
    const r=calculateHeights(input);
    // The authored support is evidence for the fit, not a newly reached tile.
    assert.deepEqual(Array.from(r.heights.slice(1)),[0,16,32,48,64,64]);
    assert.deepEqual(Array.from(r.faceStatus),[0,1,1,1,1,1,0]);
    const wrongSupport=calculateHeights({...input,authoredHeights:[{x:0,y:0,height:8}]});
    assert.equal(wrongSupport.faceStatus[1],3);
    view.setUint8(7,1); // The other shelf texture phase gives the same height.
    assert.deepEqual(Array.from(calculateHeights(input).heights.slice(1)),[0,16,32,48,64,64]);
}
// A northwest return can terminate at a straight north splice, lose its
// outer shelf trim, or meet patterned floor directly. Match placed artwork
// without borrowing a height from the straight wall.
{
    const artwork={
        g:['8b4910f87dcaa021','floor',0], t:['a47421515e3c6c8d','floor',1],
        p:['0169757dfac0ee6c','floor',1], s:['ac442a5e11290261','obstacle',0],
        f:['c3a30a166bdae080','north_east',1], F:['413d14c7a8246310','north_east',1],
        b:['0b1ce67e241f42cf','north_east',1], B:['ad64dab80ecb8749','north_east',1],
        a:['7a0f2426248a0c4d','north_east',1], e:['9a89aeddb7be8cba','north_east',1],
        c:['ced284ea84bcb160','north_east',1], u:['25aad320871faf37','floor',0],
        S:['3a37cd12d9e22dff','north',1], N:['b5feff4c50e80514','north',0],
    };
    const rows=['gtsfbBSgg','tsFaeacNg','ggsFaeacu','ggpfbBbcu'];
    const width=rows[0].length,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=rows.flatMap(row=>Array.from(row)).map((key,i)=>{
        const [id,role,flip]=artwork[key];
        view.setUint32(i*8,i,true);
        view.setUint8(i*8+7,flip);
        return {placedId:'v1:4bpp:'+id,annotation:role==='floor'||role==='obstacle' ? {role} :
            {role:'wall',normals:[role]}};
    });
    const at=(x,y)=>y*width+x;
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:0,y:0,height:0}};
    const r=calculateHeights(input);
    for (const [y,profile] of [[0,[0,16,32]],[2,[0,16,32,48,64]],[3,[0,16,32,48,64]]]) {
        const foot=at(3,y);
        assert.deepEqual(Array.from(r.heights.slice(foot,foot+profile.length)),profile);
        assert.deepEqual(Array.from(r.faceStatus.slice(foot,foot+profile.length)),profile.map(()=>1));
    }
    assert.equal(r.faceStatus[at(6,0)],0); // The splice is not part of the diagonal fit.
    const conflict=calculateHeights({...input,authoredHeights:[{x:2,y:2,height:8}]});
    assert.equal(conflict.faceStatus[at(3,2)],3);
    tiles[at(6,0)].placedId='unverified-splice';
    tiles[at(2,3)].placedId='unverified-floor';
    const unmatched=calculateHeights(input);
    assert.equal(unmatched.faceStatus[at(3,0)],0);
    assert.equal(unmatched.faceStatus[at(3,3)],0);
}
// A flat north rim can run into grass-backed diagonal and side-wall turns.
// The terminal foot gets its own datum, even with a differently pinned body.
{
    const rows=[
        'BBBBBBBC1D1D0D1D0D1','BBBBBBC1F1G0H0H1H0H1',
        'BBBBBC1I1J1K1L0L1L0L1','BBBBC1F1M1K1NOOOO',
        'BBBC1I1J1K1NPBBBB','BBBF1M1K1NPBBBBB',
        'BBBQ1R1S2TBBBBBB','BBBV1W1S0TBBBBBB',
    ];
    const art={B:'8b4910f87dcaa021',C:'a47421515e3c6c8d',D:'59b4550f7d1390a3',F:'c3a30a166bdae080',
        G:'b9de4310e8207ed5',H:'412326bd8a38e2e5',I:'413d14c7a8246310',J:'7a0f2426248a0c4d',
        K:'ced284ea84bcb160',L:'b5feff4c50e80514',M:'0b1ce67e241f42cf',N:'93b68e730b76789f',
        O:'c6f437bf9945c543',P:'55e7d0d354e3b03c',Q:'34a2dd0fc9330d92',R:'54830d0346150f1b',
        S:'007992cecbf383de',T:'3134345677f00370',V:'69272a8645efaafa',W:'a638767899667c89'};
    const width=13,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=rows.flatMap(row=>row.match(/[A-Z][0-3]?/g)).map(([id,flip='0'],i)=>{
        view.setUint32(8*i,i,true);view.setUint8(8*i+7,Number(flip));
        const normal='GHL'.includes(id)?'north':'FIJKM'.includes(id)?'north_east':
            'QRVW'.includes(id)?'east':id==='S'?'west':null;
        return {placedId:'v1:4bpp:'+art[id],annotation:normal?{role:'wall',normals:[normal]}:{role:'floor'}};
    });
    assert.deepEqual(rows.map(row=>row.match(/[A-Z]/g).length),Array(height).fill(width));
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const r=calculateHeights({world:'light',mode:'manual',algorithm,grid,tiles,
            bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:2,y:1,height:0},
            authoredHeights:[{x:4,y:5,height:28}]});
        for (const [x,y,h] of [[7,1,0],[8,1,0],[6,2,0],[7,2,16],[8,2,32],[3,5,0]]) {
            assert.equal(r.faceStatus[y*width+x],1,`fit ${x},${y}`);
            assert.equal(r.heights[y*width+x],h,`base ${x},${y}`);
        }
        assert.equal(r.heights[5*width+4],28);
        if (algorithm === 'ground-anchored-walk') {
            // The ordinary horizontal diagonal section meets its grass rim
            // at the cap height, with no extra step onto the upper floor.
            assert.equal(r.heights[4*width+6],32);
            assert.equal(r.heights[4*width+7],32);
            assert.equal(r.heights[4*width+8],32);
        }
    }
}
// A compact north-wall turn mixes horizontal and stacked diagonal tiers.
// Both mirrored feet meet the lower floor; the clipped straight rows keep
// the two-row straight profile and never borrow the diagonal cap height.
{
    const rows=[
        'A0 B3 C3 D0 D0 E1 F1 F0 F1 F0 E0 D0 D0 C2 B2 A0',
        'B3 C3 D0 D0 E1 G1 H0 I0 I1 I0 G0 E0 D0 D0 C2 B2',
        'C3 D0 D0 E1 J1 K1 L1 M0 M1 L0 K0 J0 E0 D0 D0 C2',
        'D0 D0 E1 G1 N1 L1 O0 A0 A0 P0 L0 K0 G0 E0 D0 D0',
        'F1 F0 J1 K1 L1 O0 A0 A3 A0 A0 P0 L0 K0 J0 F1 F0',
        'I1 I0 N1 L1 O0 A0 A0 A2 A3 A0 A0 P0 L0 K0 H0 I0',
        'M1 M0 M1 O0 A0 A3 A0 A3 A0 A3 A0 A0 P0 M0 M1 M0',
        'A0 A0 A0 A0 A0 A2 A3 A2 A3 A2 A3 A0 A0 A0 A0 A0',
    ];
    const art=['e2feef1e682d8ac0','9fcce044a0c4f100','ab12bb9c0682533d','8b4910f87dcaa021',
        'a47421515e3c6c8d','59b4550f7d1390a3','c3a30a166bdae080','b9de4310e8207ed5',
        '412326bd8a38e2e5','413d14c7a8246310','7a0f2426248a0c4d','ced284ea84bcb160',
        'b5feff4c50e80514','0b1ce67e241f42cf','25aad320871faf37','2cc57778466aeb43'];
    const width=16,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=rows.flatMap(row=>row.split(' ')).map(([id,flip],i)=>{
        view.setUint32(8*i,i,true); view.setUint8(8*i+7,Number(flip));
        const normal='HIM'.includes(id)?'north':'GJKLN'.includes(id)?'north_east':null;
        return {placedId:'v1:4bpp:'+art[id.charCodeAt(0)-65],annotation:normal?{role:'wall',normals:[normal]}:{role:'floor'}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:4,y:0,height:0}};
        const r=calculateHeights(input);
        const expected=['.....000000.....','....01211210....','...012....210...','..012......210..','..12........21..','..1..........1..'];
        expected.forEach((row,y)=>[...row].forEach((tier,x)=>{
            if (tier==='.') return;
            const i=(y+1)*width+x;
            assert.equal(r.faceStatus[i],1,`${algorithm} fit ${x},${y+1}`);
            assert.equal(r.heights[i],16*Number(tier),`${algorithm} base ${x},${y+1}`);
        }));
        assert.equal(r.heights[3*width+7],32);
        const conflict=calculateHeights({...input,authoredHeights:[{x:5,y:2,height:24}]});
        assert.equal(conflict.heights[2*width+5],24);
        assert.equal(conflict.faceStatus[2*width+5],3);
    }
}
// A short diagonal with a stepped rim uses ground contacts at both clipped
// ends, including the floor beyond the shelf. The straight walls only
// verify the shape of the turn.
{
    const rows=['AABPPPPPP','EFGBPPPPP','JKLMBPPPP','NOKLGBPPP','PQOKLMBPP',
        'PPQOKLGTA','PPPQOKUGT','AAAAAOVWF','EFEFEFXYY','JJJJJJJJJ'];
    const art={A:'59b4550f7d1390a3',B:'a47421515e3c6c8d',E:'b9de4310e8207ed5',
        F:'412326bd8a38e2e5',G:'c3a30a166bdae080',J:'b5feff4c50e80514',K:'ced284ea84bcb160',
        L:'7a0f2426248a0c4d',M:'413d14c7a8246310',N:'c6f437bf9945c543',O:'206b2283a355a7f3',
        P:'8b4910f87dcaa021',Q:'55e7d0d354e3b03c',T:'ac442a5e11290261',U:'0b1ce67e241f42cf',
        V:'9a89aeddb7be8cba',W:'9b5793fdc96350de',X:'598d3b16f5a16c5f',Y:'6bf486568c0399ca'};
    const width=rows[0].length,height=rows.length, grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        view.setUint32(8*i,i,true);
        const normal='EFJY'.includes(k) ? 'north' : 'GKLMUVWX'.includes(k) ? 'north_east' : null;
        return {placedId:'v1:4bpp:'+art[k],annotation:normal ? {role:'wall',normals:[normal]} :
            {role:k==='T' ? 'obstacle' : 'floor'}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:6,y:1,height:0},
        authoredHeights:[{x:3,y:5,height:32},{x:4,y:6,height:32}]};
    const r=calculateHeights(input);
    for (const [x,y,h] of [[1,1,0],[2,1,0],[2,2,16],[4,3,0],[4,4,16],[4,5,32],
        [6,5,0],[6,6,16],[7,6,0],[7,7,16],[5,6,32]]) {
        assert.equal(r.faceStatus[at(x,y)],1);
        assert.equal(r.heights[at(x,y)],h,`diagonal at ${x},${y}`);
    }
    const conflict=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:5,y:6,height:48}]});
    assert.equal(conflict.heights[at(5,6)],48);
    assert.equal(conflict.faceStatus[at(5,6)],3);
    assert.equal(conflict.heights[at(1,1)],0);
}
// A short dry diagonal between straight side and north walls uses the
// lower floor for its 0/16/32 cross-section. The offset north cap remains
// part of the straight wall and matches its own neighboring cap at 16.
for (const flip of [0,1]) {
    const rows=['?????????????','??????ggggggg','??ECabtgggggg','???uCastggggg',
        '????uCabeeeee','?????uCaFFFFF','??????uNnnnnn','???????PPPPPP'];
    const art={
        g:['8b4910f87dcaa021','floor',0], u:[flip ? '93b68e730b76789f' : '206b2283a355a7f3','floor',flip],
        t:['a47421515e3c6c8d','floor',flip], e:['59b4550f7d1390a3','floor',flip],
        P:['c6f437bf9945c543','floor',flip], E:['34a2dd0fc9330d92','east',flip],
        C:['ced284ea84bcb160','north_east',flip], a:['7a0f2426248a0c4d','north_east',flip],
        b:['413d14c7a8246310','north_east',flip], s:['c3a30a166bdae080','north_east',flip],
        F:['b9de4310e8207ed5','north',flip], '?':['unknown','unknown',0],
        N:['b5feff4c50e80514','north',flip], n:['b5feff4c50e80514','north',1-flip],
    };
    const width=rows[0].length,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const xAt=x=>flip ? width-1-x : x, at=(x,y)=>y*width+xAt(x),tiles=[];
    for (let y=0;y<height;y++) for (let x=0;x<width;x++) {
        const i=at(x,y),[id,role,phase]=art[rows[y][x]];
        view.setUint32(i*8,i,true);
        view.setUint8(i*8+7,phase);
        tiles[i]={placedId:'v1:4bpp:'+id,annotation:role==='floor'||role==='unknown' ? {role} : {role:'wall',normals:[role]}};
    }
    const input={world:'light',mode:'manual',algorithm:'ground-anchored-walk',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:xAt(10),y:4,height:0}};
    const r=calculateHeights(input);
    for (const [x,y,h] of [[3,2,32],[4,2,16],[5,2,0],[4,3,32],[5,3,16],[6,3,0],
        [5,4,32],[6,4,16],[7,4,0],[6,5,32],[7,5,16],[7,6,16]]) {
        assert.equal(r.faceStatus[at(x,y)],1,`flip ${flip} at ${x},${y}`);
        assert.equal(r.heights[at(x,y)],h);
    }
    assert.equal(r.heights[at(7,7)],32);
    assert.notEqual(r.faceStatus[at(2,2)],1);
    const pinned=calculateHeights({...input,authoredHeights:[{x:xAt(5),y:2,height:8},{x:xAt(7),y:6,height:24}]});
    assert.equal(pinned.faceStatus[at(5,2)],3);
    assert.equal(pinned.heights[at(5,2)],8);
    assert.equal(pinned.heights[at(7,6)],24);
    tiles[at(8,4)].placedId='unverified-floor-edge';
    const unmatched=calculateHeights(input);
    assert.equal(unmatched.faceStatus[at(6,5)],0);
    assert.equal(unmatched.faceStatus[at(7,6)],0);
}
// A north bank with two inland shelf tiles meets the same plateau as its
// ordinary dry-floor variant. A conflicting authored shelf is not replaced.
{
    const ids=['59b4550f7d1390a3','412326bd8a38e2e5','b5feff4c50e80514',
        'a963ae72ef42d1f3','48b68b106e93c159','e2feef1e682d8ac0'];
    const width=1,height=ids.length,grid=new ArrayBuffer(height*8),view=new DataView(grid);
    const tiles=ids.map((id,y)=>{
        view.setUint32(y*8,y,true);
        return {placedId:'v1:4bpp:'+id,annotation:y===1 || y===2 ? {role:'wall',normals:['north']} :
            {role:y===3 || y===4 ? 'obstacle' : 'floor'}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:0,y:0,height:32}};
    const r=calculateHeights(input);
    assert.equal(r.stats.faceFit.solvedTiles,2);
    assert.deepEqual(Array.from(r.heights.slice(1,5)),[32,48,64,64]);
    const conflict=calculateHeights({...input,authoredHeights:[{x:0,y:3,height:80}]});
    assert.equal(conflict.faceStatus[1],3);
    assert.equal(conflict.heights[3],80);
}
// A west-facing wall at the view edge can fit from its verified inland
// contact even though the support is offscreen. A saved foot still wins.
{
    const ids=['34a2dd0fc9330d92','54830d0346150f1b','cb1154375e3956f0','54830d0346150f1b',
        '007992cecbf383de','e2feef1e682d8ac0'];
    const width=ids.length,grid=new ArrayBuffer(width*8),view=new DataView(grid);
    const tiles=ids.map((id,x)=>{
        view.setUint32(x*8,x,true);
        view.setUint8(x*8+7,[1,1,1,1,2,0][x]);
        return {placedId:'v1:4bpp:'+id,annotation:x===5 ? {role:'floor'} :
            {role:'wall',normals:[x===4 ? 'west' : 'east']}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height:1},
        reference:{world:'light',x:5,y:0,height:64}};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights),[0,16,32,48,64,64]);
    assert.equal(r.stats.faceFit.solvedTiles,5);
    const pinned=calculateHeights({...input,authoredHeights:[{x:0,y:0,height:8}]});
    assert.equal(pinned.faceStatus[0],3);
}
// The foot of this dry east bank touches level sand, but the connected
// sand also has an authored grade. A wall-free arrival can anchor the foot
// without treating the whole floor component as flat.
{
    const width=8,height=2,grid=new ArrayBuffer(width*height*8),view=new DataView(grid),tiles=[];
    const at=(x,y)=>y*width+x;
    for (let y=0;y<height;y++) {
        const ids=['e2feef1e682d8ac0','243048c6e737fd58',y?'54830d0346150f1b':'a638767899667c89',
            y?'34a2dd0fc9330d92':'69272a8645efaafa'];
        for (let x=0;x<width;x++) {
            view.setUint32(8*at(x,y),tiles.length,true);
            view.setUint8(8*at(x,y)+7,x===1?2*y:0);
            tiles.push({placedId:'v1:4bpp:'+(ids[x] ?? '07f409cad52651eb'),annotation:
                x>=1 && x<=3 ? {role:'wall',normals:['east']} : {role:'floor'}});
        }
    }
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:6,y:0,height:0},authoredHeights:[{x:7,y:1,height:-8}]};
    const r=calculateHeights(input);
    assert.equal(r.stats.faceFit.solvedTiles,6);
    for (let y=0;y<height;y++) assert.deepEqual(Array.from(r.heights.slice(at(1,y),at(5,y))),[32,16,0,0]);
    assert.equal(r.heights[at(7,1)],-8);
    // A sand reference seeded on the other side of an obstacle cannot
    // provide a foot datum across that obstacle.
    for (let y=0;y<height;y++) tiles[at(5,y)].annotation={role:'obstacle'};
    assert.equal(calculateHeights(input).faceStatus[at(3,0)],2);
}
// Stacked dry east banks: the lower crest supplies the upper foot via the
// intervening terrace. The upper foot must not take another entry step.
{
    const ids=['e2feef1e682d8ac0','243048c6e737fd58','54830d0346150f1b','34a2dd0fc9330d92',
        'e2feef1e682d8ac0','e2feef1e682d8ac0','243048c6e737fd58','54830d0346150f1b',
        '34a2dd0fc9330d92','07f409cad52651eb'];
    const width=ids.length,grid=new ArrayBuffer(width*8),view=new DataView(grid);
    const tiles=ids.map((id,x)=>{
        view.setUint32(x*8,x,true);
        view.setUint8(x*8+7,x===1 || x===6 ? 2 : 0);
        return {placedId:'v1:4bpp:'+id,annotation:[0,4,5,9].includes(x) ? {role:'floor'} :
            {role:'wall',normals:['east']}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height:1},
        reference:{world:'light',x:9,y:0,height:0}};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights.slice(1,5)),[64,48,32,32]);
    assert.deepEqual(Array.from(r.heights.slice(6,10)),[32,16,0,0]);
    assert.equal(r.stats.faceFit.solvedTiles,6);
    const local=calculateHeights({...input,reference:{world:'light',x:4,y:0,height:0}});
    assert.deepEqual(Array.from(local.heights.slice(1,5)),[32,16,0,0]);
    tiles[4].annotation={role:'obstacle'};
    const blocked=calculateHeights(input);
    assert.equal(blocked.faceStatus[3],0);
    assert.equal(blocked.faceStatus[8],1);
}
// Exact south doorway jamb and flanking feet, with a prop interrupting the
// outer contact. Leave the upper doorway and the prop out of the fit.
{
    const rows=[['','','9b2a8ad0517ebd2e'],['6294f047049d1faa','6294f047049d1faa','5764ed1a662419e5'],
        ['bd277c4be7bd4077','bd277c4be7bd4077','f00959b452703600'],
        ['2aa78fd7374f746a','2aa78fd7374f746a','99fc83b72f78eede'],['4871d36a8d834643','','']];
    const width=3,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=rows.flat().map((id,i)=>{
        view.setUint32(8*i,i,true);
        view.setUint8(8*i+7,i%3===1 && i>=3 && i<12 ? 1 : 0);
        const role=!id ? 'floor' : i===12 ? 'obstacle' : i%3===2 ? 'doorway' : 'wall';
        return {placedId:'v1:4bpp:'+id,annotation:{role,normals:i<12 && id ? ['south'] : []},weight:2};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:1,y:4,height:0}};
    const r=calculateHeights(input);
    assert.deepEqual(Array.from(r.heights.slice(9,12)),[0,0,0]);
    assert.deepEqual(Array.from(r.faceStatus.slice(8,13)),[0,1,1,1,0]);
    tiles[12].placedId='unverified-obstacle';
    assert.deepEqual(Array.from(calculateHeights(input).faceStatus.slice(9,12)),[0,1,1]);
}
// A shelf-backed recess has two full-height diagonal returns. Neither gets
// its base from a cardinal wall, and the straight end caps use nominal relief.
{
    const rows=[
        'A0B0C0D0E0F0G0H0I0I0I0I0I0I0I0I0I0I0I0I0I0',
        'J0J1K0L0M0L0N0G0H0I0I0I0I0I0I0H1O0O1O0O1O0',
        'P0P0Q0K0E0D0E0F0G0H0I0I0I0I0H1G1G0G0G0G0G0',
        'P3P0P0Q0K0L0M0L0N0G0O0O1O0O1G0N1R0S0R0S0R0',
        'P2P3P0P0Q0K0E0D0E0F0G0G0G0G0F1E1D1C1A0B0A0',
        'P3P0P3P0P0Q0K0L0M0T0R0S0R0S0T1M1L1K1J0J1J0',
        'P2P3P2P3P0P0Q0K0U0B0A0B0A0B0A0U1K1V0P0P0P0',
        'P3P0P3P0P3P0P0Q0J0J1J0J1J0J1J0J1V0P0P3P0W0',
        'P2P3P2P3P2P3P0P0P0P0P0P0P0P0P0P0P0P0P2P3P0',
    ];
    const ids=`e637c1c99bcd2d65 6bf486568c0399ca 3a37cd12d9e22dff ad64dab80ecb8749
        0b1ce67e241f42cf c3a30a166bdae080 ac442a5e11290261 a47421515e3c6c8d 8b4910f87dcaa021
        b5feff4c50e80514 ced284ea84bcb160 7a0f2426248a0c4d 9a89aeddb7be8cba 413d14c7a8246310
        59b4550f7d1390a3 e2feef1e682d8ac0 2cc57778466aeb43 412326bd8a38e2e5 b9de4310e8207ed5
        9b5793fdc96350de 598d3b16f5a16c5f 25aad320871faf37 98cabe24d381a230`.split(/\s+/);
    const width=21,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=ids.map((id,i)=>{
        const k=String.fromCharCode(65+i),normal='ABCJRS'.includes(k)?'north':'DEFKLMNTU'.includes(k)?'north_east':null;
        return {placedId:'v1:4bpp:'+id,annotation:{role:normal?'wall':k==='G'?'obstacle':'floor',normals:normal?[normal]:[]}};
    });
    rows.forEach((row,y)=>row.match(/../g).forEach(([k,f],x)=>{
        const i=8*(y*width+x);
        view.setUint32(i,k.charCodeAt(0)-65,true); view.setUint8(i+7,Number(f));
    }));
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:11,y:1,height:32},authoredHeights:[{x:6,y:5,height:96}]};
        const r=calculateHeights(input);
        for (const [x,y,h] of [[15,3,32],[14,4,32],[15,4,48],[16,4,64],
            [8,5,64],[14,5,48],[17,5,96],[7,6,96],[8,6,80],[15,6,80],[16,6,96],
            [8,7,80],[15,7,80],[10,7,64]]) {
            assert.equal(r.faceStatus[y*width+x],1,`${x},${y}`);
            assert.equal(r.heights[y*width+x],h);
        }
        // The walk also crosses the two unverified floor slots at x=9,14.
        const landing=algorithm==='ground-anchored-walk'?[8,9,10,11,12,13,14,15]:[8,10,11,12,13,15];
        for (const x of landing) assert.equal(r.heights[8*width+x],96);
        const conflict=calculateHeights({...input,authoredHeights:[{x:16,y:6,height:88}]});
        assert.equal(conflict.faceStatus[6*width+16],3);
        assert.equal(conflict.heights[6*width+16],88);
        // Shared roof art is also annotated as a contextual floor in the
        // live catalog. The outdoor bank pattern still verifies the shelf.
        const sharedShelf = tiles.map((tile,i) => i===6 ? {...tile,
            annotation:{role:'floor', normals:[], context_dependent:true}} : tile);
        for (const reference of [input.reference,{world:'light',x:6,y:5,height:96}]) {
            const contextual = calculateHeights({...input,tiles:sharedShelf,reference,
                authoredHeights:[...input.authoredHeights,{x:11,y:1,height:32}]});
            for (const [x,y] of [[15,4],[14,5]]) {
                const i=y*width+x;
                assert.equal(contextual.faceStatus[i],1);
                assert.equal(contextual.heights[i],48);
                assert.equal(contextual.conflicts[i],0);
            }
        }
    }
}
// At a shelf-backed short splice, the cap beside the straight foot verifies
// the surviving lower body. Both mirrored faces use the floor over the shelf.
for (const mirror of [false,true]) {
    const rows=['ABCDEEEE','FABGHIJI','KFALCHHH','EKFABMNM','EEKFAOPO'];
    const ids=`ced284ea84bcb160 7a0f2426248a0c4d c3a30a166bdae080 a47421515e3c6c8d
        8b4910f87dcaa021 206b2283a355a7f3 413d14c7a8246310 ac442a5e11290261
        59b4550f7d1390a3 59b4550f7d1390a3 55e7d0d354e3b03c 0b1ce67e241f42cf
        412326bd8a38e2e5 b9de4310e8207ed5 e637c1c99bcd2d65 6bf486568c0399ca`.split(/\s+/);
    const width=8,height=rows.length,mx=x=>mirror?width-1-x:x;
    const grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=ids.map((id,i)=>{
        const k=String.fromCharCode(65+i),normal='ABCGL'.includes(k)?'north_east':'MNOP'.includes(k)?'north':null;
        if (mirror && k==='F') id='93b68e730b76789f';
        return {placedId:'v1:4bpp:'+id,annotation:{role:normal?'wall':k==='H'?'obstacle':'floor',normals:normal?[normal]:[]}};
    });
    rows.forEach((row,y)=>[...row].forEach((k,x)=>{
        const i=8*(y*width+mx(x));
        view.setUint32(i,k.charCodeAt(0)-65,true);
        view.setUint8(i+7,k==='F'?0:Number('JK'.includes(k))^Number(mirror));
    }));
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:mx(5),y:1,height:0}};
        const r=calculateHeights(input);
        for (const [x,y,h] of [[2,2,32],[3,2,16],[4,2,0],[4,3,16]]) {
            assert.equal(r.faceStatus[y*width+mx(x)],1);
            assert.equal(r.heights[y*width+mx(x)],h);
        }
        const conflict=calculateHeights({...input,authoredHeights:[{x:mx(4),y:2,height:8}]});
        assert.equal(conflict.faceStatus[2*width+mx(4)],3);
        assert.equal(conflict.heights[2*width+mx(4)],8);
    }
}
// A raised north end climbs from its strip, while its clipped diagonal
// returns climb from the independently pinned ground outside the shelves.
{
    const rows=['aabsoiwppeiostaa','absgjkffFFKJGsta','bsduvummMMUVUDst',
        'sgjkjzccccZJKJGs','duvuzlpppprZUVUD'];
    const width=16,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const art={a:'8b4910f87dcaa021',b:'a47421515e3c6c8d',s:'ac442a5e11290261',
        w:'007992cecbf383de',e:'243048c6e737fd58',p:'e2feef1e682d8ac0',
        o:'69272a8645efaafa',i:'a638767899667c89',l:'25aad320871faf37',r:'2cc57778466aeb43',
        g:'413d14c7a8246310',j:'7a0f2426248a0c4d',k:'9a89aeddb7be8cba',
        u:'0b1ce67e241f42cf',v:'ad64dab80ecb8749',d:'c3a30a166bdae080',z:'ced284ea84bcb160',
        f:'412326bd8a38e2e5',m:'e637c1c99bcd2d65',c:'b5feff4c50e80514'};
    const tiles=[...rows.join('')].map((k,i)=>{
        const x=i%width, key=k.toLowerCase();
        const normal='gjkuvdz'.includes(key)?'north_east':'fmc'.includes(key)?'north':
            key==='w'?'west':'eoi'.includes(key)?'east':null;
        const role=normal?'wall':key==='s'?'obstacle':'floor';
        view.setUint32(i*8,i,true);
        view.setUint8(i*8+7,Number(key==='b'||x<6&&['north_east','east'].includes(normal)));
        const id=k==='F'?'b9de4310e8207ed5':k==='M'?'6bf486568c0399ca':art[key==='t'?'b':key];
        return {placedId:'v1:4bpp:'+id,annotation:{role,normals:normal?[normal]:[]}};
    });
    const authoredHeights=[{x:7,y:0,height:32},{x:8,y:0,height:32},
        ...[[1,1],[14,1],[0,2],[15,2]].map(([x,y])=>({x,y,height:0})),
        ...[6,7,8,9].map(x=>({x,y:4,height:64}))];
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:0,height:0},authoredHeights};
        const r=calculateHeights(input);
        for (let y=1;y<=3;y++) for (let x=6;x<=9;x++) {
            assert.equal(r.faceStatus[y*width+x],1,`straight: ${x},${y}`);
            assert.equal(r.heights[y*width+x],32+16*(y-1));
        }
        for (const [y,start,count] of [[1,3,3],[2,2,4]]) for (let n=0;n<count;n++) {
            for (const x of [start+n,15-start-n]) {
                assert.equal(r.faceStatus[y*width+x],1,`diagonal: ${x},${y}`);
                assert.equal(r.heights[y*width+x],16*n);
            }
        }
        const conflict=calculateHeights({...input,authoredHeights:[...authoredHeights,{x:6,y:1,height:40}]});
        assert.equal(conflict.heights[width+6],40);
        assert.equal(conflict.faceStatus[width+6],3);
    }
}
// A tiled rim and an exposed crest cap the same repeated south-facing bank.
// Their authored bases constrain the wall without becoming body tiles.
{
    const art = ['2efc39498638ed87', 'a17916435c3822e6', '2603a210d0b621ac',
        '83925106af5bba01', 'dfeb451b1999a076', '1c3ad3ebef625776', '7bcdc9d5b7243306', '8b4910f87dcaa021'];
    const tiles = art.map((id,i) => ({placedId:'v1:4bpp:'+id, annotation:{
        role:i===1 ? 'obstacle' : i===7 ? 'floor' : 'wall', normals:i===1 || i===7 ? [] : ['south'],
    }}));
    const rows = [[0,1], [2,2], [3,3], [4,4], [5,5], [2,2], [3,3], [4,4], [6,6], [7,7]];
    const width = 2, height = rows.length, grid = new ArrayBuffer(width*height*8), view = new DataView(grid);
    rows.flat().forEach((id,i) => view.setUint32(i*8,id,true));
    const authoredHeights = [{x:0,y:0,height:64},{x:1,y:0,height:64},{x:0,y:9,height:0},{x:1,y:9,height:0}];
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input = {world:'light',mode:'manual',algorithm,grid,tiles,authoredHeights,bounds:{x0:0,y0:0,width,height}};
        for (const [y,h] of [[9,0],[0,64]]) {
            const result = calculateHeights({...input,reference:{world:'light',x:0,y,height:h}});
            for (let row=1;row<=8;row++) for (let x=0;x<width;x++) {
                const i = row*width+x;
                assert.equal(result.faceStatus[i],1);
                assert.equal(result.heights[i],8*(8-row));
                assert.equal(result.conflicts[i],0);
            }
        }
        const mismatch = calculateHeights({...input,reference:{world:'light',x:0,y:9,height:0},
            authoredHeights:authoredHeights.map(pin=>pin.y===0 ? {...pin,height:72} : pin)});
        assert.equal(mismatch.faceStatus[8*width],3);
        assert.equal(mismatch.heights[0],72);
    }
}
// A short bank can reach a pinned stone rail tagged as a wall. Along the
// clipped end, use the matching row of the complete column, not the side wall.
{
    const rows = ['WRR', 'WAD', 'WKB', 'WWV', 'WWF', 'GGG'];
    const art = {W:'2246afa6b07ea180',R:'a17916435c3822e6',A:'b3725264f64fffd2',
        D:'2603a210d0b621ac',K:'e4825cdae86d59e0',B:'83925106af5bba01',
        V:'dfeb451b1999a076',F:'7bcdc9d5b7243306',G:'8b4910f87dcaa021'};
    const width=3, height=rows.length, grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
    const tiles=[...rows.join('')].map((key,i)=>{
        view.setUint32(i*8,i,true);
        return {placedId:'v1:4bpp:'+art[key], annotation:{role:key==='G' ? 'floor' : key==='K' ? 'wall_corner' : 'wall',
            normals:key==='G' ? [] : key==='W' ? ['east'] : key==='K' ? ['south','east'] : ['south']}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:2,y:5,height:32},authoredHeights:[{x:2,y:0,height:64}]};
        const result=calculateHeights(input);
        for (const [i,h] of [[4,56],[5,56],[7,48],[8,48],[11,40],[14,32]]) {
            assert.equal(result.faceStatus[i],1);
            assert.equal(result.heights[i],h);
            assert.equal(result.conflicts[i],0);
        }
        const mismatch=calculateHeights({...input,authoredHeights:[{x:2,y:0,height:72}]});
        assert.equal(mismatch.faceStatus[14],3);
        assert.notEqual(mismatch.faceStatus[4],1);
        assert.equal(mismatch.heights[2],72);
    }
}
// A four-tile statue base can cover a pinned south crest and the end of
// an adjoining side plane. Both faces retain their own pitch and contact.
{
    const rows = ['GGGGGGGG', 'GFECLLLL', 'GfecLLLL', 'GFECLLLL', 'GfeOLLLL', 'GFEOLLLL',
        'GfeOLLLL', 'GFETUXTS', 'GGODDDDD', 'GGOBBBBB', 'GGOVVVVV', 'GGOAAAAA', 'GGGGGGGG'];
    const art = {F:'34a2dd0fc9330d92',f:'69272a8645efaafa',E:'54830d0346150f1b',e:'a638767899667c89',
        C:'007992cecbf383de',c:'007992cecbf383de',T:'a1cb65ab4df909db',U:'68b32b1ce1574cff',
        X:'68b32b1ce1574cff',D:'2603a210d0b621ac',B:'83925106af5bba01',V:'dfeb451b1999a076',
        A:'7bcdc9d5b7243306',G:'8b4910f87dcaa021',S:'2efc39498638ed87'};
    const width=rows[0].length, height=rows.length;
    const grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
    const tiles=[...rows.join('')].map((key,i)=>{
        view.setUint32(i*8,i,true);
        const flip='FEfe'.includes(key) ? 1 : key==='C' ? 2 : key==='X' || i===7*width+6 ? 1 : 0;
        view.setUint8(i*8+7,flip);
        const normals='FEfe'.includes(key) ? ['east'] : 'Cc'.includes(key) ? ['west'] : 'SDBVA'.includes(key) ? ['south'] : [];
        return {placedId:art[key] ? 'v1:4bpp:'+art[key] : undefined,
            annotation:{role:normals.length ? 'wall' : key==='G' || key==='L' ? 'floor' : 'obstacle',normals}};
    });
    const authoredHeights=[...[2,3,4,5,6].map(y=>({x:3,y,height:160})),
        ...[3,4,5,6,7].map(x=>({x,y:7,height:160}))];
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:4,y:12,height:128},authoredHeights};
        const result=calculateHeights(input);
        for (let y=8;y<=11;y++) for (let x=3;x<=6;x++) {
            const i=y*width+x;
            assert.equal(result.faceStatus[i],1);
            assert.equal(result.heights[i],128+8*(11-y));
            assert.equal(result.conflicts[i],0);
        }
        assert.equal(result.faceStatus[6*width+2],1);
        assert.equal(result.heights[6*width+2],144);
        const mismatch=calculateHeights({...input,reference:{...input.reference,height:120}});
        assert.notEqual(mismatch.faceStatus[11*width+4],1);
        assert.equal(mismatch.heights[7*width+4],160);
    }
}
// At a stepped turn, incomplete columns inherit the fitted south-wall
// contour. The stone rim and exposed lip use the crest's placement base.
{
    const rows = ['GGGGGGG', 'WTTTTLG', 'WRRRRCG', 'WADDDDD', 'WKBBBBB', 'WWQVVVV',
        'WWJSSSS', 'WWWADDD', 'WWWKBBB', 'WWWWQVV', 'WWWWJFF', 'WWWWGGG'];
    const art = {
        G:'8b4910f87dcaa021', L:'333c379178286bd3', W:'2246afa6b07ea180',
        T:'caa7ae7d5137d3a4', R:'a17916435c3822e6', C:'2efc39498638ed87',
        D:'2603a210d0b621ac', B:'83925106af5bba01', A:'b3725264f64fffd2',
        Q:'359af86d26cb0246', S:'1c3ad3ebef625776', F:'7bcdc9d5b7243306',
        K:'e4825cdae86d59e0', J:'bf9b2cc06dc809e8', V:'dfeb451b1999a076',
    };
    const width=rows[0].length, height=rows.length;
    for (const mirrored of [false,true]) {
        const xAt=x=>mirrored ? width-1-x : x;
        const at=(x,y)=>y*width+xAt(x);
        const grid=new ArrayBuffer(width*height*8), view=new DataView(grid);
        const tiles=[];
        rows.forEach((row,y)=>[...row].forEach((k,x)=>{
            const normals=k==='W' ? ['east'] : 'KJ'.includes(k) ? ['south','east'] :
                'CDBAQSFV'.includes(k) ? ['south'] : [];
            const role='GL'.includes(k) ? 'floor' : 'TR'.includes(k) ? 'obstacle' :
                normals.length===2 ? 'wall_corner' : 'wall';
            view.setUint32(at(x,y)*8,tiles.length,true);
            view.setUint8(at(x,y)*8+7,Number(mirrored));
            tiles.push({placedId:'v1:4bpp:'+art[k],annotation:{role,normals}});
        }));
        const authoredHeights=[1,2,3,4,5].map(x=>({x:xAt(x),y:2,height:64}));
        authoredHeights.push({x:xAt(5),y:11,height:0});
        for (const algorithm of ['ground-anchored','ground-anchored-walk']) for (const [y,h] of [[11,0],[2,64]]) {
            const input={world:'light',mode:'manual',algorithm,grid,tiles,authoredHeights,
                bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:xAt(5),y,height:h}};
            const result=calculateHeights(input);
            for (const [x,row,base] of [[1,3,56],[1,4,48],[2,5,40],[2,6,32],[3,7,24],
                [3,8,16],[4,9,8],[4,10,0],[1,1,64],[2,1,64],[5,1,64],[5,0,64]]) {
                assert.equal(result.heights[at(x,row)],base,`${algorithm}: (${x},${row})`);
                assert.equal(result.conflicts[at(x,row)],0);
                if (row>=3) assert.equal(result.faceStatus[at(x,row)],1);
            }
            const pinned=calculateHeights({...input,authoredHeights:[...authoredHeights,{x:xAt(1),y:3,height:72}]});
            assert.equal(pinned.faceStatus[at(1,3)],0);
            if (pinned.assigned[at(1,3)]) assert.equal(pinned.heights[at(1,3)],72);
        }
    }
}
// An inset doorway fits its jambs and lintel, not the opening. The lower
// terrace and upper plateau agree on 8 units per row.
{
    const rows=['PPPP','CCCC','TLLT','A..A','B..B','FSSF','GGGG'];
    const art={P:'e2feef1e682d8ac0',C:'2efc39498638ed87',T:'9b2a8ad0517ebd2e',
        L:'e88bdbe733593c93',A:'5764ed1a662419e5',B:'f00959b452703600',
        F:'99fc83b72f78eede',S:'968e932b9deeef2a',G:'8b4910f87dcaa021'};
    const width=4,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=[...rows.join('')].map((k,i)=>{
        view.setUint32(i*8,i,true); view.setUint8(i*8+7,Number(i%width>=2));
        const role='TLABF'.includes(k)?'doorway':k==='C'?'wall':k==='.'?'out-of-bounds':'floor';
        return {placedId:'v1:4bpp:'+art[k],annotation:{role,normals:['doorway','wall'].includes(role)?['south']:[]}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:6,height:32},authoredHeights:[{x:1,y:3,height:32}]};
        const r=calculateHeights(input);
        for (const i of [8,9,10,11,12,15,16,19,20,23]) {
            assert.equal(r.faceStatus[i],1);
            assert.equal(r.heights[i],32+8*(5-Math.floor(i/width)));
        }
        assert.equal(r.assigned[13],0);
        assert.equal(r.faceStatus[13],0);
        const conflict=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:3,y:5,height:36}]});
        assert.equal(conflict.faceStatus[23],3);
        assert.equal(conflict.heights[23],36);
    }
}
// A terrace interrupts a taller south bank. Its mirrored trim supplies the
// contact for the two clipped corner columns as well as the floor span.
{
    const rows=['PPPPP','CCCCC','DDDDD','EEEEE','BBBBB','FFFFF','LTGTR','GGGGG'];
    const art={P:'e2feef1e682d8ac0',C:'2efc39498638ed87',D:'2603a210d0b621ac',E:'83925106af5bba01',
        B:'dfeb451b1999a076',F:'7bcdc9d5b7243306',T:'9c9b80f3ad126755',G:'8b4910f87dcaa021',
        L:'e72874d8f7f650dd',R:'4f671d5585dfd329'};
    const width=5,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=[...rows.join('')].map((k,i)=>{
        view.setUint32(i*8,i,true); if(i===6*width+3)view.setUint8(i*8+7,1);
        const normal=k==='L'?'south_west':k==='R'?'south_east':'CDEBF'.includes(k)?'south':null;
        return {placedId:'v1:4bpp:'+art[k],annotation:normal?{role:'wall',normals:[normal]}:{role:'floor'}};
    });
    const r=calculateHeights({world:'light',mode:'manual',algorithm:'ground-anchored-walk',grid,tiles,
        bounds:{x0:0,y0:0,width,height},reference:{world:'light',x:2,y:7,height:32},
        authoredHeights:[{x:2,y:0,height:64}]});
    for (let i=width;i<6*width;i++) {
        assert.equal(r.faceStatus[i],1);
        assert.equal(r.heights[i],32+8*(5-Math.floor(i/width)));
    }
}
// A south shoreline's upper straight bank has ordinary plateau behind its
// crest. At the turn, verify the lip and same-face row; do not use either
// the straight wall or the obstacle base as the diagonal datum.
{
    const art={
        P:['e2feef1e682d8ac0','floor',0], L:['8c4794aab55110e1','obstacle',0],
        I:['2e89b99a1ee08731','obstacle',1], O:['b92ce34e395b778b','obstacle',1],
        C:['2efc39498638ed87','south',0], a:['2603a210d0b621ac','south',0],
        b:['83925106af5bba01','south',0], c:['dfeb451b1999a076','south',0],
        F:['1d7b4127520356bc','south',0], W:['f27f1b88ca1911bf','water',0],
        w:['913d0774333ea503','water',0], Z:['4f671d5585dfd329','south_east',0],
        d:['e015e2b9b61ccc83','south_east',0], e:['80431d942160a300','south_east',0],
        f:['810e488de1dc27cb','south_east',0], g:['90f8e1170ad1de20','south_east',0],
        h:['64daa9c9f0e46711','south_east',0], j:['2e33ab61cc3dd0b6','south_east',0],
    };
    const rows=['........P','........C','........a','........b','........c',
        '..OIZjhgF','PLIZfedwW','CCZjhgwWW','aafedwWWW','bbhgwWWWW','ccdwWWWWW','FFwWWWWWW','WWWWWWWWW'];
    const width=9,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=rows.join('').split('').map((key,i)=>{
        const [id,kind,flip]=art[key] ?? ['unused','obstacle',0];
        view.setUint32(8*i,i,true);
        view.setUint8(8*i+7,flip);
        const wall=kind.startsWith('south');
        return {placedId:'v1:4bpp:'+id,annotation:{role:wall?'wall':kind==='water'?'floor':kind,
            water:kind==='water',normals:wall?[kind]:[]}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:8,y:6,height:-32}};
    const feet=[[7,5],[8,5],[6,6],[5,7],[4,8],[3,9],[2,10],[0,11],[1,11]];
    const r=calculateHeights(input);
    for (const [x,y] of feet) {
        assert.equal(r.heights[y*width+x],x===8 || y===11 ? -32 : -24,`shore foot ${x},${y}`);
        assert.equal(r.faceStatus[y*width+x],1,`shore foot ${x},${y}`);
    }
    // The exact water/foot pair and visible body rows suffice when the
    // viewport cuts off the upper bank's crest or inland contact.
    for (const top of [1,2,3,4]) {
        const cropped=calculateHeights({...input,grid:grid.slice(8*width*top),
            bounds:{x0:0,y0:top,width,height:height-top}});
        for (const [x,y] of feet) {
            const i=(y-top)*width+x;
            assert.equal(cropped.heights[i],x===8 || y===11 ? -32 : -24,`cropped shore foot ${x},${y}, top=${top}`);
            assert.equal(cropped.faceStatus[i],1);
        }
    }
    // Replace a visible body tile; this is not a crop.
    const bodyTile=tiles[2*width+8];
    const bodyId=bodyTile.placedId;
    bodyTile.placedId='unverified-body';
    const malformed=calculateHeights({...input,grid:grid.slice(8*width),
        bounds:{x0:0,y0:1,width,height:height-1}});
    assert.equal(malformed.faceStatus[(5-1)*width+8],0);
    bodyTile.placedId=bodyId;
    const conflict=calculateHeights({...input,authoredHeights:[{x:8,y:5,height:-16}]});
    assert.equal(conflict.faceStatus[5*width+8],3);
    assert.equal(conflict.faceStatus[5*width+7],1); // Separate diagonal evidence.
    tiles[6*width+1].placedId='unverified-lip';
    const missingLip=calculateHeights(input);
    assert.equal(missingLip.faceStatus[11*width+1],0);
    assert.equal(missingLip.faceStatus[11*width],1);
}
// Distant, connected terrain pins must not veto an independently supported
// shoreline, or cause its local base to be painted across the whole river.
{
    const width=8,height=8,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const ids=['e2feef1e682d8ac0','2efc39498638ed87','2603a210d0b621ac','83925106af5bba01',
        'dfeb451b1999a076','1d7b4127520356bc','f27f1b88ca1911bf'];
    const tiles=Array.from({length:width*height},(_,i)=>{
        const x=i%width,y=Math.floor(i/width),wall=x===0 && y>0 && y<6;
        view.setUint32(8*i,i,true);
        return {placedId:'v1:4bpp:'+ids[x===0 && y<6?y:y>=6?6:0],
            annotation:{role:wall?'wall':y===0 || y>=6?'floor':'obstacle',water:y>=6,normals:wall?['south']:[]}};
    });
    const input={world:'light',mode:'manual',algorithm:'ground-anchored',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:0,y:7,height:-32},authoredHeights:[
            {x:7,y:6,height:-48},{x:6,y:0,height:64},{x:7,y:0,height:80},
        ]};
    const foot=5*width, result=calculateHeights(input);
    assert.equal(result.faceStatus[foot],1);
    assert.equal(result.heights[foot],-32);
    // Only the verified tile immediately above the crest joins the fitted
    // wall. The inland floor keeps its independent directional heights.
    const baseline=calculateHeights({...input,algorithm:'directional'});
    assert.notEqual(baseline.heights[0],0);
    assert.equal(result.heights[0],0);
    assert.deepEqual(Array.from(result.heights.slice(1,width)),[0,0,0,0,0,64,80]);
    // The hybrid feeds that verified contact back into the ordinary walk.
    // It reaches beyond the crest without rewriting the authored grade.
    for (const world of ['light','dark']) {
        const walk=calculateHeights({...input,world,reference:{...input.reference,world},algorithm:'ground-anchored-walk'});
        assert.deepEqual(walk.faceStatus,result.faceStatus);
        assert.deepEqual(Array.from(walk.heights.slice(0,width)),[0,0,0,0,0,0,64,80]);
        assert.equal(walk.heights[foot],-32);
        assert.equal(walk.heights[6*width+7],-48);
        assert.ok(walk.stats.fittedWalk.contacts>0);
    }
    assert.equal(result.heights[6*width+7],-48);
    assert.equal(result.heights[7],80);
    for (const pin of [{x:1,y:6,height:-48},{x:0,y:0,height:8},{x:0,y:5,height:-16}]) {
        const conflict=calculateHeights({...input,authoredHeights:[...input.authoredHeights,pin]});
        assert.equal(conflict.faceStatus[foot],3);
    }
}
// Complete reference island. Withhold its placement offsets, except for
// the water reference. The two side-to-diagonal toes have identical
// mirrored geometry but differing authored bases: keep the exact pin
// authoritative rather than encoding the asymmetry as a direction rule.
{
    const rows = [
        ['A0A0A0A0B3C0D3E2E3E2E3E2E3E2E3E2E3D2C0C0C0C0C0C0', '........................'],
        ['A0A0A0F3C2D3G1H2H3H2H3H2H3H2H3H2H3G0D2C0C0C0C0C0', '........................'],
        ['A0A0F3C0D3G1I1J1J0J1J0J1J0J1J0J1J0I0G0D2C0C0C0C0', '.....aaccccccccccaa.....'],
        ['A0F3C2D3G1I1K1L1M0M1M0M1M0M1M0M1L0K0I0G0D2C0C0C0', '....aaceeeeeeeeeecaa....'],
        ['F3C0D3G1I1N1L1O0P0P0P0P0P0P0P0P0Q0L0K0I0G0D2C0C0', '...aaceeeeeeeeeeeecaa...'],
        ['C2D3G1I1K1L1O0R0S0S1A0A0A0A0A0A0R1Q0L0K0I0G0D2C0', '..aaceeeeeeeeeeeeeecaa..'],
        ['D3G1I1N1L1O0R0A0A0A0A0A0S0S1A0A0A0R1Q0L0K0I0G0D2', '..aceeeeeeeeeeeeeeeeca..'],
        ['T3U3V3W1X2Y0A0A0A0A0Z0Z1A0A0S0S1A0A0Y1a2W0V2U2T2', '..aceeeeeeeeeeeeeeeeca..'],
        ['T1U1V1b1X0Y0A0A0A0A0c0c1A0A0A0A0A0A0Y1a0b0V0U0T0', '..aceeeeeeeeeeeeeeeeca..'],
        ['T3U3V3W1X2Y0A0A0A0A0A0A0A0A0A0A0A0A0Y1a2W0V2U2T2', '..aceeeeeeeeeeeeeeeeca..'],
        ['T1U1V1b1X0Y0A0A0A0A0S0S1A0A0A0A0A0A0Y1a0b0V0U0T0', '..aceeeeeeeeeeeeeeeeca..'],
        ['T3U3V3d1e0f0g0A0A0A0A0A0A0A0A0A0A0g1f1h0d0V2U2T2', '..aceeeeeeeeeeeeeeeeca..'],
        ['T1U1V1i1j1e0f0g0S0S1A0A0A0A0A0A0g1f1h0j0i0V0U0T0', '..bcdeeeeeeeeeeeeeedca..'],
        ['D1k1l1m1n1o1e0f0p0p0p0p0p0p0p0p0f1h0o0n0m0l0k0D0', '..abcdeeeeeeeeeeeedcba..'],
        ['C0D1k1l1q1i1j1e0r0r1r0r1r0r1r0r1h0j0i0q0l0k0D0C0', '..aabcdeeeeeeeeeedcbaa..'],
        ['C0C0D1k1l1m1n1o1s0t0s0t0s0t0s0t0o0n0m0l0k0D0C0C0', '...aabcddddddddddcbaa...'],
        ['C0C0C0D1k1l1q1i1u0v0u0v0u0v0u0v0i0q0l0k0D0C0C0C0', '....aabccccccccccbaa....'],
        ['C0C0C0C0D1k1l1m1w0x0w0x0w0x0w0x0m0l0k0D0C0C0C0C0', '.....aabbbbbbbbbbaa.....'],
        ['y0C0C0C0C0D1k1l1z0z1z0z1z0z1z0z1l0k0D0C0C0C0C0C0', '.......aaaaaaaaaaa......'],
        ['C0C0C0C0C0C0D1k1H0H1H0H1H0H1H0H1k0D0C0C0C0C0C0C0', '........................'],
        ['C0C0C0C0C0C0C0D1E0E1E0E1E0E1E0E1D0C0C0C0C0C0C0C0', '........................'],
    ];
    const ids = (`8b4910f87dcaa021 9abcd757c173a5a4 69734eda678d3c61 843ab9a2e64c0ff3 cfe1778d8f477d09
        67277f8c6f159fd5 8c8f752965e1f695 f27f1b88ca1911bf 3135d1216d41e1a3 2fd949479cbccda8
        7a0f2426248a0c4d ced284ea84bcb160 b5feff4c50e80514 0b1ce67e241f42cf 93b68e730b76789f
        c6f437bf9945c543 206b2283a355a7f3 55e7d0d354e3b03c 0169757dfac0ee6c db6660d766f076f1
        76bdd079dd46c60f a5070b125238a5f8 54830d0346150f1b 007992cecbf383de 3134345677f00370
        161e740bf3a361e7 243048c6e737fd58 a638767899667c89 6c75101403f9bbe4 0864d183c817164c
        e72874d8f7f650dd 6231ed813d9645ff 75f83d6e3bc41a88 4f671d5585dfd329 64daa9c9f0e46711
        2e33ab61cc3dd0b6 2b9251914af32089 913d0774333ea503 e015e2b9b61ccc83 80431d942160a300
        810e488de1dc27cb 333c379178286bd3 90f8e1170ad1de20 2efc39498638ed87 2603a210d0b621ac
        f061aa03f7444669 83925106af5bba01 efcff172dbcd3719 dfeb451b1999a076 2e8256ffe7c20016
        681fb234c47116d6 1d7b4127520356bc`).split(/\s+/);
    const labels = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz';
    const tiles = ids.map((id,i) => {
        const key = labels[i];
        const normal = 'JM'.includes(key) ? 'north' : 'KLN'.includes(key) ? 'north_east' :
            'VWab'.includes(key) ? 'east' : key === 'X' ? 'west' : key === 'e' ? 'south_west' :
            'hijmnoq'.includes(key) ? 'south_east' : 'rstuvwxz'.includes(key) ? 'south' : undefined;
        return {placedId:'v1:4bpp:'+id, weight:'Xaehrz'.includes(key) ? 4 : 'KN'.includes(key) ? 16 : 8,
            annotation:{role:key === 'd' ? 'wall_corner' : normal ? 'wall' : 'Zc'.includes(key) ? 'obstacle' : 'floor',
                normals:key === 'd' ? ['south','east'] : normal ? [normal] : [], water:'BDEGHITUkly'.includes(key)}};
    });
    const width=24,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    rows.forEach(([art],y) => art.match(/../g).forEach(([key,flip],x) => {
        view.setUint32(8*(y*width+x),labels.indexOf(key),true);
        view.setUint8(8*(y*width+x)+7,Number(flip));
    }));
    for (const world of ['light','dark']) for (const pinToe of [false,true]) {
        const result=calculateHeights({world,grid,tiles,mode:'manual',algorithm:'ground-anchored-walk',
            bounds:{x0:0,y0:0,width,height},reference:{world,x:10,y:19,height:-32},
            authoredHeights:pinToe ? [{x:2,y:12,height:-24}] : []});
        let compared=0;
        rows.forEach(([,expected],y) => Array.from(expected).forEach((key,x) => {
            if (key === '.') return;
            const h = !pinToe && x===2 && y===12 ? -32 : ('abcde'.indexOf(key)-4)*8;
            assert.equal(result.heights[y*width+x],h,`reference island ${world}, ${x},${y}`);
            compared++;
        }));
        assert.equal(compared,307);
    }
}
// A full north return supplies the terrace between two dry banks. At the
// map edge the second bank loses its cap and eventually its body offscreen.
{
    const art = [
        'A1B1C0C0B0A0A1B1C0C0C0C0',
        'D0E0D0E0D0E0D0E0D0E0F0G0',
        'H0I0H0I0H0I0H0I0J0K0L0M0',
        'N0N1N0N1N0N1N0N1O0P0Q0P0',
        'R0R0R0R0R0R0R0R0S0O0L0K0',
        'T0R0R3R0R3R0T0R0R0S0O0P0',
        'R0U0R2R3R2R3R0U0R0R0S0O0',
        'R3R0R3R0U0R0R3R0U0R0R0V2',
        'R2R3R2R3R0R0R2R3R0R0R0V0',
        'R3R0T0R0R3R0U0R0T0R0R0V2',
        'R2R3R0U0R2R3R0R0U0T0R0V0',
        'U0R0R3R0R3R0R3R0R3R0R0V2',
        'R0R0R2R3R2R3R2R3R2R3R0V0',
        'W0C0C0C0C0C0X0X1C0C0Y1V2',
        'G0W0C0C0C0C0C0C0C0C0Y1V0',
        'F0G0W0C0C0C0X0X1C0C0Y1V2',
        'L0M0G0W0C0C0C0C0C0C0Y1V0',
        'Q0P0F0G0W0C0C0C0C0C0Y1V2',
        'L0K0L0M0G0W0C0C0C0C0Y1V0',
        'O0P0Q0P0F0G0W0C0C0C0Y1V2',
        'S0O0L0K0L0M0G0W0X0X1Y1V0',
        'R0S0O0P0Q0P0F0G0C0C0Y1V2',
        'R0R0S0O0L0K0L0M0C0C0Y1V0',
    ];
    const ids=(`a7320c2f2656375e fa04bb784cb34373 8b4910f87dcaa021 412326bd8a38e2e5 b9de4310e8207ed5
        413d14c7a8246310 ac442a5e11290261 e637c1c99bcd2d65 6bf486568c0399ca 3a37cd12d9e22dff
        ad64dab80ecb8749 0b1ce67e241f42cf c3a30a166bdae080 b5feff4c50e80514 ced284ea84bcb160
        7a0f2426248a0c4d 9a89aeddb7be8cba e2feef1e682d8ac0 2cc57778466aeb43 98cabe24d381a230
        4137c4b2874cbeba 243048c6e737fd58 a47421515e3c6c8d 0169757dfac0ee6c 3134345677f00370`).split(/\s+/);
    const width=18,height=art.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const tiles=ids.map((id,i)=>{
        const k=String.fromCharCode(65+i), normal='DEHIJN'.includes(k) ? 'north' :
            'FKLMOPQ'.includes(k) ? 'north_east' : k==='V' ? 'east' : undefined;
        return {placedId:'v1:4bpp:'+id,weight:'HIJKLPQ'.includes(k)?16:k==='V'?4:8,
            annotation:{role:normal?'wall':'ABG'.includes(k)?'obstacle':'floor',normals:normal?[normal]:[]}};
    });
    const outer=['C0C0C0C0C0C0','W0C0C0C0C0C0','G0W0C0C0C0C0','F0G0W0C0C0C0',
        'L0M0G0W0C0C0','Q0P0F0G0C0C0','L0K0L0M0C0C0'];
    art.forEach((row,y)=>(row+(outer[y]??'A0A0A0A0A0A0')).match(/../g).forEach(([k,f],x)=>{
        const i=y*width+x;
        view.setUint32(8*i,k.charCodeAt(0)-65,true);
        view.setUint8(8*i+7,Number(f));
    }));
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',algorithm,mode:'manual',grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:2,y:0,height:-32},
            authoredHeights:[...Array.from({length:width},(_,x)=>({x,y:0,height:-32})),
                {x:12,y:1,height:-32},{x:12,y:2,height:-32},{x:13,y:2,height:-32},
                {x:13,y:3,height:-32},{x:14,y:4,height:-32},{x:15,y:5,height:-32}]};
        const r=calculateHeights(input);
        for (let y=5;y<=20;y++) for (let x=0;x<9;x++) {
            const i=y*width+x, toe=y-15;
            const expected=y<15 || x>toe ? 32 : y===20 && x===0 ? (algorithm==='ground-anchored'?64:96) : 32+16*(toe-x);
            assert.equal(r.heights[i],expected,`map-edge terrace ${algorithm} ${x},${y}`);
            if (y>=15 && x<=toe && !(y===20 && x===0)) assert.equal(r.faceStatus[i],1);
        }
        const pinned=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:0,y:14,height:24}]});
        assert.equal(pinned.heights[14*width],24);
    }
}
// A tall southwest shoreline repeats the diagonal tiers and joins a
// staggered cap. Alternate rows must agree on the water datum.
{
    const art=['....GC......','....BDC.....','....EFGC....',
        '....WABDH...','....WWEFGI..','.....WWABSX.'];
    const width=12,height=art.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const ids={A:'e015e2b9b61ccc83',B:'80431d942160a300',D:'810e488de1dc27cb',H:'6e70b4203c061340',
        E:'90f8e1170ad1de20',F:'64daa9c9f0e46711',G:'2e33ab61cc3dd0b6',I:'61c85815dc57111b',
        C:'e72874d8f7f650dd',W:'913d0774333ea503',S:'af519825aac784d4',X:'cb1154375e3956f0'};
    const tiles=[];
    for(const [y,row] of art.entries()) {
        assert.equal(row.length,width);
        for(const [x,k] of Array.from(row).entries()) {
            const i=y*width+x;
            view.setUint32(8*i,tiles.length,true);
            view.setUint8(8*i+7,k==='C'?0:1);
            tiles.push(k==='.'?null:{placedId:'v1:4bpp:'+ids[k],annotation:k==='W'?
                {role:'floor',water:true}:{role:'wall',normals:[k==='C'?'south_west':k==='X'?'east':'south_east']}});
        }
    }
    const input={world:'light',mode:'manual',bounds:{x0:0,y0:0,width,height},grid,tiles,
        reference:{world:'light',x:4,y:3,height:-32}};
    for(const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const r=calculateHeights({...input,algorithm});
        for(const [y,row] of art.entries()) for(const [x,k] of Array.from(row).entries()) {
            if(k==='.' || k==='X') continue;
            assert.equal(r.heights[y*width+x],k==='W'?-32:-24+8*(x-y-2));
            if(k!=='W') assert.equal(r.faceStatus[y*width+x],1);
        }
        assert.equal(r.faceStatus[5*width+10],0); // No transfer to the cardinal body.
        const pinnedInput={...input,authoredHeights:[{x:9,y:5,height:-5}]};
        const pinnedJoin=calculateHeights({...pinnedInput,algorithm});
        const directional=calculateHeights(pinnedInput);
        // Reject the projection. An unreachable authored tile can still
        // display its pin in the editor without claiming walk coverage.
        assert.equal(pinnedJoin.faceStatus[5*width+9],0);
        assert.equal(pinnedJoin.heights[5*width+9],directional.heights[5*width+9]);
        const conflict=calculateHeights({...input,algorithm,authoredHeights:[{x:5,y:4,height:-48}]});
        assert.equal(conflict.faceStatus[3*width+5],3);
        assert.equal(conflict.heights[4*width+5],-48);
    }
}
// Both facings of a clipped tall bank rise one step per tile, even when no
// horizontal row contains the whole profile.
for (const mirrored of [false,true]) {
    const column = x => mirrored ? 6-x : x;
    const rows=['ABCDDDD','FgBCDDD','HijBCDD','SkmgBXX','AnpijAA',
        'FgqkmRF','HijnpSH','TkmgqUA','WwpijAA','YYwkmRF','YYYwpSH'];
    const ids={
        A:'f061aa03f7444669',B:'e72874d8f7f650dd',C:'9c9b80f3ad126755',D:'e2feef1e682d8ac0',
        F:'efcff172dbcd3719',H:'2e8256ffe7c20016',S:'dfeb451b1999a076',R:'83925106af5bba01',U:'1c3ad3ebef625776',
        T:'1d7b4127520356bc',X:'2efc39498638ed87',W:'f27f1b88ca1911bf',w:'913d0774333ea503',
        Y:'2b9251914af32089',g:'2e33ab61cc3dd0b6',i:'80431d942160a300',j:'810e488de1dc27cb',
        k:'90f8e1170ad1de20',m:'64daa9c9f0e46711',n:'6e70b4203c061340',p:'e015e2b9b61ccc83',q:'61c85815dc57111b',
    };
    const width=7, height=rows.length, grid=new ArrayBuffer(width*height*8), view=new DataView(grid), tiles=[];
    for (const [y,row] of rows.entries()) {
        assert.equal(row.length,width);
        for (const [x,key] of [...row].entries()) {
            const diagonal='gijkmnpq'.includes(key), water='WwY'.includes(key);
            const normals=diagonal ? ['south_east'] : key==='B' ? ['south_west'] :
                water || 'CD'.includes(key) ? [] : ['south'];
            const offset=8*(y*width+column(x));
            view.setUint32(offset,tiles.length,true);
            const flip=Number(diagonal || water);
            view.setUint8(offset+7,mirrored && (diagonal || water || key==='C') ? flip^1 : flip);
            if (mirrored && key==='B') normals[0]='south_east';
            const id=mirrored && key==='B' ? '4f671d5585dfd329' : ids[key];
            tiles.push({placedId:'v1:4bpp:'+id,annotation:{role:normals.length ? 'wall' : 'floor',normals,water}});
        }
    }
    const input={world:'light',mode:'manual',grid,tiles,bounds:{x0:0,y0:0,width,height},
        reference:{world:'light',x:column(1),y:8,height:-32},
        authoredHeights:[{x:column(1),y:0,height:32},{x:column(2),y:0,height:32}]};
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const result=calculateHeights({...input,algorithm});
        for (let y=1;y<=10;y++) for (let x=1;x<=4;x++) {
            if (!'gijkmnpq'.includes(rows[y][x])) continue;
            const i=y*width+column(x);
            assert.deepEqual([result.heights[i],result.faceStatus[i],result.conflicts[i]],
                [-24+8*(x-y+6),1,0]);
        }
        const incompatible=calculateHeights({...input,algorithm,authoredHeights:[
            input.authoredHeights[0], {x:column(2),y:0,height:40},
        ]});
        assert.equal(incompatible.faceStatus[width+column(1)],3);
    }
}
// Full southwest shore: the exact grass-backed rim shares the crest base,
// even where plain grass replaces the edge at the verified side splice.
{
    const rows=['WABDCIOGP..','WWEFKCIOPP.','WWWAFSVPP..'];
    const art={
        W:['913d0774333ea503','water',1], A:['e015e2b9b61ccc83','south_east',1],
        B:['80431d942160a300','south_east',1], D:['810e488de1dc27cb','south_east',1],
        E:['90f8e1170ad1de20','south_east',1], F:['64daa9c9f0e46711','south_east',1],
        K:['2e33ab61cc3dd0b6','south_east',1], C:['4f671d5585dfd329','south_east',1],
        I:['2e89b99a1ee08731','obstacle',0], O:['b92ce34e395b778b','obstacle',0],
        G:['4268d7ec116fde1e','floor',0], P:['8b4910f87dcaa021','floor',0],
        S:['af519825aac784d4','south_east',1], V:['007992cecbf383de','west',2],
    };
    const width=rows[0].length,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        const [id,kind,flip]=art[k] ?? ['unused','obstacle',0];
        const wall=kind==='south_east' || kind==='west';
        view.setUint32(8*i,i,true);
        view.setUint8(8*i+7,flip);
        return {placedId:'v1:4bpp:'+id,annotation:{role:wall?'wall':kind==='water'?'floor':kind,
            water:kind==='water',normals:wall?[kind]:[]}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:0,height:-32}};
        const joined=calculateHeights(input);
        for (let y=0;y<=1;y++) {
            assert.equal(joined.faceStatus[at(4+y,y)],1);
            for(let x=4+y;x<=7+y;x++) assert.equal(joined.heights[at(x,y)],0);
        }
        const shelf=calculateHeights({...input,authoredHeights:[{x:6,y:0,height:8}]});
        assert.equal(shelf.heights[at(4,0)],0);
        assert.equal(shelf.heights[at(5,0)],8);
        assert.equal(shelf.heights[at(6,0)],8);
        assert.equal(shelf.heights[at(6,1)],0); // The adjacent row still joins.
        view.setUint8(8*at(6,2)+7,0); // Wrong side crest flip.
        assert.equal(calculateHeights(input).heights[at(6,1)],8);
        view.setUint8(8*at(6,2)+7,2);
    }
}
// A mirrored opening belongs to a tall south face even when its last
// repeat ends at an upper surface, not a dedicated crest tile.
{
    const rows=['......','CCCCCC','BBBBBB','AAAAAA','SSSSSS','CCCCCC','BBBBBB','AAAAAA',
        'SSSSSS','CKLLKC','BJ..JB','AM..MA','FNPPNF','......'];
    const ids={C:'2603a210d0b621ac',B:'83925106af5bba01',A:'dfeb451b1999a076',S:'1c3ad3ebef625776',
        F:'7bcdc9d5b7243306',N:'99fc83b72f78eede',M:'f00959b452703600',J:'5764ed1a662419e5',
        K:'9b2a8ad0517ebd2e',L:'e88bdbe733593c93',P:'968e932b9deeef2a'};
    const width=6,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        const x=i%width,y=Math.floor(i/width),door='NMJKL'.includes(k);
        const role=k==='.' && y>0 && y<height-1 ? 'out-of-bounds' :
            k==='.' || k==='P' ? 'floor' : door ? 'doorway' : 'wall';
        view.setUint32(8*i,i,true);
        view.setUint8(8*i+7,(door || k==='P') && x>=3 ? 1 : k==='B' && y<=6 ? 1 : 0);
        return {placedId:'v1:4bpp:'+(ids[k] ?? '8b4910f87dcaa021'),
            annotation:{role,normals:door || role==='wall'?['south']:[]},weight:door?2:8};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:13,height:32},authoredHeights:[{x:2,y:10,height:32}]};
        const r=calculateHeights(input);
        for(let y=1;y<=12;y++) for(let x=0;x<width;x++) {
            if('.P'.includes(rows[y][x])) continue;
            assert.equal(r.faceStatus[at(x,y)],1);
            assert.equal(r.heights[at(x,y)],32+8*(12-y));
        }
        assert.equal(r.faceStatus[at(2,10)],0);
        const conflict=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:0,y:1,height:128}]});
        assert.equal(conflict.faceStatus[at(0,1)],3);
        assert.equal(conflict.heights[at(0,1)],128);
        view.setUint8(8*at(3,9)+7,0); // Unverified mirror: do not fit the opening.
        assert.equal(calculateHeights(input).faceStatus[at(3,9)],0);
        view.setUint8(8*at(3,9)+7,1);
    }
}
// The lower straight ledge clips the outer lip, while the upper straight
// ledge clips progressively more of the diagonal body. The exact alternating
// survivors fit from water, and the trim shares the crest rather than a tier.
{
    const rows=['ABABCDDDDDD','GHGHICDDDDD','MNMNOICDDDD','PQPQROICDDD','STUVWROICDD',
        'XYXYZaROICD','bcbcdeWROIA','fgfghiZaROG','jkjklhdeWRM','mmmmnlhiZaP',
        'mmmmmnlhdeS','mmmmmmnlhiX','mmmmmmmnlhb','mmmmmmmmnlf'];
    const keys='ABCDGHIMNOPQRSTUVWXYZabcdefghijklmn';
    const hashes=`af56718cf657f54f af56718cf657f54f 4268d7ec116fde1e 8b4910f87dcaa021
        ff8abdc5daf53061 ff8abdc5daf53061 b92ce34e395b778b 2efc39498638ed87 2efc39498638ed87
        2e89b99a1ee08731 2603a210d0b621ac f061aa03f7444669 4f671d5585dfd329 efcff172dbcd3719
        83925106af5bba01 83925106af5bba01 efcff172dbcd3719 2e33ab61cc3dd0b6 dfeb451b1999a076
        2e8256ffe7c20016 80431d942160a300 810e488de1dc27cb 1d7b4127520356bc 1d7b4127520356bc
        90f8e1170ad1de20 64daa9c9f0e46711 f27f1b88ca1911bf f27f1b88ca1911bf 913d0774333ea503
        e015e2b9b61ccc83 cfe1778d8f477d09 cfe1778d8f477d09 2b9251914af32089 69734eda678d3c61
        843ab9a2e64c0ff3`.split(/\s+/);
    const width=11,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid);
    const at=(x,y)=>y*width+x;
    const tiles=hashes.map((id,i)=>{
        const k=keys[i], normal='MNPQSTUVXYbc'.includes(k)?'south':'RWZadei'.includes(k)?'south_east':undefined;
        return {placedId:'v1:4bpp:'+id,annotation:normal?{role:'wall',normals:[normal]}:
            'GHIO'.includes(k)?{role:'obstacle'}:{role:'floor',water:'fghjkln'.includes(k)}};
    });
    for (const [y,row] of rows.entries()) {
        assert.equal(row.length,width);
        for (const [x,k] of Array.from(row).entries()) {
            assert.ok(keys.includes(k));
            view.setUint32(8*at(x,y),keys.indexOf(k),true);
            view.setUint8(8*at(x,y)+7,Number('BHNRSTWZacdeghikln'.includes(k)));
        }
    }
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:4,y:7,height:-32}};
        const r=calculateHeights(input);
        for (const [x,y,h] of [[3,1,0],[4,2,0],[4,3,0],[4,4,-8],[4,5,-16],[4,6,-24],
            [8,7,0],[9,7,0],[10,7,0],[6,8,-24],[7,8,-16],[8,8,-8],[9,8,0],[4,7,-32]])
            assert.equal(r.heights[at(x,y)],h,`${x},${y}`);
        assert.equal(r.faceStatus[at(4,3)],1);
        const authored=calculateHeights({...input,authoredHeights:[{x:3,y:1,height:16}]});
        assert.equal(authored.heights[at(3,1)],16);
        view.setUint8(8*at(4,3)+7,0); // A mismatched taper cannot supply this fit.
        assert.notEqual(calculateHeights(input).faceStatus[at(4,3)],1);
        view.setUint8(8*at(4,3)+7,1);
    }
}
// A submerged west-bank toe is replaced by water artwork. The alternating
// body and shelf phases identify the wall; water remains the only datum.
{
    const rows=['abcdefg','ABCDEFG','abcdefg'];
    const art={a:['db6660d766f076f1','water',1],b:['76bdd079dd46c60f','water',1],
        c:['2246afa6b07ea180','east',1],d:['a638767899667c89','east',1],
        e:['007992cecbf383de','west',0],f:['6102f8503f4bb989','obstacle',1],g:['8b4910f87dcaa021','floor',0],
        A:['db6660d766f076f1','water',3],B:['76bdd079dd46c60f','water',3],
        C:['cb1154375e3956f0','east',1],D:['54830d0346150f1b','east',1],
        E:['007992cecbf383de','west',2],F:['bf195744703b8e49','obstacle',1],G:['8b4910f87dcaa021','floor',0]};
    const width=7,height=3,grid=new ArrayBuffer(width*height*8),view=new DataView(grid),at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        const [id,kind,flip]=art[k],wall=kind==='east'||kind==='west';
        view.setUint32(8*i,i,true);view.setUint8(8*i+7,flip);
        return {placedId:'v1:4bpp:'+id,annotation:{role:wall?'wall':kind==='water'?'floor':kind,
            water:kind==='water',normals:wall?[kind]:[]}};
    });
    for(const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:1,y:1,height:-32}};
        const r=calculateHeights(input);
        for(let y=0;y<height;y++) for(const [x,h] of [[1,-32],[2,-32],[3,-16],[4,0],[5,0],[6,0]]) {
            assert.equal(r.heights[at(x,y)],h,`${x},${y}`);
            if(x>=2&&x<=4) assert.equal(r.faceStatus[at(x,y)],1);
        }
        const conflict=calculateHeights({...input,authoredHeights:[{x:4,y:1,height:8}]});
        assert.equal(conflict.faceStatus[at(4,1)],3);
        view.setUint8(8*at(5,1)+7,0);
        assert.notEqual(calculateHeights(input).faceStatus[at(3,1)],1);
        view.setUint8(8*at(5,1)+7,1);
    }
}
// A vertically flipped, explicitly pinned dry crest may terminate against
// floor or an explicitly pinned shelf. The foot's own floor is independent.
{
    const art={g:['8b4910f87dcaa021','floor',0],f:['34a2dd0fc9330d92','east',1],
        b:['54830d0346150f1b','east',1],c:['243048c6e737fd58','east',3],
        s:['bf195744703b8e49','obstacle',1]};
    const width=6,height=3,rows=['gggggg','gfbcsg','gggggg'],
        grid=new ArrayBuffer(width*height*8),view=new DataView(grid),at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        const [id,role,flip]=art[k];view.setUint32(i*8,i,true);view.setUint8(i*8+7,flip);
        return {placedId:'v1:4bpp:'+id,annotation:{role:role==='east'?'wall':role,normals:role==='east'?['east']:[]}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:1,height:0},
            authoredHeights:[{x:0,y:1,height:0},{x:3,y:1,height:32},{x:4,y:1,height:32}]};
        let r=calculateHeights(input);
        assert.equal(r.heights[at(1,1)],0);assert.equal(r.heights[at(2,1)],16);
        assert.equal(r.heights[at(3,1)],32);assert.equal(r.faceStatus[at(1,1)],1);
        r=calculateHeights({...input,authoredHeights:[{x:0,y:1,height:0},{x:3,y:1,height:48},{x:4,y:1,height:48}]});
        assert.notEqual(r.faceStatus[at(1,1)],1);
        r=calculateHeights({...input,authoredHeights:[{x:0,y:1,height:0},{x:3,y:1,height:32},{x:4,y:1,height:24}]});
        assert.notEqual(r.faceStatus[at(1,1)],1);
        r=calculateHeights({...input,authoredHeights:[{x:0,y:1,height:0},{x:4,y:1,height:32}]});
        assert.notEqual(r.faceStatus[at(1,1)],1);
    }
}
// The clipped straight north foot meets its own pinned floor, even when
// the preceding shelf's globally shared metadata is context-dependent.
{
    const art={g:['8b4910f87dcaa021','floor',0],s:['ac442a5e11290261','mixed',0],
        e:['59b4550f7d1390a3','floor',0],p:['412326bd8a38e2e5','north',0],
        f:['b9de4310e8207ed5','north',0],d:['7a0f2426248a0c4d','north_east',1],
        b:['6bf486568c0399ca','north',0]};
    const width=5,height=3,rows=['gseg g'.replace(' ',''),'gpf dg'.replace(' ',''),'ggbgg'],
        grid=new ArrayBuffer(width*height*8),view=new DataView(grid),at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        const [id,role,flip]=art[k];view.setUint32(i*8,i,true);view.setUint8(i*8+7,flip);
        return {placedId:'v1:4bpp:'+id,annotation:{role:role==='mixed'?'floor':role==='floor'?role:'wall',
            context_dependent:role==='mixed',normals:['north','north_east'].includes(role)?[role]:[]}};
    });
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:0,height:0},authoredHeights:[{x:1,y:0,height:0},{x:2,y:0,height:0}]};
        let r=calculateHeights(input);
        assert.equal(r.heights[at(2,1)],0);assert.equal(r.faceStatus[at(2,1)],1);
        r=calculateHeights({...input,authoredHeights:[{x:1,y:0,height:8},{x:2,y:0,height:0}]});
        assert.notEqual(r.faceStatus[at(2,1)],1);
        r=calculateHeights({...input,authoredHeights:[...input.authoredHeights,{x:2,y:1,height:8}]});
        assert.equal(r.heights[at(2,1)],8);
        view.setUint8(at(3,1)*8+7,0);
        assert.notEqual(calculateHeights(input).faceStatus[at(2,1)],1);
        view.setUint8(at(3,1)*8+7,1);
    }
}
// A mirrored freestanding mound's north and side feet share independently
// reached outer floor; the fitted feet must not propagate into inner artwork.
{
    const art={g:['8b4910f87dcaa021','floor',0],
        l:['413d14c7a8246310','north_east',1],r:['413d14c7a8246310','north_east',0],
        n:['412326bd8a38e2e5','north',0],m:['b9de4310e8207ed5','north',0],
        c:['b5feff4c50e80514','north',0],a:['c3a30a166bdae080','north_east',1],
        z:['c3a30a166bdae080','north_east',0],b:['0b1ce67e241f42cf','north_east',1],
        d:['0b1ce67e241f42cf','north_east',0],f:['34a2dd0fc9330d92','east',1],
        F:['34a2dd0fc9330d92','east',0],e:['54830d0346150f1b','east',1],
        E:['54830d0346150f1b','east',0],w:['007992cecbf383de','west',2],
        W:['243048c6e737fd58','east',2]};
    const rows=['gggggggggg','ggglnmrggg','gglgccgrgg',
        'gabggggdzg','gfewggWEFg','gfewggWEFg','gggggggggg'];
    const width=10,height=rows.length,grid=new ArrayBuffer(width*height*8),view=new DataView(grid),at=(x,y)=>y*width+x;
    const tiles=rows.join('').split('').map((k,i)=>{
        const [id,role,flip]=art[k];view.setUint32(i*8,i,true);view.setUint8(i*8+7,flip);
        return {placedId:'v1:4bpp:'+id,weight:'fFwW'.includes(k)?4:8,
            annotation:{role:role==='floor'?'floor':'wall',normals:role==='floor'?[]:[role]}};
    });
    for (const row of rows) assert.equal(row.length,width);
    for (const algorithm of ['ground-anchored','ground-anchored-walk']) {
        const input={world:'light',mode:'manual',algorithm,grid,tiles,bounds:{x0:0,y0:0,width,height},
            reference:{world:'light',x:0,y:1,height:32}};
        const r=calculateHeights(input);
        for (const [x,y] of [[3,1],[4,1],[5,1],[6,1],[2,2],[7,2],[1,3],[8,3],[1,4],[8,4],[1,5],[8,5]]) {
            assert.equal(r.heights[at(x,y)],32,`${algorithm} ${x},${y}`);
            assert.equal(r.faceStatus[at(x,y)],1);
        }
        for (const y of [4,5]) for (const [x,h] of [[1,32],[2,48],[3,64],[6,64],[7,48],[8,32]]) {
            assert.equal(r.heights[at(x,y)],h,`${algorithm} side profile ${x},${y}`);
            assert.equal(r.faceStatus[at(x,y)],1);
        }
        const sideConflict=calculateHeights({...input,authoredHeights:[{x:2,y:4,height:56}]});
        assert.equal(sideConflict.heights[at(2,4)],56);
        assert.notEqual(sideConflict.faceStatus[at(1,4)],1);
        const pinned=calculateHeights({...input,authoredHeights:[{x:4,y:1,height:48}]});
        assert.equal(pinned.heights[at(4,1)],48);
        assert.notEqual(pinned.faceStatus[at(3,1)],1);
        const graded=calculateHeights({...input,authoredHeights:[{x:0,y:4,height:40}]});
        assert.notEqual(graded.faceStatus[at(3,1)],1,'Disagreeing outer contacts cannot flatten the mound');
        view.setUint8(at(8,3)*8+7,1);
        assert.notEqual(calculateHeights(input).faceStatus[at(3,1)],1);
        view.setUint8(at(8,3)*8+7,0);
    }
}
console.log('Symmetric crossings, perpendicular propagation, barriers, bounds and conflicts passed.');
