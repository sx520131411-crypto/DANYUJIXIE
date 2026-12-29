import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';
import { readFileSync, writeFileSync } from 'node:fs';

const bom = JSON.parse(readFileSync('C:/Users/m1753/.gemini/antigravity/scratch/danyu_quench_furnace/eda/resolved_bom.json', 'utf8'));
const br = await findBridge();
const wid = (await listWindows(br.port)).activeWindowId;

// First check what is currently on P1
const initSt = await exec(br.port, `
  const ids = await eda.sch_PrimitiveComponent.getAllPrimitiveId();
  const list = [];
  for (const id of ids) {
    const c = await eda.sch_PrimitiveComponent.get(id);
    list.push({ id, type: c?.componentType, name: c?.component?.name });
    if (c && c.componentType !== 'sheet') await eda.sch_PrimitiveComponent.delete(id);
  }
  return list;
`, { windowId: wid, timeoutMs: 15000 });
console.log('Initial items (cleaned non-sheet):', initSt.length);

const probeKeys = Object.keys(bom);
const out = {};

for (const k of probeKeys) {
  const b = bom[k];
  try {
    const r = await exec(br.port, `
      const dev = await eda.lib_Device.get(${JSON.stringify(b.uuid)}, ${JSON.stringify(b.libraryUuid)});
      if (!dev) return { ok: false, err: 'dev null' };
      const prim = await eda.sch_PrimitiveComponent.create(dev, 400, 1000, undefined, 0, false, true, true);
      if (!prim) return { ok: false, err: 'create null' };
      const id = prim.primitiveId || prim.id;
      const pins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(id);
      await eda.sch_PrimitiveComponent.delete(id);
      return {
        ok: true,
        pins: (pins || []).map(p => ({ num: p.pinNumber, name: p.pinName, dx: Math.round(p.x - 400), dy: Math.round(p.y - 1000) }))
      };
    `, { windowId: wid, timeoutMs: 10000 });
    out[k] = r;
    console.log(k, '->', r.ok ? `OK (${r.pins.length} pins)` : r.err);
  } catch (e) {
    out[k] = { ok: false, err: e.message };
    console.log(k, '-> ERROR:', e.message);
  }
}

try {
  const np = await exec(br.port, `
    const nf = await eda.sch_PrimitiveComponent.createNetFlag('Ground', 'GND', 100, 500, 0, false);
    const nfId = nf.primitiveId || nf.id;
    const nfPins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(nfId);
    await eda.sch_PrimitiveComponent.delete(nfId);
    const np = await eda.sch_PrimitiveComponent.createNetPort('BI', 'TEST_NET', 100, 700, 0, false);
    const npId = np.primitiveId || np.id;
    const npPins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(npId);
    await eda.sch_PrimitiveComponent.delete(npId);
    return {
      nf: (nfPins||[]).map(p=>({dx:p.x-100, dy:p.y-500})),
      np: (npPins||[]).map(p=>({dx:p.x-100, dy:p.y-700})),
    };
  `, { windowId: wid, timeoutMs: 10000 });
  out._netPins = np;
  console.log('netPins:', JSON.stringify(np));
} catch (e) {
  console.log('netPins ERROR:', e.message);
}

writeFileSync('C:/Users/m1753/.gemini/antigravity/scratch/danyu_quench_furnace/eda/probe_pins_result.json', JSON.stringify(out, null, 2));
