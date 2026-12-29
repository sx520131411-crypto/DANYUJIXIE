import { findBridge, listWindows, exec } from 'file:///C:/Users/m1753/.codex/integrations/easyeda-pro-mcp/src/bridge-client.mjs';
import { readFileSync, writeFileSync } from 'node:fs';

const WIN_ID = '3bba8c47-9b5e-4969-b6f1-02851f610606';
const SCH_P1 = 'fae7fcabcfc6ece2';
const bom = JSON.parse(readFileSync('C:/Users/m1753/.gemini/antigravity/scratch/danyu_quench_furnace/eda/resolved_bom.json', 'utf8'));

const br = await findBridge();
if (!br) throw new Error('No bridge');
const wins = await listWindows(br.port);
const targetWin = wins.windows.find(w => w.windowId === WIN_ID)?.windowId || wins.activeWindowId;
console.log('Using window:', targetWin);

// 1. Open P1, show toast, clean any leftover non-sheet items, draw 6 section frames & titles
const FRAMES = [
  { x: 60,   y: 1200, w: 980,  h: 1020, title: '一、电源电路 (24V -> 5V -> 3.3V)' },
  { x: 1070, y: 920,  w: 1100, h: 1300, title: '二、主控最小系统 (STM32G070CBT6)' },
  { x: 2200, y: 1200, w: 1040, h: 1020, title: '三、3.4寸SPI屏、EC11编码器与启停按键' },
  { x: 60,   y: 80,   w: 980,  h: 1090, title: '四、双路K型热电偶测温 (MAX31855x2)' },
  { x: 1070, y: 80,   w: 800,  h: 810,  title: '五、安全联锁输入 & 安装孔' },
  { x: 1900, y: 80,   w: 1340, h: 1090, title: '六、SSR/主接触器/三色灯/蜂鸣器输出驱动' },
];

await exec(br.port, `
  await eda.dmt_EditorControl.openDocument('${SCH_P1}');
  eda.sys_Message.showToastMessage('已接入嘉立创EDA：正在绘制《ai电热炉》原理图...');
  for (const id of await eda.sch_PrimitiveComponent.getAllPrimitiveId()) {
    const c = await eda.sch_PrimitiveComponent.get(id);
    if (c && c.componentType !== 'sheet') await eda.sch_PrimitiveComponent.delete(id);
  }
  for (const id of await eda.sch_PrimitiveWire.getAllPrimitiveId().catch(()=>[])) {
    await eda.sch_PrimitiveWire.delete(id);
  }
  for (const id of await eda.sch_PrimitiveRectangle.getAllPrimitiveId().catch(()=>[])) {
    await eda.sch_PrimitiveRectangle.delete(id);
  }
  for (const id of await eda.sch_PrimitiveText.getAllPrimitiveId().catch(()=>[])) {
    await eda.sch_PrimitiveText.delete(id);
  }
  const frames = ${JSON.stringify(FRAMES)};
  for (const f of frames) {
    await eda.sch_PrimitiveRectangle.create(f.x, f.y + f.h, f.w, f.h, 10, 0, '#4A607A', null, 2);
    await eda.sch_PrimitiveText.create(f.x + 20, f.y + f.h - 35, f.title, 0, '#0B5394', undefined, 16, true);
  }
  return { ok: true };
`, { windowId: targetWin, timeoutMs: 60000 });
console.log('Frames & toast done.');

