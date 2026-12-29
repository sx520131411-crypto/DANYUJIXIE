import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';

const JLC_SMT = 'https://jlcpcb.com/api/overseas-pcb-order/v1/shoppingCart/smtGood/selectSmtComponentList';
async function searchSmt(keyword, library = '') {
  const res = await fetch(JLC_SMT, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', 'User-Agent': 'Mozilla/5.0', Accept: 'application/json' },
    body: JSON.stringify({ keyword, currentPage: 1, pageSize: 6, componentLibraryType: library }),
  });
  const j = await res.json();
  return (j?.data?.componentPageInfo?.list || []).map(r => ({
    lcsc: r.componentCode, lib: r.componentLibraryType, stock: r.stockCount,
    mpn: r.componentModelEn, pkg: r.componentSpecificationEn, desc: r.erpComponentName || r.componentNameEn,
  }));
}

for (const [kw, lib] of [
  ['LED 0603 Red', 'base'],
  ['LED 0603 Green', 'base'],
  ['LED 0603 Yellow', 'base'],
  ['TS-1187', ''],
  ['6x6mm switch', ''],
  ['active buzzer', ''],
  ['1.5A fuse 1812', ''],
  ['SMD1812P', ''],
  ['2.54 1x14', ''],
  ['2.54 1x4P', ''],
  ['2.54 1x3P', ''],
  ['100uH', ''],
]) {
  const rows = await searchSmt(kw, lib);
  console.log(`\n=== ${kw} (${lib || 'all'}) ===`);
  for (const r of rows.slice(0, 3)) {
    console.log(`  ${r.lcsc} | ${r.lib} | stock=${r.stock} | ${r.mpn} | ${r.pkg} | ${r.desc}`);
  }
}

const br = await findBridge();
const wid = (await listWindows(br.port)).activeWindowId;
const existing = await exec(br.port, `
  const ids = await eda.sch_PrimitiveComponent.getAllPrimitiveId();
  const list = [];
  for (const id of ids) {
    const c = await eda.sch_PrimitiveComponent.get(id);
    list.push({ id, des: c?.designator, name: c?.component?.name, type: c?.componentType });
  }
  const mh = await eda.lib_Device.search('M3', undefined, undefined, undefined, 10, 1);
  const bz = await eda.lib_Device.search('有源蜂鸣器', undefined, undefined, undefined, 8, 1);
  const hdr14 = await eda.lib_Device.search('1x14P 2.54', undefined, undefined, undefined, 8, 1);
  const hdr4 = await eda.lib_Device.search('1x4P 2.54', undefined, undefined, undefined, 8, 1);
  const hdr3 = await eda.lib_Device.search('1x3P 2.54', undefined, undefined, undefined, 8, 1);
  const sw = await eda.lib_Device.search('TS-1187A', undefined, undefined, undefined, 5, 1);
  return {
    existing: list,
    mh: (mh||[]).slice(0,5).map(d=>({name:d.name,lcsc:d.supplierId,uuid:d.uuid,lib:d.libraryUuid})),
    bz: (bz||[]).slice(0,5).map(d=>({name:d.name,lcsc:d.supplierId,uuid:d.uuid,lib:d.libraryUuid})),
    hdr14: (hdr14||[]).slice(0,5).map(d=>({name:d.name,lcsc:d.supplierId,uuid:d.uuid,lib:d.libraryUuid})),
    hdr4: (hdr4||[]).slice(0,5).map(d=>({name:d.name,lcsc:d.supplierId,uuid:d.uuid,lib:d.libraryUuid})),
    hdr3: (hdr3||[]).slice(0,5).map(d=>({name:d.name,lcsc:d.supplierId,uuid:d.uuid,lib:d.libraryUuid})),
    sw: (sw||[]).slice(0,5).map(d=>({name:d.name,lcsc:d.supplierId,uuid:d.uuid,lib:d.libraryUuid})),
  };
`, { windowId: wid });
console.log('\nEDA Library & Existing:', JSON.stringify(existing, null, 2));
