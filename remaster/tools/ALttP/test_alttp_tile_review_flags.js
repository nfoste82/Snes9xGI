const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

async function test() {
    const elements = new Map(), requests = [];
    const element = id => {
        if (!elements.has(id)) elements.set(id, {showModal(){this.open = true;}, close(){this.open = false;}, focus(){}});
        return elements.get(id);
    };
    let fail = false, confirmClear = false, confirmations = [];
    const context = vm.createContext({document: {getElementById: element},
        window: {confirm(message){confirmations.push(message); return confirmClear;}}, openingProfile: false,
        worldActive: false, worldName: 'light', worldSelection: new Map(),
        meta: {profile_path: '/fixture.toml'}, renderGrid(){},
        select(id, cell, keep){
            if (!keep) vm.runInContext(`gridReviewSelection.clear(); gridReviewSelection.add(${JSON.stringify(id)});`, context);
        },
        async fetch(url, options){
            assert.equal(options.method, 'POST');
            requests.push(JSON.parse(options.body));
            if (url === '/api/review-flags/clear') return {ok: true, json: async () => ({removed_count: 2})};
            assert.equal(url, '/api/review-flags');
            return {ok: !fail, json: async () => fail ? {error: 'Profile changed'} :
                {path: '/fixture.toml.review-flags.json', group_count: 2}};
        }});
    const page = fs.readFileSync(require.resolve('./alttp_tile_semantic_atlas.py'), 'utf8');
    vm.runInContext(page.slice(page.indexOf('const gridReviewSelection'), page.indexOf('function renderGrid()')), context);
    vm.runInContext(fs.readFileSync(require.resolve('./alttp_tile_review_flags.js'), 'utf8'), context);
    const refresh = () => context.window.updateReviewSelection();
    const flag = element('flagForReview'), dialog = element('reviewDialog'), note = element('reviewMessage');
    const submit = () => element('reviewForm').onsubmit({preventDefault(){}});
    assert(flag.disabled);
    vm.runInContext("pickGridTile('a', {}); pickGridTile('b', {metaKey:true}); pickGridTile('c', {ctrlKey:true}); pickGridTile('c', {ctrlKey:true});", context);
    refresh();
    assert(!flag.disabled);
    flag.onclick();
    assert(dialog.open);
    element('cancelReview').onclick();
    assert(!dialog.open);
    assert.equal(requests.length, 0);
    flag.onclick();
    await submit();
    assert.equal(requests.length, 0);
    vm.runInContext('gridReviewSelection.clear()', context);
    note.value = 'Inspect both tiles';
    await submit();
    assert.deepEqual(requests[0], {source: 'tile_grid', profile_path: '/fixture.toml',
        content_ids: ['a', 'b'], message: 'Inspect both tiles'});
    assert(!dialog.open);
    assert.match(element('reviewStatus').textContent, /2 review groups/);

    context.worldActive = true;
    element('worldChoice').value = 'light';
    context.worldSelection.set('2:3', {x: 2, y: 3});
    refresh();
    flag.onclick();
    fail = true;
    note.value = 'Check that placement';
    await submit();
    assert.deepEqual(requests[1], {source: 'world_map', profile_path: '/fixture.toml',
        world: 'light', locations: [{x: 2, y: 3}], message: 'Check that placement'});
    assert(dialog.open);
    assert.match(element('reviewError').textContent, /Profile changed/);
    assert.equal(note.value, 'Check that placement');
    element('cancelReview').onclick();
    const clear = element('clearReviewFlags');
    assert(!clear.disabled);
    await clear.onclick();
    assert.match(confirmations[0], /Remove ALL.*\/fixture\.toml/s);
    assert.equal(requests.length, 2);
    confirmClear = true;
    await clear.onclick();
    assert.deepEqual(requests[2], {profile_path: '/fixture.toml', confirm: true});
    assert.match(element('reviewStatus').textContent, /Cleared 2 review groups/);
    context.meta = {profile_path: null};
    refresh();
    assert(flag.disabled);
    assert(clear.disabled);
}

test().catch(error => {console.error(error); process.exitCode = 1;});
