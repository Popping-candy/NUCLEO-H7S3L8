'use strict';

const fs = require('node:fs');
const path = require('node:path');
const schema = require('../Board/DriverConfig.schema.json');

// The board schema deliberately uses this small subset. Reject unsupported
// keywords so a future constraint cannot be silently ignored during a build.
const keywords = new Set(['$schema','title','description','type','properties','required',
    'additionalProperties','minimum','maximum','anyOf','enum','const']);
function validate(value, rule, field) {
    if (Object.keys(rule).some(k => !keywords.has(k))) throw Error('Unknown schema keyword at ' + field);
    let valid;
    if (rule.type === 'object') {
        valid = value !== null && typeof value === 'object' && !Array.isArray(value);
        if (valid) {
            if (rule.additionalProperties === false) {
                for (const key of Object.keys(value)) {
                    if (!Object.hasOwn(rule.properties,key)) throw Error('Unexpected key: ' + field + '.' + key);
                }
            }
            for (const key of rule.required) {
                if (!Object.hasOwn(value,key)) throw Error('Missing key: ' + field + '.' + key);
                validate(value[key], rule.properties[key], field + '.' + key);
            }
        }
    } else if (rule.type === 'integer') {
        valid = Number.isSafeInteger(value) && value >= rule.minimum && value <= rule.maximum;
    } else if (Object.hasOwn(rule,'const')) valid = value === rule.const;
    else if (rule.enum) valid = rule.enum.includes(value);
    else if (rule.anyOf) {
        valid = rule.anyOf.some(branch => {
            try { validate(value, branch, field); return true; }
            catch (error) { if (error instanceof RangeError) return false; throw error; }
        });
    } else throw Error('Unsupported schema at ' + field);
    if (!valid) throw new RangeError('Invalid value at ' + field);
}

function generate(c) {
    validate(c, schema, 'boardConfig');
    if (c.watchdog.fastMs >= c.watchdog.slowMs) throw Error('Watchdog fastMs must be less than slowMs');
    if (new Set(Object.values(c.pins)).size !== Object.keys(c.pins).length) throw Error('Pin conflict');
    const constants = {
        CLOCK: 'MCU_CLOCK_' + c.clock, BAUD: c.consoleBaud, TICK_US: c.tickUs,
        DEBOUNCE_MS: c.buttonDebounceMs, STEP_MS: c.ledStepMs,
        PWM_PERIOD: c.pwm.periodUs, PWM_DUTY: c.pwm.duty,
        WDG_FAST: c.watchdog.fastMs, WDG_SLOW: c.watchdog.slowMs,
        WDG_INITIAL: c.watchdog.initialTimeoutMs, SPI_MODE: c.spi.mode,
        SPI_DIV: c.spi.dividerCode, SPI_FILL: c.spi.fillByte,
        ADC_TRIGGER_US: c.adc.triggerPeriodUs
    };
    for (const signal of schema.properties.pins.required) constants['PIN_' + signal] = 'GPIO_PIN_' + c.pins[signal];
    const lines = ['/* Generated from Board/DriverConfig.json. */',
        '#ifndef BOARD_DRIVER_CFG_H', '#define BOARD_DRIVER_CFG_H'];
    for (const [key, value] of Object.entries(constants)) {
        lines.push('#define BOARD_' + key + ' ' + value + (typeof value === 'number' ? 'U' : ''));
    }
    return lines.concat('#endif', '').join('\n');
}

module.exports = { generate };
if (require.main === module) {
    const header = generate(JSON.parse(fs.readFileSync(process.argv[2], 'utf8')));
    const output = process.argv[3];
    fs.mkdirSync(path.dirname(output), { recursive: true });
    if (!fs.existsSync(output) || fs.readFileSync(output, 'utf8') !== header) {
        fs.writeFileSync(output, header);
    }
}
