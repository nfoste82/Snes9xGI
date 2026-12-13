import fs from 'node:fs';
import vm from 'node:vm';
import {spawnSync} from 'node:child_process';
import assert from 'node:assert/strict';
const [native]=process.argv.slice(2);
const context=vm.createContext({});
vm.runInContext(fs.readFileSync(new URL('../tools/ALttP/alttp_normal_picker.js',import.meta.url),'utf8'),context);
const picker=vm.runInContext('RoomNormalMath',context);
const cases=[
    ['t',.3,.4,.8660254,0,.09,0,0,0],['t',.3,.4,.99,0,.2,0,0,1],
    ['t',.3,.4,-1,0,-.2,0,0,1],['t',0,0,1,0,-.3,0,0,0],
    ['a',.35,.4,0,.8,.7,1,0,0],['a',.35,.4,0,.8,-.7,0,1,1],
    ['a',.35,.4,0,.8,-.7,1,1,1],['a',.35,.4,0,0,0,1,0,0],
    ['e',0,0,1,0,0,0,0,0],['e',.5,-.5,-.7,0,0,0,0,0]
];
const out=spawnSync(native,[],{input:cases.map(c=>c.join(' ')).join('\n'),encoding:'utf8'});
assert.equal(out.status,0,out.stderr);
out.stdout.trim().split('\n').forEach((line,i)=>{
    const [op,x,y,z,dx,dy,lx,ly,back]=cases[i], f=Math.fround;
    const got=op==='t'?picker.tilt([x,y],[x,y,z],dy,back):op==='a'?picker.axisLock([x,y,z],dx,dy,lx,ly,back):[x,y,z].map(f);
    const oracle=line.trim().split(/ +/).map(Number);
    assert(got.every((n,k)=>Math.abs(n-oracle[k])<2e-7),JSON.stringify({i,got,oracle}));
    assert.deepEqual(Array.from(picker.encode(got)),oracle.slice(3));
});
const initial=[13,201,98];
for(let flip=0;flip<4;flip++){
    const expected=[flip&1?242:13,flip&2?54:201,98];
    assert.deepEqual(Array.from(picker.orient(initial,flip<<14,false)),expected);
    assert.deepEqual(Array.from(picker.orient(expected,flip<<14,false)),initial);
    assert.deepEqual(Array.from(picker.orient(initial,flip<<14,true)),initial);
}
assert.equal(picker.encode([0,0,0]),null);
assert.equal(picker.encode([1,NaN,0]),null);
console.log('Native tilt/axis lock, pole azimuth, back hemisphere, byte encoding, all H/V vector transforms: PASS');
