import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';
const br = await findBridge();
const wid = (await listWindows(br.port)).activeWindowId;
const r = await exec(br.port, `
  const ids = await eda.sch_PrimitiveComponent.getAllPrimitiveId();
  const sheet = await eda.sch_PrimitiveComponent.get(ids[0]);
  return {
    id: ids[0],
    x: sheet?.x,
    y: sheet?.y,
    rot: sheet?.rotation,
  };
`, { windowId: wid });
console.log(JSON.stringify(r, null, 2));
