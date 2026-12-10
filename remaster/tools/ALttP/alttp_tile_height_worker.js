/* diagonal-propagation-v37-3: editor experiment, not validated runtime geometry.
 * CommonJS export is only for portable tests; browser runs this in a Worker. */
'use strict';
const HEIGHT_VERSION = 'diagonal-propagation-v37-3';
const CURRENT_ALGORITHM = 'directional';
const FACE_ALGORITHM = 'ground-anchored';
const TRAVERSED_FACE_ALGORITHM = 'ground-anchored-walk';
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
// South-facing dirt wall, foot through crest. Taller walls repeat the three
// body rows with a dedicated splice between tiers.
const SOUTH_DIRT_ROWS = [
    ['7bcdc9d5b7243306', '7e4ed6121945fb1d'],
    ['dfeb451b1999a076', '2e8256ffe7c20016'],
    ['83925106af5bba01', 'efcff172dbcd3719'],
    ['2603a210d0b621ac', 'f061aa03f7444669'],
    ['2efc39498638ed87'],
];
const SOUTH_DIRT_ROW = new Map(SOUTH_DIRT_ROWS.flatMap((ids, row) => ids.map(id => ['v1:4bpp:' + id, row])));
// Alternate dry starts, in placement order from foot up. Each phase must
// match its own lower three rows before joining the shared body/splice grammar.
const SOUTH_DIRT_DRY_STARTS = [
    ['8907b690fa6d3b15','8f4d581626fc17ee','20cf60022a499c85'],
    ['88754868d1552538','1db4f1b52af51cfe','93bad0acca33600d'],
].map(ids => ids.map(id => 'v1:4bpp:' + id));
const SOUTH_DIRT_SPLICE = SOUTH_DIRT_ROWS.length;
for (const id of ['1c3ad3ebef625776','a0441951deff0ee4']) SOUTH_DIRT_ROW.set('v1:4bpp:' + id, SOUTH_DIRT_SPLICE);
const SOUTH_DIRT_RIM_TOP = new Map([
    ['v1:4bpp:a17916435c3822e6','v1:4bpp:caa7ae7d5137d3a4'],
    ['v1:4bpp:a3f3ecbe3d0a94eb','v1:4bpp:2a3d74df0cb8828a'],
]);
const NORTH_STONE_RIM = new Map([
    ['v1:4bpp:30029981baa773cd', ['v1:4bpp:cf668c7525b21b47','v1:4bpp:9afc613e8bddc047']],
    ['v1:4bpp:3b38d3398ac1427a', ['v1:4bpp:00330e5433d678b1']],
    ['v1:4bpp:c9ec4b7c51b074a5', ['v1:4bpp:6b570fb532e20571']],
]);
const STONE_SIDE_RAIL = 'v1:4bpp:6b570fb532e20571';
const STONE_STATUE_BASE = ['a1cb65ab4df909db', '68b32b1ce1574cff', '68b32b1ce1574cff', 'a1cb65ab4df909db']
    .map(id => 'v1:4bpp:'+id);
const STONE_STAIR_TREADS = ['v1:4bpp:0f6b3286621fb511', 'v1:4bpp:ba65ff095c61d062'];
const STONE_STAIR_RAILS = new Set(['6605a3024e484287', 'd6e6f7d7ee75408e', 'eca2633ecc50f3dc',
    '88cd234aa3f911b7', '667969c5c22fa87d'].map(id => 'v1:4bpp:'+id));
const SOUTH_DIRT_TURN_ROWS = new Map([
    ['v1:4bpp:b3725264f64fffd2',3], ['v1:4bpp:359af86d26cb0246',1],
    ['v1:4bpp:e4825cdae86d59e0',2], ['v1:4bpp:bf9b2cc06dc809e8',0],
]);
const SOUTH_DIRT_PLATEAU = 'v1:4bpp:e2feef1e682d8ac0';
// Waterline artwork is not the dry south-wall foot. Prefer the latest
// shoreline reference; retain the older authored tiers where pins match them.
const SOUTH_SHORE_WATER = 'v1:4bpp:f27f1b88ca1911bf';
const SOUTH_SHORE_LAND = 'v1:4bpp:333c379178286bd3';
const SOUTH_SHORE_FOOT = 'v1:4bpp:1d7b4127520356bc';
const SOUTH_SHORE_END_LIP = 'v1:4bpp:8c4794aab55110e1';
const SOUTH_SHORE_LEDGE = 'v1:4bpp:ff8abdc5daf53061';
const SOUTH_SHORE_LEDGE_TOP = 'v1:4bpp:af56718cf657f54f';
const SOUTH_SHORE_LEDGE_EDGE = 'v1:4bpp:4268d7ec116fde1e';
const SOUTH_SHORE_INSET = ['437cfc05c8db2f5d','33dcd51f89d2c8ce','33dcd51f89d2c8ce','437cfc05c8db2f5d']
    .map(id => 'v1:4bpp:' + id);
const SOUTH_SHORE_INSET_RIM = 'v1:4bpp:b55462c648dfa445';
const RIVER_CENTER = 'v1:4bpp:69734eda678d3c61';
const DIAGONAL_SIDE_SPLICE = 'v1:4bpp:af519825aac784d4';
const DIAGONAL_SHORE_LIP = 'v1:4bpp:2e89b99a1ee08731';
const DIAGONAL_SHORE_LIP_OUTER = 'v1:4bpp:b92ce34e395b778b';
const SOUTH_ENTRY_WALL = ['2aa78fd7374f746a','bd277c4be7bd4077','6294f047049d1faa'].map(id=>'v1:4bpp:'+id);
const SOUTH_ENTRY_JAMB = ['99fc83b72f78eede','f00959b452703600','5764ed1a662419e5','9b2a8ad0517ebd2e'].map(id=>'v1:4bpp:'+id);
const SOUTH_ENTRY_LINTEL = 'v1:4bpp:e88bdbe733593c93';
const SOUTH_ENTRY_THRESHOLD = 'v1:4bpp:968e932b9deeef2a';
const SOUTH_ENTRY_FRONT_PROP = 'v1:4bpp:4871d36a8d834643';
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
const DRY_SIDE_FOOT = ['v1:4bpp:69272a8645efaafa','v1:4bpp:34a2dd0fc9330d92'];
const DRY_SIDE_PLATFORM_EDGE = new Set(['v1:4bpp:830a582d91ee37b9','v1:4bpp:859da1638105dde0']);
const DRY_NORTH_EDGE = 'v1:4bpp:59b4550f7d1390a3';
// This exact tile is also used on a house. Only the outdoor bank assembly
// below may use it as a support; never flood or rewrite obstacle heights.
const DRY_NORTH_SHELF = 'v1:4bpp:ac442a5e11290261';
const DRY_NORTH_SPLICE_BODY = 'v1:4bpp:3a37cd12d9e22dff';
const DRY_NORTH_INLAND_SHELF = 'v1:4bpp:48b68b106e93c159';
const DRY_NORTH_TOP_LIP = 'v1:4bpp:1ce8c43d7305e1db';
const DRY_PLATEAU_BORDER = 'v1:4bpp:abd91849c1d4d925';
const DRY_EAST_INLAND_SHELVES = ['v1:4bpp:6102f8503f4bb989','v1:4bpp:bf195744703b8e49'];
const DRY_EAST_INLAND_END = 'v1:4bpp:8fc3bdc80b8313b6';
const DRY_NORTH_DIAGONAL_SHELVES = ['v1:4bpp:98974d5f414292ce','v1:4bpp:825361d10ca5f741'];
const DRY_SOUTH_BORDER = 'v1:4bpp:9c9b80f3ad126755';
const DRY_NORTH_FOOT = new Set(['v1:4bpp:412326bd8a38e2e5','v1:4bpp:b9de4310e8207ed5']);
const DRY_NORTH_RETURN_SPLICE_BODY = 'v1:4bpp:ad64dab80ecb8749';
const DRY_NORTH_RETURN_SHOULDER = 'v1:4bpp:598d3b16f5a16c5f';
const DRY_NORTH_COMPACT_BODY = 'v1:4bpp:0b1ce67e241f42cf';
const DRY_NORTH_GRASS_BORDER = 'v1:4bpp:55e7d0d354e3b03c';
const DRY_NORTH_DIAGONAL = {
    lower:'v1:4bpp:a47421515e3c6c8d',
    plainLower:'v1:4bpp:8b4910f87dcaa021',
    patternedLower:'v1:4bpp:0169757dfac0ee6c',
    spliceFoot:'v1:4bpp:c3a30a166bdae080',
    turnBody:'v1:4bpp:9b5793fdc96350de',
    foot:new Set(['v1:4bpp:c3a30a166bdae080','v1:4bpp:413d14c7a8246310']),
    body:new Set([DRY_NORTH_RETURN_SPLICE_BODY,'v1:4bpp:9a89aeddb7be8cba']),
    upper:['v1:4bpp:2cc57778466aeb43','v1:4bpp:25aad320871faf37'],
};
const EAST_BANK_LAND = new Set(['9fcce044a0c4f100', '3134345677f00370', '34977fe3048c9303', 'e2feef1e682d8ac0']
    .map(id => 'v1:4bpp:' + id));
const WALL_ROLES = ['wall', 'wall_corner', 'door', 'doorway'];
// Freestanding six-tile dirt pillar. The complete silhouette distinguishes
// these short faces from the same tiles used on continuous banks. Null slots
// are exterior floor. Heights are relative to the independently fitted foot.
const DIRT_PILLAR = [
    [null, ['413d14c7a8246310',1,0], ['412326bd8a38e2e5',0,0], ['b9de4310e8207ed5',0,0], ['413d14c7a8246310',0,0], null],
    [['c3a30a166bdae080',1,0], ['0b1ce67e241f42cf',1,16], ['1b97e64782d6d5a6',0,16], ['1b97e64782d6d5a6',1,16], ['0b1ce67e241f42cf',0,16], ['c3a30a166bdae080',0,0]],
    [['34a2dd0fc9330d92',1,0], ['0864d183c817164c',1,16], ['502d0cf715264f39',0,16], ['502d0cf715264f39',1,16], ['0864d183c817164c',0,16], ['34a2dd0fc9330d92',0,0]],
    [['69272a8645efaafa',1,0], ['64daa9c9f0e46711',1,16], ['83925106af5bba01',0,16], ['efcff172dbcd3719',0,16], ['64daa9c9f0e46711',0,16], ['69272a8645efaafa',0,0]],
    [['f448b79fc3a7048e',1,0], ['e015e2b9b61ccc83',1,8], ['dfeb451b1999a076',0,8], ['2e8256ffe7c20016',0,8], ['e015e2b9b61ccc83',0,8], ['f448b79fc3a7048e',0,0]],
    [null, ['f448b79fc3a7048e',1,0], ['7bcdc9d5b7243306',0,0], ['7e4ed6121945fb1d',0,0], ['f448b79fc3a7048e',0,0], null],
];

function identifyDirtPillars(cells, width) {
    const pillars = [];
    for (let i=width+1; i<cells.length-6*width; i++) {
        if (cells[i+1].placedId !== 'v1:4bpp:413d14c7a8246310' || cells[i+1].flips !== 1) continue;
        const x=i%width;
        if (x<1 || x+6>=width) continue;
        const profile = new Map();
        const matches = DIRT_PILLAR.every((row,y)=>row.every((entry,dx)=>{
            const j=i+y*width+dx, cell=cells[j];
            if (!entry) return cell.dryGround;
            const [id,flip,rise]=entry;
            if (!cell.resolved || !(cell.wall || cell.obstacle) || cell.northRamp ||
                cell.placedId!==`v1:4bpp:${id}` || cell.flips!==flip) return false;
            profile.set(j,rise);
            return true;
        }));
        if (!matches) continue;
        const contacts=new Set();
        for (const j of profile.keys()) for (const step of [-1,1,-width,width]) {
            if (!profile.has(j+step)) contacts.add(j+step);
        }
        if (![...contacts].every(j=>cells[j].dryGround)) continue;
        for (const j of profile.keys()) {
            cells[j].dirtPillar=true;
            cells[j].dirtFace=false;
        }
        pillars.push({profile,contacts});
    }
    return pillars;
}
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

// Signed displacement on a verified wall plane, using the placed outward
// facing. Along a diagonal face the two axis contributions add uphill and
// cancel along the contour. The contact tile itself has zero displacement.
function wallPlaneRise(fx, fy, dx, dy) {
    return (-fx*dx - fy*dy) * (fy <= 0 ? 2*DIRT_SLOPE : DIRT_SLOPE) || 0;
}

// Waterline entry is distinct from the pitch of the exposed face. The
// authored island has a flush south and side toe, a raised southern
// diagonal toe, and a full tier at every northern toe.
const waterWallStep = (fx, fy) => fy < 0 ? 2*DIRT_SLOPE : fy > 0 && fx !== 0 ? DIRT_SLOPE : 0;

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

// Ground-anchored previews use placement-plane pitch, not artwork weights.
// A dry floor or non-wall support and its adjacent wall share their contact
// base. Steps between wall cells use the placed facing's signed pitch.
function groundAnchoredDelta(source, target, dx, dy) {
    if (!source.wall || !target.wall) return 0;
    if (target.cornerFacing && source.planeFacing && !source.facing) {
        const axis = dx ? 0 : 1;
        if (source.planeFacing[axis] === target.cornerFacing[axis]) {
            return wallPlaneRise(...source.planeFacing,dx,dy);
        }
    }
    const signed = cell => cell.planeFacing ? wallPlaneRise(...cell.planeFacing,dx,dy) : 0;
    return Math.max(0,signed(target)) + Math.min(0,signed(source));
}

function isShortNorthShoreCap(cells, i, width) {
    const cap = cells[i], foot = cells[i-width], edge = cells[i-2*width];
    return cap.northRow === 3 && foot?.northRow === 1 && edge?.water && edge.northRow === 0 &&
        cap.flips === foot.flips && edge.flips === (foot.flips ^ 3);
}

// Link verified vertical edges for short shores and published ramps.
// Both walks use the same signed edge in either direction.
function linkNorthRampEdges(cells, width) {
    for (let i = 0; i < cells.length; i++) {
        const wall = cells[i], ramp = wall.northRamp;
        const below = cells[i + width];
        // The short shoreline's cap is level with the landing. Old label
        // rows also marked these wet caps with the dry ramp's +16 step.
        if (isShortNorthShoreCap(cells,i,width) && (!ramp || ramp[5] === -16)) {
            if (below?.dryGround && [SHORT_NORTH_ROWS[3], SOUTH_DIRT_PLATEAU].includes(below.placedId)) {
                wall.northRampStep = 0;
            }
            continue;
        }
        if (!wall.northWall || !ramp) continue;
        const above = cells[i - width];
        // This published waterline foot starts at the water's level. The
        // ordinary +16 water entry still applies to unpublished north walls.
        if (ramp[5] === 64 && wall.placedId === SHORT_NORTH_ROWS[1] &&
            above?.water && above.northRow === 0) above.northRampStep = 0;
        const isCap = wall.placedId === SHORT_NORTH_ROWS[2];
        if (ramp[5] === -16 && isCap && (below?.dryGround || below?.water)) {
            wall.northRampStep = 16;
        } else if (ramp[5] === 64 || (ramp[5] === 0 && isCap)) {
            const step = ramp[5] || 48;
            const end = ramp[4] + step;
            const nextRow = ramp[5] === 64 && below?.northWall && below.northRamp?.[5] === 64 &&
                below.northRamp[4] === end;
            const landing = isCap && (below?.dryGround || below?.water) &&
                (!below.northRamp || below.northRamp[4] === end);
            if (nextRow || landing) {
                wall.northRampStep = step / 3;
            }
        }
    }
}

// The north-facing stone rim replaces the last wall row. Its matched
// south-facing trim is part of the rim, not a second north wall tier.
function linkNorthStoneRims(cells, width) {
    for (let i=0; i<cells.length-width*2; i++) {
        const foot=cells[i], rim=cells[i+width], trim=cells[i+2*width];
        if (!foot.northWall || (!DRY_NORTH_FOOT.has(foot.placedId) && foot.placedId!==DRY_NORTH_SPLICE_BODY) ||
            !Number.isFinite(rim.authoredHeight) || !(rim.northWall || rim.cornerFacing?.[1]===-1) ||
            !trim.wall || !NORTH_STONE_RIM.get(rim.placedId)?.includes(trim.placedId)) continue;
        foot.northStoneRimStep=32;
    }
    // The end splice sits above the side body, not above another north
    // tier. Match the adjacent rail corner before rejecting that crossing.
    for (let i=0; i<cells.length-width; i++) {
        const foot=cells[i], side=cells[i+width], x=i%width;
        if (!foot.northWall || foot.placedId!==DRY_NORTH_SPLICE_BODY || !side.eastWall || side.flips!==foot.flips ||
            !EAST_BANK_BODY[1].has(side.placedId)) continue;
        const inward=-side.planeFacing[0];
        if (x+inward<0 || x+inward>=width || cells[i+inward].northStoneRimStep!==32 ||
            cells[i+inward+width].cornerFacing?.[0]!==side.planeFacing[0]) continue;
        foot.northStoneSideEnd=true;
    }
}

// The last column of a published short ramp may be clipped by a rail.
// Match the entire neighboring profile, including the lower shelf and
// continuous landing art, without assigning a published base to the end.
function linkShortNorthRampEnds(cells, width) {
    for (let i=2*width; i<cells.length-width; i++) {
        const cap=cells[i], foot=cells[i-width], lower=cells[i-2*width], landing=cells[i+width];
        if (cap.northRamp || !cap.northWall || cap.placedId!==SHORT_NORTH_ROWS[2] ||
            !foot.northWall || !DRY_NORTH_FOOT.has(foot.placedId) || !lower.contextualFloor ||
            lower.placedId!==DRY_NORTH_SHELF || !landing.dryGround || landing.placedId!==SHORT_NORTH_ROWS[3]) continue;
        const x=i%width;
        if ([-1,1].some(d=>x+d>=0 && x+d<width && cells[i+d].northRamp?.[5]===-16 &&
            cells[i+d].northRampStep===16 && cells[i+d].flips===(cap.flips^1) &&
            cells[i+d-width].northWall && DRY_NORTH_FOOT.has(cells[i+d-width].placedId) &&
            cells[i+d-2*width].placedId===DRY_NORTH_EDGE && cells[i+d-2*width].dryGround &&
            cells[i+d+width].placedId===landing.placedId && cells[i+d+width].flips===landing.flips &&
            x-d>=0 && x-d<width && cells[i-d].cornerFacing?.[1]===-1)) cap.northRampStep=16;
    }
}

// Breadth-first directional wavefront. Each accepted arrival continues its
// heading and offers perpendicular traversals toward unassigned neighbors only
// on non-wall tiles. Wall crossings keep their originating heading until
// they exit onto a non-wall tile; intermediate walls cannot launch turns.
// Every step still uses the wall crossing rules; no interpolation/gap filling.
function diagonalWalk(width, height, cells, anchors, referenceHeight = 0, fitted) {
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
    const stops = {boundary: 0, repeated: 0, conflict: 0, unresolved: 0, diagonalOnly: 0, wallTypeBoundary: 0,
        lateralObstacleToWall: 0, cardinalCornerEnd: 0};
    let agreeingArrivals = 0, authoredArrivals = 0, authoredResets = 0;
    // Per-cell diagnostic bits: boundary=1, repeated heading=2,
    // unresolved metadata=4, conflicting arrival=8, no legal diagonal continuation=16,
    // cardinal/diagonal wall transition=32, lateral obstacle to wall=64
    // (both recorded at the tile being left), cardinal corner end=128.
    // A cell can have several.
    function stop(i, reason, bit) { stops[reason]++; stopReasons[i] |= bit; }
    function schedule(i, direction) {
        if (cells[i].cardinalCorner || cells[i].stoneStair || cells[i].dirtPillar) return;
        if (scheduled[i] & direction.bit) return;
        scheduled[i] |= direction.bit;
        queue.push({i, direction});
    }
    for (let i = 0; i < size; i++) if (anchors[i]) {
        heights[i] = cells[i].publishedBase ?? cells[i].authoredHeight ?? referenceHeight; assigned[i] = 1;
        anchorsCount++; seedColumns.add(i % width);
        for (const direction of directions) schedule(i, direction);
    }
    if (!anchorsCount) throw Error('No original sand anchors in scope. Select a reference in view.');
    if (fitted) for (const [i,value] of fitted.seeds) {
        if (assigned[i]) continue;
        heights[i] = value; assigned[i] = 1;
        for (const direction of directions) schedule(i, direction);
    }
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
                if (target.stoneStair || target.dirtPillar) continue; // Neither forms a path across the floor.
                if (!target.resolved) { stop(next, 'unresolved', 4); continue; }
                if (!stepX && (stepY===1 ? source.northStoneSideEnd : target.northStoneSideEnd)) continue;
                // A tangent step stays on the wall's contour. An obstacle
                // is not evidence for that contour's placement height.
                if (source.genericPreview && source.obstacle && target.planeFacing &&
                    target.planeFacing[0]*stepX + target.planeFacing[1]*stepY === 0) {
                    stop(i, 'lateralObstacleToWall', 64); continue;
                }
                // Stop before transferring any height or arrival across a wall
                // type boundary. Sibling candidates and independent arrivals
                // remain valid; floor transitions are deliberately unaffected.
                if ((source.wall || source.facing) && (target.wall || target.facing) &&
                    !!source.facing !== !!target.facing) {
                    stop(i, 'wallTypeBoundary', 32); continue;
                }
                // Enter the corner through the face on the travel axis.
                // A tangent wall arrival samples the other face instead.
                if (target.cornerFacing && source.planeFacing &&
                    source.planeFacing[stepX ? 0 : 1] !== target.cornerFacing[stepX ? 0 : 1]) {
                    stop(i, 'wallTypeBoundary', 32); continue;
                }
                // Apply the placed face's entry rise only at the lower side,
                // not at a tangent or crest contact.
                const wetFace = source.water ? target.planeFacing : target.water ? source.planeFacing : 0;
                const travel = wetFace && (wetFace[0]*stepX+wetFace[1]*stepY);
                const rampDelta = stepX === 0 ? (stepY === 1 ? source.northRampStep :
                    target.northRampStep === undefined ? undefined : -target.northRampStep) : undefined;
                // Fractional bases describe the published ramp plane. Only a
                // verified edge may carry that plane into ordinary terrain.
                if (rampDelta === undefined && source.northRamp?.[5] === 64 &&
                    source.northRamp[4] % 3 !== 0 && target.northRamp?.[5] !== 64) continue;
                const rimDelta = stepX === 0 ? (stepY === 1 ? source.northStoneRimStep :
                    target.northStoneRimStep === undefined ? undefined : -target.northStoneRimStep) : undefined;
                const delta = (target.cardinalCorner ? undefined : rimDelta) ?? rampDelta ?? (wetFace ? (source.water && travel < 0 ? waterWallStep(...wetFace) :
                    target.water && travel > 0 ? -waterWallStep(...wetFace) : 0) :
                    source.genericPreview ? groundAnchoredDelta(source,target,stepX,stepY) : traversalDelta(source, target, axis, sign));
                 const incoming = heights[i] + delta;
                 const authored = Number.isFinite(target.authoredHeight);
                 const fixed = fitted?.heights[i];
                 const nextFixed = fitted?.heights[next];
                 // A fitted wall does not export its old weight through an
                 // unverified exit. Its verified terrain contacts launch
                 // their own walk; other walls keep the directional rules.
                  if (rampDelta === undefined && Number.isFinite(fixed) && source.wall && !target.wall && !Number.isFinite(nextFixed)) continue;
                 const published = target.publishedBase;
                 const value = published ?? (authored ? target.authoredHeight : Number.isFinite(nextFixed) ? nextFixed : incoming);
                 if (authored && published === undefined) {
                     authoredArrivals++;
                     if (Math.abs(incoming - value) > 1e-9) authoredResets++;
                 }
                const arrivalBit = 1 << ARRIVAL_OFFSETS.findIndex(([sx, sy]) => sx === -stepX && sy === -stepY);
                const rampConstraint = published ?? (rampDelta !== undefined ?
                    target.authoredHeight ?? nextFixed : undefined);
                const disagreesWithRamp = rampConstraint !== undefined && Math.abs(incoming - rampConstraint) > 1e-9;
                if (disagreesWithRamp) {
                    // The verified geometry stays fixed, but preserve the
                    // disagreeing route even when it was the first arrival.
                    conflictArrivals[next] |= arrivalBit;
                    conflicts[next] = 1;
                    stop(next, 'conflict', 8);
                }
                if (assigned[next]) {
                    if (Math.abs(value - heights[next]) > 1e-9) {
                        conflictArrivals[next] |= arrivalBit;
                        conflicts[next] = 1; stop(next, 'conflict', 8); continue;
                    }
                    if (!disagreesWithRamp) agreeingArrivals++;
                } else {
                    firstArrival[next] = arrivalBit;
                    heights[next] = value; assigned[next] = 1;
                }
                if (!disagreesWithRamp) acceptedArrivals[next] |= arrivalBit;
                if (target.cardinalCorner) {
                    stop(next, 'cardinalCornerEnd', 128);
                    continue;
                }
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
        if(assigned[i]||conflicts[i]||!cell.wall||!cell.resolved||cell.publishedBase!==undefined||Number.isFinite(cell.authoredHeight))continue;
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
            // Same-art fill has no verified join to the stretched plane.
            if(Number.isFinite(value) && !(donor.northRamp?.[5] === 64 && !Number.isInteger(value))) donors.push(value);
        }
        if(!donors.length)continue;
        if(donors.some(value=>value!==donors[0])){rejected[i]=1;conflictCount++;continue;}
        result.heights[i]=donors[0];result.assigned[i]=1;filled[i]=1;count++;
    }
    return {filled,rejected,count,conflictCount};
}

// Artwork phases can alternate along a contour. Use the known same-tier
// variants, or require the exact placed artwork for unrecognized families.
function cardinalContourArt(cell) {
    const id = cell.placedId;
    if (cell.planeFacing[0]) {
        if (EAST_BANK_BODY.some(phase => phase.has(id))) return 'side:body';
        if (DRY_SIDE_FOOT.includes(id)) return 'side:dry-foot';
        if (id === EAST_BANK_CREST || id === WEST_BANK_CREST) return 'side:crest';
    } else if (SOUTH_DIRT_ROW.has(id)) {
        return `south:${SOUTH_DIRT_ROW.get(id)}`;
    } else if (NORTH_BANK_ROW.has(id)) {
        return `north:${NORTH_BANK_ROW.get(id)}`;
    }
    return id;
}

