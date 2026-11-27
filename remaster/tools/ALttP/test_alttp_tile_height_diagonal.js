'use strict';
const assert = require('node:assert/strict');
const {calculateHeights, crossingFacing, eastwardSteps, westwardSteps, traversalDelta, diagonalWalk} = require('./alttp_tile_height_worker.js');
const {heightPreviewColor,heightArrivalEdges,heightArrivalLabels} = require('./alttp_tile_height_ui.js');
const floor = () => ({resolved:true,facing:null,north:0,east:0,weight:1});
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
// Water remains ordinary floor for propagation; the marker is metadata only.
{
    const grid=new ArrayBuffer(3*3*8);
    function calc(water){return calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:3,height:3},grid,
        tiles:[{annotation:{role:'floor',water},weight:1}],reference:{world:'light',x:1,y:1,height:4}});}
    const dry=calc(false),wet=calc(true);
    for(const key of ['heights','assigned','conflicts','processed','stopReasons'])assert.deepEqual(wet[key],dry[key]);
}
// Doors/doorways match cardinal walls exactly, including flips, weights,
// stopping turns on walls and climb-entry/descend-exit timing.
for(const normal of ['north','south','east','west'])for(const flips of [0,1,2,3]) {
    function doorRun(role,normals=[normal]) {
        const grid=new ArrayBuffer(5*5*8),view=new DataView(grid);
        view.setUint32(12*8,1,true);view.setUint8(12*8+7,flips);
        return calculateHeights({world:'light',mode:'manual',bounds:{x0:0,y0:0,width:5,height:5},grid,
            tiles:[{annotation:{role:'floor'},weight:1},{annotation:{role,normals},weight:2}],
            reference:{world:'light',x:0,y:0,height:0}});
    }
    const wall=doorRun('wall');
    for(const role of ['door','doorway']) {
        const door=doorRun(role);
        for(const key of ['heights','assigned','conflicts','processed','stopReasons'])assert.deepEqual(door[key],wall[key]);
        for(const normals of [[],['north_east'],['north','east']]) {
            const unresolved=doorRun(role,normals);
            assert.equal(unresolved.assigned[12],0);
            assert(unresolved.stopReasons[12]&4);
            assert.equal(unresolved.stats.missingFacings,normals.length?0:1);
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
        for(let i=0;i<width*height;i++)if(!fit.faceStatus[i])assert.equal(fit.heights[i],baseline.heights[i]);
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
        for (const [preview, fallback] of [[disagree,calculateHeights(pinned)],[noContact,calculateHeights(withoutGround)]]) {
            for (const field of ['heights','assigned','conflicts','firstArrival','acceptedArrivals','conflictArrivals',
                'processed','stopReasons','adjacentWallFilled','adjacentWallConflicts'])
                assert.deepEqual(preview[field],fallback[field],field);
        }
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
    const baseline=calculateHeights(input);
    assert.deepEqual([at(3,3),at(2,2),at(2,1)].map(i=>result.heights[i]),[0,16,24]);
    assert.equal(result.stats.faceFit.solvedTiles,3);
    assert.equal(result.faceStatus[at(1,2)],0);
    assert.equal(result.heights[at(1,2)],baseline.heights[at(1,2)]);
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
    assert.equal(preview.heights[at(1,0)],baseline.heights[at(1,0)]); // No plateau propagation yet.
    view.setUint32(8*at(1,1),0,true); // An incomplete run is not a match.
    const incomplete=calculateHeights({...input,algorithm});
    assert.equal(incomplete.faceStatus[at(1,5)],0);
    assert.equal(incomplete.stats.faceFit.solvedTiles,5);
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
    const expected=[-32,-32,-8,16,32];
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
    assert.deepEqual(r.heights,calculateHeights(conflict).heights);
    assert.equal(r.heights[3],-24);

    view.setUint8((width+3)*8+7,0); // Wrong foot flip for this row phase.
    view.setUint32(width*8,tiles.length,true); // Block the unmatched row's alternate route onto land.
    const incomplete=calculateHeights({...input,algorithm,reference:{world:'light',x:5,y:0,height:-32}});
    assert.equal(incomplete.stats.faceFit.solvedTiles,4);
    assert.equal(incomplete.faceStatus[width+3],0);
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
    tiles[0].annotation={role:'obstacle'};
    tiles[width].annotation={role:'obstacle'};
    const blocked=calculateHeights({...input,reference:{world:'light',x:0,y:0,height:0}});
    assert.equal(blocked.stats.faceFit.noGroundFaces,1);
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
        [374,431,-8],[374,432,-16],[374,433,-24],[374,434,-32]].map(([x,y,height]) => ({x,y,height}));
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
        for (const side of [west,east]) side.forEach(([x,...expected],y) => matchRow(y,x,expected));
        [0,-8,-16,-24,-32].forEach((h,y) => matchRow(y+3,6,Array(8).fill(h)));
        assert.equal(r.heights[2*width+10],0); // Shared upper plateau.
        assert.equal(r.heights[8*width+10],-32); // Lower water.
        assert.equal(r.faceStatus[1],0); // Mixed corner is only a pattern marker.
    }
    const reference = {world:'light',x:370,y:436,height:-32};
    const older = calculateHeights({...input,algorithm:'ground-anchored',reference,
        authoredHeights:[{x:362,y:428,height:-16},{x:366,y:435,height:-24}]});
    assert.equal(older.stats.faceFit.solvedTiles,76);
    assert.equal(older.heights[2*width+4],-16); // Unpinned southwest cap.
    assert.equal(older.heights[6*width+7],-18); // Unpinned straight-bank tier.

    const pin = {x:370,y:434,height:-20}; // Neither complete profile agrees.
    const conflict = {...input,reference,authoredHeights:[pin]};
    const fallback = calculateHeights({...conflict,algorithm:'ground-anchored'});
    const directional = calculateHeights(conflict);
    for (let y=3;y<=7;y++) for (let x=6;x<=13;x++) {
        const i = y*width+x;
        assert.equal(fallback.faceStatus[i],3);
        assert.equal(fallback.heights[i],directional.heights[i]);
        assert.equal(fallback.acceptedArrivals[i],directional.acceptedArrivals[i]);
    }
    assert.equal(fallback.stats.faceFit.solvedTiles,36); // Both diagonals still fit independently.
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
        if ('HIJKL'.includes(k)) wallPins.push({x:x+360,y:y+418,height:'JK'.includes(k) ? -16 : -32});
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
    view.setUint8((width+2)*8+7,0); // Unverified body flip.
    assert.equal(calculateHeights({...input,reference}).stats.faceFit.solvedTiles,3);
}
console.log('Symmetric crossings, perpendicular propagation, barriers, bounds and conflicts passed.');