// Component placement list (SCH units: 10mil; +Y is UP in A4 3304x2338)
const PARTS = [
  // Block A: Power (x: 80..1020, y: 1230..2150)
  { des: 'J1',      key: 'TB_508_2P',  val: '24V_IN',      x: 160,  y: 2040, rot: 0 },
  { des: 'F1',      key: 'PPTC_24V',   val: '750mA/24V',   x: 320,  y: 2060, rot: 0 },
  { des: 'D1',      key: 'SS34',       val: 'SS34',        x: 470,  y: 2060, rot: 0 },
  { des: 'C1',      key: 'C_220UF',    val: '220uF/35V',   x: 610,  y: 1940, rot: 0 },
  { des: 'C26',     key: 'C_10UF_50V', val: '10uF/50V',    x: 730,  y: 1940, rot: 0 },
  { des: 'C2',      key: 'C_100NF',    val: '100nF',       x: 840,  y: 1940, rot: 0 },
  { des: 'U4',      key: 'XL1509_5V',  val: 'XL1509-5.0',  x: 360,  y: 1660, rot: 0 },
  { des: 'D2',      key: 'SS34',       val: 'SS34',        x: 610,  y: 1580, rot: 90 },
  { des: 'L1',      key: 'L_68UH',     val: '68uH',        x: 760,  y: 1680, rot: 0 },
  { des: 'C3',      key: 'C_470UF',    val: '470uF/10V',   x: 910,  y: 1580, rot: 0 },
  { des: 'C4',      key: 'C_10UF',     val: '10uF',        x: 990,  y: 1580, rot: 0 },
  { des: 'U5',      key: 'AMS1117_33', val: 'AMS1117-3.3', x: 360,  y: 1330, rot: 0 },
  { des: 'C5',      key: 'C_100NF',    val: '100nF',       x: 190,  y: 1310, rot: 0 },
  { des: 'C6',      key: 'C_10UF',     val: '10uF',        x: 560,  y: 1310, rot: 0 },
  { des: 'C7',      key: 'C_10UF',     val: '10uF',        x: 670,  y: 1310, rot: 0 },
  { des: 'C8',      key: 'C_100NF',    val: '100nF',       x: 780,  y: 1310, rot: 0 },
  { des: 'R1',      key: 'R_1K',       val: '1k',          x: 890,  y: 1350, rot: 90 },
  { des: 'LED_PWR', key: 'LED_G',      val: 'PWR_3V3',     x: 980,  y: 1310, rot: 270 },

  // Block B: MCU STM32G070CBT6 (x: 1100..2150, y: 950..2150)
  { des: 'U1',      key: 'STM32G070',  val: 'STM32G070CBT6', x: 1600, y: 1620, rot: 0 },
  { des: 'C9',      key: 'C_100NF',    val: '100nF',       x: 1200, y: 2040, rot: 0 },
  { des: 'C10',     key: 'C_100NF',    val: '100nF',       x: 1310, y: 2040, rot: 0 },
  { des: 'C11',     key: 'C_100NF',    val: '100nF',       x: 1420, y: 2040, rot: 0 },
  { des: 'C12',     key: 'C_100NF',    val: '100nF',       x: 1530, y: 2040, rot: 0 },
  { des: 'C_VDDA',  key: 'C_4U7',      val: '4.7uF',       x: 1640, y: 2040, rot: 0 },
  { des: 'R2',      key: 'R_10K',      val: '10k',         x: 1850, y: 2070, rot: 90 },
  { des: 'C13',     key: 'C_100NF',    val: '100nF',       x: 1960, y: 2020, rot: 0 },
  { des: 'SW_RST',  key: 'SW_TACT',    val: 'RESET',       x: 2070, y: 2020, rot: 0 },
  { des: 'R3',      key: 'R_10K',      val: '10k',         x: 1200, y: 1820, rot: 90 },
  { des: 'J2',      key: 'HDR_4P',     val: 'SWD',         x: 1220, y: 1120, rot: 0 },
  { des: 'J3',      key: 'HDR_3P',     val: 'UART2',       x: 1560, y: 1120, rot: 0 },
  { des: 'J12',     key: 'HDR_3P',     val: 'ADC_RSV',     x: 1920, y: 1120, rot: 0 },

  // Block C: Display, EC11, Start/Stop (x: 2220..3200, y: 1230..2150)
  { des: 'J4',      key: 'HDR_14P',    val: 'SPI_TFT_3.4', x: 2420, y: 1820, rot: 0 },
  { des: 'R31',     key: 'R_1K',       val: '1k',          x: 2720, y: 2000, rot: 0 },
  { des: 'R32',     key: 'R_10K',      val: '10k',         x: 2840, y: 1920, rot: 90 },
  { des: 'SW1',     key: 'EC11',       val: 'EC11',        x: 2980, y: 1780, rot: 0 },
  { des: 'R4',      key: 'R_10K',      val: '10k',         x: 2740, y: 1700, rot: 90 },
  { des: 'R5',      key: 'R_10K',      val: '10k',         x: 2830, y: 1700, rot: 90 },
  { des: 'R6',      key: 'R_10K',      val: '10k',         x: 2920, y: 1700, rot: 90 },
  { des: 'C14',     key: 'C_100NF',    val: '100nF',       x: 3030, y: 1620, rot: 0 },
  { des: 'C15',     key: 'C_100NF',    val: '100nF',       x: 3110, y: 1620, rot: 0 },
  { des: 'C16',     key: 'C_100NF',    val: '100nF',       x: 3190, y: 1620, rot: 0 },
  { des: 'J5',      key: 'TB_508_3P',  val: 'START_STOP',  x: 2350, y: 1350, rot: 0 },
  { des: 'R7',      key: 'R_10K',      val: '10k',         x: 2630, y: 1410, rot: 90 },
  { des: 'R8',      key: 'R_10K',      val: '10k',         x: 2740, y: 1410, rot: 90 },
  { des: 'C17',     key: 'C_100NF',    val: '100nF',       x: 2860, y: 1340, rot: 0 },
  { des: 'C18',     key: 'C_100NF',    val: '100nF',       x: 2970, y: 1340, rot: 0 },

  // Block D: Dual MAX31855 Thermocouple (x: 80..1020, y: 100..1120)
  { des: 'J6',      key: 'TB_508_2P',  val: 'TC1_CTRL',    x: 160,  y: 900,  rot: 0 },
  { des: 'C20',     key: 'C_10NF',     val: '10nF',        x: 340,  y: 900,  rot: 90 },
  { des: 'U2',      key: 'MAX31855',   val: 'MAX31855K',   x: 640,  y: 890,  rot: 0 },
  { des: 'C19',     key: 'C_100NF',    val: '100nF',       x: 920,  y: 890,  rot: 0 },
  { des: 'J7',      key: 'TB_508_2P',  val: 'TC2_MON',     x: 160,  y: 380,  rot: 0 },
  { des: 'C22',     key: 'C_10NF',     val: '10nF',        x: 340,  y: 380,  rot: 90 },
  { des: 'U3',      key: 'MAX31855',   val: 'MAX31855K',   x: 640,  y: 370,  rot: 0 },
  { des: 'C21',     key: 'C_100NF',    val: '100nF',       x: 920,  y: 370,  rot: 0 },

  // Block E: Safety Inputs & Mounting Holes (x: 1090..1850, y: 100..850)
  { des: 'J8',      key: 'TB_508_4P',  val: 'SAFETY_IN',   x: 1200, y: 600,  rot: 0 },
  { des: 'R9',      key: 'R_1K',       val: '1k',          x: 1410, y: 670,  rot: 0 },
  { des: 'R10',     key: 'R_1K',       val: '1k',          x: 1410, y: 580,  rot: 0 },
  { des: 'R11',     key: 'R_1K',       val: '1k',          x: 1410, y: 490,  rot: 0 },
  { des: 'R12',     key: 'R_10K',      val: '10k',         x: 1570, y: 740,  rot: 90 },
  { des: 'R13',     key: 'R_10K',      val: '10k',         x: 1650, y: 740,  rot: 90 },
  { des: 'R14',     key: 'R_10K',      val: '10k',         x: 1730, y: 740,  rot: 90 },
  { des: 'C23',     key: 'C_100NF',    val: '100nF',       x: 1570, y: 440,  rot: 0 },
  { des: 'C24',     key: 'C_100NF',    val: '100nF',       x: 1660, y: 440,  rot: 0 },
  { des: 'C25',     key: 'C_100NF',    val: '100nF',       x: 1750, y: 440,  rot: 0 },
  { des: 'H1',      key: 'MH_M3',      val: 'M3',          x: 1180, y: 190,  rot: 0 },
  { des: 'H2',      key: 'MH_M3',      val: 'M3',          x: 1340, y: 190,  rot: 0 },
  { des: 'H3',      key: 'MH_M3',      val: 'M3',          x: 1500, y: 190,  rot: 0 },
  { des: 'H4',      key: 'MH_M3',      val: 'M3',          x: 1660, y: 190,  rot: 0 },

  // Block F: Output Drivers (x: 1920..3220, y: 100..1120)
  // Row 1: SSR (Q1) & Contactor Relay (Q2 + K1 + D3 + J10)
  { des: 'R21',     key: 'R_1K',       val: '1k',          x: 2040, y: 950,  rot: 0 },
  { des: 'R15',     key: 'R_10K',      val: '10k',         x: 1970, y: 880,  rot: 90 },
  { des: 'Q1',      key: 'S8050',      val: 'S8050',       x: 2180, y: 940,  rot: 0 },
  { des: 'R27',     key: 'R_1K',       val: '1k',          x: 2330, y: 980,  rot: 90 },
  { des: 'LED_SSR', key: 'LED_R',      val: 'SSR_ON',      x: 2330, y: 890,  rot: 270 },
  { des: 'J9',      key: 'TB_508_2P',  val: 'SSR_OUT',     x: 2480, y: 940,  rot: 0 },

  { des: 'R22',     key: 'R_1K',       val: '1k',          x: 2660, y: 950,  rot: 0 },
  { des: 'R16',     key: 'R_10K',      val: '10k',         x: 2590, y: 880,  rot: 90 },
  { des: 'Q2',      key: 'S8050',      val: 'S8050',       x: 2800, y: 940,  rot: 0 },
  { des: 'D3',      key: 'D_1N4148W',  val: '1N4148W',     x: 2910, y: 980,  rot: 90 },
  { des: 'K1',      key: 'RELAY_5V',   val: 'SRD-05VDC',   x: 3030, y: 940,  rot: 0 },
  { des: 'J10',     key: 'TB_508_2P',  val: 'CONTACTOR',   x: 3170, y: 940,  rot: 0 },

  // Row 2: 3-Color Tower Lamps (Q3..Q5 + J11) & Buzzer (Q6 + BZ1 + D4)
  { des: 'R23',     key: 'R_1K',       val: '1k',          x: 2040, y: 660,  rot: 0 },
  { des: 'R17',     key: 'R_10K',      val: '10k',         x: 1970, y: 590,  rot: 90 },
  { des: 'Q3',      key: 'S8050',      val: 'S8050',       x: 2180, y: 650,  rot: 0 },
  { des: 'R28',     key: 'R_1K',       val: '1k',          x: 2330, y: 680,  rot: 90 },
  { des: 'LED_G',   key: 'LED_G',      val: 'RUN_G',       x: 2330, y: 590,  rot: 270 },

  { des: 'R24',     key: 'R_1K',       val: '1k',          x: 2040, y: 440,  rot: 0 },
  { des: 'R18',     key: 'R_10K',      val: '10k',         x: 1970, y: 370,  rot: 90 },
  { des: 'Q4',      key: 'S8050',      val: 'S8050',       x: 2180, y: 430,  rot: 0 },
  { des: 'R29',     key: 'R_1K',       val: '1k',          x: 2330, y: 460,  rot: 90 },
  { des: 'LED_Y',   key: 'LED_Y',      val: 'WARN_Y',      x: 2330, y: 370,  rot: 270 },

  { des: 'R25',     key: 'R_1K',       val: '1k',          x: 2040, y: 220,  rot: 0 },
  { des: 'R19',     key: 'R_10K',      val: '10k',         x: 1970, y: 150,  rot: 90 },
  { des: 'Q5',      key: 'S8050',      val: 'S8050',       x: 2180, y: 210,  rot: 0 },
  { des: 'R30',     key: 'R_1K',       val: '1k',          x: 2330, y: 240,  rot: 90 },
  { des: 'LED_R',   key: 'LED_R',      val: 'ALM_R',       x: 2330, y: 150,  rot: 270 },

  { des: 'J11',     key: 'TB_508_4P',  val: 'LAMPS_24V',   x: 2560, y: 440,  rot: 0 },

  { des: 'R26',     key: 'R_1K',       val: '1k',          x: 2800, y: 350,  rot: 0 },
  { des: 'R20',     key: 'R_10K',      val: '10k',         x: 2730, y: 280,  rot: 90 },
  { des: 'Q6',      key: 'S8050',      val: 'S8050',       x: 2940, y: 340,  rot: 0 },
  { des: 'D4',      key: 'D_1N4148W',  val: '1N4148W',     x: 3060, y: 370,  rot: 90 },
  { des: 'BZ1',     key: 'BUZZER_5V',  val: 'BUZZER_5V',   x: 3170, y: 340,  rot: 0 },
];

