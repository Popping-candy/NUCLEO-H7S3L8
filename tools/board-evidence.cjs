'use strict';
// Offline aggregation only. Read the captured test bytes, never a new build.
// The hashes make file mix-ups visible. They do not authenticate an operator.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {validate} = require('./pack-image.cjs');
const layout = require('../Board/MemoryLayout.json');
const digest = data => createHash('sha256').update(data).digest('hex').toUpperCase();

const suites = {
    McalBoardTest:'mcal', EflsBoardTest:'efls', WdgBoardTest:'wdg',
    DetBoardTest:'det', FaultBoardTest:'fault', Release:'vcp', Hboot1:'vcp', AppA:'vcp', XipGuard:'vcp'
};
const slotImage = name => name === 'AppA' || name === 'XipGuard';
function checkBaseline(b) {
    const hash = v => assert.match(v,/^[A-F0-9]{64}$/,'Missing or invalid board hash');
    assert.equal(b.board,'NUCLEO-H7S3L8');
    assert.equal(b.device,'0x485');
    assert.match(b.revision,/^[A-Z0-9]+$/);
    hash(b.restored.internal64KiB);
    hash(b.restored.nor128KiB);
    assert.deepEqual(Object.keys(b.images).sort(),Object.keys(suites).sort());
    for (const [name,suite] of Object.entries(suites)) {
        const image = b.images[name];
        const prefix = suite + '-tests/';
        assert.ok(image.log.startsWith(prefix) && /^\d{8}-\d{6}-\d{3}$/.test(image.log.slice(prefix.length)),
            'Invalid test path: ' + name);
        assert.ok(Number.isSafeInteger(image.bytes) && image.bytes > 0 &&
            image.bytes <= (slotImage(name) ? 65536 - Number(layout.imageHeaderSize) : 57344),'Invalid size: ' + name);
        hash(image.sha256);
        hash(image.testLogSha256);
        if (slotImage(name)) hash(image.slotSha256);
    }
    for (const n of ['Release','Hboot1']) {
        assert.equal(b.images[n].log,b.images.AppA.log);
        assert.equal(b.images[n].testLogSha256,b.images.AppA.testLogSha256);
    }
    assert.notEqual(b.images.AppA.log,b.images.XipGuard.log);
    return b;
}

