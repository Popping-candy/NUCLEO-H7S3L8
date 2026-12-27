'use strict';
// Read GCC VCG reports from a clean single-image -DSTACK_ANALYSIS=ON build.
// Only compiler-visible calls contribute to the totals. Unknown edges stay explicit.
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const layout = require('../Board/MemoryLayout.json');
const nameOf = title => title.slice(title.lastIndexOf(':') + 1);

function walk(dir) {
    return fs.readdirSync(dir, {withFileTypes:true}).flatMap(entry => {
        const file = path.join(dir, entry.name);
        return entry.isDirectory() ? walk(file) : file.endsWith('.ci') ? [file] : [];
    });
}

function parse(reports, callbacks = {}, guards = {}) {
    const frames = new Map();
    const edges = new Map();
    for (const body of reports) {
        for (const line of body.split(/\r?\n/)) {
            const node = line.match(/^node: \{ title: "([^"]+)" label: ".*\\n(\d+) bytes \(([^)]+)\)"/);
            if (node) {
                if (!node[3].startsWith('static')) throw Error('Dynamic stack frame: ' + node[1]);
                if (frames.has(node[1])) throw Error('Ambiguous definition: ' + node[1]);
                frames.set(node[1], Number(node[2]));
            }
            const edge = line.match(/^edge: \{ sourcename: "([^"]+)" targetname: "([^"]+)"/);
            if (edge) {
                if (!edges.has(edge[1])) edges.set(edge[1], new Set());
                edges.get(edge[1]).add(edge[2]);
            }
        }
    }
    // Resolve the configured subset only. Require exact source-relative
    // suffixes for local functions (e.g. two distinct functions named Tick).
    const resolve = id => {
        const matches = [...frames.keys()].filter(k => k === id || k.replaceAll('\\','/').endsWith('/' + id));
        if (matches.length !== 1) throw Error('Unknown or ambiguous callback binding: ' + id);
        return matches[0];
    };
    const indirect = new Map();
    for (const [source, group] of Object.entries(guards)) {
        if (!Object.hasOwn(callbacks, source) || !/^[A-Za-z]+$/.test(group)) throw Error("Unknown dispatch guard: " + source);
    }
    for (const [source, targets] of Object.entries(callbacks)) {
        const calls = edges.get(resolve(source));
        if (!calls?.has('__indirect_call') || targets.length === 0) throw Error('No indirect call: ' + source);
        calls.delete('__indirect_call');
        indirect.set(resolve(source), {group:guards[source], targets:targets.map(resolve)});
    }
    function analyze(root) {
        if (!frames.has(root)) throw Error('Missing stack frame: ' + root);
        const unknown = new Set(), pathSet = new Set(), cache = new Map();
        function visit(id, active = []) {
            // Include every direct call and every nested API frame. Only
            // suppress the second invocation of a documented guarded hook.
            const key = JSON.stringify([id, active]);
            if (pathSet.has(key)) throw Error('Recursive call path at ' + id);
            if (cache.has(key)) return cache.get(key);
            pathSet.add(key);
            let deepest = {bytes:0, chain:[]};
            function follow(next, scope) {
                if (!frames.has(next)) {
                    unknown.add(nameOf(id) + ' -> ' + nameOf(next));
                    return;
                }
                const child = visit(next, scope);
                if (child.bytes > deepest.bytes || deepest.chain.length === 0) deepest = child;
            }
            for (const next of edges.get(id) || []) follow(next, active);
            const cb = indirect.get(id);
            if (cb && !active.includes(cb.group)) {
                const scope = cb.group ? active.concat(cb.group) : active;
                for (const next of cb.targets) follow(next, scope);
            }
            pathSet.delete(key);
            const result = {bytes:frames.get(id) + deepest.bytes, chain:[nameOf(id), ...deepest.chain]};
            cache.set(key, result);
            return result;
        }
        return {...visit(root), unresolved:[...unknown].sort()};
    }
    return {analyze, frames};
}

