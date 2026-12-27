'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const {createHash} = require('node:crypto');
const {checkBaseline,checkLog,collect} = require('../../tools/board-evidence.cjs');
const baseline = require('../../docs/drivers/baseline.json');
const {pack} = require('../../tools/pack-image.cjs');
const layout = require('../../Board/MemoryLayout.json');
const {vectorBytes} = require('../../Board/ImageFormat.json');
const digest = data => createHash('sha256').update(data).digest('hex').toUpperCase();

test('offline SDK checks all nine image records and rejects incomplete evidence', () => {
    checkBaseline(baseline);
    for (const change of [
        b => delete b.images.DetBoardTest, b => delete b.images.AppA.slotSha256,
        b => delete b.images.XipGuard.testLogSha256, b => b.images.WdgBoardTest.bytes = 0,
        b => b.images.McalBoardTest.bytes = 57345, b => b.images.Hboot1.log = b.images.XipGuard.log,
        b => b.images.EflsBoardTest.log = b.images.McalBoardTest.log,
        b => delete b.restored.nor128KiB, b => delete b.restored.internal64KiB,
        b => b.device = '0x000', b => b.images.Release.sha256 = ''
    ]) {
        const b = structuredClone(baseline);
        change(b);
        assert.throws(() => checkBaseline(b));
    }
});

const logs = {
    mcal:'{checks = 1, failure = 0, ...}',
    efls:'{checks = 2, failureLine = 0, backupStatus = EFLS_OK, restoreStatus = EFLS_OK}\nFLASH_CR=0x1 FLASH_SR=0x0',
    wdg:'Wdg serviced\nIWDG reset detected\nWdg ready',
    det:'$1 = 0\n$2 = 1\n$3 = {sequence = 1, module = 15, kind = DET_DEVELOPMENT}\n$4 = {sequence = 2, module = 21, kind = DET_RUNTIME}',
    fault:'exception = 0x3, frameValid = 0x1,\n$2 = 12\n$3 = 1\n',
    app:'Echo passed 1024 bytes\nEcho passed 1024 bytes',
    guard:'Echo passed 1024 bytes\nXIP guard OK\nEcho passed 1024 bytes'
};

test('a nonempty log alone does not certify a suite', () => {
    for (const key of ['mcal','efls','wdg','det','fault']) {
        checkLog(key,logs[key]);
        assert.throws(() => checkLog(key,'incomplete'));
    }
    assert.throws(() => checkLog('mcal',logs.mcal.replace('failure = 0','failure = 1')));
    assert.throws(() => checkLog('efls',logs.efls.replace('restoreStatus = EFLS_OK','restoreStatus = EFLS_BUSY')));
});

test('missing suites, duplicate keys and nonlocal timestamps are rejected before reading', () => {
    for (const args of [[],['efls=../test'],['wdg=20000101-000000-000','wdg=20000101-000000-000']]) {
        assert.throws(() => collect('unused',args),/Expected mcal|Invalid suite/);
    }
});

test('synthetic snapshots exercise restoration, probe identity, log and NOR tail checks', t => {
    const root = fs.mkdtempSync(path.join(os.tmpdir(),'h7-fixture-'));
    t.after(() => fs.rmSync(root,{recursive:true,force:true}));
    const args = [], dirs = {};
    const internal = Buffer.alloc(65536,1), external = Buffer.alloc(131072,2);
    const payload = Buffer.alloc(vectorBytes + 16,3);
    payload.writeUInt32LE(Number(layout.appStackTop),0);
    payload.writeUInt32LE(Number(layout.norBase) + Number(layout.imageHeaderSize) + vectorBytes + 1,4);
    const slot = pack(payload);
    const block = Buffer.from(external.subarray(0,65536));
    slot.copy(block);
    const conn = 'Board : NUCLEO-H7S3L8\nDevice ID : 0x485\nST-LINK SN : A01234\nRevision ID : Rev B';
    for (const [key,log] of Object.entries(logs)) {
        const boot = key === 'app' || key === 'guard';
        const stamp = '20000101-000000-00'+args.length;
        args.push(key+'='+stamp);
        const dir = path.join(root,(boot ? 'vcp' : key)+'-tests',stamp);
        fs.mkdirSync(dir,{recursive:true});
        dirs[key] = dir;
        const write = (file,data) => fs.writeFileSync(path.join(dir,file),data);
        write('test.log',log);
        write(boot ? 'before.log':'internal-before.bin.log',conn);
        write(boot ? 'before.bin':'internal-before.bin',internal);
        write(boot ? 'after.bin':'internal-after.bin',internal);
        const pass = {suite:key,original:digest(internal),log:digest(log)};
        if (boot) {
            write('external.bin',external);
            write('external-after.bin',external);
            write('boot.bin',payload);
            write('release.bin',payload);
            write('slot.bin',slot);
            write('app.bin',block);
            Object.assign(pass,{suite:key === 'app' ? 'AppA':'XipGuard',
                release:digest(payload),boot:digest(payload),slot:digest(slot),external:digest(external)});
        } else {
            write('test.bin',payload);
            pass.image = digest(payload);
        }
        write('pass.json',JSON.stringify(pass));
    }
    assert.equal(collect(root,args).images.AppA.sha256,digest(payload));
    for (const [key,name,mutate] of [
        ['mcal','pass.json',null], ['guard','test.log',null], ['wdg','test.bin',null],
        ['fault','internal-after.bin',b=>b[65535]++], ['guard','external-after.bin',b=>b[131071]++],
        ['app','app.bin',b=>b[65535]++], ['app','before.log',b=>b[b.indexOf('A01234')]=66],
        ['efls','test.log',b=>b[0]++], ['det','test.bin',b=>b[0]++]
    ]) {
        const file = path.join(dirs[key],name);
        const saved = fs.readFileSync(file);
        if (mutate) {
            const bytes = Buffer.from(saved);
            mutate(bytes);
            fs.writeFileSync(file,bytes);
        } else fs.unlinkSync(file);
        assert.throws(() => collect(root,args),undefined,name);
        fs.writeFileSync(file,saved);
    }
});
