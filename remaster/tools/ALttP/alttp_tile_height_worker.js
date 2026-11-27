/* diagonal-propagation-v37-3: editor experiment, not validated runtime geometry.
 * CommonJS export is only for portable tests; browser runs this in a Worker. */
'use strict';
const HEIGHT_VERSION = 'diagonal-propagation-v37-3';
const CURRENT_ALGORITHM = 'directional';
const FACE_ALGORITHM = 'ground-anchored';
// Verified dirt-wall family, keyed by placed artwork, not semantic aliases.
// Caps, mixed-facing corners and the adjoining cardinal wall are not ramps.
const DIRT_FOOT = 'v1:4bpp:f448b79fc3a7048e';
const DIRT_RAMP = new Set(['64daa9c9f0e46711', '2e33ab61cc3dd0b6', '6e70b4203c061340',
    'e015e2b9b61ccc83', '80431d942160a300', '810e488de1dc27cb', '61c85815dc57111b',
    '90f8e1170ad1de20'].map(h => 'v1:4bpp:' + h));
// End pieces verified on the southeast dirt face. Other placements retain
// the directional result until their orientation and contacts are verified.
const SE_DIRT_END = new Set(['893d61ac05a83677', '28b2daf65b647eb5', '1bc906e7903c4c76',
    '08d637f997c398c7', '008282a677936356', '2d1a91e66dfb2158'].map(h => 'v1:4bpp:' + h));
const DIRT_SLOPE = 8;
// South-facing dirt wall, foot through crest. Only complete ordered runs
// qualify: these tiles can be reused in other assemblies.
const SOUTH_DIRT_ROWS = [
    ['7bcdc9d5b7243306', '7e4ed6121945fb1d'],
    ['dfeb451b1999a076', '2e8256ffe7c20016'],
    ['83925106af5bba01', 'efcff172dbcd3719'],
    ['2603a210d0b621ac', 'f061aa03f7444669'],
    ['2efc39498638ed87'],
];
const SOUTH_DIRT_ROW = new Map(SOUTH_DIRT_ROWS.flatMap((ids, row) => ids.map(id => ['v1:4bpp:' + id, row])));
// Waterline artwork is not the dry south-wall foot. Prefer the latest
// shoreline reference; retain the older authored tiers where pins match them.
const SOUTH_SHORE_WATER = 'v1:4bpp:f27f1b88ca1911bf';
const SOUTH_SHORE_LAND = 'v1:4bpp:333c379178286bd3';
const SOUTH_SHORE_FOOT = 'v1:4bpp:1d7b4127520356bc';
const SOUTH_SHORE_RISE = [0,8,16,24,32];
const SOUTH_SHORE_OLDER_RISE = [8,14,20,24,32];
const DIAGONAL_SHORE_WATER = 'v1:4bpp:913d0774333ea503';
const DIAGONAL_SHORE_LAND = 'v1:4bpp:6231ed813d9645ff';
const DIAGONAL_SHORE_BODY = [
    ['e015e2b9b61ccc83','80431d942160a300','810e488de1dc27cb'],
    ['90f8e1170ad1de20','64daa9c9f0e46711','2e33ab61cc3dd0b6'],
].map(row => row.map(id => 'v1:4bpp:' + id));
const DIAGONAL_SHORE_CAP = ['v1:4bpp:4f671d5585dfd329','v1:4bpp:e72874d8f7f650dd'];
const DIAGONAL_SHORE_TURN = 'v1:4bpp:0864d183c817164c';
// Verified north-bank sequence: water edge, three wall rows, land contact.
const NORTH_BANK_ROWS = [
    ['f27f1b88ca1911bf'], ['2fd949479cbccda8'], ['e637c1c99bcd2d65', '6bf486568c0399ca'],
    ['b5feff4c50e80514'], ['a963ae72ef42d1f3', '1ce8c43d7305e1db', 'c6f437bf9945c543'],
];
const NORTH_BANK_ROW = new Map(NORTH_BANK_ROWS.flatMap((ids, row) => ids.map(id => ['v1:4bpp:' + id, row])));
const NORTH_BANK_RISE = [0,0,24,48,64]; // Placement bases relative to the water.
// Short north shore and its mirrored diagonal returns. The intervening body
// art in NORTH_BANK_ROWS is absent, so the shared plateau is 32 above water.
const SHORT_NORTH_DIAGONAL = ['8c8f752965e1f695','3135d1216d41e1a3','7a0f2426248a0c4d',
    '0b1ce67e241f42cf','ced284ea84bcb160','206b2283a355a7f3','93b68e730b76789f']
    .map(id => 'v1:4bpp:' + id);
const SHORT_NORTH_ROWS = ['f27f1b88ca1911bf','2fd949479cbccda8','b5feff4c50e80514','c6f437bf9945c543']
    .map(id => 'v1:4bpp:' + id);
// Verified east-bank artwork: crest, repeatable body (two row phases),
// foot and water edge. No fixed body length; only complete runs qualify.
const EAST_BANK_CREST = 'v1:4bpp:243048c6e737fd58';
const WEST_BANK_CREST = 'v1:4bpp:007992cecbf383de';
const EAST_BANK_FOOT = 'v1:4bpp:a5070b125238a5f8';
const EAST_BANK_WATER = 'v1:4bpp:76bdd079dd46c60f';
const EAST_BANK_BODY = [
    ['a638767899667c89', '2246afa6b07ea180'],
    ['54830d0346150f1b', 'cb1154375e3956f0'],
].map(row => new Set(row.map(id => 'v1:4bpp:' + id)));
const EAST_BANK_STEP = 16;
const EAST_BANK_LAND = new Set(['9fcce044a0c4f100', '3134345677f00370', '34977fe3048c9303', 'e2feef1e682d8ac0']
    .map(id => 'v1:4bpp:' + id));
const WALL_ROLES = ['wall', 'wall_corner', 'door', 'doorway'];
// Source offsets relative to destination, clockwise from N. These are actual
// neighboring coordinates, NOT logical traversal headings through a detour.
const ARRIVAL_OFFSETS = [[0,-1],[1,-1],[1,0],[1,1],[0,1],[-1,1],[-1,0],[-1,-1]];
const SAND_HASHES = ['07f409cad52651eb', '73b51bc652b27b3b',
    '6273391914a22861', 'df708552688f6d4b'].map(h => 'v1:4bpp:' + h);

