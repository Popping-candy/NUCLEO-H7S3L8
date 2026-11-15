'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { crc32, elfPayload, pack, validate } = require('../../tools/pack-image.cjs');
const layout = require('../../Board/MemoryLayout.json');
const { fields, vectorBytes } = require('../../Board/ImageFormat.json');
const start = Number(layout.norBase) + Number(layout.imageHeaderSize);

function payload() {
    const data = Buffer.alloc(vectorBytes + 16, 0x42);
    data.writeUInt32LE(Number(layout.appStackTop), 0);
    data.writeUInt32LE(start + vectorBytes + 1, 4);
    return data;
}

function elf(segments) {
    const data = Buffer.alloc(4096);
    data.writeUInt32LE(0x464c457f, 0);
    data[4] = data[5] = data[6] = 1;
    data.writeUInt16LE(2, 16);
    data.writeUInt16LE(40, 18);
    data.writeUInt32LE(start + vectorBytes + 1, 24);
    data.writeUInt32LE(52, 28);
    data.writeUInt16LE(32, 42);
    data.writeUInt16LE(segments.length, 44);
    for (const [i, segment] of segments.entries()) {
        const pos = 52 + i * 32;
        const file = 512 + i * 1024;
        data.writeUInt32LE(1, pos);
        data.writeUInt32LE(file, pos + 4);
        data.writeUInt32LE(segment.run, pos + 8);
        data.writeUInt32LE(segment.load, pos + 12);
        data.writeUInt32LE(segment.bytes.length, pos + 16);
        data.writeUInt32LE(segment.bytes.length, pos + 20);
        segment.bytes.copy(data, file);
    }
    return data;
}

test('CRC32 reference vector', () => {
    assert.equal(crc32(Buffer.from('123456789')), 0xcbf43926);
});

test('uses PT_LOAD physical addresses and includes initialized RAM data', () => {
    const app = payload();
    const tail = Buffer.from([0x11, 0x22, 0x33, 0x44]);
    const first = { run: start, load: start, bytes: app };
    const second = { run: 0x24000000, load: start + app.length + 4, bytes: tail };
    const data = elfPayload(elf([second, first]));
    assert.deepEqual(data, Buffer.concat([app, Buffer.alloc(4, 0xff), tail]));
    assert.throws(() => elfPayload(elf([first, { ...second, load: start + 32 }])), /Overlapping/);
    assert.throws(() => elfPayload(elf([first, { ...second, load: second.run }])), /outside/);
    validate(pack(data));
});

test('rejects incorrect magic and board, header CRC, wrapped length and payload CRC', () => {
    for (const [key, value, pattern] of [
        ['magic', 0, /format/],
        ['board', 0, /format/],
        ['payloadLength', 0xfffffff0, /range/],
        ['vectorOffset', 0xfffffffc, /range/],
    ]) {
        const image = pack(payload());
        image.writeUInt32LE(value, fields[key]);
        image.writeUInt32LE(crc32(image.subarray(0, fields.headerCrc)), fields.headerCrc);
        assert.throws(() => validate(image), pattern);
    }
    const image = pack(payload());
    image[fields.headerCrc] ^= 1;
    assert.throws(() => validate(image), /header CRC/);
    image[fields.headerCrc] ^= 1;
    image[image.length - 1] ^= 1;
    assert.throws(() => validate(image), /payload CRC/);
});

test('rejects illegal MSP, alignment, missing Thumb bit and reset outside App', () => {
    for (const [offset, value] of [[0, 0x24000000], [0, Number(layout.appStackTop) - 4],
                                  [4, start + vectorBytes], [4, start + 9],
                                  [4, start + vectorBytes + 17], [4, start - 7]]) {
        const image = pack(payload());
        image.writeUInt32LE(value, Number(layout.imageHeaderSize) + offset);
        assert.throws(() => validate(image), /stack or Thumb/);
        const data = payload();
        data.writeUInt32LE(value, offset);
        assert.throws(() => pack(data), /stack or Thumb/);
    }
});