function fitCardinalTurns(width, cells, faceStatus, heights, pinAt, apply) {
    const proposals = new Map();
    const cardinal = c => c?.resolved && c.singleWall && c.planeFacing && !c.facing;
    const sameFacing = (facing, fx, fy) => facing?.[0] === fx && facing[1] === fy;
    const neighbor = (i, dx, dy) => {
        const x = i%width + dx, j = i + dy*width + dx;
        return x >= 0 && x < width && j >= 0 && j < cells.length ? j : -1;
    };
    const changesFacing = (i, fx) => {
        const c = cells[i];
        return c?.resolved && (c.cardinalCorner || c.singleWall && c.planeFacing &&
            (fx ? c.planeFacing[1] !== 0 : c.planeFacing[0] !== 0));
    };
    for (let i=0; i<cells.length; i++) {
        const donor = cells[i];
        if (faceStatus[i] !== 1 || !cardinal(donor) || !Number.isFinite(heights[i]) ||
            donor.publishedBase !== undefined || donor.northRamp) continue;
        const [fx, fy] = donor.planeFacing;
        if (donor.fitFacing && !sameFacing(donor.fitFacing, fx, fy)) continue;
        const art = cardinalContourArt(donor);
        for (const direction of [-1,1]) {
            const dx = direction*fy, dy = direction*fx;
            for (let j=neighbor(i,dx,dy); j>=0; j=neighbor(j,dx,dy)) {
                const target = cells[j];
                if (!cardinal(target) || !sameFacing(target.planeFacing,fx,fy) ||
                    faceStatus[j] || target.dirtFace || target.northRamp || pinAt(j)!==undefined ||
                    cardinalContourArt(target)!==art) break;
                if (!changesFacing(neighbor(j,fx,fy),fx) && !changesFacing(neighbor(j,-fx,-fy),fx)) break;
                if (!proposals.has(j)) proposals.set(j,new Set());
                proposals.get(j).add(heights[i]);
            }
        }
    }
    // Compare both directions before applying any result. A clipped tile
    // cannot become evidence for another contour during this pass.
    for (const [i,values] of proposals) if (values.size===1) apply(i,values.values().next().value);
}

function markDryBankFaces(width, cells) {
    const is = (i,id) => cells[i]?.placedId === id;
    // This art is shared with a roof. Recognize it only as part of the
    // dry-bank patterns below, which verify the surrounding wall and floor.
    const shelf = i => is(i,DRY_NORTH_SHELF) && (cells[i].obstacle || cells[i].contextualFloor) && cells[i].flips <= 1;
    // A verified outdoor shelf shares the base of the exact floor edge
    // immediately beyond it. Keep the shelf itself as an independent pin.
    const lowerContact = (i, beyond, edge, flip) => shelf(i) && is(beyond,edge) &&
        cells[beyond].dryGround && (flip === undefined || cells[beyond].flips === flip) ? beyond : i;
    const mark = (i, facing, depth, rise, lower, upper, upperRise, run) => {
        if (cells[i].dirtFace || cells[i].dirtPillar) return;
        Object.assign(cells[i], {dirtFace:true, fitFacing:facing, shoreLine:depth, shoreRise:rise,
            shoreLower:lower, shoreUpper:upper, shoreUpperRise:upperRise, dryBank:true, dryRun:run});
    };
    const entryWall = i => SOUTH_ENTRY_WALL.every((id,depth) => {
        const c=cells[i-depth*width];
        return c?.placedId === id && c.southWall && c.flips === cells[i].flips && c.flips <= 1;
    });
    const northFoot = i => DRY_NORTH_FOOT.has(cells[i]?.placedId) && cells[i].northWall;
    const northEdge = i => is(i,DRY_NORTH_EDGE) && cells[i].dryGround;
    const shelfEdge = i => shelf(i-width) && northEdge(i-2*width);
    // A platform can obscure the ground alongside the run. Use the floor
    // at both ends of its verified edge, without fitting the platform.
    const platformFloor = i => {
        const edge = k => cells[k]?.obstacle && DRY_SIDE_PLATFORM_EDGE.has(cells[k].placedId);
        if (!edge(i)) return undefined;
        const contacts = [-width,width].map(step => {
            let k=i+step;
            while (edge(k)) k+=step;
            return cells[k]?.dryGround ? k : undefined;
        });
        return contacts.every(k=>k!==undefined) ? contacts : undefined;
    };
    for (let i=0; i<cells.length; i++) {
        const c = cells[i], x = i%width, y = Math.floor(i/width);
        // Door jambs use the entrance floor, not the doorway traversal
        // increment. A verified inset opening also fits the upper rows.
        if (c.flips <= 1 && is(i,SOUTH_ENTRY_JAMB[0])) {
            const d=c.flips ? 1 : -1;
            const jamb=SOUTH_ENTRY_JAMB.every((id,depth) => {
                const j=cells[i-depth*width];
                return j?.placedId === id && j.southDoorway && j.flips === c.flips;
            });
            const across=-d, inner=i+across, lower=i+width, upper=i-5*width;
            if (jamb && x+across>=0 && x+across<width && cells[lower]?.dryGround &&
                is(inner,SOUTH_ENTRY_THRESHOLD) && cells[inner].dryGround && cells[inner].flips===c.flips &&
                is(inner-3*width,SOUTH_ENTRY_LINTEL) && cells[inner-3*width].southDoorway &&
                cells[inner-3*width].flips===c.flips && cells[i-4*width]?.southRow===4 &&
                cells[upper]?.dryGround && is(upper,SOUTH_DIRT_PLATEAU)) {
                const facing=[0,1], rise=depth=>wallPlaneRise(...facing,0,-depth);
                const markOpening = (k,depth,foot,crest) => {
                    if (cells[k].dirtFace) return;
                    mark(k,facing,y,rise(depth),foot,crest,rise(4),i);
                    cells[k].insetOpening = true;
                };
                for (let depth=0;depth<4;depth++) markOpening(i-depth*width,depth,
                    depth===0?lower:undefined,depth===3?upper:undefined);
                markOpening(inner-3*width,3);
            }
            if (jamb && x+d>=0 && x+d<width && entryWall(i+d) && cells[i+width]?.dryGround) {
                mark(i,[0,1],y,0,i+width,undefined,undefined,i);
                for (let step=1; step<=2 && x+step*d>=0 && x+step*d<width; step++) {
                    const j=i+step*d, k=j+width;
                    if (!entryWall(j)) break;
                    if (cells[k]?.dryGround) mark(j,[0,1],y,0,k,undefined,undefined,j);
                    else if (step===2 && is(k,SOUTH_ENTRY_FRONT_PROP) && cells[k].obstacle && cells[k-d]?.dryGround)
                        mark(j,[0,1],y,0,k-d,undefined,undefined,j);
                }
            }
        }
        const phase = DRY_SIDE_FOOT.indexOf(c.placedId);
        if (phase !== -1 && c.eastWall && c.flips <= 1) {
            const d = c.flips ? 1 : -1;
            const inRow = k => k >= y*width && k < (y+1)*width;
            const lower = i-d;
            const lowerShelf = inRow(lower) && shelf(lower);
            const lowerPlatform = inRow(lower) && platformFloor(lower);
            if (inRow(lower) && !cells[lower].dryGround && !lowerShelf && !lowerPlatform) continue;
            let crest = i+d;
            while (inRow(crest) && cells[crest].eastWall && cells[crest].flips === c.flips &&
                   EAST_BANK_BODY[phase].has(cells[crest].placedId)) crest+=d;
            const crestId = d === 1 ? WEST_BANK_CREST : EAST_BANK_CREST;
            let upper = crest+d;
            const inlandShelf = d === -1 && inRow(upper) && cells[upper].obstacle &&
                (is(upper,DRY_EAST_INLAND_SHELVES[phase]) || is(upper,DRY_EAST_INLAND_END)) && cells[upper].flips === 0;
            if (inlandShelf) upper+=d;
            // The east crest's vertical flip also occurs at a clipped dry
            // plateau edge. Its explicit crest pin must agree with the foot
            // and wall slope; never transfer a height from its side shelf.
            const pinnedFlippedEast = d===1 && is(crest,EAST_BANK_CREST) && cells[crest].eastWall &&
                cells[crest].flips === (2*phase|1) && Number.isFinite(cells[crest].authoredHeight);
            const pinnedShelf = pinnedFlippedEast && inRow(upper+d) && cells[upper]?.obstacle &&
                ['v1:4bpp:bf195744703b8e49','v1:4bpp:6102f8503f4bb989','v1:4bpp:8fc3bdc80b8313b6'].includes(cells[upper].placedId) &&
                (cells[upper].flips===1 || cells[upper].placedId==='v1:4bpp:8fc3bdc80b8313b6' && cells[upper].flips===3) &&
                cells[upper].authoredHeight===cells[crest].authoredHeight && cells[upper+d].dryGround;
            if (pinnedShelf) upper+=d;
            if (crest === i+d || !inRow(upper) || !(pinnedFlippedEast || is(crest,crestId) &&
                cells[crest].flips === 2*phase && (d === 1 ? cells[crest].westWall : cells[crest].eastWall)) ||
                !cells[upper].dryGround) continue;
            const facing = [-d,0];
            const rise = wallPlaneRise(...facing,crest-i,0);
            if (pinnedFlippedEast) {
                // Project this pinned crest as an isolated contact fit after
                // the main solve. It must not cut off routes used as evidence
                // by the adjoining independently oriented diagonal wall.
                cells[i].pinnedDrySide = {crest,lower,step:d,rise};
                continue;
            }
            for (let j=i; j!==crest+d; j+=d) mark(j,facing,x,wallPlaneRise(...facing,j-i,0),
                j===i && inRow(lower) ? lowerPlatform?.[0] ?? lowerContact(lower,inRow(lower-d) ? lower-d : -1,DRY_NORTH_DIAGONAL.lower,c.flips) : undefined,
                j===crest ? upper : undefined,rise,i);
            if (lowerPlatform) cells[i].drySecondLower = lowerPlatform[1];
            if (lowerShelf) cells[i].dryLowerShelf = lower;
            if (inlandShelf) cells[crest].dryInlandShelves = [crest+d];
            if (pinnedShelf) cells[crest].dryInlandShelves = [crest+d];
        }
        const croppedNorthFoot = y === 0 && northFoot(i);
        if (croppedNorthFoot || northEdge(i) || is(i,DRY_NORTH_DIAGONAL.plainLower) && c.dryGround && northFoot(i+width)) {
            let foot = croppedNorthFoot ? i : i+width;
            if (!croppedNorthFoot && shelf(foot)) foot+=width;
            if (!DRY_NORTH_FOOT.has(cells[foot]?.placedId) || !cells[foot].northWall) continue;
            let crest=foot+width;
            while (cells[crest]?.northRow === 2 || cells[crest]?.northWall &&
                cells[crest].flips <= 1 && is(crest,DRY_NORTH_SPLICE_BODY)) crest+=width;
            if (cells[crest]?.northRow !== 3) continue;
            let upper = crest+width;
            const inlandShelves = [];
            if (cells[upper]?.northRow === 4 && cells[upper].obstacle &&
                is(upper+width,DRY_NORTH_INLAND_SHELF) && cells[upper+width].obstacle &&
                cells[upper].flips === cells[crest].flips && cells[upper+width].flips === cells[crest].flips) {
                inlandShelves.push(upper,upper+width);
                upper+=2*width;
            } else if (is(upper,DRY_NORTH_TOP_LIP) && cells[upper].obstacle &&
                cells[upper].flips <= 1 && [SOUTH_DIRT_PLATEAU,DRY_PLATEAU_BORDER].includes(cells[upper+width]?.placedId)) {
                inlandShelves.push(upper);
                upper+=width;
            }
            if (!cells[upper]?.dryGround) continue;
            const adjacentPlateau = !croppedNorthFoot && !northEdge(i);
            if (adjacentPlateau && (crest!==foot+2*width || !is(upper,SOUTH_DIRT_PLATEAU))) continue;
            const facing = [0,-1], step = wallPlaneRise(...facing,0,1);
            const riseAt = j => wallPlaneRise(...facing,0,(j-foot)/width);
            for (let j=foot; j<=crest; j+=width) mark(j,facing,Math.floor(foot/width),riseAt(j),
                j===foot && !croppedNorthFoot ? lowerContact(foot-width,i,DRY_NORTH_EDGE) : undefined,
                j===crest ? upper : undefined,riseAt(crest)+(adjacentPlateau ? 0 : step),foot);
            if (shelf(foot-width)) cells[foot].dryLowerShelf = foot-width;
            if (inlandShelves.length) cells[crest].dryInlandShelves = inlandShelves;
        }
        const {lower,foot,body,upper} = DRY_NORTH_DIAGONAL;
        if (!foot.has(c.placedId) || !c.singleWall || c.facing?.[1] !== -1) continue;
        const d = -c.facing[0], f = d === 1 ? 1 : 0;
        const support = x-d>=0 && x-d<width ? i-d : undefined;
        // The shelf flip is a texture phase, not a wall direction. When the
        // support is cropped, a complete run can still fit from the crest.
        const outer = x-2*d>=0 && x-2*d<width ? i-2*d : -1;
        const trim = k => is(k,lower) && cells[k].dryGround && cells[k].flips === f;
        const plain = k => [DRY_NORTH_DIAGONAL.plainLower,SOUTH_DIRT_PLATEAU].includes(cells[k]?.placedId) && cells[k].dryGround;
        let lowerEdge = support;
        if (shelf(support) && trim(outer)) lowerEdge = outer;
        const wall = j => cells[j]?.singleWall && cells[j].flips === f &&
            cells[j].facing?.[0] === -d && cells[j].facing[1] === -1;
        if (!wall(i)) continue;
        let end=1;
        const [,,a,b,cap] = SHORT_NORTH_DIAGONAL;
        while (x+end*d>=0 && x+end*d<width && wall(i+end*d) &&
            (body.has(cells[i+end*d].placedId) || [a,b].includes(cells[i+end*d].placedId))) end++;
        const line=x+d*y, facing=[-d,-1];
        const riseAt = depth => wallPlaneRise(...facing,depth*d,0);
        // A short cap can meet its rim one row inland at the straight turn.
        // The straight cap verifies the shape, not the diagonal datum.
        const steppedRim = i+2*d+width;
        if (end===2 && trim(support) && x+3*d>=0 && x+3*d<width &&
            is(i+d,a) && wall(i+2*d) && is(i+2*d,cap) && cells[i+3*d].northRow===3 &&
            is(steppedRim,SHORT_NORTH_DIAGONAL[5+f]) && cells[steppedRim].dryGround && cells[steppedRim].flips===f) {
            for (let j=0;j<=2;j++) mark(i+j*d,facing,line,riseAt(j),
                j===0 ? support : undefined,j===2 ? steppedRim : undefined,riseAt(2),i);
            continue;
        }
        // A short dry return ends at the cap after just one body tile.
        // At either straight-wall splice, keep the diagonal tiers but get
        // their datum from the lower floor, never from the straight wall.
        if (end === 2 && is(i+d,a) && x+3*d>=0 && x+3*d<width &&
            wall(i+2*d) && is(i+2*d,cap) && !cells[i+2*d].dirtFace) {
            const crest = i+3*d, contact = cells[crest];
            const land = contact.dryGround && contact.flips === f && is(crest,SHORT_NORTH_DIAGONAL[5+f]);
            const sideSplice = contact.eastWall && contact.flips === f && DRY_SIDE_FOOT.includes(contact.placedId);
            const edge = is(support,DRY_NORTH_EDGE) && cells[support].dryGround && cells[support].flips<=1;
            if ((land || sideSplice) && (trim(support) || edge) && !c.dirtFace && !cells[i+d].dirtFace) {
                for (let j=0; j<=2; j++) mark(i+j*d,facing,line,riseAt(j),
                    j===0 ? support : undefined,j===2 && land ? crest : undefined,riseAt(2),i);
                if (land) cells[i+2*d].shortDryCrest = true;
                continue;
            }
        }
        // At the turn into a straight north wall, the splice replaces the
        // end of this diagonal row. Verify the cap at the same depth in the
        // next diagonal row; mark only the diagonal prefix, never the splice.
        const stop = i+end*d, nextCap = stop+width;
        if (end === 3 && x+4*d>=0 && x+4*d<width && shelf(support) && trim(outer) &&
            c.placedId === DRY_NORTH_DIAGONAL.spliceFoot && is(i+d,b) && is(i+2*d,DRY_NORTH_RETURN_SPLICE_BODY) &&
            is(stop,DRY_NORTH_SPLICE_BODY) && cells[stop].northWall && cells[stop].flips === f &&
            wall(nextCap) && is(nextCap,cap) && cells[nextCap+d]?.northRow === 3) {
            for (let j=0; j<end; j++) mark(i+j*d,facing,line,riseAt(j),
                j===0 ? lowerEdge : undefined,undefined,undefined,i);
            c.dryLowerShelf = support;
            continue;
        }
        let crestContact = i+(end+1)*d;
        if (end<2 || x+(end+1)*d<0 || x+(end+1)*d>=width || !wall(i+end*d) || !is(i+end*d,cap)) continue;
        // Only the complete, full-height dry return with its matching
        // plateau can use untrimmed floor, either beside the shelf or in
        // direct contact with the foot. No wall is used as a ground datum.
        const crestGrass = x+(end+2)*d>=0 && x+(end+2)*d<width &&
            is(crestContact,SHORT_NORTH_DIAGONAL[5+f]) && cells[crestContact].dryGround &&
            is(crestContact+d,DRY_NORTH_GRASS_BORDER) && cells[crestContact+d].dryGround;
        const fullDry = end === 4 && (is(crestContact,upper[f]) || crestGrass) && cells[crestContact].dryGround;
        if (fullDry && shelf(support) && cells[outer]?.dryGround) lowerEdge = outer;
        const patterned = f === 1 && is(support,DRY_NORTH_DIAGONAL.patternedLower) &&
            cells[support].dryGround && cells[support].flips === f;
        if (support !== undefined && !shelf(support) && !trim(support) && !(fullDry && (plain(support) || patterned))) continue;
        const inland = [];
        if (end === 4 && x+(end+3)*d>=0 && x+(end+3)*d<width &&
            DRY_NORTH_DIAGONAL_SHELVES.every((id,j) => is(crestContact+j*d,id) &&
                cells[crestContact+j*d].obstacle && cells[crestContact+j*d].flips === 1) &&
            is(crestContact+2*d,DRY_PLATEAU_BORDER)) {
            inland.push(crestContact,crestContact+d);
            crestContact+=2*d;
        }
        if (!inland.length && !(is(crestContact,upper[f]) || is(crestContact,SHORT_NORTH_DIAGONAL[f ? 6 : 5]))) {
            // At a straight-bank turn the inner contact moves one row
            // south, immediately behind the same diagonal crest.
            const behind = i+end*d+width;
            if (end !== 4) continue;
            if ((cells[crestContact].northRow === 3 || cells[crestContact].northRow === 4) &&
                is(behind,upper[f]) && cells[behind].dryGround) {
                crestContact = behind;
            } else if (DRY_NORTH_DIAGONAL_SHELVES.every((id,j) => is(behind+j*width,id) &&
                cells[behind+j*width].obstacle && cells[behind+j*width].flips === 1) &&
                is(behind+2*width,DRY_PLATEAU_BORDER)) {
                inland.push(behind,behind+width);
                crestContact = behind+2*width;
            } else continue;
        }
        if (!cells[crestContact].dryGround) continue;
        // Five tiles span four 16-unit steps; the full-height diagonal cap
        // meets the plateau directly, unlike the shorter return profiles.
        // This paired grass border is already level with the short cap.
        // Treating it as another step sends a false +16 seed inland.
        const grassRim = end===2 && x+4*d>=0 && x+4*d<width && trim(support) &&
            is(crestContact,SHORT_NORTH_DIAGONAL[5+f]) && cells[crestContact].flips===0 &&
            is(crestContact+d,DRY_NORTH_GRASS_BORDER) && cells[crestContact+d].dryGround;
        const shortDryCap = end === 2 && (is(crestContact,upper[f]) && is(support,lower) || grassRim ||
            is(crestContact,SHORT_NORTH_DIAGONAL[5+f]) &&
                cells[crestContact].flips===f && shelf(support) && northEdge(outer));
        const upperRise = riseAt(end === 4 || shortDryCap ? end : end+1);
        for (let j=0; j<=end; j++) mark(i+j*d,facing,line,riseAt(j),
            j===0 ? lowerEdge : undefined,
            j===end ? crestContact : undefined,upperRise,i);
        if (grassRim) cells[i+end*d].shortDryCrest = true;
        if (fullDry && shelf(support) && is(crestContact,upper[f]) && !inland.length)
            cells[i+end*d].terraceNorthReturn = true;
        if (shelf(support)) {
            c.dryLowerShelf = support;
            if (lowerEdge===support && northEdge(outer)) c.shoreLower=outer;
            // At the bottom turn the shelf continues along the straight
            // foot. The matching dry edge above it is the exposed contact.
            if (fullDry && lowerEdge===support && northEdge(support-width) && northFoot(support+width)) {
                c.shoreLower = support-width;
                const below = i+width;
                if (wall(below) && [a,b].includes(cells[below].placedId) && wall(below+d) &&
                    body.has(cells[below+d].placedId)) {
                    mark(below,facing,line,riseAt(1),undefined,undefined,undefined,i);
                }
            }
        }
        if (inland.length) cells[i+end*d].dryInlandShelves = inland;
        if (fullDry && shelf(support) && plain(outer)) {
            // Follow the same shelf-backed face into the map/view edge.
            // A missing cap or landing is legal only when its slot is offscreen.
            const tiers = [foot,new Set([a,b]),body,new Set([a,b]),new Set([cap])];
            for (let u=x+d,y0=y-1; u>=0 && u<width && y0>=0; u+=d,y0--) {
                const j=y0*width+u, depth=d===-1 ? u+1 : width-u;
                if (depth===6 && cells[j].dryBank && cells[j].shoreLine===line && cells[j].shoreRise===0 &&
                    cells[j].dryLowerShelf===j-d) continue; // The final intact section.
                if (depth>5 ||
                    u-2*d<0 || u-2*d>=width || !shelf(j-d) || !(plain(j-2*d) || trim(j-2*d)) ||
                    !tiers.slice(0,depth).every((ids,k)=>wall(j+k*d) && !cells[j+k*d].dirtFace &&
                        ids.has(cells[j+k*d].placedId))) break;
                for (let k=0;k<depth;k++) mark(j+k*d,facing,line,riseAt(k),
                    k===0 ? j-2*d : undefined,undefined,undefined,j);
                cells[j].dryLowerShelf=j-d;
            }
        }
    }
    // A three-art-row end can face an already raised strip. Verify the
    // strip between mirrored side crests, but use its own floor as the
    // contact. The cap is level with the inland floor at the normal rate.
    const raisedNorthColumn = i => northFoot(i) && cells[i+width]?.northRow===2 &&
        cells[i+2*width]?.northRow===3 && cells[i+3*width]?.dryGround && is(i+3*width,SOUTH_DIRT_PLATEAU) &&
        [i,i+width,i+2*width].every(k=>!cells[k].dirtFace);
    const raisedNorthFloor = i => cells[i]?.dryGround && is(i,SOUTH_DIRT_PLATEAU);
    for (let i=width;i<cells.length-3*width;i++) {
        if (i%width<2 || !raisedNorthFloor(i-width) || !raisedNorthColumn(i) ||
            !raisedNorthColumn(i-1) || !is(i-width-1,WEST_BANK_CREST) || !cells[i-width-1].westWall ||
            cells[i-width-1].flips!==0) continue;
        const end=i-i%width+width;
        let j=i+1;
        while (j<end && raisedNorthColumn(j) && raisedNorthFloor(j-width)) j++;
        if (j>=end-1 || !raisedNorthColumn(j) || !is(j-width,EAST_BANK_CREST) || !cells[j-width].eastWall ||
            cells[j-width].flips!==0 ||
            ![-1,1].every(d=>[0,1,2].every(depth=> {
                const c=cells[(d<0?i-2:j+1)+depth*width];
                return c.singleWall && c.facing?.[0]===d && c.facing[1]===-1;
            }))) continue;
        const facing=[0,-1], rise=depth=>wallPlaneRise(...facing,0,depth);
        for (let k=i-1;k<=j;k++) for (let depth=0;depth<=2;depth++) {
            const tile=k+depth*width;
            mark(tile,facing,Math.floor(k/width),rise(depth),
                depth===0?Math.max(i,Math.min(j-1,k))-width:undefined,
                depth===2?k+3*width:undefined,rise(2),k);
            cells[tile].raisedNorthEnd=true;
        }
    }
    // The upper diagonal contours are clipped by the straight face. The
    // complete parallel contour inland verifies the shape, not the height.
    for (let i=width;i<cells.length;i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width;
        if (!d || c.facing[1]!==-1 || !DRY_NORTH_DIAGONAL.foot.has(c.placedId) ||
            x-2*d<0 || x-2*d>=width || x+4*d<0 || x+4*d>=width) continue;
        const f=d===1?1:0;
        const same=k=>cells[k]?.singleWall && cells[k].flips===f && cells[k].facing?.[0]===-d && cells[k].facing[1]===-1;
        const lower=i-2*d;
        if (!same(i) || !shelf(i-d) || !is(lower,DRY_NORTH_DIAGONAL.lower) ||
            !cells[lower].dryGround || cells[lower].flips!==f) continue;
        const body=k=>same(k) && (DRY_NORTH_DIAGONAL.body.has(cells[k].placedId) ||
            [SHORT_NORTH_DIAGONAL[2],DRY_NORTH_COMPACT_BODY].includes(cells[k].placedId));
        let n=1;
        while (n<4 && body(i+n*d)) n++;
        const straight=i+n*d;
        if (n<3 || !cells[straight]?.raisedNorthEnd) continue;
        // The 3- and 4-tile prefixes end beside the straight foot and
        // body respectively. The full diagonal cap sits by its third row.
        const cap=i+(5-n)*width+(n-1)*d;
        if (!cells[cap+d]?.raisedNorthEnd ||
            !same(cap) || !is(cap,SHORT_NORTH_DIAGONAL[4]) ||
            !is(cap+width,DRY_NORTH_DIAGONAL.upper[f]) || !cells[cap+width].dryGround) continue;
        if (Array.from({length:n},(_,depth)=>cells[i+depth*d]).some(k=>k.dirtFace)) continue;
        const facing=[-d,-1], line=x+d*Math.floor(i/width);
        for (let depth=0;depth<n;depth++) mark(i+depth*d,facing,line,
            wallPlaneRise(...facing,depth*d,0),depth===0?lower:undefined,undefined,undefined,i);
        c.dryLowerShelf=i-d;
    }
    // A compact dry return may stack its body below the foot. Verify the
    // complete L-shaped section and its two floor edges before fitting it.
    for (let i=width; i+width<cells.length; i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width;
        if (!d || !c.singleWall || c.facing[1]!==-1 || !DRY_NORTH_DIAGONAL.foot.has(c.placedId) ||
            x-d<0 || x-d>=width || x+2*d<0 || x+2*d>=width) continue;
        const f=d===1 ? 1 : 0;
        const trim = k => is(k,DRY_NORTH_DIAGONAL.lower) && cells[k].dryGround && cells[k].flips===f;
        const footEdge=trim(i-d) ? i-d : northEdge(i-d) && trim(i-width) ? i-width : undefined;
        const same = k => cells[k]?.singleWall && cells[k].flips===f &&
            cells[k].facing?.[0]===-d && cells[k].facing[1]===-1;
        if (!same(i) || footEdge===undefined) continue;
        const bodyArt = k => is(k,SHORT_NORTH_DIAGONAL[2]) || is(k,DRY_NORTH_COMPACT_BODY);
        const inRow = (a,b) => Math.floor(a/width)===Math.floor(b/width);
        const rimAt = cap => [cap+d,cap+width].find(k=>(k===cap+width || inRow(cap,k)) && cells[k]?.dryGround &&
            (is(k,DRY_NORTH_DIAGONAL.upper[f]) && cells[k].flips===0 &&
                [k+d,k+width].some(j=>(j===k+width || inRow(k,j)) && is(j,SOUTH_DIRT_PLATEAU) && cells[j].dryGround) ||
             is(k,SHORT_NORTH_DIAGONAL[5+f]) && cells[k].flips===0 &&
                (k===cap+width && northFoot(i+d) && is(k+d,SHORT_NORTH_ROWS[3]) && cells[k+d].dryGround ||
                 k===cap+d && cap===i+2*d && northEdge(i-d) && trim(i-width) &&
                    cells[i+2*width]?.northRow===3)));
        const near = i+width-d;
        const stacked = [i+width,i+d].find(k=>same(k) && bodyArt(k) && same(k+d) &&
            is(k+d,SHORT_NORTH_DIAGONAL[4]) && rimAt(k+d)!==undefined &&
            (k===i+width || northEdge(i-d) && trim(i-width) ||
                same(near) && is(near,DRY_NORTH_DIAGONAL.spliceFoot) && cells[near].dryBank));
        if (stacked===undefined) continue;
        const body=stacked, cap=body+d, rim=rimAt(cap);
        // Require the exact rim and the dry plateau directly behind it.
        const facing=[-d,-1], line=x+d*Math.floor(i/width), step=wallPlaneRise(...facing,d,0);
        if ([[i,0],[body,step],[cap,2*step]].some(([k,rise])=>cells[k].dirtFace &&
            !(cells[k].dryBank && cells[k].fitFacing[0]===-d && cells[k].fitFacing[1]===-1 &&
                cells[k].shoreLine===line && cells[k].shoreRise===rise))) continue;
        // Group new tiers separately so their contacts cannot invalidate a
        // previously recognized return on the same contour.
        for (const k of [i,body,cap]) if (!cells[k].dirtFace) cells[k].compactNorth = true;
        mark(i,facing,line,0,footEdge,undefined,undefined,i);
        mark(body,facing,line,step,undefined,undefined,undefined,i);
        mark(cap,facing,line,2*step,undefined,rim,2*step,i);
        cells[cap].shortDryCrest = true;
        // At the top splice the diagonal cap occupies a straight crest slot.
        // Fit the surviving cardinal foot using its own floor instead.
        const straight=i+d, donor=i+2*d;
        if (northFoot(straight) && northEdge(straight-width) && northFoot(donor) &&
            cells[donor].dryBank && cells[donor].shoreLower===donor-width &&
            cells[donor+width]?.shoreUpperRise===2*step) {
            mark(straight,[0,-1],Math.floor(i/width),0,straight-width,undefined,undefined,straight);
        }
        // At the other splice the perpendicular body replaces the foot,
        // leaving the straight cap beside an intact two-row column.
        const end=body+width, straightCap=end-d;
        if (body===i+width && northEdge(i-d) && northFoot(body-d) &&
            cells[end]?.northRow===3 && cells[straightCap]?.northRow===3 &&
            cells[straightCap].shoreUpper===straightCap+width &&
            is(end+width,SOUTH_DIRT_PLATEAU) && cells[end+width].dryGround)
            cells[end].shortDryStraightDonor=straightCap;
    }
    // A second foot on the same contour may share the already recognized
    // body and cap immediately inland. Check its own exposed floor edge.
    for (let i=width; i+width<cells.length; i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width;
        if (!d || !c.singleWall || c.facing[1]!==-1 || c.dirtFace || !DRY_NORTH_DIAGONAL.foot.has(c.placedId) ||
            x-d<0 || x-d>=width || x+d<0 || x+d>=width) continue;
        const body=i+width, cap=body+d, edge=i-d, line=x+d*Math.floor(i/width);
        const facing=[-d,-1], step=wallPlaneRise(...facing,0,1);
        const tier = (k,h) => cells[k].compactNorth && cells[k].fitFacing[0]===-d && cells[k].fitFacing[1]===-1 &&
            cells[k].flips===c.flips && cells[k].shoreLine===line && cells[k].shoreRise===h;
        const trim = k => is(k,DRY_NORTH_DIAGONAL.lower) && cells[k].dryGround && cells[k].flips===c.flips;
        const contact = trim(edge) ? edge : northEdge(edge) && trim(i-width) ? i-width : undefined;
        const shared = k => tier(k,step) && tier(k+d,2*step) && cells[k+d].shortDryCrest;
        if (contact!==undefined && (shared(body) || x+2*d>=0 && x+2*d<width && shared(i+d))) {
            mark(i,facing,line,0,contact,undefined,undefined,i);
            c.compactNorth = true;
        }
    }
    // At a diagonal-to-side turn the dark foot can end on untrimmed grass.
    // Verify the preceding diagonal section and the side-wall foot below.
    // Mark only the foot: authored body/crest heights remain independent.
    for (let i=width; i+width<cells.length; i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width;
        if (!d || !c.singleWall || c.facing[1]!==-1 || c.dirtFace || c.placedId!==DRY_NORTH_DIAGONAL.spliceFoot ||
            x-d<0 || x-d>=width || x+3*d<0 || x+3*d>=width) continue;
        const edge=i-d, prior=i+d-width, rim=i+3*d, f=d===1?1:0;
        const facing=[-d,-1], line=x+d*Math.floor(i/width);
        const same = k => cells[k]?.singleWall && cells[k].flips===f && cells[k].facing?.[0]===-d && cells[k].facing[1]===-1;
        const side=cells[i+width];
        if (!same(i) || !same(prior) || !cells[prior].dryBank || cells[prior].shoreRise!==0 ||
            !is(edge,DRY_NORTH_DIAGONAL.plainLower) || !cells[edge].dryGround ||
            !same(i+d) || !(is(i+d,SHORT_NORTH_DIAGONAL[2]) || is(i+d,DRY_NORTH_COMPACT_BODY)) ||
            !same(i+2*d) || !is(i+2*d,SHORT_NORTH_DIAGONAL[4]) ||
            !is(rim,SHORT_NORTH_DIAGONAL[5+f]) || !cells[rim].dryGround || cells[rim].flips!==0 ||
            !DRY_SIDE_FOOT.includes(side.placedId) || !side.eastWall || side.flips!==f) continue;
        mark(i,facing,line,0,edge,undefined,undefined,i);
        c.compactNorth = true;
    }
    // At either clipped endpoint, the surviving diagonal body can sit one
    // row inland of its foot. Verify the neighboring same-plane section
    // and derive the rise from the displacement, not the straight wall.
    for (let i=width;i<cells.length;i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width;
        if (!d || c.facing[1]!==-1 || !DRY_NORTH_DIAGONAL.foot.has(c.placedId) || x===0 || x===width-1) continue;
        const facing=[-d,-1], line=x+d*Math.floor(i/width), below=i+width;
        const same = k => cells[k]?.singleWall && cells[k].flips===c.flips &&
            cells[k].facing?.[0]===-d && cells[k].facing[1]===-1;
        const [,,body,,cap]=SHORT_NORTH_DIAGONAL;
        if (!c.dirtFace && is(i-width,DRY_NORTH_DIAGONAL.lower) && cells[i-width].dryGround &&
            northFoot(i+d) && same(below) && is(below,body) &&
            same(below+d) && is(below+d,cap) && same(below-d) &&
            cells[below-d].dryBank && cells[below-d].shoreRise===0) {
            mark(i,facing,line,0,i-width,undefined,undefined,i);
            mark(below,facing,line,wallPlaneRise(...facing,0,1),undefined,undefined,undefined,i);
            const straight=i+d, donor=straight+d;
            if (x+2*d>=0 && x+2*d<width && northEdge(straight-width) && northFoot(donor) &&
                cells[donor].dryBank && cells[donor].shoreLower===donor-width && cells[donor].shoreRise===0) {
                // The diagonal cap replaces the straight column's upper
                // row. Fit only its surviving foot, from its own floor.
                mark(straight,[0,-1],Math.floor(i/width),0,straight-width,undefined,undefined,straight);
            }
        }
        const shelfTile=i-d, edge=shelfTile-width, previous=i+d-width;
        const next=below+d, nextRim=next+width;
        // In the shorter splice the next slot is the diagonal cap rather
        // than another body tile. Require its own inland rim in that case.
        const shortSplice=same(next) && is(next,cap) &&
            is(nextRim,SHORT_NORTH_DIAGONAL[5+c.flips]) && cells[nextRim].dryGround;
        if (c.dirtFace && c.shoreLower===shelfTile && shelf(shelfTile) && northEdge(edge) &&
            cells[previous]?.dryBank && cells[previous].shoreRise===0 && same(previous) &&
            same(below) && northFoot(below-d) &&
            (is(below,DRY_NORTH_DIAGONAL.turnBody) && same(next) && DRY_NORTH_DIAGONAL.body.has(cells[next].placedId) ||
                shortSplice && is(below,body))) {
            c.shoreLower=edge;
            mark(below,facing,line,wallPlaneRise(...facing,0,1),undefined,undefined,undefined,i);
            // The turning shelf puts the ground contact above its usual
            // slot. The verified short rim still meets the cap directly.
            if (x+3*d>=0 && x+3*d<width) {
                const crest=cells[i+2*d], rim=i+3*d;
                if (is(i+2*d,cap) && crest.dryRun===i &&
                    (crest.shoreUpper===rim || shortSplice && crest.shoreUpper===undefined) &&
                    is(rim,SHORT_NORTH_DIAGONAL[5+c.flips]) && cells[rim].dryGround && cells[rim].flips===c.flips) {
                    crest.shoreUpper=rim;
                    crest.shoreUpperRise=crest.shoreRise;
                }
            }
        }
    }
    // Adjacent columns of a verified straight bank can have their lower
    // floor hidden by foliage, or their crest clipped by a diagonal turn.
    // Match the continuous artwork and use only visible contacts from the
    // same straight bank. Never assign the foliage or the diagonal tiles.
    const foliage = k => cells[k]?.obstacle && cells[k].flips<=1 &&
        ['v1:4bpp:a7320c2f2656375e','v1:4bpp:fa04bb784cb34373'].includes(cells[k].placedId);
    for (let i=width; i<cells.length; i++) {
        if (!northFoot(i) || !cells[i].dryBank || !is(cells[i].shoreLower,DRY_NORTH_DIAGONAL.plainLower) ||
            cells[i+2*width]?.shoreUpper!==i+3*width || !is(i+3*width,SOUTH_DIRT_PLATEAU)) continue;
        const start=i-i%width, facing=[0,-1], riseAt=depth=>wallPlaneRise(...facing,0,depth);
        for (const d of [-1,1]) for (let j=i+d;j>=start && j<start+width && northFoot(j) && !cells[j].dirtFace;j+=d) {
            const lower=j-width, body=j+width, crest=body+width, upper=crest+width;
            const complete=cells[body]?.northRow===2 && cells[crest]?.northRow===3 &&
                cells[upper]?.dryGround && is(upper,SOUTH_DIRT_PLATEAU);
            const clipped=cells[lower].dryGround && is(lower,DRY_NORTH_DIAGONAL.plainLower) &&
                (cells[body]?.facing?.[1]===-1 || is(body,DRY_NORTH_SPLICE_BODY) &&
                    cells[body].northWall && cells[crest]?.facing?.[1]===-1);
            if (!(complete && foliage(lower) || clipped)) break;
            mark(j,facing,Math.floor(i/width),0,clipped ? lower : undefined,undefined,undefined,j);
            if (complete) {
                mark(body,facing,Math.floor(i/width),riseAt(1),undefined,undefined,undefined,j);
                mark(crest,facing,Math.floor(i/width),riseAt(2),undefined,upper,riseAt(2),j);
            } else if (cells[body]?.northWall) {
                mark(body,facing,Math.floor(i/width),riseAt(1),undefined,undefined,undefined,j);
            }
        }
    }
    // At a shelf-backed turn, fit only the surviving feet of a clipped
    // straight run. The continuous floor edge supplies the datum, not the
    // neighboring diagonal or straight wall heights.
    for (let i=0; i<cells.length; i++) {
        if (!northFoot(i) || !shelfEdge(i) || cells[i].dirtFace) continue;
        const below=cells[i+width];
        if (!(below?.facing?.[1]===-1 || below?.northWall && is(i+width,DRY_NORTH_SPLICE_BODY))) continue;
        const x=i%width;
        if (![-1,1].some(d => {
            for (let j=i+d;j>=i-x && j<i-x+width && northFoot(j) && shelfEdge(j);j+=d) {
                if (cells[j].dryBank && cells[j].shoreLower===j-2*width && cells[j+width]?.dryBank) return true;
            }
            return false;
        })) continue;
        mark(i,[0,-1],Math.floor(i/width),0,i-2*width,undefined,undefined,i);
        cells[i].dryLowerShelf=i-width;
    }
    for (let i=0; i<cells.length; i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width;
        if (!d || c.facing[1]!==-1 || c.dirtFace || !DRY_NORTH_DIAGONAL.foot.has(c.placedId) || x===0 || x===width-1 ||
            !northFoot(i+d) || !cells[i+d].dryBank || !shelf(i-d)) continue;
        const run=cells[i-d+width];
        if (!run?.dryBank || run.shoreRise!==0 || run.fitFacing[0]!==-d || run.fitFacing[1]!==-1) continue;
        const trim = k => is(k,DRY_NORTH_DIAGONAL.lower) && cells[k].dryGround && cells[k].flips===c.flips;
        let edge=i-d-width;
        if (!(shelf(i-width) && trim(edge))) {
            // Where the shelf turns sideways, verify both visible floor
            // contacts. The adjoining straight foot is only a shape check.
            if (!is(i-width,DRY_NORTH_DIAGONAL.plainLower) || !cells[i-width].dryGround ||
                x-2*d<0 || x-2*d>=width || !trim(i-2*d) || cells[i+d+width]?.facing?.[1]!==-1) continue;
            edge=i-2*d;
            c.drySecondLower=i-width;
        }
        mark(i,[-d,-1],x+d*Math.floor(i/width),0,edge,undefined,undefined,i);
        c.dryLowerShelf=i-d;
    }
    // A full-height return can wrap around a recessed straight bank. The
    // last two rows share diagonal tiers even though the straight wall
    // replaces the rest of those rows. Verify both rims and the shelf turn.
    const recessedEnds = new Map();
    for (let i=2*width;i<cells.length-3*width;i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width, f=c.flips;
        if (!d || f>1 || x+4*d<0 || x+4*d>=width || x-d<0 || x-d>=width ||
            !is(i,DRY_NORTH_DIAGONAL.turnBody)) continue;
        const [,,body,near,cap]=SHORT_NORTH_DIAGONAL;
        const same=(j,id)=>is(j,id) && cells[j].singleWall && cells[j].flips===f &&
            cells[j].facing?.[0]===-d && cells[j].facing[1]===-1;
        const rim=j=>is(j,DRY_NORTH_DIAGONAL.upper[f]) && cells[j].dryGround;
        const foot=i-width, straight=i-d, edge=straight-2*width;
        if (!same(i,DRY_NORTH_DIAGONAL.turnBody) || !same(foot,DRY_NORTH_DIAGONAL.spliceFoot) ||
            !shelf(foot-d) || !northEdge(edge) || !northFoot(straight) ||
            !cells[straight].dryBank || cells[straight].shoreLower!==edge ||
            ![DRY_NORTH_DIAGONAL.body.has(cells[i+d].placedId) && same(i+d,cells[i+d].placedId),
                same(i+2*d,body),same(i+3*d,cap),rim(i+4*d) ||
                    cells[i+4*d].northRow===3 && cells[i+4*d+width].dryGround && is(i+4*d+width,SOUTH_DIRT_PLATEAU),
                same(i+width+d,DRY_NORTH_RETURN_SHOULDER),same(i+width+2*d,cap),rim(i+2*width+2*d),
                cells[i+2*width+d].northRow===3,cells[i+2*width].northRow===3,
                cells[i+3*width].dryGround,is(i+3*width,SOUTH_DIRT_PLATEAU)].every(Boolean)) continue;
        const facing=[-d,-1], y=Math.floor(i/width);
        const rise=(dx,dy)=>wallPlaneRise(...facing,dx*d,dy);
        // Keep the known foot/body tiers on their original plane. The two
        // inset caps are contour neighbors (equal rise, not another step).
        const line=x+d*(y-1), upperRise=rise(4,0);
        const tiers = [
            [foot+d-width,1,-1],
            [foot,0,0,edge], [foot+d,1,0], [foot+2*d,2,0], [i,0,1],
            [i+d,1,1], [i+2*d,2,1], [i+3*d,3,1,undefined,rim(i+4*d)?i+4*d:undefined],
            [i+width+d,1,2], [i+width+2*d,2,2,undefined,i+2*width+2*d],
        ].filter(([k])=>k===foot+d-width ? same(k,'v1:4bpp:413d14c7a8246310') :
            k===foot+d ? same(k,near) : k!==foot+2*d || same(k,DRY_NORTH_RETURN_SPLICE_BODY));
        if (tiers.some(([k,dx,dy])=>cells[k].dirtFace && (!cells[k].dryBank ||
            cells[k].fitFacing[0]!==facing[0] || cells[k].fitFacing[1]!==facing[1] ||
            cells[k].shoreLine!==line || cells[k].shoreRise!==rise(dx,dy)))) continue;
        for (const [k,dx,dy,lower,upper] of tiers) {
            mark(k,facing,line,rise(dx,dy),lower,upper,upperRise,foot);
        }
        if (cells[foot].shoreLower===edge) cells[foot].dryLowerShelf=foot-d;
        // The surviving straight cap has its own shelf-backed floor edge.
        // It is one nominal step below the landing, not at the diagonal
        // cap's base. Keep it separate from the intact three-art-row run.
        const end=i+2*width+d, landing=end+width, north=[0,-1];
        if (cells[landing].dryGround && is(landing,SOUTH_DIRT_PLATEAU)) {
            const step=wallPlaneRise(...north,0,1);
            mark(end,north,y+2,3*step,edge,landing,4*step,end);
            if (cells[end].dryRun===end) {
                cells[end].recessedNorthCap=true;
                recessedEnds.set(straight,{d, rise:4*step});
            }
        }
    }
    // Both returns delimit the same landing. In the intact middle columns
    // this is the full-height three-row ramp, not the nominal 48-unit exit.
    // Keep nominal tile bases here; the published runtime ramp owns stretch.
    for (const [start,{d,rise}] of recessedEnds) {
        if (d!==-1) continue;
        const caps=[];
        for (let j=start;j<start-start%width+width;j++) {
            const c=cells[j+2*width];
            if (!northFoot(j) || !shelfEdge(j) || cells[j].shoreLower!==j-2*width ||
                c?.dryRun!==j || c.northRow!==3 || c.shoreUpper!==j+3*width ||
                !is(c.shoreUpper,SOUTH_DIRT_PLATEAU)) break;
            caps.push(c);
            if (recessedEnds.get(j)?.d===1) {
                for (const cap of caps) {
                    cap.shoreUpperRise=rise;
                    cap.recessedNorthCap=true;
                }
                break;
            }
        }
    }
    // The last diagonal row may have its foot replaced by the straight
    // north run. Require the previous complete step and the straight run's
    // own visible floor edge. Only mark the surviving diagonal tiles.
    for (let i=0; i<cells.length; i++) {
        const c=cells[i], f=c.flips, d=f===1 ? 1 : -1, x=i%width;
        if (f>1 || x-2*d<0 || x-2*d>=width || x+d<0 || x+d>=width ||
            !is(i,SHORT_NORTH_DIAGONAL[4]) || !c.singleWall || c.facing?.[0]!==-d || c.facing[1]!==-1) continue;
        const body=i-d, straight=i-2*d, lower=straight-width, previous=cells[i+d-width];
        const dryRim = is(i+d,DRY_NORTH_DIAGONAL.upper[f]) && cells[i+d].flips===0;
        const grassRim = x+2*d>=0 && x+2*d<width && is(i+d,SHORT_NORTH_DIAGONAL[5+f]) &&
            cells[i+d].flips===0 && is(i+2*d,DRY_NORTH_GRASS_BORDER) && cells[i+2*d].dryGround;
        if (!previous?.shortDryCrest || previous.flips!==f ||
            !(is(body,SHORT_NORTH_DIAGONAL[2]) || (dryRim || grassRim) && is(body,DRY_NORTH_COMPACT_BODY)) ||
            !cells[body].singleWall || cells[body].flips!==f ||
            cells[body].facing?.[0]!==-d || cells[body].facing[1]!==-1 ||
            !cells[i+d].dryGround || !(dryRim || grassRim || is(i+d,SHORT_NORTH_DIAGONAL[5+f]) && cells[i+d].flips===f) ||
            !DRY_NORTH_FOOT.has(cells[straight].placedId) || !cells[straight].northWall ||
            !is(lower,DRY_NORTH_EDGE) || !cells[lower].dryGround || cells[lower].flips>1) continue;
        const line=x+d*Math.floor(i/width);
        const facing=[-d,-1], step=wallPlaneRise(...facing,d,0);
        if (c.dirtFace || cells[body].dirtFace) {
            if (!dryRim || !c.compactNorth || !cells[body].compactNorth || cells[body].shoreLine!==line ||
                cells[body].shoreRise!==step || c.shoreRise!==2*step) continue;
        } else {
            mark(body,facing,line,step,lower,undefined,2*step,i);
            mark(i,facing,line,2*step,undefined,i+d,2*step,i);
        }
        // The edge beside the straight foot also touches the diagonal
        // foot one row above the surviving body.
        const foot=body-width;
        if (c.compactNorth && !cells[foot]?.dirtFace && DRY_NORTH_DIAGONAL.foot.has(cells[foot]?.placedId) && cells[foot].singleWall &&
            cells[foot].flips===f && cells[foot].facing?.[0]===-d && cells[foot].facing[1]===-1) {
            mark(foot,facing,line,0,lower,undefined,undefined,i);
            cells[foot].compactNorth = true;
        }
        const end=body+width;
        const plateau = k => cells[k]?.dryGround && (cells[k].northRow===4 || dryRim && is(k,SOUTH_DIRT_PLATEAU));
        if (cells[end]?.northWall && cells[end].northRow===3 && (cells[end].flips===f || dryRim) &&
            plateau(end+width) && (cells[end+width].flips===f || dryRim) &&
            cells[straight+width]?.northRow===3 && cells[straight+2*width]?.dryGround &&
            plateau(straight+2*width)) cells[end].shortDryStraightDonor=straight+width;
    }
}