function isDiagonal(annotation) {
    // Explicit diagonal facing only: two separate cardinal normals are NOT diagonal.
    // Placement flips change signs but cannot change this classification.
    return ['wall', 'wall_corner'].includes(annotation?.role) &&
        (annotation.normals || []).some(n => /^(north|south)_(east|west)$/.test(n));
}

function heightDeltas(annotation, flips = 0, weight = 1) {
    if (!WALL_ROLES.includes(annotation?.role)) return [0, 0];
    let fx = 0, fy = 0;
    for (const normal of annotation.normals || []) {
        for (const direction of normal.split('_')) {
            fx += direction === 'east' ? 1 : direction === 'west' ? -1 : 0;
            fy += direction === 'south' ? 1 : direction === 'north' ? -1 : 0;
        }
    }
    if (flips & 1) fx = -fx;
    if (flips & 2) fy = -fy;
    return [(fy > 0 ? 1 : fy < 0 ? -1 : 0) * weight,
        (fx > 0 ? -1 : fx < 0 ? 1 : 0) * weight];
}

// Phase starts at each visible line boundary (no hidden out-of-bounds lookups).
// Cardinal walls, including zero-weight/zero-axis/missing-facing walls, count and
// set the next diagonal to skip. Nonwalls reset; facings never split a wall run.
// A terminal diagonal overrides skip ONLY when the next cell is a known nonwall.
function filterContributions(width, height, rawNorth, rawEast, walls, diagonals) {
    const north = Float64Array.from(rawNorth), east = Float64Array.from(rawEast);
    const countNorth = new Uint8Array(width * height), countEast = new Uint8Array(width * height);
    function line(start, step, length, raw, filtered, counted) {
        let skip = false;
        for (let k = 0, i = start; k < length; k++, i += step) {
            if (!walls[i]) { skip = false; continue; }
            if (!diagonals[i]) { counted[i] = 1; skip = true; continue; }
            const terminal = k + 1 < length && !walls[i + step];
            const count = !skip || terminal;
            counted[i] = Number(count);
            filtered[i] = count ? raw[i] : 0;
            skip = count;
        }
    }
    for (let x = 0; x < width; x++) line((height - 1) * width + x, -width, height, rawNorth, north, countNorth);
    for (let y = 0; y < height; y++) line(y * width, 1, width, rawEast, east, countEast);
    return {north, east, countNorth, countEast};
}

// Pure walk also accepts small arrays for exact synthetic regression tests.
function anchoredWalk(width, height, north, east, anchor, referenceHeight = 0) {
    const heights = new Float64Array(width * height);
    const seeded = [];
    for (let x = 0; x < width; x++) {
        let start = -1;
        for (let y = 0; y < height; y++) if (anchor[y * width + x]) start = y;
        if (start < 0) continue;
        seeded.push(x);
        heights[start * width + x] = referenceHeight;
        for (let y = start - 1; y >= 0; y--) {
            const i = y * width + x;
            heights[i] = anchor[i] ? referenceHeight : heights[i + width] + north[i];
        }
        for (let y = start + 1; y < height; y++) {
            const i = y * width + x;
            heights[i] = heights[i - width] - north[i - width];
        }
    }
    if (!seeded.length) throw Error('No original sand anchors in scope. Select Light World and check ROM/aliases.');
    const seedSet = new Set(seeded);
    for (let y = 0; y < height; y++) {
        // Row prefix preserves the enter-cell / leave-cell convention exactly.
        const prefix = new Float64Array(width + 1);
        for (let x = 0; x < width; x++) prefix[x + 1] = prefix[x] + east[y * width + x];
        for (let x = 0; x < width; x++) {
            if (seedSet.has(x)) continue;
            let source = seeded[0];
            for (const candidate of seeded) {
                if (Math.abs(candidate - x) < Math.abs(source - x)) source = candidate;
            }
            heights[y * width + x] = heights[y * width + source] + prefix[x + 1] - prefix[source + 1];
        }
    }
    return {heights, seededColumns: seeded.length};
}

// A single explicit diagonal after placement flips; ambiguous faces are not guessed.
function crossingFacing(annotation, flips = 0) {
    if (!['wall', 'wall_corner'].includes(annotation?.role)) return null;
    const normals = annotation.normals || [];
    if (normals.length !== 1) return null;
    const match = /^(north|south)_(east|west)$/.exec(normals[0]);
    if (!match) return null;
    return [(match[2] === 'east' ? 1 : -1) * (flips & 1 ? -1 : 1),
        (match[1] === 'south' ? 1 : -1) * (flips & 2 ? -1 : 1)];
}

// Eastward branches: NE SW/NE-facing, SE NW/SE-facing, plus E
// except diagonal-to-diagonal: those crossings must be diagonal, never lateral.
// Do not use assignment state to choose a different path or bypass a conflict.
// Resolved/ambiguous faces are handled by the caller, not guessed here.
function eastwardSteps(width, height, cells, i) {
    return horizontalSteps(width, height, cells, i, 1);
}
function westwardSteps(width, height, cells, i) {
    return horizontalSteps(width, height, cells, i, -1);
}
// Reciprocal westward branches: NW SE/NW-facing, SW NE/SW-facing, plus W
// under the same diagonal-to-diagonal lateral restriction as eastward travel.
function horizontalSteps(width, height, cells, i, sign) {
    const x = i % width, y = Math.floor(i / width);
    const steps = [];
    if (cells[i].straightAxes & 1) return [[sign, 0]];
    if (x + sign < 0 || x + sign >= width) return [[sign, 0]];
    for (const dy of [-1, 1]) {
        if (y + dy < 0 || y + dy >= height) continue;
        const target = cells[(y + dy) * width + x + sign];
        if (target.facing && sign * target.facing[0] * target.facing[1] === dy) steps.push([sign, dy]);
    }
    if (!(cells[i].facing && cells[y * width + x + sign].facing)) steps.push([sign, 0]);
    return steps;
}

