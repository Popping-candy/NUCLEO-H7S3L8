'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {render} = require('../../tools/ecuc.cjs');
const {generate} = require('../../tools/configure-drivers.cjs');
const config = require('../../Board/DriverConfig.json');
const {createHash} = require('node:crypto');
const sha = value => createHash('sha256').update(value).digest('hex');

test('ECUC parameter trace identifies both build inputs', () => {
    const {xml,trace} = render(config);
    assert.equal(trace.headerSha256,sha(generate(config)));
    assert.equal(trace.arxmlSha256,sha(xml));
    assert.equal(trace.entries.length,100);
    assert.equal(new Set(trace.entries.map(e => e.instance + '/' + e.definition + (e.type === 'REFERENCE' ? e.value : ''))).size,100);
    for (const e of trace.entries) {
        assert.match(e.id,/^ECUC_(Gpt|Dio|Pwm|Spi|Fls|Mem)_[0-9]{5}$/);
        assert.ok(xml.includes('>' + e.definition + '</DEFINITION-REF>'));
    }
    const channels = trace.entries.filter(e => e.id === 'ECUC_Dio_00147');
    assert.deepEqual(channels.map(c => Number(c.value)),[58,61,23,45]);
    assert.deepEqual(render(structuredClone(config)),{xml,trace});
});
test('ECUC seconds preserve minimum and maximum integer tick periods', () => {
    for (const [periodUs,seconds] of [[2,'0.000002'],[1000,'0.001000'],[65535,'0.065535']]) {
        const {trace} = render({...config,pwm:{periodUs,duty:32768}});
        assert.equal(trace.entries.find(e => e.id === 'ECUC_Pwm_00124').value,seconds);
        assert.equal(trace.entries.find(e => e.id === 'ECUC_Pwm_00138').value,'32768');
    }
});
test('ECUC export rejects invalid board overrides', () => {
    assert.throws(() => render({...config,pwm:{periodUs:65536,duty:0}}));
    assert.throws(() => render({...config,pins:{...config.pins,B2:'PD10'}}));
});

test('SPI trace has ordered job, channel and device assignments', () => {
    const {entries} = render(config).trace;
    const refs = entries.filter(e => e.type === 'REFERENCE');
    assert.equal(refs.length,8);
    for (const ref of refs) assert.ok(entries.some(e => e.instance === ref.value),ref.value);
    const targets = suffix => refs.filter(e => e.instance.endsWith(suffix)).map(e => e.value.split('/').pop());
    assert.deepEqual(targets('/Seq2'),['Job0','Job1']);
    assert.deepEqual(targets('/Seq0'),['Job0']);
    assert.deepEqual(targets('/Seq1'),['Job1']);
    assert.deepEqual(targets('/Job0/Data'),['EB']);
    assert.deepEqual(targets('/Job1/Data'),['IB']);
    assert.deepEqual(targets('/Job0'),['Shield']);
    assert.deepEqual(targets('/Job1'),['Shield']);
    const get = id => entries.filter(e => e.id === 'ECUC_Spi_'+id).map(e => e.value);
    assert.deepEqual(get('00220'),['3','0']);
    assert.deepEqual(get('00204'),['65535']);
    assert.deepEqual(get('00205'),['16']);
});

test('all four modes and eight clock divisors propagate to SPI ECUC', () => {
    for (let mode=0; mode<4; ++mode) {
        for (let dividerCode=0; dividerCode<8; ++dividerCode) {
            const spi = {mode,dividerCode,fillByte:mode+dividerCode};
            const {entries} = render({...config,spi}).trace;
            const value = id => entries.find(e => e.id === 'ECUC_Spi_'+id).value;
            assert.equal(Number(value('00208')),32000000 >> dividerCode);
            assert.equal(value('00213'),mode >= 2 ? 'HIGH' : 'LOW');
            assert.equal(value('00211'),mode % 2 ? 'LEADING' : 'TRAILING');
            assert.deepEqual(entries.filter(e => e.id === 'ECUC_Spi_00203').map(e => +e.value),[spi.fillByte,spi.fillByte]);
        }
    }
});

test('legacy Fls parameters follow sector geometry and scheduler budgets', () => {
    const {entries} = render(config).trace;
    const v = Object.fromEntries(entries.filter(e => e.id.startsWith('ECUC_Fls_'))
        .map(e => [e.definition.split('/').pop(), e.value]));
    assert.equal(Object.keys(v).length,21);
    assert.equal(+v.FlsBaseAddress,0x0800e000);
    assert.equal(v.FlsTotalSize,v.FlsSectorSize);
    assert.equal(v.FlsDefaultMode,'MEMIF_MODE_SLOW');
    const header = require('node:fs').readFileSync(require('node:path').join(__dirname,'../../Drivers/Fls/hal/Fls.h'),'utf8');
    for (const [macro,key] of Object.entries({TOTAL_SIZE:'TotalSize',PAGE_SIZE:'PageSize',
        READ_FAST:'MaxReadFastMode',READ_NORMAL:'MaxReadNormalMode',
        WRITE_FAST:'MaxWriteFastMode',WRITE_NORMAL:'MaxWriteNormalMode'})) {
        assert.ok(header.includes('#define FLS_' + macro + ' ' + v['Fls'+key] + 'U'));
    }
});

test('Mem and the legacy Fls view refer to the same physical sector', () => {
    const {entries} = render(config).trace;
    const v = id => +entries.find(e => e.id === 'ECUC_'+id).value;
    assert.equal(v('Mem_00014'),v('Fls_00169'));
    assert.equal(v('Mem_00012'),v('Fls_00281'));
    assert.equal(v('Mem_00013'),v('Fls_00282'));
    assert.equal(v('Mem_00010'),1);
    assert.equal(v('Mem_00011'),1);
    assert.equal(v('Mem_00007'),0);
});