console.log('Placing', PARTS.length, 'parts in batches of 15...');
const placed = [];

for (let i = 0; i < PARTS.length; i += 15) {
  const batch = PARTS.slice(i, i + 15);
  const res = await exec(br.port, `
    const bom = ${JSON.stringify(bom)};
    const batch = ${JSON.stringify(batch)};
    const out = [];
    for (const p of batch) {
      const b = bom[p.key];
      const prim = await eda.sch_PrimitiveComponent.create(
        { libraryUuid: b.libraryUuid, uuid: b.uuid },
        p.x, p.y, undefined, p.rot || 0, false, true, true
      );
      if (!prim) throw new Error('create failed for ' + p.des);
      const id = prim.primitiveId || prim.id;
      await eda.sch_PrimitiveComponent.modify(prim, {
        designator: p.des,
        otherProperty: { Value: p.val },
        supplierId: b.lcsc,
        supplier: 'LCSC',
      });
      const pins = await eda.sch_PrimitiveComponent.getAllPinsByPrimitiveId(id);
      out.push({
        des: p.des,
        key: p.key,
        val: p.val,
        lcsc: b.lcsc,
        id,
        x: p.x,
        y: p.y,
        rot: p.rot || 0,
        pins: (pins || []).map(pn => ({
          num: String(pn.pinNumber),
          name: String(pn.pinName || ''),
          x: Math.round(pn.x),
          y: Math.round(pn.y),
        })),
      });
    }
    return out;
  `, { windowId: targetWin, timeoutMs: 60000 });
  placed.push(...res);
  console.log(`Batch ${Math.floor(i / 15) + 1}: placed ${placed.length}/${PARTS.length}`);
}

await exec(br.port, `
  await eda.sch_Document.save();
  eda.sys_Message.showToastMessage('原理图元件已全部摆放到位，下一步自动连线...');
  return true;
`, { windowId: targetWin, timeoutMs: 30000 });

const pinsOut = {};
for (const p of placed) pinsOut[p.des] = p;
writeFileSync('C:/Users/m1753/.gemini/antigravity/scratch/danyu_quench_furnace/eda/sch_pins.json', JSON.stringify(pinsOut, null, 2));
console.log('Saved all pin coordinates to eda/sch_pins.json');