// Climbing belongs to the wall entered; descending belongs to the wall left.
// Evaluate both endpoints independently so floor entry/exit and facing changes
// use the same reversible edge rule, without delayed mutable traversal state.
function traversalDelta(source, target, axis, sign) {
    function signed(cell) {
        const delta = cell.facing ? (axis === 'east' ? -cell.facing[0] : cell.facing[1]) * cell.weight : cell[axis];
        return sign * delta;
    }
    return Math.max(0, signed(target)) + Math.min(0, signed(source));
}

// Breadth-first directional wavefront. Each accepted arrival continues its
// heading and offers perpendicular traversals toward unassigned neighbors only
// on non-wall tiles. Wall crossings keep their originating heading until
// they exit onto a non-wall tile; intermediate walls cannot launch turns.
// Every step still uses the wall crossing rules; no interpolation/gap filling.
function diagonalWalk(width, height, cells, anchors, referenceHeight = 0) {
    const size = width * height;
    const heights = new Float64Array(size).fill(NaN);
    const assigned = new Uint8Array(size), conflicts = new Uint8Array(size);
    const processed = new Uint8Array(size), stopReasons = new Uint8Array(size);
    const firstArrival = new Uint8Array(size), acceptedArrivals = new Uint8Array(size), conflictArrivals = new Uint8Array(size);
    const seedColumns = new Set();
    const queue = [], scheduled = new Uint8Array(size);
    // Stable reference launch order, then continuation before perpendiculars.
    const directions = [{axis:'north',sign:1,bit:1,dx:0,dy:-1},
        {axis:'north',sign:-1,bit:2,dx:0,dy:1},
        {axis:'east',sign:1,bit:4,dx:1,dy:0},
        {axis:'east',sign:-1,bit:8,dx:-1,dy:0}];
    let anchorsCount = 0;
    const stops = {boundary: 0, repeated: 0, conflict: 0, unresolved: 0, diagonalOnly: 0, wallTypeBoundary: 0};
    let agreeingArrivals = 0, authoredArrivals = 0, authoredResets = 0;
    // Per-cell diagnostic bits: boundary=1, repeated heading=2,
    // unresolved metadata=4, conflicting arrival=8, no legal diagonal continuation=16,
    // cardinal/diagonal wall transition=32 (recorded at the tile being left).
    // A cell can have several.
    function stop(i, reason, bit) { stops[reason]++; stopReasons[i] |= bit; }
    function schedule(i, direction) {
        if (scheduled[i] & direction.bit) return;
        scheduled[i] |= direction.bit;
        queue.push({i, direction});
    }
    for (let i = 0; i < size; i++) if (anchors[i]) {
        heights[i] = Number.isFinite(cells[i].authoredHeight) ? cells[i].authoredHeight : referenceHeight; assigned[i] = 1;
        anchorsCount++; seedColumns.add(i % width);
        for (const direction of directions) schedule(i, direction);
    }
    if (!anchorsCount) throw Error('No original sand anchors in scope. Select a reference in view.');
    function perpendiculars(i, direction) {
        if (cells[i].wall || cells[i].facing || cells[i].straightAxes) return;
        const x = i % width, y = Math.floor(i / width);
        for (const other of directions) {
            if (other.axis === direction.axis) continue;
            const nx = x + other.dx, ny = y + other.dy;
            if (nx >= 0 && nx < width && ny >= 0 && ny < height && !assigned[ny * width + nx]) schedule(i, other);
        }
    }
    for (let cursor = 0; cursor < queue.length; cursor++) {
            const {i, direction} = queue[cursor];
            const {axis, sign, bit: heading} = direction;
            if (processed[i] & heading) { stop(i, 'repeated', 2); continue; }
            processed[i] |= heading;
            const source = cells[i];
            if (!source.resolved) { stop(i, 'unresolved', 4); continue; }
            perpendiculars(i, direction);
            let dx = axis === 'east' ? sign : 0, dy = axis === 'north' ? -sign : 0;
            if (source.facing) {
                const [fx, fy] = source.facing;
                if (axis === 'east') dy = sign * fx * fy;
                else dx = -sign * fx * fy;
            }
            const steps = axis === 'east' ? horizontalSteps(width, height, cells, i, sign) : [[dx, dy]];
            if (!steps.length) stop(i, 'diagonalOnly', 16);
            for (let k = 0; k < steps.length; k++) {
                const [stepX, stepY] = steps[k];
                const x = i % width + stepX, y = Math.floor(i / width) + stepY;
                if (x < 0 || x >= width || y < 0 || y >= height) { stop(i, 'boundary', 1); continue; }
                const next = y * width + x, target = cells[next];
                if (!target.resolved) { stop(next, 'unresolved', 4); continue; }
                // Stop before transferring any height or arrival across a wall
                // type boundary. Sibling candidates and independent arrivals
                // remain valid; floor transitions are deliberately unaffected.
                if ((source.wall || source.facing) && (target.wall || target.facing) &&
                    !!source.facing !== !!target.facing) {
                    stop(i, 'wallTypeBoundary', 32); continue;
                }
                const delta = traversalDelta(source, target, axis, sign);
                 const incoming = heights[i] + delta;
                 const authored = Number.isFinite(target.authoredHeight);
                 const value = authored ? target.authoredHeight : incoming;
                 if (authored) {
                     authoredArrivals++;
                     if (Math.abs(incoming - value) > 1e-9) authoredResets++;
                 }
                const arrivalBit = 1 << ARRIVAL_OFFSETS.findIndex(([sx, sy]) => sx === -stepX && sy === -stepY);
                if (assigned[next]) {
                    if (Math.abs(value - heights[next]) > 1e-9) {
                        conflictArrivals[next] |= arrivalBit;
                        conflicts[next] = 1; stop(next, 'conflict', 8); continue;
                    }
                    agreeingArrivals++;
                } else {
                    firstArrival[next] = arrivalBit;
                    heights[next] = value; assigned[next] = 1;
                }
                acceptedArrivals[next] |= arrivalBit;
                if (processed[next] & heading) stop(next, 'repeated', 2);
                else schedule(next, direction);
                perpendiculars(next, direction);
            }
    }
    return {heights, assigned, conflicts, processed, stopReasons, firstArrival, acceptedArrivals, conflictArrivals, stops, agreeingArrivals, authoredArrivals, authoredResets,
        seededColumns: seedColumns.size, expandedStates: queue.length};
}

