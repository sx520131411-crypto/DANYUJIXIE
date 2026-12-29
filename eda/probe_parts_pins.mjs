import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';
import { readFileSync } from 'node:fs';

const bom = JSON.parse(readFileSync('C:/Users/m1753/.gemini/antigravity/scratch/danyu_quench_furnace/eda/resolved_bom.json', 'utf8'));
const br = await findBridge();
const wid = (await listWindows(br.port)).activeWindowId;

const probeKeys = [
  'STM32G070', 'MAX31855', 'XL1509_5V', 'AMS1117_33',
  'SS34', 'S8050', 'D_1N4148W', 'RELAY_5V', 'BUZZER_5V',
  'LED_R', 'EC11', 'SW_TACT', 'R_10K', 'C_100NF', 'C_220UF',
  'HDR_14P', 'TB_508_2P', 'MH_M3',
];

const res = await exec(br.port, `
  const bom = ${JSON.stringify(bom)};
  const keys = ${JSON.stringify(probeKeys)};
  const out = {};
  const createdIds = [];
  // Clean up any leftover non-sheet items from interrupted probe
  for (const eid of (await eda.sch_PrimitiveComponent.getAllPrimitiveId())) {
    const ec = await eda.sch_PrimitiveComponent.get(eid);
    if (ec && ec.componentType !== 'sheet') await eda.sch_PrimitiveComponent.delete(eid);
  }
  let x = 300;
  for (const k of keys) {
    const b = bom[k];
    const dev = await eda.lib_Device.get(b.uuid, b.libraryUuid);
    const prim = await eda.sch_PrimitiveComponent.create(dev, x, 1000, undefined, 0, false, true, true);
    const id = prim.primitiveId || prim.id;
    createdIds.push(id);
    const pins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(id);
    out[k] = (pins || []).map(p => ({ num: p.pinNumber, name: p.pinName, dx: Math.round(p.x - x), dy: Math.round(p.y - 1000) }));
    x += 200;
  }
  const nf = await eda.sch_PrimitiveComponent.createNetFlag('Ground', 'GND', 100, 500, 0, false);
  const nfId = nf.primitiveId || nf.id;
  createdIds.push(nfId);
  const nfPins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(nfId);

  const np = await eda.sch_PrimitiveComponent.createNetPort('BI', 'TEST_NET', 100, 700, 0, false);
  const npId = np.primitiveId || np.id;
  createdIds.push(npId);
  const npPins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(npId);

  for (const id of createdIds) {
    await eda.sch_PrimitiveComponent.delete(id);
  }
  return {
    parts: out,
    netFlagPin: (nfPins||[]).map(p=>({dx:p.x-100, dy:p.y-500})),
    netPortPin: (npPins||[]).map(p=>({dx:p.x-100, dy:p.y-700})),
  };
`, { windowId: wid, timeoutMs: 120_000 });

console.log(JSON.stringify(res, null, 2));
