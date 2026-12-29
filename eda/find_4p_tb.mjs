import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';
const br = await findBridge();
const wid = (await listWindows(br.port)).activeWindowId;
const r = await exec(br.port, `
  const sysLib = await eda.lib_LibrariesList.getSystemLibraryUuid();
  const a = await eda.lib_Device.search('5.08-4P', sysLib, undefined, undefined, 15, 1) || [];
  const b = await eda.lib_Device.search('WJ500V', sysLib, undefined, undefined, 15, 1) || [];
  return {
    a: a.map(d => ({ name: d.name, lcsc: d.supplierId, uuid: d.uuid, lib: d.libraryUuid || sysLib })),
    b: b.map(d => ({ name: d.name, lcsc: d.supplierId, uuid: d.uuid, lib: d.libraryUuid || sysLib })),
  };
`, { windowId: wid });
console.log(JSON.stringify(r, null, 2));