function fillAdjacentWallHeights(width, height, cells, result) {
    const assigned=result.assigned.slice(),conflicts=result.conflicts.slice();
    const filled=new Uint8Array(cells.length),rejected=new Uint8Array(cells.length);
    let count=0,conflictCount=0;
    for(let i=0;i<cells.length;i++){
        const cell=cells[i];
        if(assigned[i]||conflicts[i]||!cell.wall||!cell.resolved||Number.isFinite(cell.authoredHeight))continue;
        // Follow the ground-parallel tangent of the placement-flipped normal,
        // never its uphill/downhill axis. Do not infer orientation from weight.
        const directions=cell.diagonal?(cell.facing?
            [[-cell.facing[1],cell.facing[0]],[cell.facing[1],-cell.facing[0]]]:[]):
            cell.straightAxes===1?[[1,0],[-1,0]]:cell.straightAxes===2?[[0,1],[0,-1]]:[];
        const donors=[];
        for(const [dx,dy] of directions)for(const distance of [1,2]){
            const x=i%width+dx*distance,y=Math.floor(i/width)+dy*distance;
            if(x<0||x>=width||y<0||y>=height)continue;
            const j=y*width+x,donor=cells[j];
            if(donor.tileId!==cell.tileId||!donor.resolved)continue;
            const value=Number.isFinite(donor.authoredHeight)?donor.authoredHeight:
                assigned[j]&&!conflicts[j]?result.heights[j]:NaN;
            if(Number.isFinite(value))donors.push(value);
        }
        if(!donors.length)continue;
        if(donors.some(value=>value!==donors[0])){rejected[i]=1;conflictCount++;continue;}
        result.heights[i]=donors[0];result.assigned[i]=1;filled[i]=1;count++;
    }
    return {filled,rejected,count,conflictCount};
}

