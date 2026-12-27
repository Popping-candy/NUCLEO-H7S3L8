'use strict';
// ECUC values for the supported board subset. No external module definitions are bundled.
const fs = require('node:fs');
const path = require('node:path');
const {generate} = require('./configure-drivers.cjs');
const {createHash} = require('node:crypto');
const hash = content => createHash('sha256').update(content).digest('hex');
const layout = require('../Board/MemoryLayout.json');
const definitions = {
    MemInstanceId:['00007','INTEGER'], MemEraseSectorSize:['00013','INTEGER'],
    MemMinReadSize:['00011','INTEGER'], MemNumberOfSectors:['00010','INTEGER'],
    MemStartAddress:['00014','INTEGER'], MemWritePageSize:['00012','INTEGER'],
    FlsBaseAddress:['00169','INTEGER'],
    FlsTotalSize:['00170','INTEGER'],
    FlsMaxReadFastMode:['00275','INTEGER'],
    FlsMaxReadNormalMode:['00276','INTEGER'],
    FlsMaxWriteFastMode:['00277','INTEGER'],
    FlsMaxWriteNormalMode:['00278','INTEGER'],
    FlsNumberOfSectors:['00280','INTEGER'],
    FlsPageSize:['00281','INTEGER'],
    FlsSectorSize:['00282','INTEGER'],
    FlsBlankCheckApi:['00319','BOOLEAN'],
    FlsCancelApi:['00285','BOOLEAN'],
    FlsCompareApi:['00286','BOOLEAN'],
    FlsDevErrorDetect:['00287','BOOLEAN'],
    FlsEraseVerificationEnabled:['00321','BOOLEAN'],
    FlsGetJobResultApi:['00289','BOOLEAN'],
    FlsGetStatusApi:['00290','BOOLEAN'],
    FlsSetModeApi:['00291','BOOLEAN'],
    FlsUseInterrupts:['00292','BOOLEAN'],
    FlsVersionInfoApi:['00293','BOOLEAN'],
    FlsWriteVerificationEnabled:['00320','BOOLEAN'],
    FlsDefaultMode:['00318','ENUMERATION'],
    DioPortId:['00145','INTEGER'], DioChannelId:['00147','INTEGER'],
    GptChannelId:['00308','INTEGER'], GptChannelMode:['00309','ENUMERATION'],
    GptChannelTickFrequency:['00331','FLOAT'], GptChannelTickValueMax:['00332','INTEGER'],
    GptEnableWakeup:['00311','BOOLEAN'],
    PwmChannelClass:['00136','ENUMERATION'], PwmChannelId:['00137','INTEGER'],
    PwmDutycycleDefault:['00138','INTEGER'], PwmIdleState:['00122','ENUMERATION'],
    SpiCancelApi:['00226','BOOLEAN'], SpiDevErrorDetect:['00228','BOOLEAN'],
    SpiHwStatusApi:['00229','BOOLEAN'], SpiInterruptibleSeqAllowed:['00230','BOOLEAN'],
    SpiSupportConcurrentSyncTransmit:['00237','BOOLEAN'], SpiVersionInfoApi:['00232','BOOLEAN'],
    SpiChannelBuffersAllowed:['00227','INTEGER'], SpiLevelDelivered:['00231','INTEGER'],
    SpiBaudrate:['00208','FLOAT'], SpiCsBehavior:['00249','ENUMERATION'],
    SpiCsIdentifier:['00209','STRING'], SpiCsPolarity:['00210','ENUMERATION'],
    SpiCsSelection:['00239','ENUMERATION'], SpiDataShiftEdge:['00211','ENUMERATION'],
    SpiEnableCs:['00212','BOOLEAN'], SpiHwUnit:['00217','ENUMERATION'],
    SpiShiftClockIdleLevel:['00213','ENUMERATION'], SpiChannelId:['00200','INTEGER'],
    SpiChannelType:['00201','ENUMERATION'], SpiDataWidth:['00202','INTEGER'],
    SpiDefaultData:['00203','INTEGER'], SpiEbMaxLength:['00204','INTEGER'],
    SpiIbNBuffers:['00205','INTEGER'], SpiTransferStart:['00206','ENUMERATION'],
    SpiJobId:['00219','INTEGER'], SpiJobPriority:['00220','INTEGER'],
    SpiChannelIndex:['00234','INTEGER'], SpiInterruptibleSequence:['00222','BOOLEAN'],
    SpiSequenceId:['00224','INTEGER'], SpiMaxHwUnit:['00236','INTEGER'],
    SpiChannelAssignment:['00215','REFERENCE'], SpiDeviceAssignment:['00216','REFERENCE'],
    SpiJobAssignment:['00221','REFERENCE'],
    PwmPeriodDefault:['00124','FLOAT'], PwmPolarity:['00125','ENUMERATION']
};

