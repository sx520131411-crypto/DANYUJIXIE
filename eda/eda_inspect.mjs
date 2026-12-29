import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';

const br = await findBridge();
if (!br) throw new Error('No EasyEDA bridge found');
const wins = await listWindows(br.port);
const wid = wins.activeWindowId;
console.log('Bridge port:', br.port, 'Active window:', wid);

const res = await exec(br.port, `
  const proj = await eda.dmt_Project.getCurrentProjectInfo().catch(() => null);
  const doc = await eda.dmt_SelectControl.getCurrentDocumentInfo().catch(() => null);
  const boards = await eda.dmt_Board.getAllBoardsInfo().catch(() => null);
  const teams = await eda.dmt_Team.getAllTeamsInfo().catch(() => null);
  return { proj, doc, boards, teams };
`, { windowId: wid });

console.log(JSON.stringify(res, null, 2));