function markShoreFaces(width, cells) {
    const match = (i, id, flips, role) => {
        const c = cells[i];
        return c?.placedId === id && c.flips === flips && role(c);
    };
    const water = c => c.water, land = c => c.dryGround;
    function mark(i, facing, line, rise, lower, upper, olderRise = rise) {
        Object.assign(cells[i], {dirtFace:true, fitFacing:facing, shoreLine:line, shoreRise:rise,
            shoreLower:lower, shoreUpper:upper, shoreOlderRise:olderRise});
    }
    // The opposite-facing short bank uses dedicated crest art, not a flipped
    // east crest. Its foot and body are mirrored, with a different flip phase
    // on the body. Verify both contacts before using the profile.
    for (let i = 0; i < cells.length; i++) {
        if (i%width+4 >= width) continue;
        const f = cells[i].flips, phase = f >> 1;
        if ((f !== 1 && f !== 3) || !match(i, EAST_BANK_WATER, f, water) ||
            !match(i+1, EAST_BANK_FOOT, f, c => c.eastWall) ||
            !cells[i+2].eastWall || cells[i+2].flips !== 1 ||
            !EAST_BANK_BODY[phase].has(cells[i+2].placedId) ||
            !match(i+3, WEST_BANK_CREST, f & 2, c => c.singleWall && c.westWall) ||
            !cells[i+4].dryGround || !EAST_BANK_LAND.has(cells[i+4].placedId)) continue;
        // Constant line joins adjacent rows; the BFS still checks facing and
        // only connects cardinal neighbors on this wall.
        mark(i+1, [-1,0], 0, 0, i);
        mark(i+2, [-1,0], 0, 16);
        mark(i+3, [-1,0], 0, 32, undefined, i+4);
    }
    const [outer, inner, foot, alternateFoot, cap, eastLand, westLand] = SHORT_NORTH_DIAGONAL;
    for (let i = 0; i < cells.length - 3*width; i++) {
        const f = cells[i].flips & 1;
        if (!match(i, SHORT_NORTH_ROWS[0], f+2, water) ||
            !match(i+width, SHORT_NORTH_ROWS[1], 1-f, c => c.northRow === 1) ||
            !match(i+2*width, SHORT_NORTH_ROWS[2], 1-f, c => c.northRow === 3) ||
            !match(i+3*width, SHORT_NORTH_ROWS[3], 0, land)) continue;
        const line = Math.floor(i/width);
        mark(i+width, [0,-1], line, 0, i);
        mark(i+2*width, [0,-1], line, 16, undefined, i+3*width);
    }
    // At the ends the first straight wall row sits above the diagonal cap.
    // Require the adjoining complete straight column and the mirrored return.
    for (let i = 0; i < cells.length - 2*width; i++) {
        const f = cells[i].flips & 1, d = f ? -1 : 1, x = i%width;
        if (x+d < 0 || x+d >= width || x-d < 0 || x-d >= width ||
            !match(i, SHORT_NORTH_ROWS[0], f+2, water) ||
            !match(i+width, SHORT_NORTH_ROWS[1], 1-f, c => c.northRow === 1) ||
            !match(i+2*width, cap, 1-f, c => c.singleWall && c.facing?.[0] === -d && c.facing[1] === -1) ||
            !match(i-d+width, inner, 1-f, water) || cells[i+d+width].shoreLower !== i+d) continue;
        mark(i+width, [0,-1], Math.floor(i/width), 0, i);
    }
    for (let i = 0; i < cells.length; i++) {
        const f = cells[i].flips, d = f ? 1 : -1;
        const x = i%width, y = Math.floor(i/width), facing = [-d,-1];
        const wall = c => c.singleWall && c.facing?.[0] === -d && c.facing[1] === -1;
        if (f > 1 || x+3*d < 0 || x+3*d >= width || !match(i, inner, f, water) ||
            !(match(i+d, foot, f, wall) || match(i+d, alternateFoot, f, wall)) ||
            !match(i+2*d, cap, f, wall)) continue;
        const outerVisible = x-d >= 0 && x-d < width;
        if (outerVisible && !match(i-d, outer, f, water)) continue;
        const upper = i+3*d;
        const hasLand = match(upper, f ? westLand : eastLand, 0, land);
        // The straight bank can replace the inland tile at the turn. Its
        // artwork verifies the termination, but cannot supply a datum.
        if (!hasLand && !(outerVisible && cells[upper].shoreRise === 16 && cells[upper].fitFacing[0] === 0 &&
            cells[upper].fitFacing[1] === -1)) continue;
        const line = x+d*y;
        mark(i+d, facing, line, 0, i);
        mark(i+2*d, facing, line, 16, undefined, hasLand ? upper : undefined);
    }
    for (let i = 6*width; i < cells.length; i++) {
        const f = cells[i].flips, foot = i-width, crest = i-5*width, upper = i-6*width;
        if (f > 1 || !match(i, SOUTH_SHORE_WATER, f, water) ||
            !match(foot, SOUTH_SHORE_FOOT, f, c => c.southWall) ||
            !SOUTH_SHORE_RISE.slice(1).every((_, row) => cells[foot-(row+1)*width].southRow === row+1) ||
            !match(upper, SOUTH_SHORE_LAND, 0, land)) continue;
        for (let row = 0; row < SOUTH_SHORE_RISE.length; row++) {
            const j = foot-row*width;
            mark(j, [0,1], Math.floor(i/width), SOUTH_SHORE_RISE[row], j === foot ? i : undefined,
                j === crest ? upper : undefined, SOUTH_SHORE_OLDER_RISE[row]);
        }
    }
    for (let i = 0; i < cells.length; i++) {
        const f = cells[i].flips;
        if (f > 1 || !match(i, DIAGONAL_SHORE_WATER, f, water)) continue;
        const d = f ? 1 : -1, x = i%width, y = Math.floor(i/width), facing = [-d,1];
        const inRow = j => j >= y*width && j < (y+1)*width;
        const wall = c => c.singleWall && c.facing?.[0] === -d && c.facing[1] === 1;
        const cap = c => c.singleWall && c.facing?.[1] === 1;
        const bodyMatches = (k, phase, step) => match(k, DIAGONAL_SHORE_BODY[phase][step-1], f, wall);
        const capMatches = k => match(k, DIAGONAL_SHORE_CAP[f], 0, cap);
        const landMatches = k => match(k, DIAGONAL_SHORE_LAND, 1-f, land);
        const phase = [0,1].find(p => inRow(i+d) && bodyMatches(i+d,p,1));
        if (phase === undefined) continue;
        let end = 1;
        while (end <= 3 && inRow(i+end*d) && bodyMatches(i+end*d,phase,end)) end++;
        if (end === 4 && inRow(i+end*d) && capMatches(i+end*d)) end++;
        const next = i+end*d;
        // At the bottom of the diagonal the straight wall clips the body or
        // cap. Check the adjacent fitted artwork, but never take its height.
        const upper = end === 5 && inRow(next) && landMatches(next) ? next : undefined;
        const meetsSouthShore = inRow(next) && cells[next].shoreRise !== undefined && cells[next].fitFacing[0] === 0;
        if (upper === undefined && !meetsSouthShore) continue;
        const line = x-d*y;
        function row(start, from, to, lower, upper) {
            for (let j = from; j < to; j++) {
                const rise = 8*(j-1);
                mark(start+j*d, facing, line, rise, j === 1 ? lower : undefined,
                    j === 4 ? upper : undefined, j === 4 && f ? 16 : rise);
            }
        }
        row(i,1,end,i,upper);
        // At the upper turn the side wall replaces the water and the mixed
        // corner replaces the foot. They identify the assembly, not a datum.
        const prev = i-width, top = prev-width;
        if (phase !== 0 || upper === undefined || y < 2 ||
            !match(prev, EAST_BANK_FOOT, f, c => c.eastWall) ||
            !bodyMatches(prev+d,1,2) || !bodyMatches(prev+2*d,1,3) ||
            !capMatches(prev+3*d) || !landMatches(prev+4*d) ||
            !match(top+d, DIAGONAL_SHORE_TURN, f, c => c.mixedSouthCorner) ||
            !capMatches(top+2*d) || !landMatches(top+3*d)) continue;
        row(prev-d,2,5,undefined,prev+4*d);
        row(top-2*d,4,5,undefined,top+3*d);
    }
}

// A shoreline datum comes from a connected flat surface, never from a walk
// through another wall or from a floor to water just because they touch.
function shorelineGround(width, cells, anchor, referenceHeight) {
    const components = new Array(cells.length);
    return (i) => {
        if (components[i]) return components[i];
        const water = cells[i].water;
        const group = {tiles:[i], pins:new Set(), proposals:new Set()};
        components[i] = group;
        for (const j of group.tiles) {
            const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
            if (pin !== undefined) group.pins.add(pin);
            for (const k of [j%width ? j-1 : -1, j%width < width-1 ? j+1 : -1, j-width, j+width]) {
                if (!cells[k] || components[k] || cells[k].dirtFace || !(water ? cells[k].water : cells[k].dryGround)) continue;
                components[k] = group;
                group.tiles.push(k);
            }
        }
        return group;
    };
}