// At the south turn, the diagonal return replaces the inland part of a
// straight side run. Match only the remaining straight artwork, using an
// adjacent complete run at the same depth, never the diagonal's height.
function fitDrySideEnds(width, cells, faceStatus, heights, anchor, referenceHeight, apply) {
    for (let i=0; i<cells.length; i++) {
        const foot=cells[i], phase=DRY_SIDE_FOOT.indexOf(foot.placedId);
        if (phase<0 || !foot.eastWall || foot.flips>1 || foot.dryBank) continue;
        const d=foot.flips ? 1 : -1, x=i%width;
        const inRow=k => x+k*d>=0 && x+k*d<width;
        let count=1;
        while (inRow(count) && cells[i+count*d].eastWall && cells[i+count*d].flips===foot.flips &&
            EAST_BANK_BODY[phase].has(cells[i+count*d].placedId)) count++;
        if (!inRow(count)) continue;
        const end=cells[i+count*d];
        const southReturn = end.facing?.[1]===1 && (end.placedId===DIRT_FOOT || DIRT_RAMP.has(end.placedId));
        if (!end.mixedSouthCorner && end.placedId!=='v1:4bpp:4bdfa48fdb5ba52c' && !southReturn) continue;
        const datums=new Set();
        // All verified runs in this vertical strip must agree on the foot.
        // Stop at a different foot, a gap, or the edge of the view.
        for (const step of [-width,width]) for (let j=i+step; cells[j]; j+=step) {
            const donor=cells[j];
            if (!DRY_SIDE_FOOT.includes(donor.placedId) || !donor.eastWall || donor.flips!==foot.flips) break;
            if (donor.dryBank) {
                if (donor.shoreRise===0 && faceStatus[j]===1) datums.add(heights[j]);
                break;
            }
        }
        if (datums.size!==1) continue;
        const [base]=datums, lower=x-d>=0 && x-d<width ? cells[i-d] : null;
        const pin = j => cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
        if (lower && (!lower.dryGround || (pin(i-d) ?? base)!==base)) continue;
        const run=Array.from({length:count},(_,k)=>i+k*d);
        const heightAt=k=>base+wallPlaneRise(-d,0,k*d,0);
        if (!run.every((j,k)=>(pin(j) ?? heightAt(k))===heightAt(k))) continue;
        run.forEach((j,k)=>apply(j,heightAt(k)));
    }
}

// At a turn the dry north diagonal can lose its last tiles to the next
// assembly. Continue its own verified plane only on the matching foot/body
// artwork, with a visible support or a foot clipped by the view boundary.
function fitDryNorthReturns(width, cells, faceStatus, heights, anchor, referenceHeight, apply) {
    const {lower,foot,body} = DRY_NORTH_DIAGONAL;
    const [,,near,alternate,cap] = SHORT_NORTH_DIAGONAL;
    const tierIds = [foot, new Set([near,alternate]), body, new Set([near,alternate]), new Set([cap])];
    const datums = new Map();
    const pin = j => cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
    const key = (x,y,d) => `${d}:${x+d*y}`;
    for (let i=0; i<cells.length; i++) {
        const c=cells[i], d=-c.fitFacing?.[0];
        if (faceStatus[i]!==1 || !c.dryBank || c.fitFacing[1]!==-1 || !d || c.shoreRise!==0) continue;
        const k=key(i%width,Math.floor(i/width),d);
        if (!datums.has(k)) datums.set(k,new Set());
        datums.get(k).add(heights[i]);
    }
    for (let i=0; i<cells.length; i++) {
        const c=cells[i], d=-c.facing?.[0], x=i%width, y=Math.floor(i/width);
        if (!foot.has(c.placedId) || !c.singleWall || c.facing[1]!==-1 || faceStatus[i]===1 || c.dryBank) continue;
        const bases=datums.get(key(x,y,d));
        if (bases?.size!==1) continue;
        const [base]=bases;
        if (x-d>=0 && x-d<width) {
            const support=cells[i-d];
            if (!(support.dryGround && support.placedId===lower || support.obstacle &&
                support.placedId===DRY_NORTH_SHELF && support.flips<=1) || pin(i-d)!==base) continue;
        }
        // Require an immediately adjacent, solved section of that face. A
        // distant coplanar wall alone cannot certify a separate assembly.
        if (![-1,1].some(s => {
            const j=i+s*(width-d);
            return x-s*d>=0 && x-s*d<width && faceStatus[j]===1 && cells[j]?.dryBank &&
                cells[j].shoreRise===0 && heights[j]===base;
        })) continue;
        const run=[];
        for (let depth=0; depth<tierIds.length && x+depth*d>=0 && x+depth*d<width; depth++) {
            const j=i+depth*d, w=cells[j];
            if (!w.singleWall || w.flips!==c.flips || w.facing?.[0]!==-d || w.facing[1]!==-1 ||
                !tierIds[depth].has(w.placedId) || faceStatus[j]===1) break;
            run.push(j);
        }
        const heightAt = k => base+wallPlaneRise(-d,-1,k*d,0);
        if (run.length<2 || !run.every((j,k)=>(pin(j) ?? heightAt(k))===heightAt(k))) continue;
        run.forEach((j,k)=>apply(j,heightAt(k)));
    }
}