function spiContainers(config) {
    const {mode,dividerCode,fillByte} = config.spi;
    const ref = (key,name) => ({key,value:'/H7Drivers/Spi/Bus/' + name});
    const channels = ['EB','IB'];
    const children = [
        {name:'Shield',def:'SpiExternalDevice',values:{
            SpiBaudrate:64000000 / (2 << dividerCode), SpiCsBehavior:'CS_KEEP_ASSERTED',
            SpiCsIdentifier:config.pins.CS, SpiCsPolarity:'LOW', SpiCsSelection:'CS_VIA_GPIO',
            SpiEnableCs:true, SpiHwUnit:'CSIB0', SpiShiftClockIdleLevel:mode & 2 ? 'HIGH' : 'LOW',
            SpiDataShiftEdge:mode & 1 ? 'LEADING' : 'TRAILING'
        }},
        ...channels.map((label,i) => ({name:label,def:'SpiChannel',values:{
            SpiChannelId:i, SpiChannelType:label, SpiDataWidth:8, SpiDefaultData:fillByte,
            SpiTransferStart:'MSB', ...(i ? {SpiIbNBuffers:16} : {SpiEbMaxLength:65535})
        }})),
        ...channels.map((label,i) => ({name:'Job'+i, def:'SpiJob',
            values:{SpiJobId:i, SpiJobPriority:i ? 0 : 3}, refs:[ref('SpiDeviceAssignment','Shield')],
            children:[{name:'Data',def:'SpiChannelList',values:{SpiChannelIndex:0},
                refs:[ref('SpiChannelAssignment',label)]}]
        })),
        ...[[0],[1],[0,1]].map((jobs,i) => ({name:'Seq'+i,def:'SpiSequence',
            values:{SpiSequenceId:i,SpiInterruptibleSequence:false},
            refs:jobs.map(job => ref('SpiJobAssignment','Job'+job))
        }))
    ];
    return [
        {name:'General', def:'SpiGeneral', values:{
            SpiCancelApi:true, SpiDevErrorDetect:true, SpiHwStatusApi:true, SpiInterruptibleSeqAllowed:false,
            SpiSupportConcurrentSyncTransmit:false, SpiVersionInfoApi:true, SpiChannelBuffersAllowed:2,
            SpiLevelDelivered:2
        }},
        {name:'Bus', def:'SpiDriver', children},
        {name:'Published', def:'SpiPublishedInformation', values:{SpiMaxHwUnit:1}}
    ];
}

function flsContainers() {
    const base = Number(layout.internalBase) + Number(layout.hbootSize);
    const size = Number(layout.internalSize) - Number(layout.hbootSize);
    if (base !== 0x0800E000 || size !== 8192) throw Error('Review the Fls partition');
    return [
        {name:'General',def:'FlsGeneral',values:{
            FlsBaseAddress:base,FlsTotalSize:size,FlsBlankCheckApi:true,FlsCancelApi:true,
            FlsCompareApi:true,FlsDevErrorDetect:true,FlsEraseVerificationEnabled:true,
            FlsGetJobResultApi:true,FlsGetStatusApi:true,FlsSetModeApi:true,FlsUseInterrupts:false,
            FlsVersionInfoApi:true,FlsWriteVerificationEnabled:true
        }},
        {name:'Data',def:'FlsConfigSet',values:{
            FlsDefaultMode:'MEMIF_MODE_SLOW',FlsMaxReadFastMode:512,FlsMaxReadNormalMode:128,
            FlsMaxWriteFastMode:64,FlsMaxWriteNormalMode:16
        },children:[{name:'Sectors',def:'FlsSectorList',children:[
            {name:'Sector7',def:'FlsSector',values:{FlsNumberOfSectors:1,FlsPageSize:16,FlsSectorSize:size}}
        ]}]}
    ];
}

