import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';

const br = await findBridge();
const wid = (await listWindows(br.port)).activeWindowId;

const res = await exec(br.port, `
  const g = await eda.lib_Device.search('KT-0603G', undefined, undefined, undefined, 5, 1);
  const y = await eda.lib_Device.search('KT-0603Y', undefined, undefined, undefined, 5, 1);
  const bz5 = await eda.lib_Device.search('TMB12A05', undefined, undefined, undefined, 5, 1);
  const hdr2 = await eda.lib_Device.search('2.54 1x2P', undefined, undefined, undefined, 5, 1);
  const testIds = [
    'C529338',   // STM32G070CBT6
    'C52028',    // MAX31855KASA+T
    'C6186',     // AMS1117-3.3
    'C2902368',  // XL1509-5.0
    'C8678',     // SS34
    'C2146',     // S8050
    'C81598',    // 1N4148W
    'C14663',    // 100nF 0603
    'C57112',    // 10nF 0603
    'C19666',    // 4.7uF 0603
    'C440198',   // 10uF 0805 50V
    'C15850',    // 10uF 0805 25V
    'C970697',   // 220uF 35V SMD
    'C2033',     // 470uF 10V TH (or C2064 470uF 35V)
    'C9184',     // 68uH 1.12A SMD (or C9169 100uH 3A)
    'C25804',    // 10k 0603
    'C21190',    // 1k 0603
    'C23193',    // 510R 0603
    'C23162',    // 4.7k 0603
    'C2286',     // KT-0603R Red LED
    'C143790',   // PEC11R-4215F-S0024 EC11
    'C8465',     // WJ500V-5.08-2P
    'C395741',   // DB2EK-5.08-3P-GN-S (or search WJ500V-5.08-3P)
    'C395748',   // DB2EKA-5.08-4P-GN-S
    'C688861',   // SRD-05VDC-SL-A (5V NO relay)
    'C35449',    // SRD-05VDC-SL-C
    'C20810',    // SMD1812P150TF/16
    'C12557',    // SMD1812P075TF/24 (24V 750mA PPTC)
    'C2905490',  // KH-2.54PH180-1X14P-L11.5 (14P header)
    'C46635840', // 1x4P 2.54mm
    'C54876732', // 1x3P 2.54mm
    'C2885180',  // TS-1187A tactile switch
    'C2993494',  // M3 mounting hole
    'C7544832',  // HYT-1203 IC buzzer
  ];
  const devs = await eda.lib_Device.getByLcscIds(testIds);
  const found = new Set((devs || []).map(d => d.supplierId));
  const missing = testIds.filter(id => !found.has(id));
  return {
    g: (g||[]).slice(0,3).map(d=>({name:d.name,lcsc:d.supplierId})),
    y: (y||[]).slice(0,3).map(d=>({name:d.name,lcsc:d.supplierId})),
    bz5: (bz5||[]).slice(0,3).map(d=>({name:d.name,lcsc:d.supplierId})),
    hdr2: (hdr2||[]).slice(0,3).map(d=>({name:d.name,lcsc:d.supplierId})),
    resolvedCount: found.size,
    missing,
  };
`, { windowId: wid });

console.log(JSON.stringify(res, null, 2));