function report(dir, elf) {
    const files = ['H7Drivers.dir','NUCLEO-H7S3L8.dir'].flatMap(d => walk(path.join(dir, 'CMakeFiles', d)));
    const reports = files.map(file => fs.readFileSync(file, 'utf8'));
    const mcal = path.basename(elf) === 'McalBoardTest.elf';
    const board = (...names) => names.map(n => 'tests/mcal/board.c:' + n);
    const guards = mcal ? {
        Can_MainFunction_Mode:'can', Can_MainFunction_Write:'can', Can_MainFunction_Read:'can',
        'Drivers/Eth/Eth.c:Eth_Confirm':'eth', Eth_Receive:'eth',
        'Drivers/Services/Det.c:Det_Log.isra.0':'det'
    } : {};
    const bindings = mcal ? {
        'Drivers/Services/Det.c:Det_Log.isra.0':['tests/mcal/requirements.c:Hook'],
        Test_Requirements:['Det','Dio','Port','Gpt','Adc','Can','Eth','Fls','Ocu','Pwm','Wdg','Spi','Icu','Mcu']
            .map(n => n + '_GetVersionInfo'),
        Can_MainFunction_Mode:board('ChainMode'),
        Can_MainFunction_Read:board('Rx','ChainRx','CanFifoRx'),
        Can_MainFunction_Write:board('Tx','ChainTx','ChainMode'),
        'Drivers/Eth/Eth.c:Eth_Confirm':board('EthernetTx','ChainEthTx'),
        Eth_Receive:board('EthernetRx','ChainEthRx'),
        'Drivers/Serial/Spi.c:Spi_Service':board('SpiSelect'),
        'Drivers/Serial/Spi.c:Spi_EndJob':board('SpiSelect'),
        'Drivers/Serial/Spi.c:Spi_Notify':board('SpiJobEb','SpiJobIb','SpiSeqEb','SpiSeqIb','SpiSeqBoth'),
        'Drivers/Timer/Gpt.c:Gpt_Interrupt':['tests/mcal/requirements.c:Notify',
            'tests/mcal/board.c:Wake','tests/mcal/board.c:Alarm','tests/mcal/board.c:Tick','tests/mcal/board.c:StressTick'],
        EXTI13_IRQHandler:['tests/mcal/board.c:Button'],
        TIM4_IRQHandler:['tests/mcal/board.c:PwmEvent','tests/mcal/board.c:StressPwm'],
        TIM12_IRQHandler:['tests/mcal/board.c:Stamp','tests/mcal/board.c:StressIcu'],
        TIM15_IRQHandler:['tests/mcal/board.c:CompareA','tests/mcal/board.c:CompareB','tests/mcal/board.c:StressCompare'],
        Adc_MainFunction:['tests/mcal/board.c:Converted']
    } : {};
    if (reports.some(s => s.replaceAll('\\','/').includes('tests/efls/board.c:JobEnd'))) {
        const source = 'Drivers/Fls/hal/Fls.c:Fls_Finish';
        bindings[source] = ['tests/efls/board.c:JobEnd','tests/efls/board.c:JobError'];
        guards[source] = 'fls';
    }
    const {analyze} = parse(reports,bindings,guards);
    const symbols = execFileSync('arm-none-eabi-nm', ['--defined-only',elf], {encoding:'utf8'});
    const irq = [...symbols.matchAll(/^[0-9a-f]+ T (\w+_IRQHandler)\r?$/gm)].map(m => m[1]);
    const roots = Object.fromEntries(['main', 'SystemInit', 'Cdd_Fault_Save', ...irq].map(n => [n, analyze(n)]));
    const largest = Math.max(0, ...irq.map(n => roots[n].bytes));
    const exceptionFrame = 108; // Extended FP context plus one possible alignment word.
    const budget = Number(layout.appStackTop) - Number(layout.appStackStart);
    const estimate = roots.main.bytes + largest + exceptionFrame;
    return {image:path.basename(elf), roots, bindings, guards, budget, largestLinkedIrq:largest,
        exceptionFrame, mainWithOneException:estimate, emergencyStack:448,
        reviewRequired:true,
        limitations:'Compiler-visible frames only. Review unresolved calls, assembly, libraries, startup, preemption and exception nesting.'};
}
module.exports = {parse, report};
if (require.main === module) {
    const result = report(process.argv[2], process.argv[3]);
    const body = JSON.stringify(result, null, 2) + '\n';
    if (process.argv[4]) fs.writeFileSync(process.argv[4],body);
    else process.stdout.write(body);
    if (result.mainWithOneException > result.budget || result.roots.Cdd_Fault_Save.bytes > result.emergencyStack) {
        throw Error('Visible frames exceed the linked stack budget');
    }
}