function model(config) {
    const ports = new Map();
    for (const name of ['LD1','LD2','LD3','B2']) {
        const pin = config.pins[name];
        const port = pin.charCodeAt(1) - 65;
        if (!ports.has(port)) ports.set(port, {name:'GPIO' + pin[1], def:'DioPort',
            values:{DioPortId:port}, children:[]});
        ports.get(port).children.push({name, def:'DioChannel',
            values:{DioChannelId:port * 16 + Number(pin.slice(2))}});
    }
    return {
        Spi:spiContainers(config),
        Fls:flsContainers(),
        Mem:{name:'Internal', def:'MemInstance',values:{MemInstanceId:0},children:[
            {name:'Data',def:'MemSectorBatch',values:{
                MemEraseSectorSize:8192,MemMinReadSize:1,MemNumberOfSectors:1,
                MemStartAddress:Number(layout.internalBase)+Number(layout.hbootSize),MemWritePageSize:16
            }}
        ]},
        Dio:{name:'BoardPins',def:'DioConfig',children:[...ports.values()]},
        Gpt:{name:'Demo',def:'GptChannelConfigSet',children:['Tick','Alarm'].map((name,index) => ({
            name, def:'GptChannelConfiguration', values:{
                GptChannelId:index, GptChannelMode:index ? 'GPT_CH_MODE_ONESHOT' : 'GPT_CH_MODE_CONTINUOUS',
                GptChannelTickFrequency:1000000, GptChannelTickValueMax:4294967295, GptEnableWakeup:false
            }}))},
        Pwm:{name:'BoardPwm',def:'PwmChannelConfigSet',children:[{name:'LD2',def:'PwmChannel',values:{
            PwmChannelClass:'PWM_VARIABLE_PERIOD', PwmChannelId:0, PwmDutycycleDefault:config.pwm.duty,
            PwmIdleState:'PWM_LOW', PwmPeriodDefault:(config.pwm.periodUs / 1000000).toFixed(6),
            PwmPolarity:'PWM_HIGH'
        }}]}
    };
}

function render(config) {
    const header = generate(config); // apply the same allowlist and cross-field checks as C
    const lines = ['<?xml version="1.0" encoding="UTF-8"?>'];
    const entries = [];
    let depth = 0;
    const line = value => lines.push('  '.repeat(depth) + value);
    const tag = (name,body,attrs='') => {
        line('<' + name + attrs + '>');
        depth++;
        body();
        depth--;
        line('</' + name + '>');
    };
    const ref = (dest,p) => line('<DEFINITION-REF DEST="ECUC-' + dest + '-DEF">' + p + '</DEFINITION-REF>');
    function container(module, item, base, location) {
        const def = base + '/' + item.def;
        const instance = location + '/' + item.name;
        tag('ECUC-CONTAINER-VALUE', () => {
            line('<SHORT-NAME>' + item.name + '</SHORT-NAME>');
            ref('PARAM-CONF-CONTAINER',def);
            if (item.values) tag('PARAMETER-VALUES', () => {
                for (const [key,value] of Object.entries(item.values)) {
                    const [id,type] = definitions[key];
                    const definition = def + '/' + key;
                    const kind = type === 'ENUMERATION' || type === 'STRING' ? 'TEXTUAL' : 'NUMERICAL';
                    tag('ECUC-' + kind + '-PARAM-VALUE', () => {
                        ref(type + '-PARAM',definition);
                        line('<VALUE>' + value + '</VALUE>');
                    });
                    entries.push({instance,definition,id:'ECUC_' + module + '_' + id,type,value:String(value)});
                }
            });
            if (item.refs) tag('REFERENCE-VALUES', () => {
                for (const {key,value} of item.refs) {
                    const [id,type] = definitions[key];
                    const definition = def + '/' + key;
                    tag('ECUC-REFERENCE-VALUE', () => {
                        ref(type,definition);
                        line('<VALUE-REF DEST="ECUC-CONTAINER-VALUE">' + value + '</VALUE-REF>');
                    });
                    entries.push({instance,definition,id:'ECUC_' + module + '_' + id,type,value});
                }
            });
            if (item.children) tag('SUB-CONTAINERS', () => {
                for (const child of item.children) container(module,child,def,instance);
            });
        });
    }
    tag('AUTOSAR', () => tag('AR-PACKAGES', () => tag('AR-PACKAGE', () => {
        line('<SHORT-NAME>H7Drivers</SHORT-NAME>');
        tag('ELEMENTS', () => {
            for (const [module,item] of Object.entries(model(config))) {
                const base = '/AUTOSAR/EcucDefs/' + module;
                tag('ECUC-MODULE-CONFIGURATION-VALUES', () => {
                    line('<SHORT-NAME>' + module + '</SHORT-NAME>');
                    ref('MODULE',base);
                    tag('CONTAINERS', () => {
                        for (const root of [item].flat()) container(module,root,base,'/H7Drivers/' + module);
                    });
                });
            }
        });
    })), ' xmlns="http://autosar.org/schema/r4.0"');
    const xml = lines.join('\n') + '\n';
    const trace = {release:'R24-11',subset:true,headerSha256:hash(header),arxmlSha256:hash(xml),entries};
    return {xml,trace};
}

module.exports = {render};
if (require.main === module) {
    const {xml,trace} = render(JSON.parse(fs.readFileSync(process.argv[2],'utf8')));
    const folder = process.argv[3];
    fs.mkdirSync(folder,{recursive:true});
    for (const [name,value] of [['BoardValues.arxml',xml],['BoardValues.trace.json',JSON.stringify(trace,null,2)+'\n']]) {
        const dest = path.join(folder,name);
        if (!fs.existsSync(dest) || fs.readFileSync(dest,'utf8') !== value) fs.writeFileSync(dest,value);
    }
}