// Preview only: solve the placement-base plane on each connected face. Use
// ground reached without crossing any of these faces for independent datums.
// Do not propagate this plane into unverified caps, turns or other terrain.
function fitGroundAnchoredFaces(width, height, cells, anchor, referenceHeight, result) {
    const faceStatus = new Uint8Array(cells.length); // 0 unaffected, 1 solved, 2 no ground, 3 disagreement
    const stats = {solvedFaces: 0, solvedTiles: 0, noGroundFaces: 0, disagreementFaces: 0};
    markShoreFaces(width, cells);
    for (let i = (SOUTH_DIRT_ROWS.length-1)*width; i < cells.length; i++) {
        if (cells[i].southRow !== 0 || !SOUTH_DIRT_ROWS.every((_, row) => cells[i-row*width].southRow === row)) continue;
        for (let row = 0; row < SOUTH_DIRT_ROWS.length; row++) {
            const cell = cells[i-row*width];
            cell.dirtFace = true;
            cell.fitFacing = [0,1];
            cell.dirtFoot = row === 0;
        }
    }
    for (let i = 0; i < cells.length - (NORTH_BANK_ROWS.length-1)*width; i++) {
        if (cells[i].northRow !== 0 || !NORTH_BANK_ROWS.every((_, row) => cells[i+row*width].northRow === row)) continue;
        for (let row = 0; row < NORTH_BANK_ROWS.length; row++) {
            const cell = cells[i+row*width];
            cell.dirtFace = true;
            cell.fitFacing = [0,-1];
            cell.dirtFoot = row === 0;
        }
    }
    for (let i = 0; i < cells.length; i++) {
        const crest = cells[i];
        if (crest.placedId !== EAST_BANK_CREST || !crest.eastWall) continue;
        const phase = crest.flips === 2 ? 1 : crest.flips === 0 ? 0 : -1;
        if (phase < 0) continue;
        const rowEnd = i - i%width + width;
        let foot = i+1;
        while (foot < rowEnd && cells[foot].eastWall && cells[foot].flips === 0 &&
               EAST_BANK_BODY[phase].has(cells[foot].placedId)) foot++;
        if (foot+1 >= rowEnd || !cells[foot].eastWall || cells[foot].placedId !== EAST_BANK_FOOT ||
            cells[foot].flips !== crest.flips || !cells[foot+1].water ||
            cells[foot+1].placedId !== EAST_BANK_WATER || cells[foot+1].flips !== crest.flips) continue;
        for (let j = i; j <= foot+1; j++) {
            const cell = cells[j];
            cell.dirtFace = true;
            cell.fitFacing = [1,0];
            cell.eastDepth = foot-j; // Water edge is -1 but shares the foot's base.
            cell.eastCrest = j === i;
            cell.dirtFoot = j === foot+1;
        }
    }
    if (!cells.some(c => c.dirtFace)) return {faceStatus, stats};
    const ground = diagonalWalk(width, height,
        cells.map(c => c.dirtFace ? {...c, resolved:false} : c), anchor, referenceHeight);
    // An alternate route through an unverified wall can reach the opposite
    // shore with a directional height error. Don't use that as independent
    // evidence against an east-bank fit. Explicit contact heights still count.
    const eastGround = cells.some(c => c.eastCrest) ? diagonalWalk(width, height,
        cells.map(c => c.dirtFace || c.wall ? {...c, resolved:false} : c), anchor, referenceHeight) : null;
    const visited = new Uint8Array(cells.length);
    const shoreGround = shorelineGround(width, cells, anchor, referenceHeight), shoreGroups = new Set();
    for (let i = 0; i < cells.length; i++) {
        if (visited[i] || !cells[i].dirtFace) continue;
        const [fx, fy] = cells[i].fitFacing, ox = i % width, oy = Math.floor(i / width);
        const northBank = fx === 0 && fy === -1;
        const eastBank = fy === 0 && fx === 1;
        const shoreline = cells[i].shoreRise !== undefined;
        const contacts = eastBank ? eastGround : ground;
        let shoreRise = 'shoreRise';
        const relative = j => shoreline ? cells[j][shoreRise] : northBank ? NORTH_BANK_RISE[cells[j].northRow] :
            eastBank ? EAST_BANK_STEP * Math.max(0,cells[j].eastDepth) :
                -DIRT_SLOPE * (fx*(j%width-ox) + fy*(Math.floor(j/width)-oy));
        const face = [i]; visited[i] = 1;
        let datum, disagreement = false;
        const shoreContacts = new Map();
        function constrain(value) {
            if (datum === undefined) datum = value;
            else if (Math.abs(datum-value) > 1e-9) disagreement = true;
        }
        for (const j of face) {
            if (shoreline) for (const [k,rise] of [[cells[j].shoreLower,0],[cells[j].shoreUpper,32]]) {
                if (k === undefined || cells[k].dirtFace) continue;
                const group = shoreGround(k);
                if (shoreContacts.has(group) && shoreContacts.get(group) !== rise) disagreement = true;
                shoreContacts.set(group,rise);
                for (const pin of group.pins) constrain(pin-rise);
            }
            const x = j % width, y = Math.floor(j / width);
            for (const [dx,dy] of ARRIVAL_OFFSETS) {
                if ((fx === 0 || fy === 0) && dx && dy) continue;
                const nx = x+dx, ny = y+dy;
                if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
                const k = ny*width+nx, neighbor = cells[k];
                if (neighbor.dirtFace && neighbor.fitFacing[0] === fx && neighbor.fitFacing[1] === fy &&
                    (shoreline ? neighbor.shoreLine === cells[j].shoreLine : neighbor.shoreRise === undefined && (
                    eastBank ? neighbor.eastDepth === cells[j].eastDepth-dx :
                        fx !== 0 || (northBank ? neighbor.northRow === cells[j].northRow+dy :
                            neighbor.southRow === cells[j].southRow-dy)))) {
                    if (!visited[k]) { visited[k] = 1; face.push(k); }
                } else if (!shoreline && (eastBank ?
                    (cells[j].dirtFoot && dx === 1 && neighbor.water) ||
                    (cells[j].eastCrest && dx === -1 && neighbor.dryGround && EAST_BANK_LAND.has(neighbor.placedId)) :
                    cells[j].dirtFoot && ((dx === fx && dy === 0) || (dy === fy && dx === 0)) &&
                        (northBank ? neighbor.water : neighbor.dryGround))) {
                    const contactHeight = (eastBank ? neighbor.authoredHeight : undefined) ??
                        (contacts.assigned[k] && !contacts.conflicts[k] ? contacts.heights[k] : undefined);
                    if (contactHeight === undefined) continue;
                    constrain(contactHeight - relative(j));
                }
            }
        }
        const facePins = face.flatMap(j => {
            const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
            return pin === undefined ? [] : [[j,pin]];
        });
        const contactDatum = datum, contactDisagreement = disagreement;
        function constrainPins() {
            for (const [j,pin] of facePins) {
                const implied = pin - relative(j);
                if (shoreline || northBank || eastBank) constrain(implied);
                else if (datum !== undefined && Math.abs(implied-datum) > 1e-9) disagreement = true;
            }
        }
        constrainPins();
        // Do not bend individual tiers to make incompatible references fit.
        // Try the entire older profile only when the latest one fails and the
        // contacts themselves agree. Both profiles use the same plateau rise.
        if (shoreline && disagreement && !contactDisagreement && facePins.length) {
            datum = contactDatum;
            disagreement = false;
            shoreRise = 'shoreOlderRise';
            constrainPins();
        }
        const status = datum === undefined ? 2 : disagreement ? 3 : 1;
        if (status === 1) for (const [group,rise] of shoreContacts) {
            group.proposals.add(datum+rise);
            shoreGroups.add(group);
        }
        if (status === 1) { stats.solvedFaces++; stats.solvedTiles += face.length; }
        else if (status === 2) stats.noGroundFaces++;
        else stats.disagreementFaces++;
        for (const j of face) {
            faceStatus[j] = status;
            // Failed fits are diagnostic only. Do not erase coverage, conflicts
            // or recorded arrivals from the directional walk. In particular,
            // a disagreement at a distant turn must not black out the face.
            if (status !== 1) continue;
            const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
            applyFit(j, pin ?? datum + relative(j));
        }
    }
    for (const group of shoreGroups) if (group.proposals.size === 1) {
        const [value] = group.proposals;
        if (group.pins.size && (group.pins.size !== 1 || !group.pins.has(value))) continue;
        for (const j of group.tiles) if (cells[j].authoredHeight === undefined && !anchor[j]) applyFit(j,value);
    }
    return {faceStatus, stats};

    function applyFit(j, value) {
        result.heights[j] = value;
        result.assigned[j] = 1;
        result.conflicts[j] = 0;
        // A fitted height is not an arrival of the directional walk.
        for (const field of ['processed','stopReasons','firstArrival','acceptedArrivals','conflictArrivals'])
            result[field][j] = 0;
    }
}

