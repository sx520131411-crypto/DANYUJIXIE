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

const queries = [
  ['5.08 3P', ''],
  ['5.08 4P', ''],
  ['2.54 14P 母', ''],
  ['2.54 4P 排针', ''],
  ['2.54 3P 排针', ''],
  ['SRD-05VDC', ''],
  ['HF46F', ''],
  ['继电器 5V', ''],
  ['蜂鸣器 5V', ''],
  ['MLT-8530', ''],
  ['470uF', ''],
  ['220uF 35V', ''],
  ['1k 0603', 'base'],
  ['510R 0603', 'base'],
  ['4.7k 0603', 'base'],
  ['LED 0603 红', 'base'],
  ['LED 0603 绿', 'base'],
  ['LED 0603 黄', 'base'],
  ['轻触开关', 'base'],
  ['自恢复保险丝 1A', ''],
  ['68uH', ''],
  ['4.7uF 0603', 'base'],
  ['M3 定位孔', ''],
];

for (const [kw, lib] of queries) {
  const rows = await searchSmt(kw, lib);
  console.log(`\n=== ${kw} (${lib || 'all'}) ===`);
  for (const r of rows.slice(0, 3)) {
    console.log(`  ${r.lcsc} | ${r.lib} | stock=${r.stock} | ${r.mpn} | ${r.pkg} | ${r.desc}`);
  }
}

const br = await findBridge();
const wins = await listWindows(br.port);
const wid = wins.activeWindowId;

const opened = await exec(br.port, `
  const tabId = await eda.dmt_EditorControl.openDocument('fae7fcabcfc6ece2');
  const doc = await eda.dmt_SelectControl.getCurrentDocumentInfo();
  const ids = await eda.sch_PrimitiveComponent.getAllPrimitiveId();
  return { tabId, doc, schCount: ids.length };
`, { windowId: wid });
console.log('\nOpened P1:', JSON.stringify(opened));