// The pass marker binds the log and payload. Also verify the observable
// result of each specific suite before recording a passing result.
function checkLog(suite,log) {
    switch (suite) {
    case 'mcal':
        assert.match(log,/\{checks = [1-9]\d*, failure = 0,/);
        break;
    case 'efls':
        assert.match(log,/\{checks = [1-9]\d*, failureLine = 0,.*backupStatus = EFLS_OK, restoreStatus = EFLS_OK[,}]/);
        assert.match(log,/FLASH_CR=0x1 FLASH_SR=0x0\b/);
        break;
    case 'det':
        assert.match(log,/\$1 = 0\s+\$2 = 1\s+\$3 = \{sequence = 1, module = 15,.*kind = DET_DEVELOPMENT\}/);
        assert.match(log,/\$4 = \{sequence = 2, module = 21,.*kind = DET_RUNTIME\}/);
        break;
    case 'fault':
        assert.match(log,/exception = 0x3,.*frameValid = 0x1,/);
        assert.match(log,/\$2 = 12\s+\$3 = 1\s/);
        break;
    case 'wdg':
        assert.match(log,/Wdg serviced\s+IWDG reset detected\s+Wdg ready/);
        break;
    default: throw Error('Invalid internal suite');
    }
}

function collect(root,args) {
    const names = {mcal:'McalBoardTest',efls:'EflsBoardTest',wdg:'WdgBoardTest',
        det:'DetBoardTest',fault:'FaultBoardTest',app:'AppA',guard:'XipGuard'};
    const dates = new Map();
    for (const arg of args) {
        const m = /^([a-z]+)=(\d{8}-\d{6}-\d{3})$/.exec(arg);
        if (!m || !Object.hasOwn(names,m[1]) || dates.has(m[1])) throw Error('Invalid suite or timestamp');
        dates.set(m[1],m[2]);
    }
    assert.equal(dates.size,Object.keys(names).length,'Expected mcal, efls, wdg, det, fault, app, guard');
    const images = {};
    let probe, revision, original, external;
    for (const [key,name] of Object.entries(names)) {
        const boot = key === 'app' || key === 'guard';
        const log = (boot ? 'vcp' : key) + '-tests/' + dates.get(key);
        const read = file => fs.readFileSync(path.join(root,log,file));
        const pass = JSON.parse(read('pass.json'));
        assert.equal(pass.suite,boot ? name : key);
        const evidence = read('test.log');
        assert.ok(evidence.length > 0);
        assert.equal(digest(evidence),pass.log);
        const connection = read(boot ? 'before.log' : 'internal-before.bin.log').toString();
        assert.match(connection,/Board\s*:\s*NUCLEO-H7S3L8\b/);
        assert.match(connection,/Device ID\s*:\s*0x485\b/i);
        const sn = /ST-LINK SN\s*:\s*([0-9A-F]+)/i.exec(connection)?.[1];
        const rev = /Revision ID\s*:\s*Rev ([A-Z0-9]+)/.exec(connection)?.[1];
        assert.ok(sn && rev);
        probe ??= sn;
        revision ??= rev;
        assert.ok(probe === sn && revision === rev,'Probe or revision changed');
        const before = read(boot ? 'before.bin' : 'internal-before.bin');
        const after = read(boot ? 'after.bin' : 'internal-after.bin');
        assert.ok(before.length === 65536 && before.equals(after),'Internal restore mismatch');
        original ??= digest(before);
        assert.equal(original,pass.original);
        assert.equal(original,digest(before));
        const record = data => ({log,bytes:data.length,sha256:digest(data),testLogSha256:pass.log});
        if (!boot) {
            checkLog(key,evidence.toString());
            const image = read('test.bin');
            assert.ok(image.length > 0 && image.length <= 57344);
            assert.equal(pass.image,digest(image));
            images[name] = record(image);
            continue;
        }
        const nor = read('external.bin');
        assert.ok(nor.length === 131072 && nor.equals(read('external-after.bin')),'NOR restore mismatch');
        external ??= digest(nor);
        assert.equal(external,pass.external);
        assert.equal(external,digest(nor));
        for (const [field,preset] of [['release','Release'],['boot','Hboot1']]) {
            const data = read(field + '.bin');
            assert.ok(data.length > 0 && data.length <= 57344);
            assert.equal(pass[field],digest(data));
            if (images[preset]) assert.equal(images[preset].sha256,pass[field]);
            else images[preset] = record(data);
        }
        const slot = read('slot.bin');
        validate(slot);
        assert.equal(pass.slot,digest(slot));
        const block = read('app.bin');
        assert.ok(block.length === 65536 && block.subarray(0,slot.length).equals(slot));
        assert.ok(block.subarray(slot.length).equals(nor.subarray(slot.length,65536)));
        assert.equal(evidence.toString().match(/Echo passed 1024 bytes/g)?.length,2);
        if (key === 'guard') assert.match(evidence.toString(),/XIP guard OK/);
        images[name] = {...record(slot.subarray(Number(layout.imageHeaderSize))),slotSha256:pass.slot};
    }
    return checkBaseline({board:'NUCLEO-H7S3L8',device:'0x485',revision,
        format:'Internal: objcopy -O binary. AppA and XipGuard: actual slot payload, gaps filled with 0xFF.',
        restored:{internal64KiB:original,nor128KiB:external},images});
}

module.exports = {collect,checkBaseline,checkLog};
if (require.main === module) {
    if (process.argv[2] === '--check') {
        checkBaseline(JSON.parse(fs.readFileSync(process.argv[3],'utf8')));
        console.log('Board evidence metadata verified');
        process.exit(0);
    }
    const baseline = collect(path.join(__dirname,'../flash-backups'),process.argv.slice(2));
    console.log(JSON.stringify(baseline,null,2));
}
