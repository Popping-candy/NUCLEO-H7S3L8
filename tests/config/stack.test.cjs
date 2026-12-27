'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {parse} = require('../../tools/stack-report.cjs');
const node = (name, bytes) => 'node: { title: "' + name + '" label: "x\\nsrc\\n' + bytes + ' bytes (static)" }';
const edge = (caller, target) => 'edge: { sourcename: "' + caller + '" targetname: "' + target + '" }';
test('stack report takes the deepest branch and retains unresolved calls', () => {
    const report = parse([node('main',16), node('a', 8), node('path:b',24),
        edge('main','a'), edge('main','path:b'), edge('a','__indirect_call')]);
    assert.deepEqual(report.analyze('main'), {bytes:40, chain:['main','b'], unresolved:['a -> __indirect_call']});
});
test('recursive or dynamic stack use cannot masquerade as a fixed estimate', () => {
    assert.throws(() => parse([node('a',8),edge('a','a')]).analyze('a'), /Recursive/);
    assert.throws(() => parse([node('a',8).replace('static','dynamic')]), /Dynamic/);
    assert.throws(() => parse([]).analyze('main'), /Missing/);
});

test('declared callback bindings must resolve uniquely and cannot hide recursion', () => {
    const body = [node('irq',24),node('src/t.c:Call',16),node('src/u.c:Call',40),edge('irq','__indirect_call')];
    const targets = {irq:['t.c:Call','u.c:Call']};
    assert.deepEqual(parse(body,targets).analyze('irq'),{bytes:64,chain:['irq','Call'],unresolved:[]});
    assert.throws(() => parse(body,{irq:['none']}), /ambiguous/);
    assert.throws(() => parse(body,{irq:[]}), /indirect/);
    assert.throws(() => parse(body,{irq:['irq']}).analyze('irq'), /Recursive/);
});

test('guarded nested calls retain the second API stack frame, but skip redispatch', () => {
    const body = [node('read',32),node('rx',24),node('check',8),edge('read','__indirect_call'),
        edge('read','check'),edge('rx','read')];
    const bindings = {read:['rx']};
    assert.throws(() => parse(body,bindings).analyze('read'),/Recursive/);
    assert.throws(() => parse(body,bindings,{other:'can'}),/guard/);
    assert.deepEqual(parse(body,bindings,{read:'can'}).analyze('read'),
        {bytes:96, chain:['read','rx','read','check'],unresolved:[]});
    assert.throws(() => parse([...body,edge('read','read')],bindings,{read:'can'}).analyze('read'),/Recursive/);
});
test('guards apply to the declared group, not to callbacks in another driver', () => {
    const body = [node('tx',16),node('txDone',8),node('rx',16),node('rxDone',64),
        edge('tx','__indirect_call'),edge('rx','__indirect_call'),edge('txDone','rx')];
    const bindings = {tx:['txDone'],rx:['rxDone']};
    assert.equal(parse(body,bindings,{tx:'eth',rx:'eth'}).analyze('tx').bytes,40);
    assert.equal(parse(body,bindings,{tx:'eth',rx:'can'}).analyze('tx').bytes,104);
});
