'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { generate } = require('../../tools/configure-drivers.cjs');
const base = require('../../Board/DriverConfig.json');

test('B02 produces stable compiler input', () => {
    const result = generate(base);
    assert.equal(generate(structuredClone(base)), result);
    assert.match(result, /BOARD_CLOCK MCU_CLOCK_PLL1_600MHZ/);
    assert.match(result, /BOARD_PIN_LD2 GPIO_PIN_PD13/);
});
for (const [key, value] of [
    ['board', 'MB1737-A01'], ['clock', 'PLL2'], ['pins.LD2', 'PD10'], ['pins.MISO', 'PA13'],
    ['consoleBaud', 0], ['tickUs', 0], ['watchdog.slowMs', 100], ['watchdog.fastMs', -1],
    ['pwm.duty', 32769], ['pwm.periodUs', 1], ['spi.mode', 4], ['spi.fillByte', 1.5],
    ['spi.dividerCode', 8], ['extra', 99], ['adc.triggerPeriodUs', 1], ['adc.triggerPeriodUs', 199],
    ['adc.triggerPeriodUs', 65536], ['pins', null], ['watchdog', []]
]) {
    test('reject ' + key, () => {
        const c = structuredClone(base);
        const parts = key.split('.');
        if (parts.length === 1) c[key] = value;
        else c[parts[0]][parts[1]] = value;
        assert.throws(() => generate(c));
    });
}

test('software and hardware ADC timing boundaries', () => {
    for (const triggerPeriodUs of [0, 200, 65535]) {
        const c = {...base, adc: {triggerPeriodUs}};
        assert.ok(generate(c).includes('#define BOARD_ADC_TRIGGER_US ' + triggerPeriodUs + 'U'));
    }
});

test('reordering pins leaves the generated file unchanged', () => {
    const pins = Object.fromEntries(Object.entries(base.pins).reverse());
    assert.equal(generate({...base, pins}), generate(base));
});
