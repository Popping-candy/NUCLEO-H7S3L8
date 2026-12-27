'use strict';

const fs = require('node:fs');
const layout = require('../Board/MemoryLayout.json');
const format = require('../Board/ImageFormat.json');
const vectorBase = Number(layout.norBase) + Number(layout.slotAOffset) + Number(layout.imageHeaderSize);
const payloadLimit = Number(layout.slotSize) - Number(layout.imageHeaderSize);

function crc32(bytes) {
    let crc = 0xffffffff;
    for (const byte of bytes) {
        crc ^= byte;
        for (let i = 0; i < 8; i += 1) {
            crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
        }
    }
    return (~crc) >>> 0;
}

function elfPayload(elf) {
    if (elf.length < 52 || elf.readUInt32LE(0) !== 0x464c457f ||
        elf[4] !== 1 || elf[5] !== 1 || elf[6] !== 1 ||
        elf.readUInt16LE(16) !== 2 || elf.readUInt16LE(18) !== 40) {
        throw new Error('Expected a little-endian ARM ELF32 executable');
    }
    const start = elf.readUInt32LE(28);
    const stride = elf.readUInt16LE(42);
    const count = elf.readUInt16LE(44);
    if (stride < 32 || start + stride * count > elf.length) {
        throw new Error('Invalid ELF program header table');
    }
    const segments = [];
    for (let i = 0; i < count; i += 1) {
        const at = start + i * stride;
        if (elf.readUInt32LE(at) !== 1) continue; // PT_LOAD
        const fileOffset = elf.readUInt32LE(at + 4);
        const address = elf.readUInt32LE(at + 12); // p_paddr，含 SRAM .data 的 NOR 装载地址
        const size = elf.readUInt32LE(at + 16);
        if (size === 0) continue; // NOBITS / 仅 RAM
        if (size > elf.readUInt32LE(at + 20) || fileOffset + size > elf.length ||
            address < vectorBase || address + size > vectorBase + payloadLimit) {
            throw new Error('ELF load segment lies outside the App A payload or the input file');
        }
        segments.push({ offset: address - vectorBase, bytes: elf.subarray(fileOffset, fileOffset + size) });
    }
    segments.sort((a, b) => a.offset - b.offset);
    if (segments.length === 0 || segments[0].offset !== 0 || segments[0].bytes.length < format.vectorBytes) {
        throw new Error('ELF is missing the App A vectors');
    }
    let length = 0;
    for (const segment of segments) {
        if (segment.offset < length) throw new Error('Overlapping ELF load segments');
        length = segment.offset + segment.bytes.length;
    }
    const payload = Buffer.alloc(length, 0xff);
    for (const segment of segments) {
        segment.bytes.copy(payload, segment.offset);
    }
    const reset = payload.readUInt32LE(4);
    if (reset !== elf.readUInt32LE(24)) throw new Error('ELF entry differs from the reset vector');
    return payload;
}

function checkVector(payload) {
    const stack = payload.readUInt32LE(0);
    const reset = payload.readUInt32LE(4);
    const address = reset - (reset % 2);
    if (stack <= Number(layout.appStackStart) || stack > Number(layout.appStackTop) ||
        stack % 8 !== 0 || reset % 2 !== 1 ||
        address < vectorBase + format.vectorBytes || address > vectorBase + payload.length - 2) {
        throw new Error('Invalid App stack or Thumb reset vector');
    }
}

function pack(payload, appVersion = 1) {
    if (payload.length < format.vectorBytes + 2 || payload.length > payloadLimit) throw new Error('Invalid payload length');
    if (!Number.isInteger(appVersion) || appVersion < 0 || appVersion > 0xffffffff) {
        throw new Error('App version must be an unsigned 32-bit integer');
    }
    checkVector(payload);
    const header = Buffer.alloc(Number(layout.imageHeaderSize), 0xff);
    const fields = {
        magic: Number(format.magic), formatVersion: format.version, board: Number(format.board),
        slot: 0, appVersion, bootAbi: format.bootAbi, payloadLength: payload.length,
        vectorOffset: header.length, payloadCrc: crc32(payload)
    };
    for (const [key, value] of Object.entries(fields)) {
        header.writeUInt32LE(value, format.fields[key]);
    }
    header.writeUInt32LE(crc32(header.subarray(0, format.fields.headerCrc)), format.fields.headerCrc);
    return Buffer.concat([header, payload]);
}

function validate(image) {
    const headerSize = Number(layout.imageHeaderSize);
    const get = (key) => image.readUInt32LE(format.fields[key]);
    if (image.length < headerSize || get('magic') !== Number(format.magic) ||
        get('formatVersion') !== format.version || get('board') !== Number(format.board) ||
        get('slot') !== 0 || get('bootAbi') !== format.bootAbi) {
        throw new Error('Invalid image header format');
    }
    if (get('headerCrc') !== crc32(image.subarray(0, format.fields.headerCrc))) {
        throw new Error('Invalid header CRC');
    }
    const length = get('payloadLength');
    if (get('vectorOffset') !== headerSize || length < format.vectorBytes + 2 || length > payloadLimit ||
        image.length !== headerSize + length) {
        throw new Error('Invalid payload range');
    }
    const payload = image.subarray(headerSize);
    checkVector(payload);
    if (get('payloadCrc') !== crc32(payload)) throw new Error('Invalid payload CRC');
}

module.exports = { crc32, elfPayload, pack, validate };

if (require.main === module) {
    try {
        const [input, output, version] = process.argv.slice(2);
        if (!input || !output) throw new Error('Usage: node tools/pack-image.cjs AppA.elf AppA.slot.bin [version]');
        const payload = elfPayload(fs.readFileSync(input));
        if (version === '--payload-only') {
            fs.writeFileSync(output,payload);
            process.exit(0);
        }
        const image = pack(payload, version === undefined ? 1 : Number(version));
        validate(image);
        fs.writeFileSync(output, image);
        console.log(`App A: ${image.length} bytes at 0x${Number(layout.norBase).toString(16)}`);
    } catch (error) {
        console.error(error.message);
        process.exitCode = 1;
    }
}