function calculateHeights(input, progress = () => {}) {
    if (!['light', 'dark'].includes(input.world)) throw Error('Invalid world');
    const algorithm = input.algorithm ?? CURRENT_ALGORITHM;
    if (algorithm !== CURRENT_ALGORITHM && algorithm !== FACE_ALGORITHM) throw Error('Invalid height algorithm');
    const {x0, y0, width, height} = input.bounds || {};
    if (![x0, y0, width, height].every(Number.isInteger) || x0 < 0 || y0 < 0 ||
        width < 1 || height < 1 || x0 + width > 512 || y0 + height > 512) {
        throw Error('Invalid visible bounds: expected a nonempty rectangle within 512×512 cells');
    }
    const grid = new DataView(input.grid);
    if (grid.byteLength !== width * height * 8) throw Error('Expected compact placement grid matching visible bounds');
    const preset = input.mode === 'legacy-sand';
    if (preset && input.world !== 'light') throw Error('Desert sand anchors are Light World only');
    if (!preset && input.mode !== 'manual') throw Error('Choose manual reference or explicit legacy-sand mode');
    const ref = input.reference;
    if (!preset && (!ref || ref.world !== input.world || !Number.isInteger(ref.x) ||
        !Number.isInteger(ref.y) || !Number.isFinite(ref.height))) throw Error('Select a visible tile as reference and enter a finite height for this world');
    if (!preset && (ref.x < x0 || ref.x >= x0 + width || ref.y < y0 || ref.y >= y0 + height)) {
        throw Error('Reference is outside visible bounds. Select a visible tile and use it as reference.');
    }
    const north = new Float64Array(width * height), east = new Float64Array(width * height);
    const anchor = new Uint8Array(width * height);
    const cells = [];
    // Authored overrides and the manual reference are already in height units.
    const deltaScale = 2;
    const authoredHeights = new Map();
    for (const entry of input.authoredHeights || []) {
        if (!Number.isInteger(entry.x) || !Number.isInteger(entry.y) || !Number.isFinite(entry.height))
            throw Error('Invalid authored placement height');
        authoredHeights.set(`${entry.x}:${entry.y}`, entry.height);
    }
    let anchors = 0, unknownRoles = 0, missingSources = 0, missingFacings = 0, contextDependent = 0;
    progress('Resolving visible placement facings and explicit reference…');
    for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
        const i = y * width + x, offset = i * 8;
        const tile = input.tiles[grid.getUint32(offset, true)];
        if (!tile) missingSources++;
        const a = tile?.annotation;
        if (!a || a.role === 'unknown') unknownRoles++;
        if (a?.context_dependent) contextDependent++;
        if (WALL_ROLES.includes(a?.role) && !(a.normals || []).length) missingFacings++;
        const weight = (tile?.weight ?? 8) * deltaScale;
        const flips = grid.getUint8(offset + 7);
        [north[i], east[i]] = heightDeltas(a, flips, weight);
        const wall = WALL_ROLES.includes(a?.role);
        const facing = crossingFacing(a, flips);
        const knownRole = ['floor', ...WALL_ROLES, 'obstacle', 'other'].includes(a?.role);
        const door = ['door', 'doorway'].includes(a?.role);
        const knownNormals = a?.normals?.length && a.normals.every(n => /^(north|south|east|west|(?:north|south)_(?:east|west))$/.test(n)) &&
            (!door || a.normals.length === 1 && /^(north|south|east|west)$/.test(a.normals[0]));
        // Axis-parallel cardinal faces allow straight continuation only. Use
        // semantic normals, not height deltas: zero weights/opposing normals
        // must not disable this rule, and floors must not acquire it.
        const straightAxes = wall && knownNormals ?
            (a.normals.every(n => n === 'north' || n === 'south') ? 1 :
                a.normals.every(n => n === 'east' || n === 'west') ? 2 : 0) : 0;
        const dirtFoot = tile?.placedId === DIRT_FOOT;
        const singleWall = a?.role === 'wall' && !a.context_dependent && a.normals?.length === 1;
        const southWall = singleWall && a.normals[0] === 'south' && !(flips & 2);
        const northRow = algorithm === FACE_ALGORITHM ? NORTH_BANK_ROW.get(tile?.placedId) : undefined;
        const water = a?.role === 'floor' && a.water && !a.context_dependent;
        const northBankRole = northRow === 0 ? water && !!(flips & 2) : !(flips & 2) && !a?.context_dependent &&
            (northRow === 4 ? (a?.role === 'floor' && !a.water) || a?.role === 'obstacle' :
                a?.role === 'wall' && a.normals?.length === 1 && a.normals[0] === 'north');
        cells.push({north: north[i], east: east[i], facing, weight,
            placedId:tile?.placedId, flips, singleWall, southWall,
            eastWall:singleWall && a.normals[0] === 'east',
            westWall:singleWall && a.normals[0] === 'west',
            mixedSouthCorner:a?.role === 'wall_corner' && !a.context_dependent &&
                a.normals?.length === 2 && a.normals.includes('south') && a.normals.includes('east'),
            tileId:grid.getUint32(offset,true),diagonal:isDiagonal(a),
            straightAxes, wall, authoredHeight: authoredHeights.get(`${x+x0}:${y+y0}`),
            fitFacing:facing, southRow: algorithm === FACE_ALGORITHM && southWall ?
                SOUTH_DIRT_ROW.get(tile.placedId) : undefined,
            dirtFoot, dirtFace: algorithm === FACE_ALGORITHM && a?.role === 'wall' &&
                a.normals?.[0] === 'south_east' && !!facing && !a.context_dependent &&
                (dirtFoot || DIRT_RAMP.has(tile.placedId) || (flips === 0 && SE_DIRT_END.has(tile.placedId))),
            northRow: northBankRole ? northRow : undefined, water,
            dryGround: a?.role === 'floor' && !a.water && !a.context_dependent,
            resolved: !!tile && knownRole && (!wall || !!knownNormals && (!isDiagonal(a) || !!facing))});
        if (preset ? x + x0 < 256 && y + y0 >= 492 && tile?.sand : x + x0 === ref.x && y + y0 === ref.y) {
            anchor[i] = 1; anchors++;
        }
    }
    progress('Propagating directional wavefront with diagonal wall crossings (no interpolation)…');
    const result = diagonalWalk(width, height, cells, anchor, preset ? 0 : ref.height);
    const adjacent={filled:new Uint8Array(cells.length),rejected:new Uint8Array(cells.length),count:0,conflictCount:0,passes:0};
    for(let pass=1;pass<=4;pass++){
        progress(`Phase 2: nearby same-ID wall fill, pass ${pass}/4…`);
        const round=fillAdjacentWallHeights(width,height,cells,result);
        adjacent.passes=pass;adjacent.count+=round.count;
        for(let i=0;i<cells.length;i++){
            adjacent.filled[i]|=round.filled[i];
            adjacent.rejected[i]=result.assigned[i]?0:round.rejected[i];
        }
        if(!round.count)break;
    }
    let faceFit;
    if (algorithm === FACE_ALGORITHM) {
        progress('Preview: fitting dirt-wall faces to lower ground contacts…');
        faceFit = fitGroundAnchoredFaces(width,height,cells,anchor,preset ? 0 : ref.height,result);
        for (let i = 0; i < cells.length; i++) if (faceFit.faceStatus[i] === 1) {
            adjacent.count -= adjacent.filled[i];
            adjacent.filled[i] = adjacent.rejected[i] = 0;
        }
    }
    adjacent.conflictCount=adjacent.rejected.reduce((sum,value)=>sum+value,0);
    let min = Infinity, max = -Infinity;
    let computed = 0, conflictCount = 0;
    for (let i = 0; i < result.heights.length; i++) {
        if (result.assigned[i]) { computed++; min = Math.min(min, result.heights[i]); max = Math.max(max, result.heights[i]); }
        conflictCount += result.conflicts[i];
    }
    return {world: input.world, bounds: {x0, y0, width, height}, reference: preset ? null : {...ref},
        faceStatus: faceFit?.faceStatus,
        heights: result.heights, assigned: result.assigned, conflicts: result.conflicts,
        adjacentWallFilled:adjacent.filled,adjacentWallConflicts:adjacent.rejected,
        processed: result.processed, stopReasons: result.stopReasons,
        traceFormat: 'incoming-neighbors-v1', firstArrival: result.firstArrival,
        acceptedArrivals: result.acceptedArrivals, conflictArrivals: result.conflictArrivals,
        stats: {version: HEIGHT_VERSION, algorithm, faceFit:faceFit?.stats, world: input.world,
        mode: input.mode, x0, y0, width, height,
        min, max, anchors, seededColumns: result.seededColumns, expandedStates: result.expandedStates,
        computed, missing: width * height - computed, conflictCount, stops: result.stops, agreeingArrivals: result.agreeingArrivals,
        authoredArrivals: result.authoredArrivals, authoredResets: result.authoredResets,
        adjacentWallFills:adjacent.count,adjacentWallConflictCount:adjacent.conflictCount,
        adjacentWallPasses:adjacent.passes,
        unknownRoles, missingSources, missingFacings, contextDependent, validatedGeometry: false}};
}

if (typeof module !== 'undefined') module.exports = {heightDeltas, isDiagonal, crossingFacing, eastwardSteps, westwardSteps, traversalDelta, diagonalWalk, filterContributions, anchoredWalk, calculateHeights, SAND_HASHES, ARRIVAL_OFFSETS};
if (typeof module !== 'undefined') module.exports.fillAdjacentWallHeights=fillAdjacentWallHeights;
if (typeof self !== 'undefined' && typeof self.postMessage === 'function') {
    self.onmessage = event => {
        const {id, input} = event.data;
        try {
            const result = calculateHeights(input, status => self.postMessage({id, status}));
            self.postMessage({id, ...result}, [result.heights.buffer, result.assigned.buffer, result.conflicts.buffer,
                result.processed.buffer, result.stopReasons.buffer, result.firstArrival.buffer,
                result.acceptedArrivals.buffer, result.conflictArrivals.buffer,
                ...(result.faceStatus ? [result.faceStatus.buffer] : [])]);
        } catch (error) { self.postMessage({id, error: error.message}); }
    };
}
