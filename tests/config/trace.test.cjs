'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {readFileSync} = require('node:fs');
const {resolve} = require('node:path');
const read = path => readFileSync(resolve(__dirname, '../..', path), 'utf8');

test('SWS subset maps to test functions reached by the MCAL and Flash harnesses', () => {
    const rows = read('docs/drivers/trace.md').split('## 服务号')[0].split(/\r?\n/)
        .filter(line => /^\| [A-Z][a-z]+ \|/.test(line));
    const board = read('tests/mcal/board.c');
    const flash = read('tests/efls/board.c');
    const cases = read('tests/mcal/requirements.c');
    const seen = new Set();
    const modules = new Set();
    assert.match(board, /int main\(void\)[^]*Test_Requirements\(\);/);
    for (const row of rows) {
        const [, module, ids, name, description] = row.split('|').map(x => x.trim());
        assert.match(ids, /^\d{5}( \d{5})*$/);
        assert.ok(description);
        modules.add(module);
        for (const id of ids.split(' ')) {
            const key = module + '_' + id;
            assert.ok(!seen.has(key), key);
            seen.add(key);
        }
        const source = name.startsWith('Case_') ? cases : name.startsWith('Run') ? flash : board;
        const entry = source === cases ? 'void Test_Requirements(void)' : 'int main(void)';
        assert.ok(source.includes('static void ' + name + '(void)'), name);
        assert.ok(source.slice(source.indexOf(entry)).includes(name + '();'), name);
    }
    assert.deepEqual([...modules].sort(), ['Adc','Can','Crc','Det','Dio','Eth','Fls','Gpt','Icu','Mcu','Mem','Ocu','Port','Pwm','Spi','Wdg']);
    assert.ok(seen.size >= 333);
});

test('trace export binds exact images only, with one entry per requirement', () => {
    const {render} = require('../../tools/requirements.cjs');
    const table = read('docs/drivers/trace.md');
    const baseline = JSON.parse(read('docs/drivers/baseline.json'));
    const audit = Object.fromEntries(Object.entries(baseline.images).map(([name,x])=>[name,x.sha256]));
    const {images,coverage} = render(table,baseline,audit);
    assert.equal(images.EflsBoardTest.matched,true);
    assert.equal(images.McalBoardTest.testLogSha256,baseline.images.McalBoardTest.testLogSha256);
    assert.equal(coverage.SWS_Mem_00061.image,'EflsBoardTest');
    assert.equal(coverage.SWS_Spi_00057.file,'tests/mcal/board.c');
    assert.ok(Object.keys(coverage).length >= 333);
    for (const {file,line,entry} of Object.values(coverage)) {
        assert.ok(read(file).split(/\r?\n/)[line-1].includes(entry+'(void)'));
    }
    audit.McalBoardTest = '0'.repeat(64);
    const changed = render(table,baseline,audit).images;
    assert.equal(changed.McalBoardTest.matched,false);
    assert.equal(changed.McalBoardTest.testLogSha256,undefined);
    assert.equal(changed.EflsBoardTest.matched,true);
    assert.throws(()=>render(table.replace('| RunMem |','| RunMissing |'),baseline,audit),/Unresolved/);
    assert.throws(()=>render(table.replace('00001 00002 00087','00001 00001 00087'),baseline,audit),/Duplicate/);
    assert.throws(()=>render(table,baseline,{}),/Missing build hash/);
});
