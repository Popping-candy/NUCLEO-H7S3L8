'use strict';
const fs = require('node:fs');
const path = require('node:path');
const {test} = require('node:test');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '../..');
function markdown(dir) {
    return fs.readdirSync(dir, {withFileTypes:true}).flatMap(entry => {
        const name = path.join(dir, entry.name);
        return entry.isDirectory() ? markdown(name) : name.endsWith('.md') ? [name] : [];
    });
}

test('local documentation links resolve in the source tree and SDK', () => {
    const files = ['README.md','tests/README.md'].map(p => path.join(root,p))
        .concat(markdown(path.join(root,'docs')));
    const headings = new Map();
    const failures = [];
    for (const file of files) {
        const source = fs.readFileSync(file,'utf8').replace(/```[^]*?```/g,'');
        for (const [,url] of source.matchAll(/\]\(([^\s)]+)\)/g)) {
            if (/^[a-z]+:/i.test(url)) continue;
            const [name,anchor] = decodeURIComponent(url).split('#');
            const target = name ? path.resolve(path.dirname(file),name) : file;
            const error = path.relative(root,file) + ' -> ' + url;
            if ((target !== root && !target.startsWith(root + path.sep)) || !fs.existsSync(target)) {
                failures.push(error);
            } else if (anchor && target.endsWith('.md')) {
                if (!headings.has(target)) {
                    const lines = fs.readFileSync(target,'utf8').match(/^#+ .+$/gm) || [];
                    headings.set(target,new Set(lines.map(line => line.replace(/^#+ /,'').trim()
                        .toLowerCase().replace(/[^\p{L}\p{N}_ -]/gu,'').replaceAll(' ','-'))));
                }
                if (!headings.get(target).has(anchor)) failures.push(error);
            }
        }
    }
    assert.deepEqual(failures,[]);
});