function markShoreFaces(width, cells) {
    const match = (i, id, flips, role) => {
        const c = cells[i];
        return c?.placedId === id && c.flips === flips && role(c);
    };
    const water = c => c.water, land = c => c.dryGround;
    function mark(i, facing, line, rise, lower, upper) {
        Object.assign(cells[i], {dirtFace:true, fitFacing:facing, shoreLine:line, shoreRise:rise,
            shoreLower:lower, shoreUpper:upper});
    }
    const northShelves = i => cells[i]?.northRow===4 && cells[i].obstacle &&
        match(i+width,DRY_NORTH_INLAND_SHELF,cells[i].flips,c=>c.obstacle) ? [i,i+width] : [];
    // Open river artwork can replace the narrow water-edge strip. It is
    // catalogued as floor because it is reused: accept it only against the
    // exact alternating, shelf-backed bank, and require a direct datum.
    const river = i => match(i,RIVER_CENTER,0,c=>c.water || c.dryGround);
    const openEastPhase = i => {
        const x = i%width, f = cells[i]?.flips;
        if (!cells[i] || x<3 || x+1>=width || (f!==0 && f!==2)) return -1;
        return match(i,EAST_BANK_FOOT,f,c=>c.eastWall) && river(i+1) &&
            match(i-2,EAST_BANK_CREST,f,c=>c.eastWall) && cells[i-1].eastWall && cells[i-1].flips===0 &&
            EAST_BANK_BODY[f>>1].has(cells[i-1].placedId) &&
            match(i-3,DRY_EAST_INLAND_SHELVES[f>>1],0,c=>c.obstacle) ? f : -1;
    };
    const openEast = (j, foot, depth, rim) => {
        mark(j,[1,0],Math.floor(foot/width),wallPlaneRise(1,0,-depth,0));
        Object.assign(cells[j],{openEastWater:foot+1,openEastRim:rim,waterOnlyLedge:true});
    };
    for (let i=0; i<cells.length; i++) {
        const f = openEastPhase(i);
        if (f<0 || ![i-width,i+width].some(k=>openEastPhase(k)===(f^2))) continue;
        for (let depth=0; depth<=2; depth++) openEast(i-depth,i,depth,depth===2 ? i-3 : undefined);
        // At the southeast turn only the east-facing toe survives. The
        // mixed corner and next diagonal body validate the two toe slots,
        // but neither provides their height or inherits the cardinal pitch.
        const first=i+width, second=first+width;
        if (!match(first,EAST_BANK_FOOT,f^2,c=>c.eastWall) || !river(first+1) ||
            !match(second,EAST_BANK_FOOT,f,c=>c.eastWall) || !river(second+1) ||
            !match(first-1,DIAGONAL_SHORE_TURN,0,c=>c.mixedSouthCorner) ||
            !match(second-1,DIAGONAL_SHORE_BODY[1][1],0,c=>c.facing?.[0]===1 && c.facing[1]===1)) continue;
        openEast(first,first,0);
        openEast(second,second,0);
    }
    const addRim = (i, rims, rise) => {
        if (rims.length) Object.assign(cells[i],{shoreRims:rims,shoreRimRise:rise});
    };
    const capRim = (i, k) => { cells[i].shoreCapRim = k; };
    // At a ledged corner the inner lip, outer trim and exact grass edge
    // form one crest contact. Without the grass edge the outer shelf stays
    // independent (it can carry a different authored tier).
    const ledgedRim = (i, k, d, f, end = false) => {
        const x = i%width;
        if (x+3*d<0 || x+3*d>=width ||
            !match(k+d,DIAGONAL_SHORE_LIP_OUTER,1-f,c=>c.obstacle) ||
            !match(k+2*d,SOUTH_SHORE_LEDGE_EDGE,1-f,land)) return;
        const floors = [k+2*d], shelves = [k+d];
        if (end && cells[i].southShoreLedge &&
            match(k+d-width,SOUTH_SHORE_LEDGE_EDGE,1-f,land) &&
            match(k-width,DIAGONAL_SHORE_LIP_OUTER,1-f,c=>c.obstacle) &&
            match(k-2*width,SOUTH_SHORE_LEDGE_EDGE,1-f,land) &&
            match(k+d-2*width,DRY_NORTH_DIAGONAL.plainLower,0,land)) {
            floors.push(k+d-width,k+d-2*width);
            shelves.push(k-width);
        }
        Object.assign(cells[i], {ledgeFloors:floors, ledgeShelves:shelves});
    };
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
            !match(i+3, WEST_BANK_CREST, f & 2, c => c.singleWall && c.westWall)) continue;
        const hasLand = cells[i+4].dryGround && EAST_BANK_LAND.has(cells[i+4].placedId);
        // An exact outdoor end shelf can terminate the short side bank at
        // this river turn. It identifies the assembly but is not a contact.
        const hasShelf = f===3 && match(i+4,DRY_EAST_INLAND_END,1,c=>c.obstacle) &&
            match(i-width,DIAGONAL_SHORE_WATER,1,water) &&
            match(i+1-width,DIAGONAL_SHORE_BODY[1][0],1,c=>c.singleWall && c.facing?.[0]===-1 && c.facing[1]===1);
        const hasSideShelf = match(i+4,DRY_EAST_INLAND_SHELVES[phase],1,c=>c.obstacle);
        if (!hasLand && !hasShelf && !hasSideShelf) continue;
        // Constant line joins adjacent rows; the BFS still checks facing and
        // only connects cardinal neighbors on this wall.
        const facing = [-1,0], step = wallPlaneRise(...facing,1,0), rise = 2*step;
        mark(i+1, facing, 0, 0, i);
        mark(i+2, facing, 0, step);
        mark(i+3, facing, 0, rise, undefined, hasLand ? i+4 : undefined);
        cells[i+3].shoreUpperRise = rise;
        if (!hasLand && hasSideShelf) {
            addRim(i+3,[i+4],rise);
            for (let j=i+1;j<=i+3;j++) cells[j].waterOnlyLedge = true;
        }
    }
    // On a deeper west bank the normal foot is submerged and replaced by
    // water artwork. Require adjacent alternating complete cross-sections;
    // neither the inland shelf nor a directional walk supplies the datum.
    const submergedWest = i => {
        const x=i%width, f=cells[i]?.flips, p=f>>1;
        if (x<1 || x+5>=width || (f!==1 && f!==3) ||
            !match(i,'v1:4bpp:76bdd079dd46c60f',f,water) ||
            !match(i-1,'v1:4bpp:db6660d766f076f1',f,water) ||
            !match(i+1,p?'v1:4bpp:cb1154375e3956f0':'v1:4bpp:2246afa6b07ea180',1,c=>c.eastWall) ||
            !cells[i+2].eastWall || cells[i+2].flips!==1 || !EAST_BANK_BODY[p].has(cells[i+2].placedId) ||
            !match(i+3,WEST_BANK_CREST,f&2,c=>c.westWall) ||
            !match(i+4,DRY_EAST_INLAND_SHELVES[p],1,c=>c.obstacle) || !cells[i+5].dryGround) return -1;
        return f;
    };
    for (let i=0;i<cells.length;i++) {
        const f=submergedWest(i);
        if (f<0 || ![i-width,i+width].some(j=>submergedWest(j)===(f^2))) continue;
        const facing=[-1,0], step=wallPlaneRise(-1,0,1,0);
        for (let n=1;n<=3;n++) {
            mark(i+n,facing,0,(n-1)*step,n===1?i:undefined,n===3?i+5:undefined);
            cells[i+n].waterOnlyLedge=true;
        }
        cells[i+3].shoreUpperRise=2*step;
        cells[i+3].submergedWestCrest=true;
        addRim(i+3,[i+4],2*step);
    }
    const [outer, inner, foot, alternateFoot, cap, eastLand, westLand] = SHORT_NORTH_DIAGONAL;
    const northFacing = [0,-1], northStep = wallPlaneRise(...northFacing,0,1);
    // Four exposed tiers between the submerged diagonal toe and a dry
    // plateau. Confirm both artwork phases, mirror, and the exact floor rim.
    for (let i=0; i<cells.length; i++) {
        const f=cells[i].flips, d=f===1?1:-1, x=i%width;
        if (f>1 || x-d<0 || x-d>=width || x+5*d<0 || x+5*d>=width ||
            !match(i,inner,f,water) || !match(i-d,outer,f,water)) continue;
        const wall=c=>c.singleWall && c.facing?.[0]===-d && c.facing[1]===-1;
        const upper=i+5*d;
        const flank=k=>[foot,alternateFoot].some(id=>match(k,id,f,wall));
        // The flank artwork can change phase near the straight-bank join.
        if (!flank(i+d) || ![...DRY_NORTH_DIAGONAL.body].some(id=>match(i+2*d,id,f,wall)) ||
            !flank(i+3*d) || !match(i+4*d,cap,f,wall) ||
            !match(upper,DRY_NORTH_DIAGONAL.upper[f],0,land)) continue;
        const facing=[-d,-1], line=x+d*Math.floor(i/width);
        const rise=j=>wallPlaneRise(...facing,j*d,0);
        for (let j=1;j<=4;j++) {
            const k=i+j*d;
            mark(k,facing,line,rise(j-1),j===1?i:undefined,j===4?upper:undefined);
            cells[k].shoreUpperRise=rise(3); // Cap and landing share a base.
        }
    }
    for (let i = 0; i < cells.length - 3*width; i++) {
        const crest=i+2*width;
        if (!isShortNorthShoreCap(cells,crest,width)) continue;
        const upper=i+3*width, hasLand=cells[crest].northRampStep === 0;
        const shelves=northShelves(upper);
        if (!hasLand && !shelves.length) continue;
        const line = Math.floor(i/width);
        mark(i+width, northFacing, line, 0, i);
        mark(i+2*width, northFacing, line, northStep, undefined, hasLand ? upper : undefined);
        if (hasLand) cells[i+2*width].shoreUpperRise = northStep;
        // These short-bank trims carry their own pixel relief. Their
        // placement base continues the crest rather than adding a wall row.
        addRim(i+2*width,shelves,northStep);
        if (!hasLand) for (const j of [i+width,i+2*width]) cells[j].waterOnlyLedge=true;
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
            !(match(i+d, foot, f, wall) || match(i+d, alternateFoot, f, wall))) continue;
        const outerVisible = x-d >= 0 && x-d < width;
        const hasOuter = outerVisible && match(i-d,outer,f,water);
        const straightWater = outerVisible && match(i-d,SHORT_NORTH_ROWS[0],f+2,water);
        const upper = i+3*d;
        const line = x+d*y;
        if (!match(i+2*d,cap,f,wall)) {
            // The first straight foot replaces the diagonal cap at the turn.
            const straight=cells[i+2*d], under=cells[i+d+width];
            if (straight.northRow===1 && straight.shoreRise===0 && straight.fitFacing[0]===0 &&
                under?.northRow===3 &&
                match(i+3*d+width,DRY_NORTH_DIAGONAL_SHELVES[0],1-f,c=>c.obstacle) &&
                northShelves(i+d+2*width).length) {
                mark(i+d,facing,line,0,i);
                // This offset crest has its own straight-water contact.
                mark(i+d+width,northFacing,y+1,northStep,straight.shoreLower);
                addRim(i+d+width,northShelves(i+d+2*width),northStep);
                addRim(i+d,[i+3*d+width],northStep);
                for (const j of [i+d,i+d+width]) cells[j].waterOnlyLedge=true;
            }
            continue;
        }
        const hasLand = match(upper, f ? westLand : eastLand, 0, land);
        const shelfPair=outerVisible && x+4*d>=0 && x+4*d<width &&
            DRY_NORTH_DIAGONAL_SHELVES.every((id,j)=>match(upper+j*d,id,1-f,c=>c.obstacle));
        const sideBody = cells[i+d+width];
        const sideTurn = shelfPair && (cells[i-d].water || match(i-d,RIVER_CENTER,0,land)) &&
            match(i+width,EAST_BANK_FOOT,2+f,c=>c.eastWall) &&
            sideBody?.eastWall && sideBody.flips===f && EAST_BANK_BODY[1].has(sideBody.placedId) &&
            match(i+2*d+width,f ? WEST_BANK_CREST : EAST_BANK_CREST,2,c=>c.singleWall);
        if (outerVisible && !hasOuter && !(shelfPair && straightWater) && !sideTurn) continue;
        // The straight bank can replace the inland tile at the turn. Its
        // artwork verifies the termination, but cannot supply a datum.
        if (!hasLand && !shelfPair && !(outerVisible && cells[upper].shoreRise === 16 && cells[upper].fitFacing[0] === 0 &&
            cells[upper].fitFacing[1] === -1)) continue;
        mark(i+d, facing, line, 0, i);
        mark(i+2*d, facing, line, wallPlaneRise(...facing,d,0), undefined, hasLand ? upper : undefined);
        if (hasLand) cells[i+2*d].shoreUpperRise = northStep;
        if (shelfPair) {
            addRim(i+2*d,[upper,upper+d],northStep);
            for (const j of [i+d,i+2*d]) cells[j].waterOnlyLedge=true;
        }
    }
    // The last diagonal foot steps directly south from its water edge;
    // the end of the straight bank occupies the next slot inland.
    for (let i=0;i<cells.length;i++) {
        const f=cells[i].flips,d=f ? 1 : -1,x=i%width;
        if (f>1 || x+2*d<0 || x+2*d>=width || x-d<0 || x-d>=width ||
            !match(i,inner,f,water) || cells[i+d].shoreLower!==i ||
            !match(i+width,foot,f,c=>c.singleWall && c.facing?.[0]===-d && c.facing[1]===-1)) continue;
        const straight=i-d+width, crest=i+2*width, rims=northShelves(crest+width);
        const rim=i+d+2*width;
        if (cells[straight].northRow!==1 || cells[straight].shoreRise!==0 || cells[crest]?.northRow!==3 ||
            !rims.length || !match(rim,DRY_NORTH_DIAGONAL_SHELVES[0],1-f,c=>c.obstacle)) continue;
        mark(i+width,[-d,-1],x+d*(Math.floor(i/width)+1),0,i);
        addRim(i+width,[rim],northStep);
        const sideCap=i+d+width, sideRim=sideCap+d;
        if (x+3*d>=0 && x+3*d<width &&
            match(sideCap,cap,f,c=>c.singleWall && c.facing?.[0]===-d && c.facing[1]===-1) &&
            DRY_NORTH_DIAGONAL_SHELVES.every((id,j)=>match(sideRim+j*d,id,1-f,c=>c.obstacle))) {
            mark(sideCap,[-d,-1],x+d*(Math.floor(i/width)+1),wallPlaneRise(-d,-1,d,0));
            addRim(sideCap,[sideRim,sideRim+d],northStep);
            cells[sideCap].waterOnlyLedge=true;
        }
        mark(crest,northFacing,Math.floor(i/width)+1,northStep,cells[straight].shoreLower);
        addRim(crest,rims,northStep);
        for (const j of [i+width,crest]) cells[j].waterOnlyLedge=true;
    }
    const southShorePair = i => {
        const f = cells[i]?.flips;
        return f <= 1 && match(i, SOUTH_SHORE_WATER, f, water) &&
            match(i-width, SOUTH_SHORE_FOOT, f, c => c.southWall);
    };
    for (let i = width; i < cells.length; i++) {
        const f = cells[i].flips, foot = i-width, crest = i-5*width, upper = i-6*width;
        if (!southShorePair(i)) continue;
        const visibleDepth = Math.min(SOUTH_DIRT_ROWS.length-1, Math.floor(foot/width));
        // A four-tile architectural inset replaces the crest, not the
        // adjoining wall below it. Verify the whole inset and water edge.
        const inset = visibleDepth===4 && SOUTH_SHORE_INSET.some((_,slot)=>i%width>=slot &&
            i%width-slot+SOUTH_SHORE_INSET.length<=width && SOUTH_SHORE_INSET.every((id,k)=>
                match(crest-slot+k,id,k>>1,()=>true) && southShorePair(i-slot+k)));
        const depth = visibleDepth - (inset ? 1 : 0);
        if (!SOUTH_DIRT_ROWS.slice(1,depth+1).every((_, row) =>
            cells[foot-(row+1)*width].southRow === row+1)) continue;
        // A crop can hide the crest or its land contact. Fit the verified
        // visible rows from water, but do not propose an offscreen plateau.
        // A foot-only crop needs an adjacent matching foot/water pair.
        if (visibleDepth === 0 && !(i%width > 0 && southShorePair(i-1) ||
            i%width < width-1 && southShorePair(i+1))) continue;
        const cropped = upper < 0;
        const hasLand = match(upper, SOUTH_SHORE_LAND, 0, land) || match(upper, SOUTH_DIRT_PLATEAU, 0, land);
        // The end column can instead be backed by the exact lip at the
        // return. Verify the neighboring straight column and diagonal cap;
        // the lip itself is not a datum or a surface to rewrite.
        const hasLip = i%width > 0 && i%width < width-1 &&
            match(upper, SOUTH_SHORE_END_LIP, 0, c => c.obstacle) &&
            cells[foot-1].shoreLower === i-1 && cells[foot-1].fitFacing[0] === 0 &&
            match(crest+1, DIAGONAL_SHORE_CAP[0], 0, c => c.singleWall && c.facing?.[0] === 1 && c.facing[1] === 1);
        const hasLedge = match(upper,SOUTH_SHORE_LEDGE,f,c=>c.obstacle) &&
            match(upper-width,SOUTH_SHORE_LEDGE_TOP,f,land);
        // The inset's flanking rims also back full wall columns. Check the
        // adjacent straight waterline rather than using the rim as a datum.
        const insetRim = [-1,1].some(d => i%width+d>=0 && i%width+d<width && southShorePair(i+d) &&
            (match(upper,SOUTH_SHORE_INSET_RIM,d===1 ? 0 : 1,c=>c.obstacle) &&
                SOUTH_SHORE_INSET.includes(cells[crest+d]?.placedId) ||
             match(upper,SOUTH_SHORE_END_LIP,d===1 ? 1 : 0,c=>c.obstacle) &&
                match(upper+d,SOUTH_SHORE_LAND,0,land) ||
             match(upper,SOUTH_SHORE_END_LIP,cells[i+d].flips,c=>c.obstacle) &&
                match(upper+d,SOUTH_SHORE_LEDGE,cells[i+d].flips,c=>c.obstacle) &&
                match(upper+d-width,SOUTH_SHORE_LEDGE_TOP,cells[i+d].flips,land)));
        if (!cropped && !hasLand && !hasLip && !hasLedge && !inset && !insetRim) continue;
        for (let row = 0; row <= depth; row++) {
            const j = foot-row*width;
            mark(j, [0,1], Math.floor(i/width), wallPlaneRise(0,1,0,-row), j === foot ? i : undefined,
                j === crest && hasLand ? upper : undefined);
            if ((hasLedge || inset) && !cropped) cells[j].waterOnlyLedge = true;
            if (j === crest && hasLedge) {
                cells[j].southShoreLedge = true;
                cells[j].straightLedgeFloor = upper-width;
            }
            // Do not let the inset's shorter profile change the datum on
            // adjoining full-height wall assemblies.
            if (!hasLand && !hasLip && !hasLedge && (inset || insetRim)) cells[j].shoreInset = true;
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
        const ledgeCap = k => match(k,DIAGONAL_SHORE_CAP[0],f,wall);
        const landMatches = k => match(k, DIAGONAL_SHORE_LAND, 1-f, land);
        const phase = [0,1].find(p => inRow(i+d) && bodyMatches(i+d,p,1));
        if (phase === undefined) continue;
        let end = 1;
        while (end <= 3 && inRow(i+end*d) && bodyMatches(i+end*d,phase,end)) end++;
        const lipMatches = k => match(k,DIAGONAL_SHORE_LIP,1-f,c=>c.obstacle);
        const rimPair = k => lipMatches(k) && match(k+d,DIAGONAL_SHORE_LIP_OUTER,1-f,c=>c.obstacle);
        const clippedLedgeLip = inRow(i+6*d) && lipMatches(i+5*d) &&
            cells[i+6*d+width]?.straightLedgeFloor===i+6*d-width;
        if (end === 4 && inRow(i+end*d) && (capMatches(i+end*d) ||
            ledgeCap(i+end*d) && inRow(i+5*d) && cells[i+5*d].southShoreLedge ||
            ledgeCap(i+end*d) && clippedLedgeLip ||
            inRow(i+6*d) && ledgeCap(i+4*d) && lipMatches(i+5*d) &&
                match(i+6*d,DIAGONAL_SHORE_LIP_OUTER,1-f,c=>c.obstacle))) end++;
        const next = i+end*d;
        // This grass-backed variant alternates the plateau and its mirrored
        // border behind the diagonal cap, without a separate shoreline lip.
        const grassLanding = k => cells[k]?.dryGround &&
            (match(k,DRY_SOUTH_BORDER,1-f,land) || match(k,SOUTH_DIRT_PLATEAU,0,land));
        const grassBackedCap = end===5 && inRow(next) && grassLanding(next);
        // At the bottom of the diagonal the straight wall clips the body or
        // cap. Check the adjacent fitted artwork, but never take its height.
        const upper = end === 5 && inRow(next) && (landMatches(next) || grassBackedCap) ? next : undefined;
        const meetsSouthShore = inRow(next) && cells[next].shoreRise !== undefined && cells[next].fitFacing[0] === 0;
        const meetsOutdoorLip = end === 5 && inRow(next) && inRow(next+d) && lipMatches(next) &&
            (match(next+d, DIAGONAL_SHORE_LIP_OUTER, 1-f, c => c.obstacle) ||
             f===0 && match(next+d, SOUTH_SHORE_END_LIP, 0, c => c.obstacle) || clippedLedgeLip);
        const sideCrest = (k, flip) => f ? match(k,WEST_BANK_CREST,flip,c=>c.westWall) :
            match(k,EAST_BANK_CREST,flip,c=>c.eastWall);
        // The mirrored side splice can use the alternate second body tile.
        const splice = i+3*d;
        const meetsSideSplice = (end===3 || end===2 && phase===0 && bodyMatches(i+2*d,1,2)) &&
            inRow(i+4*d) && match(splice,DIAGONAL_SIDE_SPLICE,f,wall) && sideCrest(i+4*d,2);
        const meetsSideBody = end===2 && inRow(next+d) && cells[next].flips===f && cells[next].eastWall &&
            EAST_BANK_BODY[0].has(cells[next].placedId) && sideCrest(next+d,0) &&
            inRow(i-d) && match(i-d-width,DIAGONAL_SHORE_WATER,f,water) && match(next-width,DIAGONAL_SIDE_SPLICE,f,wall);
        // The diagonal foot can replace the west bank's first tile. Fit
        // the cardinal body and crest from water, not from that foot.
        const westFacing = [-1,0], westStep = wallPlaneRise(...westFacing,1,0);
        if (f===1 && meetsSideBody && inRow(next+2*d) &&
            match(next+2*d,DRY_EAST_INLAND_SHELVES[0],1,c=>c.obstacle) &&
            cells[next+width]?.shoreRise===westStep && cells[next+width].fitFacing[0]===-1 &&
            cells[next+d+width]?.shoreRise===2*westStep && cells[next+d+width].fitFacing[0]===-1) {
            mark(next,westFacing,0,westStep,i);
            mark(next+d,westFacing,0,2*westStep);
            addRim(next+d,[next+2*d],2*westStep);
            cells[next].waterOnlyLedge = cells[next+d].waterOnlyLedge = true;
        }
        if (upper === undefined && !meetsSouthShore && !meetsOutdoorLip && !meetsSideSplice && !meetsSideBody) continue;
        const line = x-d*y;
        function row(start, from, to, lower, upper) {
            for (let j = from; j < to; j++) {
                const rise = wallPlaneRise(...facing,(j-1)*d,0);
                const k = start+j*d;
                mark(k, facing, line, rise, j === 1 ? lower : undefined, j === 4 ? upper : undefined);
                // The grass trim meets the cap at its base; separately
                // verified obstacle shelves can still sit another tier up.
                if (j === 4 && upper !== undefined) cells[k].shoreUpperRise = rise;
            }
        }
        const shelfRise = wallPlaneRise(...facing,4*d,0);
        function staggeredCrest(prev, clippedOuter) {
            const rim=prev+4*d;
            if (rimPair(rim)) addRim(prev+3*d,clippedOuter ? [rim] : [rim,rim+d],shelfRise);
            let lastCap=prev+3*d;
            for (let n=0;n<3;n++) {
                const start=prev-d-(n+1)*(width+d), first=n+2, capIndex=start+4*d;
                const rowOffset=(n+2)*width;
                if (!inRow(start+first*d+rowOffset) || !inRow(capIndex+2*d+rowOffset) ||
                    !ledgeCap(capIndex) || !rimPair(capIndex+d) ||
                    !Array.from({length:4-first},(_,j)=>first+j).every(step=>bodyMatches(start+step*d,n%2,step))) break;
                row(start,first,5,undefined,undefined);
                addRim(capIndex,[capIndex+d,capIndex+2*d],shelfRise);
                lastCap=capIndex;
            }
            const clipped=lastCap-width-d, endRim=clipped+d;
            // An intact straight crest and its ledge close this taper. The
            // inside lip continues the crest, unlike the outer shelf.
            if (lastCap===prev+3*d-3*(width+d) && inRow(clipped+5*width) &&
                inRow(endRim+2*d+5*width) && cells[clipped]?.southRow===4 && cells[clipped].flips===f &&
                rimPair(endRim) && cells[endRim+2*d].dryGround &&
                match(clipped-width,SOUTH_SHORE_LEDGE,f,c=>c.obstacle) &&
                match(clipped-2*width,SOUTH_SHORE_LEDGE_TOP,f,land)) {
                for (let j=prev+3*d;;j-=width+d) {
                    capRim(j,j+d);
                    ledgedRim(j,j+d,d,f);
                    if (j===lastCap) break;
                }
                capRim(clipped,endRim);
                ledgedRim(clipped,endRim,d,f,true);
            }
            return lastCap;
        }
        row(i,1,meetsSideSplice ? 3 : end,i,upper);
        if (f===1 && meetsSideSplice && inRow(splice+3*d) &&
            match(splice+2*d,DRY_EAST_INLAND_SHELVES[1],1,c=>c.obstacle) &&
            cells[splice+3*d].dryGround &&
            [1,2].some(rows => cells[splice+rows*width]?.fitFacing?.[0]===-1 &&
                cells[splice+d+rows*width]?.fitFacing?.[0]===-1 &&
                (rows===1 || EAST_BANK_BODY[0].has(cells[splice+width]?.placedId) &&
                    sideCrest(splice+d+width,0)))) {
            // The splice completes the diagonal body. The adjacent west
            // crest uses its own cardinal rise from the same water contact.
            row(i,3,4,undefined,undefined);
            const rise=2*westStep;
            mark(splice+d,westFacing,0,rise,i);
            addRim(splice+d,[splice+2*d],rise);
            cells[splice+d].waterOnlyLedge=true;
        }
        if (end===5 && ledgeCap(i+4*d) && meetsOutdoorLip && (rimPair(next) || clippedLedgeLip)) {
            const crest = i+4*d, edge = next+2*d, inland = next+3*d;
            if (clippedLedgeLip) capRim(crest,next);
            else addRim(crest,[next,next+d],shelfRise);
            // The full diagonal can meet the same grass-backed trim as the
            // staggered ledge. At its lower end the plain grass replaces the
            // edge tile where the diagonal splices into the short side bank.
            const grassEdge = k => match(k,SOUTH_SHORE_LEDGE_EDGE,1-f,land);
            const plain = k => match(k,DRY_NORTH_DIAGONAL.plainLower,0,land);
            const previous = edge-width-d, following = crest+width+d;
            if (!clippedLedgeLip && inRow(inland) && plain(inland) && (grassEdge(edge) || plain(edge) &&
                grassEdge(previous) && rimPair(previous-2*d) && ledgeCap(previous-3*d) &&
                match(following-d,DIAGONAL_SIDE_SPLICE,f,wall) && sideCrest(following,2))) {
                cells[crest].grassBackedRim = edge;
            }
            // A straight ledged bank can occupy the missing slots in the
            // upper taper. Verify all surviving diagonal rows before fitting
            // them from the diagonal water contact, not the straight wall.
            const prev=i-width, step=width+d;
            if (clippedLedgeLip && phase===0 && inRow(i-d) && southShorePair(i-d) &&
                cells[i-d-5*width]?.southShoreLedge &&
                [1,2,3,4].every(n => {
                    const start=i-n*step, cap=start+4*d;
                    return cap%width===x+(4-n)*d && ledgeCap(cap) && rimPair(cap+d) &&
                        (grassEdge(cap+3*d) || n===1 && clippedLedgeLip) &&
                        Array.from({length:4-n},(_,j)=>n+j).every(k=>bodyMatches(start+k*d,n%2,k));
                })) {
                for (let n=1;n<=4;n++) {
                    const start=i-n*step, cap=start+4*d;
                    row(start,n,5,n===1?i:undefined,undefined);
                    if (grassEdge(cap+3*d)) {
                        addRim(cap,[cap+d,cap+2*d],shelfRise);
                        cells[cap].grassBackedRim=cap+3*d;
                    } else capRim(cap,cap+d); // The straight ledge takes the place of the grass edge.
                }
                const straight=i-d-5*width, lip=straight+d;
                if (rimPair(lip) && grassEdge(lip+2*d)) {
                    addRim(straight,[lip,lip+d],cells[straight].shoreRise);
                    cells[straight].grassBackedRim=lip+2*d;
                }
            }
        }
        // On the ledged turn, the diagonal foot is one row above its water.
        // The adjoining straight foot and the lip/cap sequence verify it;
        // use the water's datum rather than taking a height from the straight face.
        if (meetsSideSplice && inRow(i-d) && inRow(i+4*d) &&
            cells[i-d-width]?.shoreLower===i-d && cells[i-d-width].fitFacing[0]===0) {
            const prev=i-width;
            if ([1,2,3].every(step=>bodyMatches(prev+(step-1)*d,1,step)) && ledgeCap(prev+3*d) &&
                match(prev+4*d,DIAGONAL_SHORE_LIP,1-f,c=>c.obstacle)) {
                row(prev-d,1,5,i,undefined);
                // Above the full staggered run, the neighboring straight bank
                // occupies progressively more of the diagonal cross-section.
                staggeredCrest(prev,true);
            }
        }
        // At the upper straight-to-diagonal turn, water is one row below
        // the foot. The next full diagonal row verifies the same face.
        if (meetsOutdoorLip && phase === 0 && y > 0 && inRow(i+4*d) && inRow(i-d)) {
            const prev=i-width;
            if (southShorePair(i-d) &&
                [1,2,3].every(step => bodyMatches(prev+(step-1)*d,1,step)) &&
                (capMatches(prev+3*d) || ledgeCap(prev+3*d)) && lipMatches(prev+4*d)) {
                row(prev-d,1,5,i,undefined);
                if (rimPair(prev+4*d) && ledgeCap(prev+3*d)) {
                    const last=staggeredCrest(prev,false), clipped=last-width-d;
                    const rim=clipped+d;
                    if (last===prev+3*d-3*(width+d) && inRow(rim+2*d+5*width) &&
                        inRow(clipped+5*width) && cells[clipped]?.southRow===4 && cells[clipped].flips===f &&
                        rimPair(rim) && cells[rim+2*d].dryGround) {
                        addRim(last,[...cells[last].shoreRims,
                            ...(cells[clipped].shoreCapRim===rim ? [] : [rim]),rim+d],shelfRise);
                    }
                }
            }
            // A short straight side bank can end at the same staggered
            // diagonal. The upper diagonal tier is clipped by the mixed cap.
            const edge=prev-d, sideFoot=prev, mixed=prev+d-width;
            if (y>1 && match(edge,EAST_BANK_WATER,f,water) && match(edge-width,EAST_BANK_WATER,f+2,water) &&
                match(sideFoot,EAST_BANK_FOOT,f,c=>c.eastWall) && match(sideFoot-width,EAST_BANK_FOOT,f+2,c=>c.eastWall) &&
                match(mixed,DIAGONAL_SHORE_TURN,f,c=>c.mixedSouthCorner) &&
                bodyMatches(prev+d,1,2) && bodyMatches(prev+2*d,1,3) &&
                ledgeCap(prev+3*d) && lipMatches(prev+4*d)) {
                const westFacing=[-d,0];
                mark(sideFoot,westFacing,0,0,edge);
                mark(sideFoot-width,westFacing,0,0,edge-width);
                cells[sideFoot].waterOnlyLedge = cells[sideFoot-width].waterOnlyLedge = true;
                row(prev-d,2,5,undefined,undefined);
            }
        }
        // At the upper turn the side wall replaces the water and the mixed
        // corner replaces the foot. They identify the assembly, not a datum.
        const prev = i-width, top = prev-width;
        const landing = prev+4*d;
        const joinsGrass = grassBackedCap && grassLanding(landing);
        const joinsStraight = inRow(i+5*d) && meetsSouthShore && cells[landing]?.southRow===4 &&
            match(landing-width,SOUTH_SHORE_LAND,0,land) && cells[i+4*d].southRow===3 && cells[i+5*d].southRow===3;
        if (phase===0 && y>1 && (joinsGrass || joinsStraight) &&
            match(prev,EAST_BANK_FOOT,f,c=>c.eastWall) &&
            match(top+d,DIAGONAL_SHORE_TURN,f,c=>c.mixedSouthCorner) &&
            bodyMatches(prev+d,1,2) && bodyMatches(prev+2*d,1,3) && capMatches(prev+3*d)) {
            row(prev-d,2,5,undefined,joinsGrass ? landing : undefined);
        }
        if (phase !== 0 || upper === undefined || y < 2 ||
            !match(prev, EAST_BANK_FOOT, f, c => c.eastWall) ||
            !bodyMatches(prev+d,1,2) || !bodyMatches(prev+2*d,1,3) ||
            !capMatches(prev+3*d) || !landMatches(prev+4*d) ||
            !match(top+d, DIAGONAL_SHORE_TURN, f, c => c.mixedSouthCorner) ||
            !capMatches(top+2*d) || !landMatches(top+3*d)) continue;
        row(prev-d,2,5,undefined,prev+4*d);
        row(top-2*d,4,5,undefined,top+3*d);
    }

    // Tall southwest banks can repeat the diagonal tiers instead of ending
    // at the ordinary four-tile grass rim. Match alternating cross-sections
    // from the exact water edge, not the adjoining cardinal wall.
    const extendedPhase = i => {
        const x = i%width;
        if (i<0 || x<1 || x+3>=width || !match(i-1,DIAGONAL_SHORE_WATER,1,water)) return -1;
        return DIAGONAL_SHORE_BODY.findIndex((body,p)=>[...body,
            p ? 'v1:4bpp:61c85815dc57111b' : 'v1:4bpp:6e70b4203c061340'].every((id,n)=>
            match(i+n,id,1,c=>c.dirtFace && c.shoreRise===undefined && c.facing?.[0]===-1 && c.facing[1]===1)));
    };
    // Follow alternating body artwork on the placed diagonal plane from
    // its waterline. Straight banks can clip either side of the face; the
    // surviving tiles still share a pitch and meet a grass-backed cap.
    const tallBody = DIAGONAL_SHORE_BODY.map((body,phase)=>[
        ...body, phase ? 'v1:4bpp:61c85815dc57111b' : 'v1:4bpp:6e70b4203c061340',
    ]);
    for (let i=0; i<cells.length; i++) {
        const f=cells[i].flips, d=f===1 ? 1 : -1, x=i%width, y=Math.floor(i/width);
        if (f>1 || !match(i,DIAGONAL_SHORE_WATER,f,water) || x+d<0 || x+d>=width) continue;
        const foot=i+d, phase=tallBody.findIndex(body=>body[0]===cells[foot].placedId);
        const facing=[-d,1], line=x-d*y;
        const onPlane=c=>c.singleWall && c.shoreRise===undefined && c.facing?.[0]===-d && c.facing[1]===1;
        if (phase<0 || !match(foot,tallBody[phase][0],f,onPlane)) continue;
        const face=[], pending=[foot], seen=new Set(pending), caps=new Set();
        let height=0, hasLanding=false, hasRepeat=false;
        for (let k=0; k<pending.length; k++) {
            const j=pending[k], col=j%width, row=Math.floor(j/width);
            const tier=d*(col-x)-(row-y);
            if (tier<1) continue;
            const cap=tier%4===0 && match(j,DIAGONAL_SHORE_CAP[f],0,onPlane);
            const body=tallBody[(phase+Math.abs(row-y))%2];
            if (!cap && !match(j,body[(tier-1)%4],f,onPlane)) continue;
            const lower=tier===1 && col-d>=0 && col-d<width &&
                match(j-d,DIAGONAL_SHORE_WATER,f,water) ? j-d : undefined;
            const upper=cap && col+d>=0 && col+d<width &&
                match(j+d,DRY_SOUTH_BORDER,1-f,land) ? j+d : undefined;
            if (cap) caps.add(tier);
            hasLanding ||= upper!==undefined;
            hasRepeat ||= !cap && tier===4;
            height=Math.max(height,tier);
            face.push([j,tier,lower,upper]);
            for (const [dx,dy] of ARRIVAL_OFFSETS) {
                if (cap && d*dx-dy>0) continue;
                const next=j+dy*width+dx;
                if (col+dx<0 || col+dx>=width || !cells[next] || seen.has(next)) continue;
                seen.add(next);
                pending.push(next);
            }
        }
        if (!hasRepeat || !hasLanding || caps.size!==1 || !caps.has(height) || height<8) continue;
        for (const [j,tier,lower,upper] of face) {
            const rise=wallPlaneRise(...facing,(tier-1)*d,0);
            mark(j,facing,line,rise,lower,upper);
            if (upper!==undefined) cells[j].shoreUpperRise=rise;
        }
    }
    for (let i=0;i<cells.length;i++) {
        const phase = extendedPhase(i), x = i%width;
        if (phase<0 || !(x>0 && extendedPhase(i-width-1)===(phase^1) ||
            x+1<width && extendedPhase(i+width+1)===(phase^1))) continue;
        // At the upper join a short cap closes the same plane after its
        // first three tiers. Verify the whole stagger before adding caps.
        if (phase!==0 || x+2>=width || i<3*width) continue;
        const caps=[];
        const capId=DIAGONAL_SHORE_CAP[1];
        for (let n=1;n<=3;n++) {
            const start=i-n*(width+1), first=Math.max(0,n-1);
            if (x-n+first<0 || !DIAGONAL_SHORE_BODY[n%2].slice(first).every((id,j)=>
                match(start+first+j,id,1,c=>c.dirtFace && c.shoreRise===undefined)) ||
                !match(start+3,capId,0,c=>c.singleWall && c.facing?.[0]===-1 && c.facing[1]===1)) break;
            caps.push(start+3);
        }
        if (caps.length!==3) continue;
        for (const j of caps) Object.assign(cells[j],{dirtFace:true,waterOnlyLedge:true});
        // Use every complete water contact along this return, so a local
        // change in water level is a disagreement rather than a silent fit.
        for (const d of [-1,1]) {
            let row=i, p=phase;
            while (extendedPhase(row)===p) {
                cells[row].extendedShoreWater=row-1;
                if (row%width+d<0 || row%width+d>=width) break;
                row+=d*(width+1);
                p^=1;
            }
        }
    }
}

