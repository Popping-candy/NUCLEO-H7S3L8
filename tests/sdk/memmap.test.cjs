'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { spawnSync } = require('node:child_process');
const { resolve } = require('node:path');

function check(input, allowed) {
    const result = spawnSync('arm-none-eabi-gcc', ['-std=c11', '-Wall', '-Werror',
        '-I', resolve(__dirname, '../../Inc'), '-fsyntax-only', '-x', 'c', '-'],
    {input, encoding: 'utf8'});
    if (result.error) throw result.error;
    if (allowed) assert.equal(result.status, 0, result.stderr);
    else {
        assert.notEqual(result.status, 0);
        assert.match(result.stderr, /error: #error .*MemMap/);
    }
}

const request = name => '#define ' + name + '\n#include "MemMap.h"\n';
const open = request('ETH_START_SEC_VAR_CLEARED_DMA');
test('paired memory sections may be reused', () => {
    check(open + 'unsigned char x[32] MCAL_SECTION;\n' + request('ETH_STOP_SEC_VAR_CLEARED_DMA') +
        request('EFLS_START_SEC_CODE_RAM') + 'MCAL_SECTION void test(void) {}\n' +
        request('EFLS_STOP_SEC_CODE_RAM') +
        '#ifdef MCAL_SECTION\n#error attribute leaked\n#endif\n', true);
});
test('application RAM has an independent memory class', () => {
    const start = request('MCU_START_SEC_VAR_CLEARED_32');
    check(start + 'unsigned int words[128] MCAL_SECTION;\n' + request('MCU_STOP_SEC_VAR_CLEARED_32'), true);
    check(start + request('ETH_STOP_SEC_VAR_CLEARED_DMA'), false);
});
test('missing or ambiguous memory class is rejected', () => {
    check('#include "MemMap.h"\n', false);
    check('#define EFLS_START_SEC_CODE_RAM\n' + open, false);
});
test('nesting, unmatched and cross-module stops are rejected', () => {
    check(open + request('EFLS_START_SEC_CODE_RAM'), false);
    check(request('ETH_STOP_SEC_VAR_CLEARED_DMA'), false);
    check(open + request('EFLS_STOP_SEC_CODE_RAM'), false);
});
