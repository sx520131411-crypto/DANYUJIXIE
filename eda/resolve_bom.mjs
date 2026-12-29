import { writeFileSync } from 'node:fs';
import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';

const BOM_SPEC = [
  { key: 'STM32G070',  lcsc: 'C529338',   name: 'STM32G070CBT6' },
  { key: 'MAX31855',   lcsc: 'C52028',    name: 'MAX31855KASA+T' },
  { key: 'XL1509_5V',  lcsc: 'C2902368',  name: 'XL1509-5.0' },
  { key: 'AMS1117_33', lcsc: 'C6186',     name: 'AMS1117-3.3' },
  { key: 'SS34',       lcsc: 'C8678',     name: 'SS34' },
  { key: 'L_68UH',     lcsc: 'C9184',     name: 'SM7850-680MT' },
  { key: 'PPTC_24V',   lcsc: 'C12557',    name: 'SMD1812P075TF/24' },
  { key: 'C_220UF',    lcsc: 'C970697',   name: '220uF 35V' },
  { key: 'C_470UF',    lcsc: 'C2033',     name: '470uF 10V' },
  { key: 'C_100NF',    lcsc: 'C14663',    name: '100nF' },
  { key: 'C_10NF',     lcsc: 'C57112',    name: '10nF' },
  { key: 'C_4U7',      lcsc: 'C19666',    name: '4.7uF' },
  { key: 'C_10UF',     lcsc: 'C15850',    name: '10uF' },
  { key: 'C_10UF_50V', lcsc: 'C440198',   name: 'GRM21BR61H106KE43L' },
  { key: 'R_10K',      lcsc: 'C25804',    name: '10k' },
  { key: 'R_1K',       lcsc: 'C21190',    name: '1k' },
  { key: 'R_510R',     lcsc: 'C23193',    name: '510R' },
  { key: 'S8050',      lcsc: 'C2146',     name: 'S8050' },
  { key: 'D_1N4148W',  lcsc: 'C81598',    name: '1N4148W' },
  { key: 'RELAY_5V',   lcsc: 'C35449',    name: 'SRD-05VDC-SL-C' },
  { key: 'BUZZER_5V',  lcsc: 'C781860',   name: 'TMB12A05' },
  { key: 'LED_R',      lcsc: 'C2286',     name: 'KT-0603R' },
  { key: 'LED_G',      lcsc: 'C12624',    name: 'KT-0603G' },
  { key: 'LED_Y',      lcsc: 'C2287',     name: 'KT-0603Y' },
  { key: 'EC11',       lcsc: 'C143790',   name: 'PEC11R-4215F-S0024' },
  { key: 'SW_TACT',    lcsc: 'C2885180',  name: 'TS-1187A-B-E-B' },
  { key: 'HDR_14P',    lcsc: 'C2905490',  name: 'KH-2.54PH180-1X14P-L11.5' },
  { key: 'HDR_4P',     lcsc: 'C46635840', name: 'HX PM2.54-1x4P' },
  { key: 'HDR_3P',     lcsc: 'C54876732', name: 'PM2.54-1x3PWZ-H8.5' },
  { key: 'HDR_2P',     lcsc: 'C55218893', name: 'PM2.54-1x2PLT-H8.5-R' },
  { key: 'TB_508_2P',  lcsc: 'C8465',     name: 'WJ500V-5.08-2P' },
  { key: 'TB_508_3P',  lcsc: 'C72334',    name: 'WJ500V-5.08-03P-14-00A' },
  { key: 'TB_508_4P',  lcsc: 'C42377749', name: 'WJ500V-5.08-04P-14-00A' },
  { key: 'MH_M3',      lcsc: 'C2993494',  name: 'M3' },
];

const br = await findBridge();
if (!br) throw new Error('Bridge not running');
const wid = (await listWindows(br.port)).activeWindowId;
if (!wid) throw new Error('No EasyEDA window connected');

const resolved = await exec(br.port, `
  const SPEC = ${JSON.stringify(BOM_SPEC)};
  const sysLib = await eda.lib_LibrariesList.getSystemLibraryUuid();
  const out = {};
  const failed = [];
  for (const item of SPEC) {
    let devs = [];
    try {
      devs = await eda.lib_Device.searchByProperties({ supplierId: item.lcsc }, sysLib, undefined, undefined, 5, 1) || [];
    } catch (e) {}
    if (!devs.length) {
      try {
        devs = await eda.lib_Device.search(item.lcsc, sysLib, undefined, undefined, 5, 1) || [];
        devs = devs.filter(d => d.supplierId === item.lcsc);
      } catch (e) {}
    }
    if (!devs.length) {
      try {
        devs = await eda.lib_Device.search(item.name, sysLib, undefined, undefined, 5, 1) || [];
      } catch (e) {}
    }
    if (devs.length) {
      const d = devs[0];
      out[item.key] = {
        key: item.key,
        lcsc: d.supplierId || item.lcsc,
        uuid: d.uuid,
        libraryUuid: d.libraryUuid || sysLib,
        name: d.name,
        mfrId: d.manufacturerId || '',
        mfr: d.manufacturer || '',
        fpUuid: d.footprintUuid || '',
      };
    } else {
      failed.push(item);
    }
  }
  return { sysLib, resolvedCount: Object.keys(out).length, total: SPEC.length, failed, out };
`, { windowId: wid }, 120_000);

console.log('Resolved:', resolved.resolvedCount, '/', resolved.total);
if (resolved.failed.length) {
  console.log('FAILED:', JSON.stringify(resolved.failed, null, 2));
}
const outPath = 'C:/Users/m1753/.gemini/antigravity/scratch/danyu_quench_furnace/eda/resolved_bom.json';
writeFileSync(outPath, JSON.stringify(resolved.out, null, 2));
console.log('Saved to', outPath);
