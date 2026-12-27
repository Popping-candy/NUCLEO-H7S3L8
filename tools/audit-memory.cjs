'use strict';
const { readFileSync } = require('node:fs');
const assert = require('node:assert/strict');
const layout = require('../Board/MemoryLayout.json');
const file = process.argv[2];
const elf = readFileSync(file);
assert.equal(elf.readUInt32LE(0), 0x464c457f);
assert.equal(elf[4], 1);
assert.equal(elf[5], 1);
assert.equal(elf.readUInt16LE(18), 40);
const table = elf.readUInt32LE(32);
const stride = elf.readUInt16LE(46);
const count = elf.readUInt16LE(48);
const strings = elf.readUInt32LE(table + elf.readUInt16LE(50) * stride + 16);
const sections = new Map();
for (let i = 0; i < count; ++i) {
    const at = table + i * stride;
    const nameAt = strings + elf.readUInt32LE(at);
    const name = elf.toString('ascii', nameAt, elf.indexOf(0, nameAt));
    const type = elf.readUInt32LE(at + 4);
    const flags = elf.readUInt32LE(at + 8);
    const address = elf.readUInt32LE(at + 12);
    const offset = elf.readUInt32LE(at + 16);
    const size = elf.readUInt32LE(at + 20);
    if (size && (flags & 2)) assert.notEqual(flags & 5, 5, 'Writable code: ' + name);
    sections.set(name, {address, size, offset, type, flags});
}

const vector = sections.get('.isr_vector');
const text = sections.get('.text');
assert.equal(elf.readUInt32LE(vector.offset), Number(layout.appStackTop));
const handlers = new Set();
for (let i = 3; i <= 6; ++i) {
    const handler = elf.readUInt32LE(vector.offset + i * 4);
    assert.ok((handler & 1) && handler >= text.address && handler < text.address + text.size);
    handlers.add(handler);
}
assert.equal(handlers.size, 4, 'Fault vectors still alias a default handler');
for (const [name, base, length] of [
    ['.fault_record', 0x20000000, 60], ['.fault_stack', 0x20000040, 448],
    ['._user_stack', Number(layout.appStackStart), Number(layout.appStackTop) - Number(layout.appStackStart)]
]) {
    const s = sections.get(name);
    assert.equal(s.type, 8, name);
    assert.equal(s.address, base, name);
    assert.equal(s.size, length, name);
}
const heap = sections.get('._user_heap');
assert.ok(heap.address >= 0x20000200 && heap.address + heap.size <= Number(layout.appStackStart));
const dma = sections.get('.mcal_dma');
if (file.includes('McalBoardTest') || file.endsWith('all.elf')) assert.equal(dma.size, 12416);
if (dma?.size) {
    assert.equal(dma.type, 8);
    assert.equal(dma.address % 32, 0);
    assert.ok(dma.address >= 0x24000000 && dma.address + dma.size <= 0x24071c00);
}
const user = sections.get('.mcal_ram');
if (file.includes('McalBoardTest') || file.endsWith('all.elf')) assert.equal(user?.size,512);
if (user?.size) {
    assert.equal(user.type,8);
    assert.equal(user.address % 32,0);
    assert.equal(user.size,512);
    assert.ok(user.address >= 0x24000000 && user.address + user.size <= sections.get('.bss').address);
    if (dma?.size) assert.ok(user.address >= dma.address + dma.size);
}
const ram = sections.get('.RamFunc');
if (file.includes('EflsBoardTest') || file.endsWith('all.elf')) assert.ok(ram.size > 0);
if (ram?.size) assert.equal(ram.flags & 7, 6, 'Expected read-only executable RAM code');
console.log('Memory audit passed: ' + file);