// A shoreline datum comes from a connected flat surface, never from a walk
// through another wall or from a floor to water just because they touch.
function shorelineGround(width, cells, anchor, referenceHeight, stopAtDryPins = false) {
    const components = new Array(cells.length);
    return (i) => {
        if (components[i]) return components[i];
        const water = cells[i].water;
        const group = {tiles:[i], pins:new Set(), proposals:new Set()};
        components[i] = group;
        for (const j of group.tiles) {
            const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
            if (pin !== undefined) group.pins.add(pin);
            if (stopAtDryPins && pin !== undefined) continue;
            for (const k of [j%width ? j-1 : -1, j%width < width-1 ? j+1 : -1, j-width, j+width]) {
                if (!cells[k] || cells[k].dirtFace ||
                    !(water ? cells[k].water : cells[k].dryGround)) continue;
                // A pinned border may be shared by two regions; record its
                // height without claiming it or walking through it.
                if (stopAtDryPins) {
                    const border = cells[k].authoredHeight ?? (anchor[k] ? referenceHeight : undefined);
                    if (border !== undefined) { group.pins.add(border); continue; }
                }
                if (components[k]) continue;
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
function fitGroundAnchoredFaces(width, height, cells, anchor, referenceHeight, result, traversal, x0, pillars) {
    const faceStatus = new Uint8Array(cells.length); // 0 unaffected, 1 solved, 2 no ground, 3 disagreement
    const isolatedFeet = new Map();
    const stats = {solvedFaces: 0, solvedTiles: 0, noGroundFaces: 0, disagreementFaces: 0};
    markShoreFaces(width, cells);
    const southTurnFeet = [];
    const markSouthRun = (i, depth, hasCrest, capless = false) => {
        for (let row = 0; row <= depth; row++) {
            const cell = cells[i-row*width];
            cell.dirtFace = true;
            cell.fitFacing = [0,1];
            cell.dirtFoot = row === 0;
            cell.southDepth = row;
            cell.southCrest = hasCrest && row === depth;
            if (capless) cell.caplessSouthRun = true;
        }
    };
    // A repeat can end after its last body row against an upper surface,
    // without the usual separate crest tile. The upper surface identifies
    // the boundary only; the lower floor and wall pins still set the fit.
    const southRunBoundary = c => c?.dryGround || c?.obstacle && !c.wall;
    const caplessSouthRun = (next, depth) => depth >= 7 && depth%4===3 && southRunBoundary(next);
    const caplessCandidates = new Map();
    // A matched statue base can replace four cap tiles. Require the
    // complete mirrored base and an adjoining crest at the same pinned level.
    const statueCaps = new Set(), statueStarts = [];
    for (let i=0; i<cells.length; i++) {
        const x=i%width, h=cells[i].authoredHeight;
        if (x+4>=width || h===undefined || !STONE_STATUE_BASE.every((id,n)=>{
            const c=cells[i+n];
            return c.obstacle && c.placedId===id && c.flips===Number(n>=2) && c.authoredHeight===h;
        })) continue;
        if (cells[i+4].authoredHeight!==h || !(cells[i+4].southRow===4 || cells[i+4].mixedSouthCorner ||
            cells[i+4].cornerFacing?.[1]===1)) continue;
        if (![0,1,2,3].every(n=>[3,2,1,0].every((row,depth)=>cells[i+n+(depth+1)*width]?.southRow===row))) continue;
        statueStarts.push(i);
        for (let n=0;n<4;n++) statueCaps.add(i+n);
    }
    for (let i = width; i < cells.length; i++) {
        const start = cells[i].southWall && cells[i].flips === 0 ?
            SOUTH_DIRT_DRY_STARTS.find(ids => ids[0] === cells[i].placedId) : undefined;
        if (cells[i].dirtPillar || (start ? !cells[i+width]?.dryGround : cells[i].southRow !== 0)) continue;
        let depth = 0;
        while (true) {
            const nextDepth = depth + 1, row = nextDepth % 4;
            const next = cells[i-nextDepth*width];
            // Only a real viewport boundary can truncate a matched run.
            // Require at least one body row and a visible dry foot contact;
            // a truncated run never proposes an inland plateau height.
            if (!next) {
                if (depth > 0 && cells[i+width]?.dryGround) markSouthRun(i,depth,false);
                break;
            }
            // A pinned stone rim sits one step above the last body row.
            // Short runs also use this rim artwork classified as a wall.
            const pinnedRim = next.flips <= 1 && SOUTH_DIRT_RIM_TOP.has(next.placedId) &&
                (next.obstacle || nextDepth === 4 && next.southWall);
            if (row === 0 && !start && cells[i+width]?.dryGround && Number.isFinite(next.authoredHeight) &&
                (pinnedRim || nextDepth === 4 && statueCaps.has(i-nextDepth*width) || nextDepth >= 8 && next.southRow === 4)) {
                const facing = [0,1];
                for (let n = 0; n <= depth; n++) Object.assign(cells[i-n*width], {
                    dirtFace:true, dryBank:true, fitFacing:facing, shoreLine:Math.floor(i/width),
                    repeatedSouthDepth:n,
                    shoreRise:wallPlaneRise(...facing,0,-n), dryRun:i,
                    shoreLower:n===0 ? i+width : undefined,
                    shoreUpper:n===depth ? i-nextDepth*width : undefined,
                    shoreUpperRise:wallPlaneRise(...facing,0,-nextDepth),
                });
                break;
            }
            if (row === 0 && next.southRow === 4) {
                markSouthRun(i,nextDepth,true);
                break;
            }
            if (cells[i+width]?.dryGround && caplessSouthRun(next,depth)) {
                caplessCandidates.set(i,depth);
                break;
            }
            if (row === 0 && nextDepth === 4 && next.dirtFoot && next.placedId === DIRT_FOOT &&
                next.flips === 0 && next.facing?.[0] === 1 && next.facing[1] === 1) {
                southTurnFeet.push(i);
                break;
            }
            if (start && nextDepth < start.length) {
                if (!next.southWall || next.flips !== 0 || next.placedId !== start[nextDepth]) break;
            } else if (next.southRow !== (row || SOUTH_DIRT_SPLICE)) break;
            depth = nextDepth;
        }
    }
    // A two-tile opening can cut the first tier of a repeated south wall.
    // Match both mirrored jambs, threshold and lintel, and require the
    // upper rows to match the depth of both flanking columns. The void
    // inside the opening is not a wall tile or a height reference.
    const entryTile = (i,id,flip,isDoor) => cells[i]?.placedId===id && cells[i].flips===flip &&
        (isDoor ? cells[i].southDoorway : cells[i].dryGround);
    for (let i=width; i<cells.length-width; i++) {
        const x=i%width, left=i-1, right=i+4;
        if (x<1 || x+4>=width || !entryTile(i,SOUTH_ENTRY_JAMB[0],0,true)) continue;
        const depth=caplessCandidates.get(left);
        if (depth===undefined || caplessCandidates.get(right)!==depth ||
            ![0,1].every(f => {
                const jamb=i+3*f, inner=i+1+f;
                return cells[jamb+width].dryGround && entryTile(inner,SOUTH_ENTRY_THRESHOLD,f,false) &&
                    entryTile(inner-3*width,SOUTH_ENTRY_LINTEL,f,true) &&
                    SOUTH_ENTRY_JAMB.every((id,n)=>entryTile(jamb-n*width,id,f,true));
            })) continue;
        const wall=[];
        for (let n=4; n<=depth; n++) for (let j=0;j<4;j++) {
            const k=i+j-n*width;
            if (cells[k].southRow===(n%4 || SOUTH_DIRT_SPLICE)) wall.push([k,n]);
        }
        if (wall.length!==4*(depth-3) || ![0,1,2,3].every(j=>southRunBoundary(cells[i+j-(depth+1)*width]))) continue;
        for (const [start,step] of [[left,-1],[right,1]]) {
            for (let k=start; Math.floor(k/width)===Math.floor(i/width) && caplessCandidates.get(k)===depth; k+=step) {
                markSouthRun(k,depth,false,true);
            }
        }
        for (let n=0;n<4;n++) wall.push([i-n*width,n],[i+3-n*width,n]);
        wall.push([i+1-3*width,3],[i+2-3*width,3]);
        for (const [k,n] of wall) Object.assign(cells[k],{dirtFace:true,fitFacing:[0,1],
            dirtFoot:n===0,southDepth:n,caplessSouthRun:true});
    }
    // An inset terrace interrupts the lower tier of a taller bank. Verify
    // the whole span between its mirrored floor trims before fitting the
    // ordinary foot rows that face it. At each turn the diagonal below the
    // straight foot is a shape check only; use the adjacent terrace trim.
    const terraceColumn = i => [0,1,2,3,4].every(row=>cells[i-row*width]?.southRow===row) &&
        cells[i-5*width]?.dryGround && cells[i-5*width].placedId===SOUTH_DIRT_PLATEAU;
    const terraceTrim = (i,flip) => cells[i]?.dryGround && cells[i].placedId===DRY_SOUTH_BORDER && cells[i].flips===flip;
    const markTerraceColumn = (i,lower) => {
        for (let row=0;row<=4;row++) Object.assign(cells[i-row*width], {
            dirtFace:true,dryBank:true,fitFacing:[0,1],shoreLine:Math.floor(i/width),
            shoreRise:wallPlaneRise(0,1,0,-row),dryRun:i,
            shoreLower:row===0?lower:undefined,shoreUpper:row===4?i-5*width:undefined,shoreUpperRise:4*DIRT_SLOPE,
        });
    };
    for (let i=5*width;i<cells.length-width;i++) {
        if (!terraceTrim(i+width,0) || !terraceColumn(i)) continue;
        const end=i-i%width+width;
        let j=i+1;
        while (j<end && cells[j+width].dryGround && terraceColumn(j) && !terraceTrim(j+width,1)) j++;
        if (j>=end || !terraceTrim(j+width,1) || !terraceColumn(j)) continue;
        for (let k=i;k<=j;k++) markTerraceColumn(k,k+width);
        for (const [k,d] of [[i,-1],[j,1]]) {
            if ((k+d)%width!==k%width+d || !terraceColumn(k+d)) continue;
            const turn=cells[k+d+width];
            if (turn.singleWall && turn.facing?.[0]===d && turn.facing[1]===1) markTerraceColumn(k+d,k+width);
        }
    }
    // A diagonal foot can occupy the cap/splice slot between two complete
    // south runs. Join only the four matching straight rows at equal depths;
    // the diagonal foot keeps its own fit and supplies no height constraint.
    for (const i of southTurnFeet) {
        if (i%width === 0 || i%width === width-1 || !cells[i+width]?.dryGround) continue;
        if (![0,1,2,3].every(row => [-1,1].every(dx => cells[i-row*width+dx].southDepth === row))) continue;
        markSouthRun(i,3,false);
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
            cell.eastDepth = foot-j; // Water edge and exposed side toe share a base.
            cell.eastCrest = j === i;
            cell.dirtFoot = j === foot+1;
        }
    }
    markDryBankFaces(width,cells);
    // The stone rail can occupy the last wall row or sit just beyond it.
    // Verify its profile from the outside floor in the placed direction.
    const stoneRuns = [];
    const stoneRim = (j, id) => cells[j]?.obstacle && cells[j].placedId===id;
    for (let i=0; i<cells.length; i++) {
        const c=cells[i], x=i%width;
        const northEdge=i-width, southLower=i+width;
        const northLower=cells[northEdge]?.placedId===DRY_NORTH_SHELF && cells[northEdge].contextualFloor ?
            northEdge-width : northEdge;
        const northRim=i+width, northBack=i+2*width;
        const southRim=i-4*width, southBack=i-5*width;
        if (c.northWall && DRY_NORTH_FOOT.has(c.placedId) && cells[northLower]?.dryGround &&
            cells[northRim]?.obstacle && cells[northBack]?.obstacle &&
            NORTH_STONE_RIM.get(cells[northRim].placedId)?.includes(cells[northBack].placedId)) {
            stoneRuns.push({wall:[i], lower:northLower, rim:[northRim,northBack], crestStep:32});
        }
        if (c.southRow===0 && cells[southLower]?.dryGround && cells[southRim]?.obstacle &&
            (stoneRim(southBack,SOUTH_DIRT_RIM_TOP.get(cells[southRim].placedId)) ||
                stoneRim(southRim,'v1:4bpp:a669f6c6a74aded3') && stoneRim(southBack,'v1:4bpp:6b570fb532e20571') ||
                SOUTH_DIRT_RIM_TOP.has(cells[southRim].placedId) && stoneRim(southBack,'v1:4bpp:e8158dd2bc21ee63')) &&
            [1,2,3].every(n=>cells[i-n*width]?.southRow===n)) {
            stoneRuns.push({wall:Array.from({length:4},(_,n)=>i-n*width), lower:southLower,
                rim:[southRim,southBack], crestStep:32});
        }
        const phase=DRY_SIDE_FOOT.indexOf(c.placedId), fx=c.planeFacing?.[0];
        if (phase<0 || !c.eastWall || !fx || c.flips>1 || x+fx<0 || x+fx>=width || x-3*fx<0 || x-3*fx>=width) continue;
        const lower=i+fx, body=i-fx, rail=i-2*fx;
        const railBody=stoneRim(rail,STONE_SIDE_RAIL) || stoneRim(rail,'v1:4bpp:a669f6c6a74aded3') ||
            NORTH_STONE_RIM.has(cells[rail].placedId) && cells[rail].obstacle;
        if (!cells[lower].dryGround || cells[body].planeFacing?.[0]!==fx ||
            !EAST_BANK_BODY[phase].has(cells[body].placedId) || !railBody ||
            ![-width,width].some(d=>stoneRim(rail+d,STONE_SIDE_RAIL))) continue;
        stoneRuns.push({wall:[i,body], lower, rim:[rail], crestStep:32});
    }
    for (const cell of cells) if (cell.publishedBase !== undefined) cell.dirtFace = false;
    // Ledge profiles have their own explicit water evidence. Keep their
    // recognition from changing the baseline walk used by other faces.
    // Inset openings and repeated walls without caps must not cut the
    // existing directional evidence routes for surrounding banks.
    const ground = diagonalWalk(width, height,
        cells.map(c => c.dirtFace && !c.waterOnlyLedge && !c.insetOpening && !c.caplessSouthRun ? {...c, resolved:false} : c), anchor, referenceHeight);
    // An alternate route through an unverified wall can reach the opposite
    // shore with a directional height error. Don't use that as independent
    // evidence against an east-bank fit. Explicit contact heights still count.
    const eastGround = cells.some(c => c.eastCrest) ? diagonalWalk(width, height,
        cells.map(c => c.dirtFace || c.wall ? {...c, resolved:false} : c), anchor, referenceHeight) : null;
    // A dry bank foot can receive its datum from a nearby reference on
    // graded terrain. The whole floor component need not have a single pin.
    const dryFloorCells = stoneRuns.length || pillars.length || cells.some(c => c.dryBank || c.caplessSouthRun || c.pinnedDrySide) ?
        cells.map(c => c.dryGround && !c.dirtFace ? c : {...c, resolved:false}) : null;
    const drySideGround = dryFloorCells ? diagonalWalk(width, height, dryFloorCells, anchor, referenceHeight) : null;
    const visited = new Uint8Array(cells.length);
    const shoreGround = shorelineGround(width, cells, anchor, referenceHeight), shoreGroups = new Set();
    // A large connected river or plateau can contain several authored levels.
    // Resolve a mixed component from its nearest pins within four same-surface
    // steps of the verified contact. Never project that local datum globally.
    const localShorePins = new Map();
    function shoreContactPins(i) {
        if (localShorePins.has(i)) return localShorePins.get(i);
        const water = cells[i].water;
        const pins = new Set(), seen = new Set([i]);
        let ring = [i];
        const maxSteps = 4;
        for (let step=0; step<=maxSteps && ring.length; step++) {
            for (const j of ring) {
                const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
                if (pin !== undefined) pins.add(pin);
            }
            if (pins.size || step === maxSteps) break;
            const next = [];
            for (const j of ring) for (const k of [j%width ? j-1 : -1, j%width<width-1 ? j+1 : -1, j-width, j+width]) {
                if (!cells[k] || !(water ? cells[k].water : cells[k].dryGround) || cells[k].dirtFace || seen.has(k)) continue;
                seen.add(k);
                next.push(k);
            }
            ring = next;
        }
        localShorePins.set(i,pins);
        return pins;
    }
    const pinAt = i => cells[i]?.publishedBase ?? cells[i]?.authoredHeight ?? (anchor[i] ? referenceHeight : undefined);
    const eastRimPins = j => {
        const x=j%width, rim=cells[j-1];
        if (cells[j].eastDepth!==2 || !x || !rim.obstacle || rim.flips!==0 ||
            rim.placedId!==DRY_EAST_INLAND_SHELVES[cells[j].flips>>1]) return [];
        const pin=pinAt(j-1);
        if (pin!==undefined) return [pin];
        return x>1 && cells[j-2].dryGround ? [...shoreContactPins(j-2)] : [];
    };
    const boundedDryGround = shorelineGround(width, cells, anchor, referenceHeight, true);
    const dryFootGroup = k => {
        const group = shoreGround(k);
        return group.pins.size > 1 ? boundedDryGround(k) : group;
    };
    const dryFootProposals = new Map();
    const shoreCrestProposals = new Map();
    const fittedExtendedShore = new Set();
    const ledgeFloorContacts = new Set();
    const plateauHeights = new Map();
    const shelfProposals = new Map();
    const pendingDryFaces = [], terraceSeeds = new Map();
    const terracePlateaus = new Map();
    const sideCrests = new Map();
    const waterContactRise = c => cells[c.shoreLower]?.water ? -waterWallStep(...c.fitFacing) : 0;
    let terraceGround;
    // One retry through verified crest contacts and dry floor only. Retry
    // fits cannot seed further faces or use directional heights as evidence.
    for (let cursor = 0; cursor < cells.length + pendingDryFaces.length; cursor++) {
        const retry = cursor >= cells.length;
        if (cursor === cells.length) {
            visited.fill(0);
            const seeds = new Uint8Array(cells.length);
            const floors = dryFloorCells.slice();
            for (const [group, proposal] of terraceSeeds) {
                if (proposal.heights.size !== 1) continue;
                const [h] = proposal.heights;
                if (group.pins.size && !group.pins.has(h)) continue;
                if (proposal.northReturn && (!group.pins.size || group.pins.size===1) &&
                    !group.tiles.some(k=>drySideGround.assigned[k] && drySideGround.heights[k]!==h)) {
                    terracePlateaus.set(group,h);
                }
                for (const k of proposal.tiles) {
                    if ((cells[k].authoredHeight ?? (anchor[k] ? referenceHeight : h)) !== h) continue;
                    if (drySideGround.assigned[k]) continue; // Never replace independent floor evidence.
                    seeds[k] = 1;
                    floors[k] = {...floors[k], authoredHeight:h};
                }
            }
            if (seeds.some(Boolean)) terraceGround = diagonalWalk(width, height, floors, seeds);
        }
        const i = retry ? pendingDryFaces[cursor-cells.length] : cursor;
        if (visited[i] || !cells[i].dirtFace) continue;
        const [fx, fy] = cells[i].fitFacing, ox = i % width, oy = Math.floor(i / width);
        const northBank = fx === 0 && fy === -1;
        const eastBank = fy === 0 && fx === 1;
        const shoreline = cells[i].shoreRise !== undefined;
        const contacts = eastBank ? eastGround : ground;
        const relative = j => shoreline ? cells[j].shoreRise :
            northBank ? wallPlaneRise(0,-1,0,cells[j].northRow) :
            eastBank ? wallPlaneRise(1,0,-Math.max(0,cells[j].eastDepth),0) :
                wallPlaneRise(fx,fy,j%width-ox,Math.floor(j/width)-oy);
        const face = [i]; visited[i] = 1;
        let extendedShore = false;
        let datum, disagreement = false, missingShelf = false;
        const shoreContacts = new Map();
        const localShoreCrests = new Map();
        const shoreRimPins = [];
        const grassBackedRims = [];
        let supportedShoreWater = false;
        const distantShoreUpperPins = new Set();
        const southCrestContacts = new Map();
        const southFootGround = new Set();
        const supportedDryFeet = new Map();
        const dryRuns = new Map();
        const reachedFeet = new Map();
        const dryFootGroups = new Set();
        function constrain(value) {
            if (datum === undefined) datum = value;
            else if (Math.abs(datum-value) > 1e-9) disagreement = true;
        }
        for (const j of face) {
            if (!shoreline && cells[j].extendedShoreWater!==undefined) {
                const k = cells[j].extendedShoreWater, rise = waterWallStep(fx,fy)-relative(j);
                const pins = shoreContactPins(k);
                extendedShore ||= pins.size > 0;
                if (pins.size) for (const h of pins) constrain(h+rise);
            }
            if (cells[j].openEastWater!==undefined) {
                const water = pinAt(cells[j].openEastWater), rim = pinAt(cells[j].openEastRim);
                if (water!==undefined) {
                    constrain(water);
                    if (rim!==undefined) constrain(rim-relative(j));
                } else missingShelf = true; // Do not infer a level from unclassified open water.
            }
            if (!shoreline && eastBank && cells[j].eastCrest) {
                for (const h of eastRimPins(j)) constrain(h-relative(j));
            }
            if (cells[j].southDepth === 0 && cells[j+width]?.dryGround && !cells[j+width].dirtFace) {
                southFootGround.add(shoreGround(j+width));
            }
            if (cells[j].southCrest) {
                const k = j-width;
                if (cells[k]?.placedId === SOUTH_DIRT_PLATEAU && cells[k].dryGround && !cells[k].dirtFace) {
                    // Only the verified inland edge is level with the crest.
                    // Collect its proposal after the independent foot fit;
                    // never use an alternate directional route as evidence.
                    const whole = shoreGround(k);
                    const group = whole.pins.size > 1 ? boundedDryGround(k) : whole;
                    if (!southCrestContacts.has(group)) southCrestContacts.set(group, new Set());
                    southCrestContacts.get(group).add(relative(j));
                }
            }
            if (shoreline) for (const [k,rise] of [[cells[j].shoreLower,waterContactRise(cells[j])],[cells[j].drySecondLower,0],
                [cells[j].shoreUpper,cells[j].shoreUpperRise ?? 32]]) {
                if (k === undefined || cells[k].dirtFace) continue;
                if (cells[j].dryBank) {
                    const lower = k === cells[j].shoreLower || k === cells[j].drySecondLower;
                    if (lower && cells[k].dryGround) dryFootGroups.add(shoreGround(k));
                    // Connected dry terrain can include authored grades. Use
                    // a local pin first; never flatten or rewrite these floors.
                    const pin = cells[k].authoredHeight ?? (anchor[k] ? referenceHeight : undefined);
                    const shelves = k === cells[j].shoreUpper ? cells[j].dryInlandShelves :
                        cells[j].dryLowerShelf === undefined ? [] : [cells[j].dryLowerShelf];
                    const shelfPins = (shelves ?? []).map(s => cells[s].authoredHeight ??
                        (anchor[s] ? referenceHeight : undefined)).filter(h => h !== undefined);
                    if (pin !== undefined || shelfPins.length) {
                        const heights = pin === undefined ? shelfPins : [pin,...shelfPins];
                        if (pin === undefined && lower && cells[k].dryGround) {
                            const {pins} = dryFootGroup(k);
                            if (pins.size === 1) heights.push(pins.values().next().value);
                        }
                        for (const value of heights) constrain(value-rise);
                        const run = cells[j].dryRun;
                        if (!dryRuns.has(run)) dryRuns.set(run,{lower:undefined, values:new Set()});
                        const evidence = dryRuns.get(run);
                        for (const value of heights) evidence.values.add(value-rise);
                        if (lower) evidence.lower = heights[0];
                    } else if (cells[k].dryGround) {
                        const {pins} = lower ? dryFootGroup(k) : shoreGround(k);
                        if (pins.size === 1) constrain(pins.values().next().value-rise);
                        else if (lower && drySideGround.assigned[k] && !drySideGround.conflicts[k]) {
                            const h = drySideGround.heights[k];
                            constrain(h-rise);
                            if (!dryRuns.has(cells[j].dryRun)) dryRuns.set(cells[j].dryRun,{lower:h,values:new Set()});
                            dryRuns.get(cells[j].dryRun).values.add(h-rise);
                        } else if (lower && retry &&
                            !drySideGround.assigned[k] && terraceGround?.assigned[k] && !terraceGround.conflicts[k]) {
                            const h = terraceGround.heights[k];
                            constrain(h-rise);
                            reachedFeet.set(k,h);
                        }
                    } else {
                        missingShelf = true;
                    }
                    continue;
                }
                const group = shoreGround(k);
                const lowerWater = cells[k].water && k === cells[j].shoreLower;
                if ((cells[k].water || cells[k].dryGround) && group.pins.size > 1) {
                    const local = shoreContactPins(k);
                    if (cells[k].dryGround && k === cells[j].shoreUpper) {
                        if (localShoreCrests.has(k) && localShoreCrests.get(k) !== rise) disagreement = true;
                        localShoreCrests.set(k,rise);
                    }
                    // Preserve a disagreement if local evidence cannot resolve
                    // it. Other contacts on this face must still agree.
                    if (lowerWater && local.size === 1) supportedShoreWater = true;
                    if (cells[k].dryGround && k === cells[j].shoreUpper && !local.size) {
                        for (const pin of group.pins) distantShoreUpperPins.add(pin-rise);
                        continue;
                    }
                    for (const pin of local.size ? local : group.pins) constrain(pin-rise);
                    continue;
                }
                if (lowerWater && group.pins.size === 1) supportedShoreWater = true;
                if (shoreContacts.has(group) && shoreContacts.get(group) !== rise) disagreement = true;
                shoreContacts.set(group,rise);
                for (const pin of group.pins) constrain(pin-rise);
            }
            if (shoreline) for (const k of cells[j].shoreRims ?? []) {
                if (k===cells[j].shoreCapRim) continue;
                if (cells[j].ledgeShelves?.includes(k)) {
                    const pin = pinAt(k);
                    if (pin!==undefined) shoreRimPins.push([pin,relative(j)]);
                    continue;
                }
                const pin=cells[k].authoredHeight ?? (anchor[k] ? referenceHeight : undefined);
                if (pin!==undefined) shoreRimPins.push([pin,cells[j].shoreRimRise,j]);
            }
            if (cells[j].grassBackedRim!==undefined) grassBackedRims.push(j);
            const x = j % width, y = Math.floor(j / width);
            for (const [dx,dy] of ARRIVAL_OFFSETS) {
                if ((fx === 0 || fy === 0) && dx && dy) continue;
                const nx = x+dx, ny = y+dy;
                if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
                const k = ny*width+nx, neighbor = cells[k];
                if (neighbor.dirtFace && neighbor.fitFacing[0] === fx && neighbor.fitFacing[1] === fy &&
                    (shoreline ? neighbor.shoreLine === cells[j].shoreLine && neighbor.dryBank === cells[j].dryBank &&
                        neighbor.shoreInset === cells[j].shoreInset && neighbor.compactNorth === cells[j].compactNorth &&
                        neighbor.insetOpening === cells[j].insetOpening &&
                        neighbor.raisedNorthEnd === cells[j].raisedNorthEnd : neighbor.shoreRise === undefined && (
                    eastBank ? neighbor.eastDepth === cells[j].eastDepth-dx :
                        fx !== 0 || (northBank ? neighbor.northRow === cells[j].northRow+dy :
                            neighbor.southDepth !== undefined && neighbor.southDepth === cells[j].southDepth-dy)))) {
                    if (!visited[k]) { visited[k] = 1; face.push(k); }
                } else if (!shoreline && (eastBank ?
                    (cells[j].dirtFoot && dx === 1 && neighbor.water) ||
                    (cells[j].eastCrest && dx === -1 && neighbor.dryGround && EAST_BANK_LAND.has(neighbor.placedId)) :
                    cells[j].dirtFoot && ((dx === fx && dy === 0) || (dy === fy && dx === 0)) &&
                        (northBank ? neighbor.water : neighbor.dryGround))) {
                    if (cells[j].caplessSouthRun) {
                        const pins = shoreContactPins(k);
                        for (const h of pins) constrain(h-relative(j));
                        if (pins.size===1) supportedDryFeet.set(k,pins.values().next().value);
                        if (!pins.size && drySideGround.assigned[k] && !drySideGround.conflicts[k])
                            constrain(drySideGround.heights[k]-relative(j));
                        continue;
                    }
                    // Prefer independent dry floor evidence over a walk that
                    // may have entered this floor through a different wall.
                    const drySouth = fy === 1 && neighbor.dryGround;
                    const pins = drySouth ? dryFootGroup(k).pins : null;
                    const support = drySouth ? neighbor.authoredHeight ?? (anchor[k] ? referenceHeight :
                        pins.size === 1 ? pins.values().next().value : undefined) : undefined;
                    if (support !== undefined) supportedDryFeet.set(k,support);
                    const contactHeight = support ?? (eastBank ? neighbor.authoredHeight : undefined) ??
                        (contacts.assigned[k] && !contacts.conflicts[k] ? contacts.heights[k] : undefined);
                    if (contactHeight === undefined) continue;
                    constrain(contactHeight - relative(j) + (neighbor.water && !cells[j].water ? waterWallStep(fx,fy) : 0));
                }
            }
        }
        // A verified water contact can fit the wall without claiming a height
        // for a mixed inland region whose pins are all distant from the crest.
        if (!supportedShoreWater) for (const pin of distantShoreUpperPins) constrain(pin);
        const facePins = face.flatMap(j => {
            const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
            return pin === undefined ? [] : [[j,pin]];
        });
        // Do not replace a separately authored shelf tier. The grass-backed
        // join is a projection from an independently supported crest.
        const joinedGrassRims = new Set();
        if (datum!==undefined) for (const j of grassBackedRims) {
            const h = datum+relative(j);
            if ([cells[j].grassBackedRim,...cells[j].shoreRims].every(k => (pinAt(k) ?? h)===h))
                joinedGrassRims.add(j);
        }
        if (datum!==undefined) for (const [h,rise,j] of shoreRimPins) {
            constrain(h-(joinedGrassRims.has(j) ? relative(j) : rise));
        }
        for (const [j,pin] of facePins) {
            const implied = pin - relative(j);
            if (!cells[j].dryBank && (shoreline || northBank || eastBank)) constrain(implied);
            else if (datum !== undefined && Math.abs(implied-datum) > 1e-9) disagreement = true;
        }
        const status = datum === undefined || missingShelf ? 2 : disagreement ? 3 : 1;
        if (status === 2 && datum === undefined && !missingShelf && cells[i].dryBank && !retry) {
            pendingDryFaces.push(i);
            continue;
        }
        // A dry face can border a graded floor. Recover complete sections with
        // independently pinned feet rather than leveling the grade or forcing
        // one datum onto the whole face. Adjacent wall types never supply pins.
        const sectionFits = new Map();
        if (status !== 1 && cells[i].dryBank) {
            for (const [j,pin] of facePins) dryRuns.get(cells[j].dryRun)?.values.add(pin-relative(j));
            for (const [run,evidence] of dryRuns) {
                if (evidence.lower !== undefined && evidence.values.size === 1) sectionFits.set(run,evidence.lower);
            }
        }
        // One incompatible old offset must not invalidate every cross-section
        // of a long east bank. Recover only rows with explicit agreeing water
        // evidence and no conflicting pins on that same cross-section.
        if (status===3 && !shoreline && eastBank) {
            const rows=new Map();
            for (const j of face) {
                const y=Math.floor(j/width);
                if (!rows.has(y)) rows.set(y,{water:undefined,values:new Set()});
                const row=rows.get(y), pin=cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
                if (cells[j].dirtFoot && cells[j].water) {
                    const pins=shoreContactPins(j);
                    for (const h of pins) row.values.add(h-relative(j));
                    if (pins.size===1) row.water=pins.values().next().value-relative(j);
                }
                if (cells[j].eastCrest && j%width && cells[j-1].dryGround && EAST_BANK_LAND.has(cells[j-1].placedId)) {
                    const landPin=cells[j-1].authoredHeight ?? (anchor[j-1] ? referenceHeight : undefined);
                    if (landPin!==undefined) row.values.add(landPin-relative(j));
                }
                if (cells[j].eastCrest) for (const h of eastRimPins(j)) row.values.add(h-relative(j));
                if (pin!==undefined) row.values.add(pin-relative(j));
            }
            for (const [y,row] of rows) if (row.water!==undefined && row.values.size===1) sectionFits.set(y,row.water);
        }
        if (sectionFits.size) stats.solvedSections = (stats.solvedSections ?? 0) + sectionFits.size;
        if (status === 1) for (const [group,rise] of shoreContacts) {
            group.proposals.add(datum+rise);
            shoreGroups.add(group);
        }
        // Apply the verified crest-to-floor join even when the inland
        // component is graded. Do not seed or flatten the rest of that floor.
        if (status === 1) for (const [k,rise] of localShoreCrests) {
            if (!shoreCrestProposals.has(k)) shoreCrestProposals.set(k,new Set());
            shoreCrestProposals.get(k).add(datum+rise);
        }
        if (status === 1) for (const [group,rises] of southCrestContacts) {
            // A route around a wall end (or a cropped view) can connect both
            // sides. Such a component is not a verified separate plateau.
            if (southFootGround.has(shoreGround(group.tiles[0]))) continue;
            for (const rise of rises) group.proposals.add(datum+rise);
            shoreGroups.add(group);
        }
        if (status === 1) { stats.solvedFaces++; stats.solvedTiles += face.length; }
        else if (status === 2) stats.noGroundFaces++;
        else stats.disagreementFaces++;
        if (status === 1) for (const [k,h] of supportedDryFeet) {
            if (!dryFootProposals.has(k)) dryFootProposals.set(k,new Set());
            dryFootProposals.get(k).add(h);
        }
        if (status === 1 && cells[i].dryBank) {
            if (retry) {
                for (const [k,h] of reachedFeet) applyFit(k,h);
            } else for (const j of face) {
                const c = cells[j], k = c.shoreUpper;
                if (k === undefined || c.dryInlandShelves?.length || !cells[k].dryGround || cells[k].dirtFace ||
                    !(fy === 0 && cells[k].placedId === SOUTH_DIRT_PLATEAU || c.terraceNorthReturn ||
                      northBank && cells[k].placedId === SHORT_NORTH_ROWS[3])) continue;
                const group = shoreGround(k);
                if (dryFootGroups.has(group)) continue;
                // Unlike the short crest rule, a full diagonal return may
                // supply an inland datum only on a map-edge terrace.
                if (c.terraceNorthReturn && !group.tiles.some(j=>{
                    const x=x0+j%width;
                    return x===0 || x===511;
                })) continue;
                if (!terraceSeeds.has(group)) terraceSeeds.set(group,{heights:new Set(),tiles:new Set()});
                const proposal = terraceSeeds.get(group);
                proposal.heights.add(datum+c.shoreUpperRise);
                proposal.tiles.add(k);
                if (c.terraceNorthReturn) proposal.northReturn = true;
            }
        }
        for (const j of face) {
            const sectionDatum = sectionFits.get(!shoreline && eastBank ? Math.floor(j/width) : cells[j].dryRun);
            faceStatus[j] = sectionDatum === undefined ? status : 1;
            // Failed fits are diagnostic only. Do not erase coverage, conflicts
            // or recorded arrivals from the directional walk. In particular,
            // a disagreement at a distant turn must not black out the face.
            if (faceStatus[j] !== 1) continue;
            if (extendedShore) fittedExtendedShore.add(j);
            if (sectionDatum !== undefined) stats.solvedTiles++;
            const pin = cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
            const base = sectionDatum ?? datum;
            applyFit(j, pin ?? base + relative(j));
            const lower = cells[j].shoreLower, shelf = cells[j].dryLowerShelf;
            if (retry && shelf!==undefined && cells[j].fitFacing[1]===-1 && cells[j].fitFacing[0] &&
                [DRY_NORTH_DIAGONAL.plainLower,DRY_NORTH_DIAGONAL.lower].includes(cells[lower]?.placedId) &&
                terracePlateaus.get(shoreGround(lower))===base && pinAt(shelf)===undefined) {
                if (!shelfProposals.has(shelf)) shelfProposals.set(shelf,new Set());
                shelfProposals.get(shelf).add(base);
                // At a clipped toe the matching shelf strip can extend
                // one row above the foot at the boundary.
                const x=j%width, front=j-width, beside=shelf-width;
                if ((x0+x===0 || x0+x===511) && cells[front]?.obstacle &&
                    cells[front].placedId===DRY_NORTH_SHELF && cells[front].flips===cells[shelf].flips &&
                    cells[beside]?.dryGround && shoreGround(beside)===shoreGround(lower) && pinAt(front)===undefined) {
                    if (!shelfProposals.has(front)) shelfProposals.set(front,new Set());
                    shelfProposals.get(front).add(base);
                }
            }
            if (traversal) {
                // Use only contacts recognized by the fitted assembly. A
                // skipped/mixed crest or a cropped run cannot invent a seed.
                if (shoreline) {
                    proposeSeed(cells[j].shoreLower,base+waterContactRise(cells[j]));
                    proposeSeed(cells[j].drySecondLower,base);
                    proposeSeed(cells[j].shoreUpper,base+(cells[j].shoreUpperRise ?? 32));
                } else if (cells[j].southCrest && j>=width && !southFootGround.has(shoreGround(j-width))) {
                    const k = j-width;
                    if (cells[k]?.placedId === SOUTH_DIRT_PLATEAU) proposeSeed(k,base+relative(j));
                } else if (cells[j].eastCrest && j%width && EAST_BANK_LAND.has(cells[j-1].placedId)) {
                    proposeSeed(j-1,base+relative(j));
                } else if ((cells[j].dirtFoot && cells[j].water) ||
                    (northBank && cells[j].northRow === 4 && cells[j].dryGround)) {
                    proposeSeed(j,base+relative(j));
                }
                if (!shoreline && fy === 1 && cells[j].dirtFoot) {
                    for (const k of [j+width, fx && (j%width+fx>=0 && j%width+fx<width) ? j+fx : -1]) {
                        if (supportedDryFeet.get(k) === base+relative(j)) proposeSeed(k,base+relative(j));
                    }
                }
            }
            const upper = cells[j].shoreUpper;
            if (cells[j].submergedWestCrest && upper!==undefined && pinAt(upper)===undefined) {
                if (!shoreCrestProposals.has(upper)) shoreCrestProposals.set(upper,new Set());
                shoreCrestProposals.get(upper).add(base+cells[j].shoreUpperRise);
            }
            if (cells[j].recessedNorthCap) {
                if (!shoreCrestProposals.has(upper)) shoreCrestProposals.set(upper,new Set());
                shoreCrestProposals.get(upper).add(base+cells[j].shoreUpperRise);
            }
            if (cells[j].dryBank && fy===0 && cells[upper]?.placedId===SOUTH_DIRT_PLATEAU &&
                !cells[j].dryInlandShelves?.length) {
                sideCrests.set(j,{upper, toward:-fx, height:base+cells[j].shoreUpperRise});
            }
            for (const k of cells[j].dryInlandShelves ?? []) {
                if (cells[k].authoredHeight === undefined && !anchor[k]) {
                    if (!shelfProposals.has(k)) shelfProposals.set(k,new Set());
                    shelfProposals.get(k).add((sectionDatum ?? datum)+cells[j].shoreUpperRise);
                }
            }
            const h = base+relative(j);
            const straightFloor = cells[j].straightLedgeFloor;
            if (straightFloor!==undefined && [straightFloor,j-width].every(k=>(pinAt(k) ?? h)===h)) {
                const trim=j-width;
                if (pinAt(trim)===undefined) {
                    if (!shelfProposals.has(trim)) shelfProposals.set(trim,new Set());
                    shelfProposals.get(trim).add(h);
                }
                ledgeFloorContacts.add(straightFloor);
                if (!shoreCrestProposals.has(straightFloor)) shoreCrestProposals.set(straightFloor,new Set());
                shoreCrestProposals.get(straightFloor).add(h);
            }
            const grassRim = joinedGrassRims.has(j) ? cells[j].grassBackedRim : undefined;
            const ledgeContact = cells[j].ledgeFloors?.every(k => (pinAt(k) ?? h)===h);
            for (const k of cells[j].shoreRims ?? []) {
                if (k===cells[j].shoreCapRim || ledgeContact && cells[j].ledgeShelves.includes(k) ||
                    cells[k].authoredHeight!==undefined || anchor[k]) continue;
                if (!shelfProposals.has(k)) shelfProposals.set(k,new Set());
                shelfProposals.get(k).add(grassRim!==undefined ? h : base+cells[j].shoreRimRise);
            }
            if (grassRim!==undefined) {
                ledgeFloorContacts.add(grassRim);
                if (!shoreCrestProposals.has(grassRim)) shoreCrestProposals.set(grassRim,new Set());
                shoreCrestProposals.get(grassRim).add(h);
            }
            const capRim = cells[j].shoreCapRim;
            if (capRim!==undefined && pinAt(capRim)===undefined) {
                if (!shelfProposals.has(capRim)) shelfProposals.set(capRim,new Set());
                shelfProposals.get(capRim).add(base+relative(j));
            }
            if (ledgeContact) {
                for (const k of cells[j].southShoreLedge ? [...cells[j].ledgeShelves,j-width] : cells[j].ledgeShelves) {
                    if (pinAt(k)!==undefined) continue;
                    if (!shelfProposals.has(k)) shelfProposals.set(k,new Set());
                    shelfProposals.get(k).add(h);
                }
                for (const k of cells[j].ledgeFloors ?? []) {
                    ledgeFloorContacts.add(k);
                    if (!shoreCrestProposals.has(k)) shoreCrestProposals.set(k,new Set());
                    shoreCrestProposals.get(k).add(h);
                }
            }
        }
    }
    // Mirror-image crests can bound a strip of continuous plateau artwork.
    // Join only the enclosed row when both independent fits agree; never
    // flood the connected inland terrain or cross a differently pinned tile.
    const pairedSidePlateau = new Set();
    for (const [i, {upper, toward, height:h}] of sideCrests) {
        if (toward!==1 || upper!==i+1) continue;
        const row=[];
        let k=upper;
        for (; k%width && cells[k]?.placedId===SOUTH_DIRT_PLATEAU && cells[k].dryGround &&
            (pinAt(k) ?? h)===h; k++) row.push(k);
        const other=sideCrests.get(k);
        if (!row.length || k%width===0 || other?.toward!==-1 || other.upper!==k-1 || other.height!==h) continue;
        for (const j of row) {
            pairedSidePlateau.add(j);
            if (traversal) proposeSeed(j,h);
            else applyFit(j,h);
        }
    }
    for (const [k,values] of shelfProposals) if (values.size===1) applyFit(k,values.values().next().value);
    for (const [group,h] of terracePlateaus) for (const j of group.tiles) {
        if (pinAt(j)!==undefined) continue;
        if (traversal) proposeSeed(j,h);
        else applyFit(j,h);
    }
    const applyReturn = (j,h) => {
        if (anchor[j] || faceStatus[j]===1 || cells[j].publishedBase !== undefined) return;
        applyFit(j,h);
        faceStatus[j]=1;
        stats.solvedTiles++;
    };
    const stoneContacts = new Map();
    for (const {wall,lower,rim,crestStep} of stoneRuns) {
        const pins=shoreContactPins(lower);
        const base=pins.size===1 ? pins.values().next().value :
            !pins.size && drySideGround.assigned[lower] && !drySideGround.conflicts[lower] ? drySideGround.heights[lower] : undefined;
        if (base===undefined) continue;
        const [fx,fy]=cells[wall[0]].planeFacing;
        const values=wall.map((j,n)=>base+wallPlaneRise(fx,fy,-n*fx,-n*fy));
        const crest=base+crestStep;
        if (wall.some((j,n)=>(pinAt(j) ?? values[n])!==values[n] || faceStatus[j]===3 ||
            faceStatus[j]===1 && result.heights[j]!==values[n]) || rim.some(j=>(pinAt(j) ?? crest)!==crest)) continue;
        wall.forEach((j,n)=>applyReturn(j,values[n]));
        for (const [j,h] of [[lower,base],...rim.map(j=>[j,crest])]) {
            if (!stoneContacts.has(j)) stoneContacts.set(j,new Set());
            stoneContacts.get(j).add(h);
        }
    }
    // A pinned rail end can replace the crest of a two-step side wall.
    // Require the matching rail immediately along its contour, and keep
    // the contact local when the outside floor has no independent pin.
    for (let i=0; i<cells.length; i++) {
        const foot=cells[i], phase=DRY_SIDE_FOOT.indexOf(foot.placedId), fx=foot.planeFacing?.[0], x=i%width;
        if (phase<0 || !foot.eastWall || !fx || foot.flips>1 || x+fx<0 || x+fx>=width || x-2*fx<0 || x-2*fx>=width) continue;
        const lower=i+fx, body=i-fx, end=i-2*fx, cap=cells[end], h=pinAt(end);
        if (!cells[lower].dryGround || cells[body].planeFacing?.[0]!==fx || cells[body].flips!==foot.flips ||
            !EAST_BANK_BODY[phase].has(cells[body].placedId) || !cap.obstacle || cap.placedId!=='v1:4bpp:6f390c1d0ac9eb83' ||
            h===undefined || ![-width,width].some(d=>cells[end+d]?.placedId===STONE_SIDE_RAIL &&
                cells[end+d].planeFacing?.[0]===fx && pinAt(end+d)===h)) continue;
        const base=h-32;
        if ([...shoreContactPins(lower)].some(pin=>pin!==base) || (pinAt(i) ?? base)!==base ||
            (pinAt(body) ?? base+16)!==base+16 || [i,body].some(j=>faceStatus[j]===3 ||
                faceStatus[j]===1 && result.heights[j]!==base+(j===body?16:0))) continue;
        applyReturn(i,base);
        applyReturn(body,base+16);
    }
    for (const [j,values] of stoneContacts) if (values.size===1) {
        const [h]=values;
        if (pinAt(j)===undefined) applyFit(j,h);
        if (traversal && cells[j].dryGround) proposeSeed(j,h);
    }
    // The clipped side toe still touches the same independent lawn. Its
    // mixed corner is the next step of the fitted side body above it.
    for (const {wall} of stoneRuns) {
        if (wall.length!==2) continue;
        const [foot,body]=wall, fx=cells[foot].planeFacing[0];
        if (faceStatus[foot]!==1 || faceStatus[body]!==1) continue;
        const base=result.heights[foot];
        for (const d of [-width,width]) {
            for (let j=foot+d; cells[j]; j+=d) {
                const c=cells[j], lower=j+fx, end=j-fx;
                if (!DRY_SIDE_FOOT.includes(c.placedId) || c.planeFacing?.[0]!==fx ||
                    !cells[lower]?.dryGround || !drySideGround.assigned[lower] ||
                    drySideGround.conflicts[lower] || drySideGround.heights[lower]!==base ||
                    !(cells[end]?.facing || cells[end]?.mixedSouthCorner) || (pinAt(j) ?? base)!==base) break;
                applyReturn(j,base);
                if (cells[end].placedId===DIAGONAL_SHORE_TURN && cells[end].mixedSouthCorner &&
                    cells[end].flips===Number(fx<0) && (pinAt(end) ?? base+16)===base+16) applyReturn(end,base+16);
            }
        }
    }
    // A turn can clip several columns of a short or repeated south bank. Complete
    // each contour from a solved row, checking the artwork phase all the
    // way to the transverse face. Collect both sides before applying fits.
    const turnRows = new Map();
    // A pinned inside corner may replace the foot of a short south return.
    // Match the full neighboring column before fitting the clipped row.
    for (let i=width; i<cells.length; i++) {
        const corner=cells[i], d=corner.cornerFacing?.[0], x=i%width, base=pinAt(i);
        if (!d || corner.cornerFacing[1]!==1 || corner.placedId!=='v1:4bpp:bf9b2cc06dc809e8' ||
            base===undefined || x+d<0 || x+d>=width) continue;
        const foot=i+d, lower=foot+width, turn=i-width;
        if (cells[foot].southRow!==0 || cells[foot-width].southRow!==1 || cells[foot-2*width]?.southRow!==2 ||
            cells[foot-3*width]?.southRow!==3 || !cells[lower]?.dryGround || !ground.assigned[lower] ||
            ground.conflicts[lower] || ground.heights[lower]!==base || !cells[turn].southWall ||
            cells[turn].flips!==corner.flips || SOUTH_DIRT_TURN_ROWS.get(cells[turn].placedId)!==1 ||
            (pinAt(turn) ?? base+DIRT_SLOPE)!==base+DIRT_SLOPE) continue;
        applyReturn(turn,base+DIRT_SLOPE);
    }
    for (let i=0; i<cells.length; i++) {
        const depth = cells[i].repeatedSouthDepth ?? cells[i].southDepth;
        if (depth === undefined || faceStatus[i] !== 1) continue;
        const row = depth%4, expected = depth && !row ? SOUTH_DIRT_SPLICE : row;
        const h = result.heights[i], start = i-i%width, end = start+width;
        for (const d of [-1,1]) {
            const strip = [];
            let endsAtTurn = false;
            for (let j=i+d; j>=start && j<end; j+=d) {
                const c = cells[j];
                if (c.singleWall && c.planeFacing?.[0]===-d && c.planeFacing[1]===0) {
                    endsAtTurn = true;
                    break;
                }
                if (faceStatus[j] || c.dirtFace || c.publishedBase !== undefined) break;
                const turnRow = SOUTH_DIRT_TURN_ROWS.get(c.placedId);
                const facesBank = c.southWall && (c.southRow===expected || turnRow===row);
                const corner = c.mixedSouthCorner && c.flips===Number(d===1) && turnRow===row;
                if ((!facesBank && !corner) || (pinAt(j) ?? h)!==h) break;
                strip.push(j);
                if (corner) {
                    const side = cells[j+d];
                    endsAtTurn = j+d>=start && j+d<end && side.singleWall &&
                        side.planeFacing?.[0]===-d && side.planeFacing[1]===0;
                    break;
                }
            }
            if (!endsAtTurn) continue;
            for (const j of strip) {
                if (!turnRows.has(j)) turnRows.set(j,{depths:new Set(), heights:new Set()});
                turnRows.get(j).depths.add(depth);
                turnRows.get(j).heights.add(h);
            }
        }
    }
    for (const [j, {depths,heights}] of turnRows) {
        if (depths.size===1 && heights.size===1) applyReturn(j,heights.values().next().value);
    }
    // A repeated south bank can end at a pinned stone rim even when its
    // bottom corner is clipped. Fit the straight columns first, then use
    // their verified contour for the neighboring corner or clipped body.
    const repeatedRimFeet = new Map();
    for (let i=9*width;i<cells.length-width;i++) {
        if (cells[i].southRow!==0 || !cells[i+width].dryGround) continue;
        const rim=i-8*width, base=pinAt(rim)-8*DIRT_SLOPE;
        if (!Number.isFinite(base) || SOUTH_DIRT_RIM_TOP.get(cells[rim].placedId)!==cells[rim-width].placedId ||
            cells[rim].flips!==cells[rim-width].flips ||
            ![1,2,3,SOUTH_DIRT_SPLICE,1,2,3].every((row,n)=>cells[i-(n+1)*width].southRow===row)) continue;
        const pins=shoreContactPins(i+width);
        const foot=pinAt(i) ?? repeatedLower(i+width,pins);
        if (foot!==base || [...pins].some(h=>h!==base) ||
            Array.from({length:8},(_,n)=>i-n*width).some((j,n)=>(pinAt(j) ?? base+n*DIRT_SLOPE)!==base+n*DIRT_SLOPE ||
                faceStatus[j]===1 && result.heights[j]!==base+n*DIRT_SLOPE)) continue;
        repeatedRimFeet.set(i,base);
        for (let n=0;n<8;n++) applyReturn(i-n*width,base+n*DIRT_SLOPE);
    }
    for (const [i,base] of repeatedRimFeet) for (const d of [-1,1]) {
        for (let j=i+d; Math.floor(j/width)===Math.floor(i/width) && !repeatedRimFeet.has(j); j+=d) {
            const body=j-width,h=base+DIRT_SLOPE, foot=cells[j];
            const corner=foot.cornerFacing?.[0]===-d && foot.cornerFacing[1]===1 && SOUTH_DIRT_TURN_ROWS.get(foot.placedId)===0;
            if (corner ? !cells[body].southWall || cells[body].flips!==foot.flips || SOUTH_DIRT_TURN_ROWS.get(cells[body].placedId)!==1 :
                foot.southRow!==0 || cells[body].southRow!==1) break;
            if (cells[j-2*width].southRow!==2 || cells[j-3*width].southRow!==3 ||
                cells[j-4*width].southRow!==SOUTH_DIRT_SPLICE || (pinAt(j) ?? base)!==base || (pinAt(body) ?? h)!==h) break;
            if (!corner) {
                const lower=j+width,pins=shoreContactPins(lower);
                if (!cells[lower].dryGround || [...pins].some(v=>v!==base) || (pinAt(j) ?? repeatedLower(lower,pins))!==base) break;
            }
            applyReturn(body,h);
            if (corner) break;
        }
    }
    function repeatedLower(lower,pins) {
        // The paired stair's terminal tread meets this floor strip. The
        // higher pinned treads/rails belong to the stair, not the bank.
        const x=lower%width;
        for (const d of [-1,1]) for (let distance=0; distance<=1; distance++) {
            const edge=lower+d*distance;
            if (x+d*(distance+3)<0 || x+d*(distance+3)>=width || !cells[edge].dryGround) continue;
            const rail=edge+d, tread=rail+2*d, end=tread+width, h=pinAt(end);
            if (cells[rail].placedId==='v1:4bpp:88cd234aa3f911b7' &&
                cells[rail+width]?.placedId==='v1:4bpp:667969c5c22fa87d' &&
                cells[tread].stoneStair && cells[end]?.stoneStair && h!==undefined &&
                [...pins].every(pin=>pin===h)) return h;
        }
        if (pins.size) return pins.size===1 ? pins.values().next().value : undefined;
        if (drySideGround?.assigned[lower] && !drySideGround.conflicts[lower]) return drySideGround.heights[lower];
        const component=dryFootGroup(lower).pins;
        if (component.size===1) return component.values().next().value;
    }
    // The two halves of the same stone rim share a placement base. Verify
    // the stack against its pinned lower half and the fitted body below it.
    const fittedRimTops = new Set();
    // Apply the exact crest contacts without launching a new floor walk:
    // the stone rim does not establish the level of the surrounding terrain.
    const fitRimLand = (j,h) => {
        if (cells[j]?.dryGround && !cells[j].dirtFace && pinAt(j)===undefined) applyFit(j,h);
    };
    for (let i=width; i<cells.length-width; i++) {
        const rim = cells[i], top = cells[i-width], body = i+width;
        const h = pinAt(i);
        if (h===undefined || !rim.obstacle || !top.obstacle || rim.flips>1 || top.flips!==rim.flips ||
            SOUTH_DIRT_RIM_TOP.get(rim.placedId)!==top.placedId || faceStatus[body]!==1) continue;
        const depth = cells[body].repeatedSouthDepth ?? turnRows.get(body)?.depths.values().next().value;
        if (depth%4!==3 ||
            result.heights[body]+DIRT_SLOPE!==h || (pinAt(i-width) ?? h)!==h) continue;
        if (pinAt(i-width)===undefined) applyFit(i-width,h);
        fittedRimTops.add(i-width);
        fitRimLand(i-2*width,h);
    }
    // An exposed crest between rim pieces supports the adjoining floor trim
    // at the same height. Restrict the join to the lip and its next floor tile.
    for (let i=2*width; i<cells.length-width; i++) {
        const lip = i-width, h = pinAt(i), x = i%width;
        if (h===undefined || cells[i].southRow!==4 || cells[i+width].shoreUpper!==i ||
            faceStatus[i+width]!==1 || cells[lip].placedId!==SOUTH_SHORE_LAND || !cells[lip].dryGround ||
            ![-1,1].some(d => x+d>=0 && x+d<width && fittedRimTops.has(lip+d) && result.heights[lip+d]===h)) continue;
        fitRimLand(lip,h);
        if ((pinAt(lip) ?? h)===h && cells[i-2*width].placedId===DRY_NORTH_DIAGONAL.plainLower) {
            fitRimLand(i-2*width,h);
        }
    }
    // A shoreline's side-to-diagonal turn can replace the side body with a
    // mixed corner. Fit it from the same-foot water contact and the solved
    // diagonal crest, never by stepping between the two wall orientations.
    for (let i=width;i<cells.length-width;i++) {
        const c=cells[i], f=c.flips, x=i%width;
        if (!c.mixedSouthCorner || f>1 || faceStatus[i]===1) continue;
        const d=f ? 1 : -1, foot=i-d, water=foot-d, cap=i+d;
        if (x-2*d<0 || x-2*d>=width || x+d<0 || x+d>=width ||
            cells[foot]?.placedId!==EAST_BANK_FOOT || !cells[foot].eastWall || cells[foot].flips!==(f|2) ||
            cells[water]?.placedId!==EAST_BANK_WATER || !cells[water].water || cells[water].flips!==(f|2) ||
            !sameSolvedSide(foot-width,d,f) || cells[cap]?.placedId!==DIAGONAL_SHORE_CAP[f] ||
            cells[cap].flips!==0 || faceStatus[cap]!==1 || cells[cap].shoreRise===undefined) continue;
        const waterPins=shoreContactPins(water);
        const base=waterPins.size===1 ? waterPins.values().next().value :
            !waterPins.size && ground.assigned[water] && !ground.conflicts[water] ? ground.heights[water] : undefined;
        const middle=base+16;
        if (base===undefined || result.heights[cap]!==base+32 || (pinAt(i) ?? middle)!==middle ||
            (pinAt(foot) ?? base)!==base) continue;
        applyReturn(i,middle);
    }
    function sameSolvedSide(foot,d,f) {
        const body=foot+d,crest=foot+2*d;
        return faceStatus[foot]===1 && cells[foot]?.placedId===EAST_BANK_FOOT && cells[foot].flips===f &&
            cells[body]?.eastWall && cells[body].flips===(f?1:0) && EAST_BANK_BODY[0].has(cells[body].placedId) &&
            cells[crest]?.placedId===(f?WEST_BANK_CREST:EAST_BANK_CREST) && cells[crest].flips===0 && faceStatus[crest]===1;
    }
    // The mixed join, its terminal side foot, and the diagonal splice
    // each occupy one slot on the verified southwest face. Match each
    // assembly, then project only that slot (not the adjoining side wall).
    const onExtendedShore = (j,id) => fittedExtendedShore.has(j) && cells[j].flips===1 && cells[j].placedId===id;
    const [,oddBody,oddEnd] = DIAGONAL_SHORE_BODY[1];
    const evenEnd = 'v1:4bpp:6e70b4203c061340', oddSplice = 'v1:4bpp:61c85815dc57111b';
    for (const donor of fittedExtendedShore) {
        const x = donor%width;
        if (x>0 && onExtendedShore(donor,evenEnd) && onExtendedShore(donor-1+width,oddBody)) {
            const j=donor-1, c=cells[j], h=result.heights[donor]-DIRT_SLOPE;
            if (c.mixedSouthCorner && c.flips===1 && c.placedId===DIAGONAL_SHORE_TURN && (pinAt(j) ?? h)===h)
                applyReturn(j,h);
        }
        if (x>0 && x+2<width && onExtendedShore(donor,oddBody) && onExtendedShore(donor+1,oddEnd) &&
            onExtendedShore(donor+2,oddSplice) && onExtendedShore(donor-1+width,evenEnd)) {
            const j=donor-1, c=cells[j], h=result.heights[donor]-DIRT_SLOPE;
            if (c.eastWall && c.flips===1 && c.placedId===DRY_SIDE_FOOT[0] && (pinAt(j) ?? h)===h)
                applyReturn(j,h);
        }
        if (x+2<width && onExtendedShore(donor,DIAGONAL_SHORE_BODY[0][1]) &&
            onExtendedShore(donor+1-width,oddSplice)) {
            const j=donor+1, c=cells[j], side=cells[j+1], h=result.heights[donor]+DIRT_SLOPE;
            if (c.placedId===DIAGONAL_SIDE_SPLICE && c.flips===1 && c.facing?.[0]===-1 && c.facing[1]===1 &&
                side.eastWall && side.flips===1 && EAST_BANK_BODY[1].has(side.placedId) && (pinAt(j) ?? h)===h)
                applyReturn(j,h);
        }
    }
    fitDrySideEnds(width,cells,faceStatus,result.heights,anchor,referenceHeight,applyReturn);
    // Broad dry ridges may have no distinct crest artwork. Alternating
    // cross-sections identify the side face; its own dry floor sets the toe.
    const sidePrefix = i => {
        const c=cells[i], p=DRY_SIDE_FOOT.indexOf(c?.placedId);
        return p>=0 && c.eastWall && c.flips===1 && i%width+1<width &&
            cells[i+1].eastWall && cells[i+1].flips===1 && EAST_BANK_BODY[p].has(cells[i+1].placedId) ? p : -1;
    };
    const dryBase = k => {
        if (!cells[k]?.dryGround) return undefined;
        const pins=shoreContactPins(k);
        return pins.size===1 ? pins.values().next().value : !pins.size && drySideGround?.assigned[k] &&
            !drySideGround.conflicts[k] ? drySideGround.heights[k] : undefined;
    };
    // A statue can also cover the inner edge of the adjoining side wall.
    // Verify its two-row phase against the exposed, pinned side crest, then
    // use the exact pins along that crest. Any independent evidence on
    // the lower floor must agree with the two-step side profile.
    for (const base of statueStarts) {
        if (base%width<3) continue;
        const end=base-2, h=pinAt(base), lower=h-32;
        if (![4,5].every(n=>{
            const j=end-n*width, crest=cells[j+2], phase=sidePrefix(j);
            return phase>=0 && crest?.placedId===WEST_BANK_CREST && crest.flips===2*phase && pinAt(j+2)===h;
        })) continue;
        for (let n=0;n<4;n++) {
            const j=end-n*width, footContact=j-1;
            if (sidePrefix(j)<0 || !cells[footContact]?.dryGround || !cells[j+2].obstacle || pinAt(j+2)!==h ||
                drySideGround.conflicts[footContact] || [...shoreContactPins(footContact)].some(value=>value!==lower) ||
                (dryBase(footContact) ?? lower)!==lower ||
                (pinAt(j) ?? lower)!==lower || (pinAt(j+1) ?? lower+16)!==lower+16) continue;
            applyReturn(j,lower);
            applyReturn(j+1,lower+16);
        }
    }
    // A freestanding outdoor mound can have a two-row north face clipped by
    // mirrored diagonal returns, with its side crests against object artwork
    // rather than inland floor. Use only the common wall-free outer floor;
    // require both complete returns and the two-step side profile.
    const independentFloor = k => {
        if (!cells[k]?.dryGround) return undefined;
        const local=shoreContactPins(k);
        if (local.size) return local.size===1 ? local.values().next().value : undefined;
        const component=dryFootGroup(k);
        if (component.pins.size) return component.pins.size===1 ? component.pins.values().next().value : undefined;
        return ground.assigned[k] && !ground.conflicts[k] ? ground.heights[k] : undefined;
    };
    for (let i=width;i<cells.length-3*width;i++) {
        const x=i%width, start=cells[i];
        if (x<2 || !DRY_NORTH_FOOT.has(start.placedId) || !start.northWall || start.flips>1 ||
            cells[i-1]?.placedId!=='v1:4bpp:413d14c7a8246310' || cells[i-1].flips!==1) continue;
        let end=i;
        while (end%width<width-2 && DRY_NORTH_FOOT.has(cells[end]?.placedId) &&
            cells[end].northWall && cells[end].flips<=1) end++;
        const span=end-i;
        if (span<2 || cells[end]?.placedId!=='v1:4bpp:413d14c7a8246310' || cells[end].flips!==0) continue;
        const same=(j,id,flip)=>cells[j]?.placedId===id && cells[j].flips===flip && cells[j].resolved;
        const foot='v1:4bpp:413d14c7a8246310',toe=DRY_NORTH_DIAGONAL.spliceFoot;
        if (!same(i-2+width,foot,1) || !same(end+1+width,foot,0) ||
            !same(i-3+2*width,toe,1) || !same(end+2+2*width,toe,0) ||
            !same(i-2+2*width,'v1:4bpp:0b1ce67e241f42cf',1) ||
            !same(end+1+2*width,'v1:4bpp:0b1ce67e241f42cf',0)) continue;
        if (!Array.from({length:span-2},(_,n)=>i+1+n).every(j=>cells[j+width]?.northRow===3)) continue;
        const sideY=i+3*width, left=sideY-3, right=end+2+3*width;
        const pairedSides=[];
        for (let row=0;row<cells.length/width-Math.floor(sideY/width);row++) {
            const l=left+row*width,r=right+row*width,p=DRY_SIDE_FOOT.indexOf(cells[l]?.placedId);
            if (p<0 || !cells[l].eastWall || cells[l].flips!==1 || cells[r]?.placedId!==cells[l].placedId ||
                !cells[r].eastWall || cells[r].flips!==0 || !cells[l+1]?.eastWall || cells[l+1].flips!==1 ||
                !EAST_BANK_BODY[p].has(cells[l+1].placedId) || !cells[r-1]?.eastWall || cells[r-1].flips!==0 ||
                !EAST_BANK_BODY[p].has(cells[r-1].placedId) || !isCellCrest(l+2,WEST_BANK_CREST,2*p) ||
                !isCellCrest(r-2,EAST_BANK_CREST,2*p)) break;
            pairedSides.push([l,r]);
        }
        const completeSideRows=pairedSides.slice();
        // The lower two rows turn into the established south-return artwork.
        // Only extend the toes: the corner and diagonal belong to their own
        // already fitted face and are never used as height donors.
        const turnRow=pairedSides.length;
        if (turnRow>=2) for (let n=0;n<2;n++) {
            const row=turnRow+n,l=left+row*width,r=right+row*width,p=DRY_SIDE_FOOT.indexOf(cells[l]?.placedId);
            const endId=n===0?'v1:4bpp:0864d183c817164c':'v1:4bpp:64daa9c9f0e46711';
            if (p<0 || !cells[l].eastWall || cells[l].flips!==1 || cells[r]?.placedId!==cells[l].placedId ||
                !cells[r].eastWall || cells[r].flips!==0 || !same(l+1,endId,1) || !same(r-1,endId,0)) break;
            pairedSides.push([l,r]);
        }
        function isCellCrest(j,id,flip) {
            return cells[j]?.placedId===id && cells[j].flips===flip && cells[j].singleWall;
        }
        if (pairedSides.length<2) continue;
        const targets=[...Array.from({length:span},(_,n)=>i+n),i-1,end,i-2+width,end+1+width,
            i-3+2*width,end+2+2*width,...pairedSides.flat()];
        const contacts=[...Array.from({length:span+2},(_,n)=>i-1+n-width),i-2,i+span+1,
            i-3+width,end+2+width,i-4+2*width,end+3+2*width,
            ...pairedSides.flatMap(([l,r])=>[l-1,r+1])];
        const values=contacts.map(independentFloor);
        if (values.some(v=>v===undefined || v!==values[0])) continue;
        const base=values[0];
        // The matched cardinal cross-sections have their own 16-unit wall
        // plane. Their inner surfaces do not borrow the north or diagonal
        // wall's height; use the same independently established foot datum.
        const profile=[...targets.map(j=>[j,base]),...completeSideRows.flatMap(([l,r])=>
            [[l+1,base+16],[r-1,base+16],[l+2,base+32],[r-2,base+32]])];
        if (profile.some(([j,h])=>(pinAt(j) ?? h)!==h || faceStatus[j]===1 && result.heights[j]!==h)) continue;
        for (const [j,h] of profile) {
            if (anchor[j] || faceStatus[j]===1 || cells[j].publishedBase !== undefined) continue;
            // Project only the independently verified side and foot cells;
            // do not start a traversal into the object or adjoining returns.
            result.heights[j]=h;result.assigned[j]=1;result.conflicts[j]=0;
            for (const field of ['processed','stopReasons','firstArrival','acceptedArrivals','conflictArrivals']) result[field][j]=0;
            faceStatus[j]=1;stats.solvedTiles++;isolatedFeet.set(j,h);
        }
    }
    for (let i=0;i<cells.length;i++) {
        const fit=cells[i].pinnedDrySide;
        if (!fit || !cells[fit.lower]?.dryGround) continue;
        const base=dryBase(fit.lower), crestPin=pinAt(fit.crest);
        if (base===undefined || crestPin!==base+fit.rise) continue;
        const run=[];
        for (let j=i; ; j+=fit.step) {
            const h=base+wallPlaneRise(-fit.step,0,j-i,0);
            run.push([j,h]);
            if (j===fit.crest) break;
        }
        if (run.some(([j,h])=>(pinAt(j) ?? h)!==h || faceStatus[j]===1 && result.heights[j]!==h)) continue;
        for (const [j,h] of run) applyReturn(j,h);
    }
    // At a cropped north-bank return, the last straight foot can touch an
    // explicitly pinned floor while its lower rows are replaced by the
    // diagonal turn. The foot takes only that floor's base; no wall-to-wall
    // height transfer or extrapolation of the unverified body is allowed.
    for (let i=width;i<cells.length-width;i++) {
        const c=cells[i], x=i%width, lower=i-width;
        if (x===0 || x+1>=width || !DRY_NORTH_FOOT.has(c.placedId) || !c.northWall || c.flips>1 ||
            !cells[lower]?.dryGround || pinAt(lower)===undefined || cells[i+width]?.northRow!==2) continue;
        const previous=cells[i-1], next=cells[i+1];
        if (!DRY_NORTH_FOOT.has(previous.placedId) || !previous.northWall || previous.flips>1 ||
            cells[lower-1]?.placedId!==DRY_NORTH_SHELF ||
            pinAt(lower-1)!==pinAt(lower) || !next.singleWall || next.facing?.[0]!==-1 || next.facing[1]!==-1 ||
            ![...DRY_NORTH_DIAGONAL.body,SHORT_NORTH_DIAGONAL[2],SHORT_NORTH_DIAGONAL[3]].includes(next.placedId)) continue;
        const base=pinAt(lower);
        if ((pinAt(i) ?? base)===base) applyReturn(i,base);
    }
    for (let i=0;i<cells.length;i++) {
        const c=cells[i], p=DRY_SIDE_FOOT.indexOf(c.placedId), x=i%width;
        if (p<0 || !c.eastWall || c.flips!==1 || !x || cells[i].dryBank) continue;
        const ridge = [0,-1,1,-2,2,-3,3,-4,4,-5,5].some(n=>{
            const j=i+n*width, phase=sidePrefix(j);
            return phase>=0 && x+4<width && [2,3,4].every(k=>cells[j+k].eastWall &&
                cells[j+k].flips===1 && EAST_BANK_BODY[phase].has(cells[j+k].placedId));
        });
        if (!ridge) continue;
        const contact = j => dryBase(j-1) ?? (j%width>1 && cells[j-1]?.obstacle &&
            ['v1:4bpp:b55462c648dfa445','v1:4bpp:ac442a5e11290261'].includes(cells[j-1].placedId) ? dryBase(j-2) : undefined);
        let base=contact(i);
        if (base===undefined && ['v1:4bpp:13aa5b3e032a0aee','v1:4bpp:b55462c648dfa445'].includes(cells[i-1].placedId))
            base=contact(i+(p===0?2:1)*width);
        if (base===undefined) continue;
        if ((pinAt(i) ?? base)===base) applyReturn(i,base);
    }
    // At a staggered northwest turn the alternating diagonal toes replace
    // the side toes. Use the dry contact on each row, not the wall body.
    const northToe = i => cells[i]?.flips===1 && cells[i].facing?.[0]===-1 && cells[i].facing[1]===-1 &&
        DRY_NORTH_DIAGONAL.foot.has(cells[i].placedId);
    for (let i=0;i<cells.length;i++) {
        const x=i%width;
        if (x<2 || !northToe(i) || ![i-width+1,i+width-1].some(j=>northToe(j) && cells[j].placedId!==cells[i].placedId)) continue;
        if (![1,2,3,4].some(n=>sidePrefix(i-n*(width-1))>=0 || sidePrefix(i+n*(width-1))>=0)) continue;
        const base = dryBase(i-1) ?? (cells[i-1].placedId==='v1:4bpp:ac442a5e11290261' ? dryBase(i-2) : undefined);
        if (base!==undefined && (pinAt(i) ?? base)===base) applyReturn(i,base);
    }
    fitDryNorthReturns(width,cells,faceStatus,result.heights,anchor,referenceHeight,applyReturn);
    // The offset straight cap at a diagonal splice has its own floor edge.
    // Use the adjacent fitted straight cap and plateau, not the diagonal.
    const contactPin = j => cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : undefined);
    for (let i=0; i<cells.length; i++) {
        const donor=cells[i].shortDryStraightDonor;
        if (donor===undefined || faceStatus[i]===1 || faceStatus[donor]!==1 ||
            !cells[donor].dryBank || cells[donor].shoreUpper!==donor+width ||
            cells[donor].shoreUpperRise-cells[donor].shoreRise!==16) continue;
        const cap=result.heights[donor], upper=cap+16, k=i+width;
        if ((contactPin(i) ?? cap)!==cap || (contactPin(k) ?? upper)!==upper) continue;
        applyReturn(i,cap);
        if (traversal) proposeSeed(k,upper);
    }
    for (const group of shoreGroups) if (group.proposals.size === 1) {
        const [value] = group.proposals;
        if (group.pins.size && (group.pins.size !== 1 || !group.pins.has(value))) continue;
        for (const j of group.tiles) {
            if (pairedSidePlateau.has(j)) continue; // Exact opposing crests outrank a regional plateau proposal.
            if (cells[j].dryGround) plateauHeights.set(j,value);
            if (cells[j].authoredHeight === undefined && !anchor[j]) applyFit(j,value);
        }
    }
    for (const [k,values] of dryFootProposals) if (values.size===1 && !cells[k].dirtFace &&
        cells[k].authoredHeight===undefined && !anchor[k] && !plateauHeights.has(k) && !pairedSidePlateau.has(k)) {
        applyFit(k,values.values().next().value);
    }
    // A dry diagonal's exact cap and border can complete the last step of
    // its fitted body even when the upper floor has no independent plateau
    // fit. The shoreline rim artwork also appears on dry faces; accept it
    // only with the same fitted dry body, not from a shoreline tier.
    const dryCapContacts = new Map();
    for (let i=0; i<cells.length; i++) {
        const c=cells[i], x=i%width;
        const mirrored=c.placedId===DIAGONAL_SHORE_CAP[0] && c.flips===1;
        const f=mirrored ? 1 : DIAGONAL_SHORE_CAP.indexOf(c.placedId), d=f ? 1 : -1;
        if (f<0 || (!mirrored && c.flips!==0) || !c.singleWall || c.facing?.[0]!==-d || c.facing[1]!==1 ||
            c.dirtFace || x+d<0 || x+d>=width) continue;
        const borders=[i+d,i-width].filter(k => cells[k]?.dryGround && !cells[k].dirtFace &&
            cells[k].flips===1-f &&
            (cells[k].placedId===DRY_SOUTH_BORDER || cells[k].placedId===DIAGONAL_SHORE_LAND));
        // A matched rim pair can identify a dry cap too. The rim pieces
        // are separate surfaces and do not inherit the cap's height.
        const rimPair=x+2*d>=0 && x+2*d<width &&
            [DIAGONAL_SHORE_LIP,DIAGONAL_SHORE_LIP_OUTER].every((id,k)=>{
                const rim=cells[i+(k+1)*d];
                return rim.placedId===id && rim.obstacle && rim.flips===1-f;
            });
        // At the end of a return, the straight bank can occupy the outer
        // rim slot or abut the cap directly. Its ledge stack verifies the
        // termination; the cap still takes its rise from its own body.
        const ledgedStraight = j => cells[j]?.southRow===4 && cells[j-width]?.obstacle &&
            cells[j-width].placedId===SOUTH_SHORE_LEDGE && cells[j-width].flips===cells[j].flips &&
            cells[j-2*width]?.dryGround && cells[j-2*width].placedId===SOUTH_SHORE_LEDGE_TOP &&
            cells[j-2*width].flips===cells[j].flips;
        const clippedRim = x+2*d>=0 && x+2*d<width && cells[i+d].obstacle &&
            cells[i+d].placedId===DIAGONAL_SHORE_LIP && cells[i+d].flips===1-f && ledgedStraight(i+2*d+width);
        if (!borders.length && !rimPair && !clippedRim && !ledgedStraight(i+d)) continue;
        const donors=[x-d>=0 && x-d<width ? i-d : -1,i+width].filter(j =>
            faceStatus[j]===1 && cells[j].fitFacing?.[0]===-d && cells[j].fitFacing[1]===1);
        const values=new Set(donors.filter(j => cells[j].shoreRise===undefined && cells[j].flips===f &&
            DIAGONAL_SHORE_BODY.some(phase => phase[2]===cells[j].placedId)).map(j => result.heights[j]+
                wallPlaneRise(-d,1,x-j%width,Math.floor(i/width)-Math.floor(j/width))));
        // Keep the existing plateau-backed rule for other verified body art.
        for (const k of borders) {
            const h=plateauHeights.get(k);
            if (cells[k].placedId===DRY_SOUTH_BORDER && h!==undefined &&
                donors.some(j => result.heights[j]+DIRT_SLOPE===h)) values.add(h);
        }
        if (values.size!==1) continue;
        const [h]=values;
        if ((contactPin(i) ?? h)!==h || borders.some(k => (contactPin(k) ?? h)!==h ||
            (plateauHeights.get(k) ?? h)!==h)) continue;
        dryCapContacts.set(i,{borders,h});
    }
    // Collect shared floor evidence before committing any cap or walk seed.
    const borderProposals=new Map();
    for (const {borders,h} of dryCapContacts.values()) for (const k of borders) {
        if (!borderProposals.has(k)) {
            const values=new Set([
                ...(shoreCrestProposals.get(k) ?? []), ...(dryFootProposals.get(k) ?? []), ...(traversal?.proposals.get(k) ?? []),
            ]);
            const d=cells[k].flips ? 1 : -1, x=k%width, j=k+d;
            if (cells[k].placedId===DIAGONAL_SHORE_LAND && x+d>=0 && x+d<width &&
                cells[j].southCrest && faceStatus[j]===1) values.add(result.heights[j]);
            borderProposals.set(k,values);
        }
        borderProposals.get(k).add(h);
    }
    for (const [i,{borders,h}] of dryCapContacts) {
        if (borders.some(k => borderProposals.get(k).size!==1)) continue;
        applyReturn(i,h);
        for (const k of borders) {
            shoreCrestProposals.set(k,borderProposals.get(k));
            if (traversal) proposeSeed(k,h);
        }
    }
    // Fit only the verified crest contact or rim, not its floor component.
    // Combine evidence where both rules recognize the same placement.
    for (let i=0; i<cells.length; i++) {
        const c=cells[i];
        if (!c.dryGround || c.dirtFace || c.authoredHeight!==undefined || anchor[i]) continue;
        const values = new Set(shoreCrestProposals.get(i));
        const f = c.flips, d = f ? 1 : -1, x = i%width;
        const inRow = dx => x+dx>=0 && x+dx<width;
        const addStraight = j => {
            if (cells[j]?.southCrest && faceStatus[j]===1) values.add(result.heights[j]);
        };
        if (c.placedId===SOUTH_SHORE_LAND && f===0) {
            addStraight(i+width);
        } else if (c.placedId===DIAGONAL_SHORE_LAND && f<=1 && inRow(d)) {
            // At a turn the dry straight crest can occupy the slot that
            // normally contains a diagonal cap.
            addStraight(i+d);
            const cap = i+d, capCell = cells[cap];
            if (capCell.placedId===DIAGONAL_SHORE_CAP[1-f] && capCell.flips===0 && capCell.singleWall &&
                capCell.facing?.[0]===d && capCell.facing[1]===1) {
                for (const j of [inRow(2*d) ? cap+d : -1,cap+width]) {
                    const body=cells[j];
                    if (faceStatus[j]!==1 || body.fitFacing?.[0]!==d || body.fitFacing[1]!==1 ||
                        body.shoreRise!==undefined || body.flips!==1-f ||
                        !DIAGONAL_SHORE_BODY.some(phase => phase[2]===body.placedId)) continue;
                    values.add(result.heights[j]+DIRT_SLOPE);
                }
                if (faceStatus[cap]===1 && capCell.shoreRise===undefined) values.add(result.heights[cap]);
            }
        }
        if (!values.size) continue;
        if (plateauHeights.has(i)) values.add(plateauHeights.get(i));
        for (const h of dryFootProposals.get(i) ?? []) values.add(h);
        if (values.size===1) {
            const [h] = values;
            applyFit(i,h);
            if (traversal && ledgeFloorContacts.has(i)) proposeSeed(i,h);
        }
    }
    // The inset lip can appear as a paired diagonal shelf at the plateau's
    // border even where the wall cross-section itself is interrupted. Use
    // the directly adjoining floor, not the unverified wall on its far side.
    for (const [k,h] of plateauHeights) {
        if (cells[k].placedId!==DRY_PLATEAU_BORDER || cells[k].flips!==0) continue;
        for (const step of [1,-width]) {
            if (step===1 && k%width+2>=width) continue;
            const pair = [k+step,k+2*step];
            if (!pair.every((j,n) => cells[j]?.obstacle && cells[j].flips===1 &&
                cells[j].placedId===DRY_NORTH_DIAGONAL_SHELVES[1-n] &&
                (cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : h))===h &&
                [...(shelfProposals.get(j) ?? [])].every(value => value===h))) continue;
            pair.forEach(j => applyFit(j,h));
        }
    }
    // Reconstruct the end columns of a straight north bank only when the
    // shelf stack and the neighboring complete column identify the same tier.
    for (let i=0; i<cells.length; i++) {
        if (faceStatus[i]===1 || cells[i].northRow!==3 || !cells[i+width]?.obstacle ||
            cells[i+width].northRow!==4 || cells[i+2*width]?.placedId!==DRY_NORTH_INLAND_SHELF) continue;
        const k=i+3*width, upper=plateauHeights.get(k);
        if (upper===undefined || ![-1,1].some(d => i%width+d>=0 && i%width+d<width &&
            cells[i+d].northRow===3 && faceStatus[i+d]===1 && result.heights[i+d]===upper-16)) continue;
        if ([[i,upper-16],[i+width,upper],[i+2*width,upper]].some(([j,h]) =>
            (cells[j].authoredHeight ?? (anchor[j] ? referenceHeight : h))!==h)) continue;
        applyFit(i,upper-16);
        faceStatus[i]=1;
        stats.solvedTiles++;
        applyFit(i+width,upper);
        applyFit(i+2*width,upper);
    }
    fitCardinalTurns(width,cells,faceStatus,result.heights,pinAt,applyReturn);
    for (const {profile,contacts} of pillars) {
        const datums = new Set();
        for (const j of contacts) {
            const local=shoreContactPins(j);
            if (local.size) for (const h of local) datums.add(h);
            else if (drySideGround?.assigned[j] && !drySideGround.conflicts[j]) datums.add(drySideGround.heights[j]);
        }
        for (const [j,rise] of profile) if (pinAt(j)!==undefined) datums.add(pinAt(j)-rise);
        const [base]=datums;
        if (datums.size!==1) {
            for (const j of profile.keys()) faceStatus[j]=datums.size>1 ? 3 : 2;
            continue;
        }
        if (traversal) for (const j of contacts) proposeSeed(j,base);
        for (const [j,rise] of profile) {
            applyReturn(j,base+rise);
            isolatedFeet.set(j,base+rise);
        }
    }
    return {faceStatus, stats, isolatedFeet};

    function applyFit(j, value) {
        if (cells[j].publishedBase !== undefined) return;
        if (traversal) traversal.heights[j] = value;
        result.heights[j] = value;
        result.assigned[j] = 1;
        result.conflicts[j] = 0;
        // A fitted height is not an arrival of the directional walk.
        for (const field of ['processed','stopReasons','firstArrival','acceptedArrivals','conflictArrivals'])
            result[field][j] = 0;
    }

    function proposeSeed(j,value) {
        const c = cells[j];
        if (!(c?.dryGround || c?.water) || !Number.isFinite(value)) return;
        if (!traversal.proposals.has(j)) traversal.proposals.set(j,new Set());
        traversal.proposals.get(j).add(value);
    }
}

function calculateHeights(input, progress = () => {}) {
    if (!['light', 'dark'].includes(input.world)) throw Error('Invalid world');
    const algorithm = input.algorithm ?? CURRENT_ALGORITHM;
    const traverseFits = algorithm === TRAVERSED_FACE_ALGORITHM;
    const fitFaces = traverseFits || algorithm === FACE_ALGORITHM;
    if (algorithm !== CURRENT_ALGORITHM && !fitFaces) throw Error('Invalid height algorithm');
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
    const rampRows = new Map();
    if (fitFaces && input.world === 'light') for (const row of input.northWallRamps ?? []) {
        const [x,y,,,base,rise,control] = row;
        if (Number.isInteger(x) && Number.isInteger(y) && Number.isInteger(base) &&
            Number.isInteger(control) && [-16,0,64].includes(rise)) rampRows.set(`${x}:${y}`,row);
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
        const flips = grid.getUint8(offset + 7);
        const normal = a?.normals?.length === 1 ? a.normals[0] : undefined;
        const south = normal === (flips & 2 ? 'north' : 'south');
        // Placed cardinal doorway slopes follow the overworld wall plane,
        // not legacy per-artwork weights. North keeps its existing rule.
        const doorwayRise = a?.role === 'doorway' && !a.context_dependent &&
            (south ? wallPlaneRise(0,1,0,-1) : ['east','west'].includes(normal) ? wallPlaneRise(1,0,-1,0) : undefined);
        const weight = doorwayRise || (tile?.weight ?? 8) * deltaScale;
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
        const northRow = fitFaces ? NORTH_BANK_ROW.get(tile?.placedId) : undefined;
        const water = a?.role === 'floor' && a.water && !a.context_dependent;
        const northBankRole = northRow === 0 ? water && !!(flips & 2) : !(flips & 2) && !a?.context_dependent &&
            (northRow === 4 ? (a?.role === 'floor' && !a.water) || a?.role === 'obstacle' :
                a?.role === 'wall' && a.normals?.length === 1 && a.normals[0] === 'north');
        const planeFacing = wall && !a.context_dependent && normal ? facing ?? ({north:[0,-1],south:[0,1],east:[1,0],west:[-1,0]})[normal]?.map(
            (component,axis)=>component*(flips & (1<<axis)?-1:1)) : undefined;
        const horizontalCornerNormal = a?.normals?.find(n => n === 'east' || n === 'west');
        const verticalCornerNormal = a?.normals?.find(n => n === 'north' || n === 'south');
        const cardinalCorner = fitFaces && a?.role === 'wall_corner' && !a.context_dependent && a.normals?.length === 2 &&
            !!horizontalCornerNormal && !!verticalCornerNormal;
        const cornerFacing = cardinalCorner ? [
            (horizontalCornerNormal === 'east' ? 1 : -1)*(flips & 1 ? -1 : 1),
            (verticalCornerNormal === 'south' ? 1 : -1)*(flips & 2 ? -1 : 1),
        ] : undefined;
        const key = `${x+x0}:${y+y0}`;
        const candidate = rampRows.get(key);
        const northWall = singleWall && normal === 'north' && !(flips & 2);
        const dryGround = a?.role === 'floor' && !a.water && !a.context_dependent;
        const northRamp = candidate && candidate[2] === tile?.placedId && candidate[3] === flips &&
            (candidate[5] === -16 || (authoredHeights.get(key) ?? null) === candidate[7]) &&
            (northWall || candidate[5] === 0 && (dryGround || water)) ? candidate : undefined;
        cells.push({north: north[i], east: east[i], facing, planeFacing, weight,
            northRamp, publishedBase:northRamp && northRamp[5] !== -16 ? northRamp[4]/3 : undefined,
            genericPreview:fitFaces,
            southDoorway:a?.role === 'doorway' && !a.context_dependent && a.normals?.length === 1 && a.normals[0] === 'south',
            placedId:tile?.placedId, flips, singleWall, southWall, obstacle:a?.role === 'obstacle',
            eastWall:singleWall && a.normals[0] === 'east',
            westWall:singleWall && a.normals[0] === 'west',
            northWall,
            cardinalCorner, cornerFacing,
            mixedSouthCorner:a?.role === 'wall_corner' && !a.context_dependent &&
                a.normals?.length === 2 && a.normals.includes('south') && a.normals.includes('east'),
            tileId:grid.getUint32(offset,true),diagonal:isDiagonal(a),
            straightAxes, wall, authoredHeight: authoredHeights.get(`${x+x0}:${y+y0}`),
            fitFacing:facing, southRow: fitFaces && southWall ?
                SOUTH_DIRT_ROW.get(tile.placedId) : undefined,
            dirtFoot, dirtFace: fitFaces && a?.role === 'wall' &&
                a.normals?.[0] === 'south_east' && !!facing && !a.context_dependent &&
                (dirtFoot || DIRT_RAMP.has(tile.placedId) || (flips === 0 && SE_DIRT_END.has(tile.placedId))),
            northRow: northBankRole ? northRow : undefined, water,
            dryGround, contextualFloor:a?.role === 'floor' && !!a.context_dependent && !a.water,
            resolved: !!tile && knownRole && (!wall || !!knownNormals && (!isDiagonal(a) || !!facing))});
        if (preset ? x + x0 < 256 && y + y0 >= 492 && tile?.sand : x + x0 === ref.x && y + y0 === ref.y) {
            anchor[i] = 1; anchors++;
        }
    }
    if (fitFaces) for (let i=0; i<cells.length; i++) {
        // Verify the paired tread art and both rails on this row. The left
        // tread is also used in other assemblies; its ID alone is not enough.
        const x=i%width;
        if (x<2 || x+3>=width || !STONE_STAIR_TREADS.every((id,n)=>
            cells[i+n].dryGround && cells[i+n].placedId===id && cells[i+n].flips===0) ||
            ![-2,-1,2,3].every(d=>cells[i+d].obstacle && STONE_STAIR_RAILS.has(cells[i+d].placedId))) continue;
        for (const tread of [cells[i],cells[i+1]]) {
            tread.stoneStair=true;
            tread.dryGround=false;
        }
    }
    if (fitFaces) linkNorthRampEdges(cells,width);
    if (rampRows.size) linkShortNorthRampEnds(cells,width);
    if (fitFaces) linkNorthStoneRims(cells,width);
    const pillars = fitFaces ? identifyDirtPillars(cells,width) : [];
    progress('Propagating directional wavefront with diagonal wall crossings (no interpolation)…');
    const referenceHeight = preset ? 0 : ref.height;
    let result = diagonalWalk(width, height, cells, anchor, referenceHeight);
    function fillWalls(walk) {
        const adjacent={filled:new Uint8Array(cells.length),rejected:new Uint8Array(cells.length),count:0,conflictCount:0,passes:0};
        for(let pass=1;pass<=4;pass++){
            progress(`Nearby same-ID wall fill, pass ${pass}/4…`);
            const round=fillAdjacentWallHeights(width,height,cells,walk);
            adjacent.passes=pass;adjacent.count+=round.count;
            for(let i=0;i<cells.length;i++){
                adjacent.filled[i]|=round.filled[i];
                adjacent.rejected[i]=walk.assigned[i]?0:round.rejected[i];
            }
            if(!round.count)break;
        }
        return adjacent;
    }
    let adjacent = traverseFits ? null : fillWalls(result);
    let faceFit, fittedWalk;
    if (fitFaces) {
        progress('Preview: fitting dirt-wall faces to lower ground contacts…');
        const traversal = traverseFits ? {heights:new Float64Array(cells.length).fill(NaN), proposals:new Map()} : undefined;
        faceFit = fitGroundAnchoredFaces(width,height,cells,anchor,referenceHeight,result,traversal,x0,pillars);
        if (traversal) {
            const seeds = new Map();
            let conflictingContacts = 0;
            for (const [i,values] of traversal.proposals) {
                const [value] = values;
                const fixed = cells[i].publishedBase ?? cells[i].authoredHeight ?? (anchor[i] ? referenceHeight : traversal.heights[i]);
                if (values.size !== 1 || Number.isFinite(fixed) && Math.abs(fixed-value) > 1e-9) {
                    conflictingContacts++;
                    continue;
                }
                traversal.heights[i] = value;
                seeds.set(i,value);
            }
            progress('Preview: traversing from verified wall contacts…');
            result = diagonalWalk(width,height,cells,anchor,referenceHeight,{heights:traversal.heights,seeds});
            for (let i=0; i<cells.length; i++) if (Number.isFinite(traversal.heights[i])) {
                result.heights[i] = cells[i].publishedBase ?? cells[i].authoredHeight ?? (anchor[i] ? referenceHeight : traversal.heights[i]);
                result.assigned[i] = 1;
            }
            adjacent = fillWalls(result);
            for (const [i,h] of faceFit.isolatedFeet) {
                result.heights[i]=h;result.assigned[i]=1;result.conflicts[i]=0;
                for (const field of ['processed','stopReasons','firstArrival','acceptedArrivals','conflictArrivals']) result[field][i]=0;
            }
            fittedWalk = {contacts:seeds.size, conflictingContacts};
        }
        // Keep existing tread pins visible without using them as flat seeds.
        for (let i=0; i<cells.length; i++) if ((cells[i].stoneStair || cells[i].dirtPillar) && cells[i].authoredHeight!==undefined) {
            result.heights[i]=cells[i].authoredHeight;
            result.assigned[i]=1;
        }
        // Clipped ramp rows can lack a legal arrival. Their guarded bases
        // are still known, but do not launch an extra traversal from them.
        for (let i = 0; i < cells.length; i++) if (!result.assigned[i] && cells[i].publishedBase !== undefined) {
            result.heights[i] = cells[i].publishedBase;
            result.assigned[i] = 1;
        }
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
         stats: {version: HEIGHT_VERSION, algorithm, faceFit:faceFit?.stats, fittedWalk, world: input.world,
        mode: input.mode, x0, y0, width, height,
        min, max, anchors, seededColumns: result.seededColumns, expandedStates: result.expandedStates,
        computed, missing: width * height - computed, conflictCount, stops: result.stops, agreeingArrivals: result.agreeingArrivals,
        authoredArrivals: result.authoredArrivals, authoredResets: result.authoredResets,
        adjacentWallFills:adjacent.count,adjacentWallConflictCount:adjacent.conflictCount,
        adjacentWallPasses:adjacent.passes,
        unknownRoles, missingSources, missingFacings, contextDependent, validatedGeometry: false}};
}

if (typeof module !== 'undefined') module.exports = {heightDeltas, isDiagonal, crossingFacing, eastwardSteps, westwardSteps, traversalDelta, groundAnchoredDelta, diagonalWalk, filterContributions, anchoredWalk, calculateHeights, SAND_HASHES, ARRIVAL_OFFSETS};
if (typeof module !== 'undefined') module.exports.fillAdjacentWallHeights=fillAdjacentWallHeights;
if (typeof module !== 'undefined') module.exports.wallPlaneRise=wallPlaneRise;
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
