'use strict';
// Trace a documented check to a test entry point and an audited image.
// A matching image only identifies a run. Compliance requires separate review.
const fs = require('node:fs');
const path = require('node:path');
const {checkBaseline} = require('./board-evidence.cjs');
const read = p => fs.readFileSync(path.resolve(__dirname,'..',p),'utf8');

function render(table,baseline,audit) {
    checkBaseline(baseline);
    const rows = table.split('## 服务号')[0].split(/\r?\n/).filter(r => /^\| [A-Z][a-z]+ \|/.test(r));
    const coverage = {};
    const images = {};
    for (const name of ['McalBoardTest','EflsBoardTest']) {
        const recorded = baseline.images[name];
        const hash = audit[name];
        if (typeof hash !== 'string' || !/^[0-9A-F]{64}$/.test(hash)) throw Error('Missing build hash: '+name);
        const matched = hash === recorded.sha256;
        images[name] = {sha256:hash, matched, ...(matched ? {log:recorded.log, testLogSha256:recorded.testLogSha256} : {})};
    }
    for (const row of rows) {
        const columns = row.split('|').map(x=>x.trim());
        const [,module,ids,name,description] = columns;
        if (columns.length !== 6 || !description || !/^\d{5}( \d{5})*$/.test(ids) ||
            !/^(Case_|Test_|Run)[A-Za-z0-9_]+$/.test(name)) throw Error('Malformed requirement row: '+row);
        const flash = name.startsWith('Run');
        const part = name.startsWith('Case_');
        const file = flash ? 'tests/efls/board.c' : part ? 'tests/mcal/requirements.c' : 'tests/mcal/board.c';
        const image = flash ? 'EflsBoardTest' : 'McalBoardTest';
        const lines = read(file).split(/\r?\n/);
        const line = lines.findIndex(x => x.includes('static void '+name+'(void)')) + 1;
        const entry = lines.indexOf(part ? 'void Test_Requirements(void)' : 'int main(void)');
        if (!line || entry < 0 || !lines.slice(entry).some(x => x.includes(name+'();'))) {
            throw Error('Unresolved test: '+name);
        }
        for (const number of ids.split(' ')) {
            const id = 'SWS_' + module + '_' + number;
            if (coverage[id]) throw Error('Duplicate requirement: '+id);
            coverage[id] = {file,line,entry:name,image,description};
        }
    }
    if (!rows.length) throw Error('Missing requirement table');
    return {release:'R24-11',scope:'Selected behavior only',images,coverage};
}

if (require.main === module) {
    const [audit,output] = process.argv.slice(2);
    const report = render(read('docs/drivers/trace.md'),JSON.parse(read('docs/drivers/baseline.json')),
        JSON.parse(fs.readFileSync(audit,'utf8')));
    fs.writeFileSync(output,JSON.stringify(report,null,2)+'\n');
    console.log('Verified test mappings: '+Object.keys(report.coverage).length);
}
module.exports = {render};
