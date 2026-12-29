import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';

const JLC_SMT = 'https://jlcpcb.com/api/overseas-pcb-order/v1/shoppingCart/smtGood/selectSmtComponentList';
const UA = 'Mozilla/5.0';

async function searchSmt(keyword, library = '') {
  const res = await fetch(JLC_SMT, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', 'User-Agent': UA, Accept: 'application/json' },
    body: JSON.stringify({ keyword, currentPage: 1, pageSize: 8, componentLibraryType: library }),
  });
  const j = await res.json();
  const list = j?.data?.componentPageInfo?.list || [];
  return list.map(r => ({
    lcsc: r.componentCode,
    lib: r.componentLibraryType,
    stock: r.stockCount,
    mpn: r.componentModelEn,
    pkg: r.componentSpecificationEn,
    desc: r.erpComponentName || r.componentNameEn,
  }));
}

const queries = [
  ['STM32G070CBT6', ''],
  ['MAX31855KASA', ''],
  ['AMS1117-3.3', 'base'],
  ['XL1509-5.0', ''],
  ['LM2596S-5.0', ''],
  ['SS34', 'base'],
  ['S8050', 'base'],
  ['1N4148W', 'base'],
  ['100nF 0603', 'base'],
  ['10uF 0805', 'base'],
  ['10k 0603', 'base'],
  ['1k 0603', 'base'],
  ['EC11', ''],
  ['5.08 2P', ''],
  ['2.54 14P', ''],
  ['5V 继电器', ''],
  ['有源蜂鸣器', ''],
  ['47uH', ''],
  ['10nF 0603', 'base'],
];

for (const [kw, lib] of queries) {
  const rows = await searchSmt(kw, lib);
  console.log(`\n=== ${kw} (${lib || 'all'}) ===`);
  for (const r of rows.slice(0, 4)) {
    console.log(`  ${r.lcsc} | ${r.lib} | stock=${r.stock} | ${r.mpn} | ${r.pkg} | ${r.desc}`);
  }
}

const br = await findBridge();
const wins = await listWindows(br.port);
const wid = wins.activeWindowId;
const counts = await exec(br.port, `
  const schIds = await eda.sch_PrimitiveComponent.getAllPrimitiveId();
  return { schCount: schIds.length };
`, { windowId: wid });
console.log('\nCurrent schematic primitive count:', counts);
