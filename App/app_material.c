/* ============================================================================
 * 模块名称：20 类 160 种金属材料热处理数据库与纯整数算法（App/app_material.c）
 * 模块职责：
 *   - 存储 20 个材料大类（DY_CATS）及 160 个牌号（DY_MATS，含淬火/推荐回火/推荐退火/介质/用途）
 *   - 实现淬火、淬火+回火、调质、退火（完全/球化/软化/去应力）全部整数工艺推导
 * 修改指引：
 *   - 修改某材料温度/硬度偏移：直接在 DY_MATS[] 找到对应行调整第 2~7 列
 *   - 前 98 种材料下标 (0..97) 与 V8 演示页保持 100% 一致，请勿随意打乱原有顺序
 * ============================================================================ */
#include "app_material.h"
#include <string.h>

const int16_t DY_TEMPER_TEMPS[DY_TEMPER_PTS] = {150, 200, 300, 400, 500, 600, 650};

const dy_category_t DY_CATS[DY_CAT_COUNT] = {
    { "中碳钢",             {57, 55, 49, 42, 34, 26, 22}, 56,  0U,  6U, DY_ANN_FULL,   100U },
    { "高碳钢",             {61, 59, 53, 46, 38, 30, 26}, 61,  6U,  6U, DY_ANN_SPHER,  100U },
    { "碳素工具钢",         {63, 61, 55, 47, 39, 31, 27}, 63, 12U,  8U, DY_ANN_SPHER,   90U },
    { "锰系钢",             {55, 53, 49, 43, 34, 26, 22}, 55, 20U, 10U, DY_ANN_FULL,   100U },
    { "铬系钢",             {54, 52, 48, 42, 33, 25, 22}, 54, 30U,  8U, DY_ANN_FULL,   100U },
    { "铬钼·铬镍钼钢",      {55, 53, 50, 45, 37, 28, 24}, 55, 38U,  9U, DY_ANN_FULL,   100U },
    { "渗碳钢（渗后淬火）", {61, 60, 57, 52, 45, 38, 33}, 62, 47U,  8U, DY_ANN_FULL,   100U },
    { "弹簧钢",             {61, 59, 55, 48, 41, 31, 27}, 62, 55U,  8U, DY_ANN_SPHER,   90U },
    { "轴承钢",             {64, 62, 55, 48, 40, 32, 27}, 65, 63U,  6U, DY_ANN_SPHER,   90U },
    { "合金工具钢",         {64, 62, 57, 50, 42, 34, 29}, 65, 69U, 12U, DY_ANN_SPHER,   90U },
    { "冷作模具钢",         {63, 62, 60, 58, 55, 50, 45}, 64, 81U,  6U, DY_ANN_SPHER,   90U },
    { "热作模具钢",         {56, 54, 51, 47, 42, 36, 30}, 57, 87U,  7U, DY_ANN_SPHER,   90U },
    { "马氏体不锈钢",       {49, 48, 47, 45, 44, 33, 29}, 49, 94U,  4U, DY_ANN_SOFT,   100U },
    { "铸铁·球墨铸铁",     {52, 50, 46, 41, 35, 28, 24}, 52, 98U,  8U, DY_ANN_STRESS,  60U },
    { "塑料模具钢",         {55, 53, 49, 44, 38, 32, 27}, 55, 106U, 8U, DY_ANN_FULL,   100U },
    { "高强·氮化钢",       {56, 54, 51, 46, 39, 31, 27}, 56, 114U, 10U, DY_ANN_FULL,  100U },
    { "美标常用钢",         {57, 55, 51, 45, 38, 29, 25}, 58, 124U, 10U, DY_ANN_FULL,  100U },
    { "日标·德标钢",       {57, 55, 51, 45, 38, 29, 25}, 58, 134U, 10U, DY_ANN_FULL,  100U },
    { "进口工具模钢",       {63, 61, 57, 52, 46, 39, 34}, 64, 144U, 10U, DY_ANN_SPHER,  90U },
    { "易切·硼钢类",       {56, 54, 50, 44, 36, 28, 24}, 56, 154U, 6U, DY_ANN_FULL,   100U }
};

const dy_material_t DY_MATS[DY_MAT_COUNT] = {
    /* 0..5: 中碳钢 */
    { "30钢",        870, 560, 12, -8,  0U, 170U, "水",    "小轴、销钉" },
    { "35钢",        860, 560, 12, -6,  0U, 168U, "水",    "螺栓、销轴" },
    { "40钢",        850, 560, 12, -3,  0U, 164U, "水",    "轴类、连杆" },
    { "45钢",        840, 560, 12,  0,  0U, 162U, "水",    "轴、齿轮" },
    { "50钢",        830, 550, 12,  2,  0U, 160U, "水",    "轴、齿轮" },
    { "55钢",        830, 540, 12,  3,  0U, 158U, "水",    "曲轴、齿轮" },

    /* 6..11: 高碳钢 */
    { "60钢",        830, 480, 12, -1,  1U, 156U, "水/油", "弹簧、辊轴" },
    { "65钢",        830, 460, 12,  0,  1U, 154U, "水/油", "弹簧、垫圈" },
    { "70钢",        810, 450, 12,  1,  1U, 152U, "水/油", "弹簧、钢丝" },
    { "75钢",        810, 430, 12,  2,  1U, 152U, "水/油", "弹簧、刀片" },
    { "80钢",        800, 430, 12,  2,  1U, 150U, "水/油", "弹簧、刀具" },
    { "85钢",        790, 420, 12,  3,  1U, 150U, "水/油", "弹簧、耐磨件" },

    /* 12..19: 碳素工具钢 */
    { "T7",          800, 200, 12, -2,  2U, 152U, "水",    "锤、凿子" },
    { "T8",          780, 200, 12,  0,  2U, 150U, "水",    "冲头、木工刀" },
    { "T8Mn",        790, 200, 12,  0,  2U, 150U, "水",    "切削工具" },
    { "T9",          770, 200, 12,  1,  2U, 150U, "水",    "冲模、凿岩" },
    { "T10",         780, 180, 12,  1,  2U, 150U, "水",    "刨刀、锉刀" },
    { "T11",         770, 180, 12,  1,  2U, 150U, "水",    "丝锥、钻头" },
    { "T12",         780, 180, 12,  2,  2U, 150U, "水",    "锉刀、量具" },
    { "T13",         770, 160, 12,  2,  2U, 150U, "水",    "刮刀、剃刀" },

    /* 20..29: 锰系钢 */
    { "30Mn2",       850, 540, 15, -3,  3U, 166U, "水/油", "轴、杆件" },
    { "40Mn2",       840, 540, 15, -1,  3U, 162U, "油",    "轴、连杆" },
    { "45Mn2",       840, 540, 15,  0,  3U, 160U, "油",    "轴、齿轮" },
    { "50Mn2",       830, 540, 15,  1,  3U, 158U, "油",    "重载轴" },
    { "35SiMn",      880, 550, 15, -1,  3U, 166U, "油",    "轴、齿轮" },
    { "42SiMn",      880, 550, 15,  1,  3U, 164U, "油",    "齿轮、轴" },
    { "40B",         840, 550, 12, -3,  3U, 164U, "水",    "轴、销" },
    { "40MnB",       850, 550, 15,  0,  3U, 164U, "油",    "轴、齿轮" },
    { "45MnB",       840, 550, 15,  1,  3U, 162U, "油",    "轴、花键" },
    { "40MnVB",      850, 520, 15,  0,  3U, 164U, "油",    "轴、齿轮" },

    /* 30..37: 铬系钢 */
    { "30Cr",        860, 540, 15, -3,  4U, 168U, "油",    "轴、销" },
    { "35Cr",        860, 540, 15, -2,  4U, 166U, "油",    "轴、连杆" },
    { "40Cr",        850, 550, 15,  0,  4U, 164U, "油",    "轴、齿轮" },
    { "45Cr",        840, 540, 15,  1,  4U, 160U, "油",    "轴、齿轮" },
    { "50Cr",        830, 540, 15,  2,  4U, 158U, "油",    "重载轴" },
    { "40CrMn",      840, 550, 15,  0,  4U, 162U, "油",    "轴、螺栓" },
    { "30CrMnSi",    880, 520, 15,  0,  4U, 168U, "油",    "高强度件" },
    { "38CrSi",      900, 600, 15, -1,  4U, 166U, "油",    "轴、齿轮" },

    /* 38..46: 铬钼·铬镍钼钢 */
    { "30CrMo",      880, 600, 15, -3,  5U, 168U, "油",    "轴、齿轮" },
    { "35CrMo",      850, 560, 15, -1,  5U, 166U, "油",    "大轴、齿轮" },
    { "42CrMo",      850, 580, 15,  2,  5U, 164U, "油",    "重载轴、齿轮" },
    { "40CrNi",      820, 550, 15,  0,  5U, 158U, "油",    "轴、连杆" },
    { "40CrMnMo",    850, 600, 15,  0,  5U, 164U, "油",    "大截面轴" },
    { "40CrNiMo",    850, 580, 15,  1,  5U, 160U, "油",    "大截面轴件" },
    { "30CrNi3",     820, 550, 15, -2,  5U, 156U, "油",    "重载件" },
    { "34CrNi3Mo",   840, 580, 15,  1,  5U, 158U, "油",    "大型轴、转子" },
    { "38CrMoAl",    940, 640, 15, -3,  5U, 172U, "油",    "氮化件" },

    /* 47..54: 渗碳钢（渗后淬火） */
    { "20Mn2",       850, 180, 12, -2,  6U, 166U, "油",    "齿轮、轴" },
    { "20Cr",        840, 180, 15, -1,  6U, 164U, "油",    "齿轮、活塞销" },
    { "20CrMnTi",    850, 180, 15,  0,  6U, 166U, "油",    "汽车齿轮" },
    { "20MnVB",      860, 180, 15,  0,  6U, 166U, "油",    "齿轮、轴" },
    { "20CrMnMo",    850, 180, 15,  0,  6U, 166U, "油",    "重载齿轮" },
    { "20CrNiMo",    840, 180, 15,  0,  6U, 160U, "油",    "重载齿轮" },
    { "12CrNi3",     830, 180, 15, -1,  6U, 158U, "油",    "渗碳齿轮" },
    { "18Cr2Ni4WA",  850, 180, 15,  0,  6U, 132U, "油",    "大型齿轮" },

    /* 55..62: 弹簧钢 */
    { "65Mn",        830, 450, 12, -1,  7U, 152U, "油",    "弹簧、卡簧" },
    { "55Si2Mn",     870, 470, 15, -1,  7U, 156U, "油",    "板簧" },
    { "60Si2Mn",     870, 460, 15,  0,  7U, 154U, "油",    "板簧、螺旋簧" },
    { "60Si2CrA",    870, 440, 15,  1,  7U, 156U, "油",    "重载弹簧" },
    { "55CrMnA",     840, 460, 15, -1,  7U, 154U, "油",    "大型弹簧" },
    { "60CrMnA",     840, 460, 15,  0,  7U, 154U, "油",    "大型板簧" },
    { "50CrVA",      850, 450, 15, -4,  7U, 156U, "油",    "大截面弹簧" },
    { "55SiMnVB",    860, 460, 15, -1,  7U, 156U, "油",    "汽车板簧" },

    /* 63..68: 轴承钢 */
    { "GCr15",       840, 170, 15,  0,  8U, 158U, "油",    "轴承套圈、滚动体" },
    { "GCr15SiMn",   830, 170, 15,  0,  8U, 158U, "油",    "大型轴承" },
    { "GCr9",        810, 170, 15, -1,  8U, 156U, "油",    "小型轴承" },
    { "GCr9SiMn",    820, 170, 15, -1,  8U, 156U, "油",    "中型轴承" },
    { "GCr6",        810, 170, 15, -2,  8U, 156U, "油",    "滚珠、小件" },
    { "GCr4",        830, 170, 15, -3,  8U, 156U, "油",    "滚针、小套圈" },

    /* 69..80: 合金工具钢 */
    { "8MnSi",       810, 180, 15, -2,  9U, 152U, "油",    "木工工具" },
    { "Cr06",        800, 150, 15,  0,  9U, 152U, "水",    "锉刀、刮刀" },
    { "Cr2",         850, 170, 15,  0,  9U, 156U, "油",    "量具、冷轧辊" },
    { "9Cr2",        830, 180, 15,  0,  9U, 156U, "油",    "冷轧辊" },
    { "9SiCr",       860, 180, 15,  0,  9U, 158U, "油",    "板牙、丝锥" },
    { "CrWMn",       830, 180, 15, -1,  9U, 156U, "油",    "量具、拉刀" },
    { "9CrWMn",      820, 200, 15, -1,  9U, 156U, "油",    "冷冲模" },
    { "9Mn2V",       800, 180, 15, -1,  9U, 152U, "油",    "量具、丝锥" },
    { "MnCrWV",      800, 180, 15, -1,  9U, 152U, "油",    "落料模、量具" },
    { "4CrW2Si",     880, 250, 15, -9,  9U, 158U, "油",    "冲击工具" },
    { "5CrW2Si",     880, 300, 15, -5,  9U, 158U, "油",    "冲子、剪刀" },
    { "6CrW2Si",     870, 250, 15, -4,  9U, 158U, "油",    "冲头、剪刀" },

    /* 81..86: 冷作模具钢 */
    { "Cr12",        970, 200, 20,  0, 10U, 172U, "油",    "冷冲模、拉丝模" },
    { "Cr5Mo1V",     960, 200, 20, -2, 10U, 170U, "空冷",  "冲模、剪刀" },
    { "7CrSiMnMoV",  890, 200, 15, -3, 10U, 160U, "空冷",  "冷作模" },
    { "6CrNiSiMnMoV",890, 200, 15, -2, 10U, 158U, "油",    "大型冷作模" },
    { "9Cr2Mo",      850, 180, 15,  0, 10U, 158U, "油",    "冷轧辊" },
    { "8Cr2MnWMoVS", 870, 200, 15, -1, 10U, 158U, "油",    "精密冷作模" },

    /* 87..93: 热作模具钢 */
    { "5CrNiMo",     850, 530, 15, -1, 11U, 152U, "油",    "锻模" },
    { "5CrMnMo",     840, 520, 15, -2, 11U, 152U, "油",    "中小锻模" },
    { "5CrNiW",      860, 530, 15, -1, 11U, 152U, "油",    "热锻模" },
    { "3Cr2Mo",      860, 600, 15, -4, 11U, 158U, "油",    "塑料模" },
    { "3Cr2MnNiMo",  850, 600, 15, -4, 11U, 156U, "油",    "塑料模（718）" },
    { "4CrMnSiMoV",  900, 560, 15,  0, 11U, 164U, "油",    "热锻模、压铸模" },
    { "8Cr3",        870, 450, 15,  1, 11U, 160U, "油",    "热冲头、热剪刃" },

    /* 94..97: 马氏体不锈钢 */
    { "1Cr13",       980, 650, 20, -7, 12U, 164U, "油",    "叶片、阀件" },
    { "2Cr13",       960, 600, 20, -2, 12U, 164U, "油",    "阀门、轴" },
    { "3Cr13",       960, 250, 20,  2, 12U, 166U, "油",    "刀具、量具" },
    { "1Cr17Ni2",    960, 600, 20, -4, 12U, 150U, "油",    "轴、泵件" },

    /* 98..105: 铸铁·球墨铸铁 */
    { "HT200",       880, 300, 15, -4, 13U, 110U, "油",    "床身、导轨" },
    { "HT250",       870, 300, 15, -2, 13U, 110U, "油",    "导轨、箱体" },
    { "HT300",       860, 300, 15,  0, 13U, 112U, "油",    "重载导轨" },
    { "QT450-10",    900, 550, 15, -3, 13U, 116U, "油",    "阀体、支架" },
    { "QT500-7",     890, 550, 15, -1, 13U, 116U, "油",    "齿轮、曲轴" },
    { "QT600-3",     880, 540, 15,  0, 13U, 118U, "油",    "曲轴、凸轮" },
    { "QT700-2",     870, 520, 15,  1, 13U, 120U, "油",    "重载齿轮" },
    { "QT800-2",     860, 480, 15,  2, 13U, 120U, "油",    "高强曲轴" },

    /* 106..113: 塑料模具钢 */
    { "P20",         860, 560, 15, -2, 14U, 152U, "油",    "注塑模架" },
    { "718",         850, 560, 15, -1, 14U, 150U, "油",    "大型注塑模" },
    { "2311",        860, 560, 15, -2, 14U, 152U, "油",    "中大型塑模" },
    { "2738",        850, 560, 15, -1, 14U, 150U, "油",    "大型精密塑模" },
    { "2312",        850, 560, 15, -2, 14U, 152U, "油",    "易切塑模架" },
    { "S50C",        830, 550, 12,  1, 14U, 158U, "水/油", "模架、导板" },
    { "S55C",        820, 540, 12,  2, 14U, 156U, "水/油", "耐磨模架" },
    { "5CrNiMnMoV",  870, 550, 15,  1, 14U, 156U, "油",    "精密塑模" },

    /* 114..123: 高强·氮化钢 */
    { "35CrMnSiA",   890, 520, 15,  1, 15U, 166U, "油",    "高强销轴" },
    { "30CrMnSiNi2A",900, 300, 15,  2, 15U, 160U, "油",    "超高强轴件" },
    { "40CrNi2MoA",  850, 580, 15,  1, 15U, 158U, "油",    "重载曲轴" },
    { "45CrNiMoVA",  860, 480, 15,  3, 15U, 158U, "油",    "高强扭杆轴" },
    { "30Cr2Ni2Mo",  850, 580, 15,  0, 15U, 158U, "油",    "大型传动轴" },
    { "34CrNiMo6",   850, 580, 15,  1, 15U, 158U, "油",    "风电、重型轴" },
    { "25Cr2MoVA",   900, 620, 15, -3, 15U, 166U, "油",    "高温螺栓" },
    { "25Cr2Mo1VA",  960, 650, 15, -4, 15U, 168U, "油",    "耐热螺柱" },
    { "35CrMoV",     890, 600, 15, -1, 15U, 166U, "油",    "汽轮机轴" },
    { "40CrSi",      880, 560, 15,  0, 15U, 164U, "油",    "耐磨轴、齿" },

    /* 124..133: 美标常用钢 */
    { "1045",        840, 560, 12, -2, 16U, 162U, "水",    "轴、齿轮" },
    { "1060",        820, 460, 12,  2, 16U, 156U, "水/油", "弹簧、耐磨件" },
    { "1095",        790, 200, 12,  6, 16U, 150U, "油/水", "刃具、簧片" },
    { "4130",        870, 580, 15, -4, 16U, 166U, "油",    "管件、销轴" },
    { "4140",        850, 580, 15,  0, 16U, 162U, "油",    "重载轴、齿轮" },
    { "4340",        840, 580, 15,  1, 16U, 158U, "油",    "大截面强轴" },
    { "5140",        850, 550, 15, -1, 16U, 164U, "油",    "轴、连杆" },
    { "5160",        840, 450, 15,  3, 16U, 154U, "油",    "板簧、刀片" },
    { "6150",        860, 460, 15,  2, 16U, 156U, "油",    "弹簧、冲杆" },
    { "52100",       840, 180, 15,  6, 16U, 158U, "油",    "轴承、量规" },

    /* 134..143: 日标·德标钢 */
    { "S45C",        840, 560, 12, -2, 17U, 162U, "水",    "日标轴、齿轮" },
    { "SCr440",      850, 550, 15, -1, 17U, 164U, "油",    "日标轴、销" },
    { "SCM435",      860, 560, 15, -1, 17U, 166U, "油",    "高强螺栓、轴" },
    { "SCM440",      850, 580, 15,  0, 17U, 162U, "油",    "日标重载轴" },
    { "SNCM439",     840, 580, 15,  1, 17U, 158U, "油",    "重型传动轴" },
    { "SUJ2",        840, 170, 15,  6, 17U, 158U, "油",    "日标轴承钢" },
    { "42CrMo4",     850, 580, 15,  0, 17U, 162U, "油",    "德标重载轴" },
    { "34CrMo4",     850, 560, 15, -1, 17U, 164U, "油",    "德标轴、螺栓" },
    { "16MnCr5",     850, 180, 15,  3, 17U, 164U, "油",    "渗碳齿轮" },
    { "20MnCr5",     850, 180, 15,  4, 17U, 164U, "油",    "重载渗碳齿" },

    /* 144..153: 进口工具模钢 */
    { "SK4",         790, 180, 12,  0, 18U, 150U, "水",    "刃具、冲头" },
    { "SK5",         800, 200, 12, -1, 18U, 150U, "水/油", "刀片、簧片" },
    { "SKS3",        820, 180, 15,  0, 18U, 154U, "油",    "冲模、量规" },
    { "SKS93",       810, 180, 15, -1, 18U, 152U, "油",    "剪刃、导柱" },
    { "O1",          810, 180, 15,  0, 18U, 154U, "油",    "冲裁模、量具" },
    { "O2",          800, 180, 15,  0, 18U, 152U, "油",    "冷冲模、丝锥" },
    { "W1",          790, 180, 12,  0, 18U, 150U, "水",    "冲头、锉刀" },
    { "A2",          960, 200, 20, -1, 18U, 170U, "空冷",  "精密冷冲模" },
    { "S7",          950, 220, 20, -5, 18U, 164U, "空冷",  "抗冲击冲头" },
    { "L6",          840, 250, 15, -4, 18U, 156U, "油",    "剪刀、成型模" },

    /* 154..159: 易切·硼钢类 */
    { "Y40Mn",       840, 550, 12, -2, 19U, 162U, "水/油", "易切轴、套" },
    { "Y45Ca",       840, 550, 12, -1, 19U, 162U, "水/油", "精密车削轴" },
    { "22MnB5",      900, 200, 15, -6, 19U, 170U, "水/油", "冲压防撞件" },
    { "30MnB5",      880, 220, 15, -2, 19U, 166U, "油",    "耐磨刀刃" },
    { "8620",        840, 180, 15,  5, 19U, 164U, "油",    "美标渗碳齿" },
    { "40Mn",        840, 550, 12, -1, 19U, 162U, "水/油", "销轴、套筒" }
};

static uint8_t clamp_mat(uint8_t idx)
{
    return (idx < DY_MAT_COUNT) ? idx : 0U;
}

int32_t dy_div_round(int32_t n, int32_t d)
{
    if (d <= 0) {
        return 0;
    }
    return (2 * n + (n < 0 ? -d : d)) / (2 * d);
}

void dy_mat_get_curve(uint8_t mat_idx, int16_t out_curve[DY_TEMPER_PTS])
{
    const dy_material_t *m = &DY_MATS[clamp_mat(mat_idx)];
    const dy_category_t *c = &DY_CATS[m->cat_idx];
    uint8_t i;

    for (i = 0U; i < DY_TEMPER_PTS; i++) {
        out_curve[i] = (int16_t)(c->curve[i] + m->hrc_offset);
    }
}

int16_t dy_mat_quench_hrc(uint8_t mat_idx)
{
    const dy_material_t *m = &DY_MATS[clamp_mat(mat_idx)];
    return (int16_t)(DY_CATS[m->cat_idx].quench_hrc + m->hrc_offset);
}

int16_t dy_mat_hrc_of_temp(uint8_t mat_idx, int16_t temp_c)
{
    int16_t c[DY_TEMPER_PTS];
    uint8_t i = 0U;

    dy_mat_get_curve(mat_idx, c);
    if (temp_c < 150) {
        temp_c = 150;
    } else if (temp_c > 650) {
        temp_c = 650;
    }
    while (i < 5U && temp_c > DY_TEMPER_TEMPS[i + 1U]) {
        i++;
    }
    return (int16_t)(c[i] + dy_div_round((int32_t)(c[i + 1U] - c[i]) * (temp_c - DY_TEMPER_TEMPS[i]),
                                         (int32_t)(DY_TEMPER_TEMPS[i + 1U] - DY_TEMPER_TEMPS[i])));
}

int16_t dy_mat_temp_of_hrc(uint8_t mat_idx, int16_t hrc)
{
    int16_t c[DY_TEMPER_PTS];
    uint8_t i = 0U;

    dy_mat_get_curve(mat_idx, c);
    if (hrc < c[6]) {
        hrc = c[6];
    } else if (hrc > c[0]) {
        hrc = c[0];
    }
    while (i < 5U && hrc < c[i + 1U]) {
        i++;
    }
    if (c[i] == c[i + 1U]) {
        return DY_TEMPER_TEMPS[i];
    }
    return (int16_t)(DY_TEMPER_TEMPS[i] +
                     dy_div_round((int32_t)(DY_TEMPER_TEMPS[i + 1U] - DY_TEMPER_TEMPS[i]) * (c[i] - hrc),
                                  (int32_t)(c[i] - c[i + 1U])));
}

int16_t dy_mat_temp_of_hrc_5c(uint8_t mat_idx, int16_t hrc)
{
    int16_t t = dy_mat_temp_of_hrc(mat_idx, hrc);
    return (int16_t)(((t + 2) / 5) * 5);
}

void dy_mat_hrc_range(uint8_t mat_idx, uint8_t proc_type, int8_t hrc_corr,
                      int16_t *min_hrc, int16_t *max_hrc)
{
    int16_t c[DY_TEMPER_PTS];
    dy_mat_get_curve(mat_idx, c);
    if (proc_type == DY_PROC_QT) {
        *min_hrc = (int16_t)(c[6] + hrc_corr);
        *max_hrc = (int16_t)(c[4] + hrc_corr);
    } else {
        *min_hrc = (int16_t)(c[4] + hrc_corr);
        *max_hrc = (int16_t)(c[0] + hrc_corr);
    }
}

void dy_calc_geom(const dy_auto_cfg_t *a, dy_geom_t *out)
{
    uint64_t vol;
    uint16_t d;
    uint16_t k_x100 = 100U;

    if (!a || !out) {
        return;
    }

    if (a->shape == DY_SHAPE_ROUND) {
        d = (a->dia_mm < a->rnd_len) ? a->dia_mm : a->rnd_len;
        /* floor(D * D * 7854 / 10000) * Ln */
        vol = ((uint64_t)a->dia_mm * (uint64_t)a->dia_mm * 7854ULL) / 10000ULL;
        vol *= (uint64_t)a->rnd_len;
    } else {
        uint16_t q0 = a->len_mm;
        uint16_t q1 = a->wid_mm;
        uint16_t q2 = a->hei_mm;
        uint16_t tmp;
        uint32_t ratio;

        if (q0 > q1) { tmp = q0; q0 = q1; q1 = tmp; }
        if (q1 > q2) { tmp = q1; q1 = q2; q2 = tmp; }
        if (q0 > q1) { tmp = q0; q0 = q1; q1 = tmp; }
        if (q0 == 0U) { q0 = 1U; }

        d = q0;
        ratio = ((uint32_t)q1 * 100UL) / (uint32_t)q0;
        if (ratio > 400UL) {
            ratio = 400UL;
        }
        k_x100 = (uint16_t)(133UL + ((ratio - 100UL) * 67UL) / 300UL);
        vol = (uint64_t)a->len_mm * (uint64_t)a->wid_mm * (uint64_t)a->hei_mm;
    }

    out->d_mm     = d;
    out->k_x100   = k_x100;
    out->weight_g = (uint32_t)(((vol * 785ULL) / 100000ULL) * (uint64_t)a->count);
}

uint16_t dy_calc_temper_hold_min(uint16_t d_mm, uint8_t proc_type)
{
    uint16_t min_hold = (proc_type == DY_PROC_QT) ? 90U : 60U;
    uint32_t calc = ((2UL * (uint32_t)d_mm + 4UL) / 5UL) * 5UL;
    if (calc > 600UL) {
        calc = 600UL;
    }
    return ((uint16_t)calc > min_hold) ? (uint16_t)calc : min_hold;
}

void dy_auto_update_temper_hold(dy_auto_cfg_t *a)
{
    dy_geom_t g;
    if (!a) {
        return;
    }
    dy_calc_geom(a, &g);
    a->temper_min = dy_calc_temper_hold_min(g.d_mm, a->proc_type);
}

void dy_auto_on_hrc_changed(dy_auto_cfg_t *a, int8_t hrc_corr)
{
    int16_t hmin, hmax;
    if (!a) {
        return;
    }
    dy_mat_hrc_range(a->mat_idx, a->proc_type, hrc_corr, &hmin, &hmax);
    if (a->target_hrc < hmin) {
        a->target_hrc = hmin;
    } else if (a->target_hrc > hmax) {
        a->target_hrc = hmax;
    }
    a->temper_c = dy_mat_temp_of_hrc_5c(a->mat_idx, (int16_t)(a->target_hrc - hrc_corr));
}

void dy_auto_on_temper_changed(dy_auto_cfg_t *a, int8_t hrc_corr)
{
    if (!a) {
        return;
    }
    a->target_hrc = (int16_t)(dy_mat_hrc_of_temp(a->mat_idx, a->temper_c) + hrc_corr);
}

int16_t dy_mat_anneal_c(uint8_t mat_idx)
{
    return (int16_t)((uint16_t)DY_MATS[clamp_mat(mat_idx)].anneal_c_div5 * 5U);
}

uint8_t dy_mat_anneal_type(uint8_t mat_idx)
{
    uint8_t mi = clamp_mat(mat_idx);
    /* 18Cr2Ni4WA (54) 采用高镍铬钢高温软化退火 */
    if (mi == 54U) {
        return DY_ANN_SOFT;
    }
    return DY_CATS[DY_MATS[mi].cat_idx].anneal_type;
}

const char *dy_mat_anneal_type_name(uint8_t anneal_type)
{
    switch (anneal_type) {
    case DY_ANN_SPHER:  return "球化退火";
    case DY_ANN_SOFT:   return "软化退火";
    case DY_ANN_STRESS: return "去应力";
    case DY_ANN_RECRYS: return "再结晶";
    case DY_ANN_ISO:    return "等温退火";
    default:            return "完全退火";
    }
}

int16_t dy_mat_anneal_cool_c(uint8_t mat_idx)
{
    uint8_t ci = DY_MATS[clamp_mat(mat_idx)].cat_idx;
    return (int16_t)((uint16_t)DY_CATS[ci].anneal_cool_c_div5 * 5U);
}

uint16_t dy_calc_anneal_hold_min(uint16_t quench_min, uint8_t hold_x10)
{
    uint32_t m;
    if (hold_x10 < 10U) {
        hold_x10 = 10U;
    } else if (hold_x10 > 25U) {
        hold_x10 = 25U;
    }
    m = ((uint32_t)quench_min * (uint32_t)hold_x10 + 5UL) / 10UL;
    m = ((m + 4UL) / 5UL) * 5UL;
    if (m < 30UL) {
        m = 30UL;
    } else if (m > 600UL) {
        m = 600UL;
    }
    return (uint16_t)m;
}

static uint16_t calc_base_quench_min(const dy_auto_cfg_t *a, const dy_geom_t *g,
                                     const dy_material_t *m)
{
    uint32_t load_pct;
    uint64_t num;
    uint16_t qh;

    load_pct = (a->count > 1U) ? (uint32_t)(3U * (a->count - 1U)) : 0UL;
    if (load_pct > 30UL) {
        load_pct = 30UL;
    }
    load_pct += 100UL;

    num = (uint64_t)g->d_mm * (uint64_t)g->k_x100 *
          (uint64_t)m->alpha_x10 * (uint64_t)load_pct + 50000ULL;
    qh = (uint16_t)(num / 100000ULL);
    if (qh < 15U) {
        qh = 15U;
    }
    return qh;
}

static int16_t clamp_5c(int16_t t, int16_t lo, int16_t hi)
{
    int16_t r = (int16_t)(((t + 2) / 5) * 5);
    if (r < lo) { r = lo; }
    if (r > hi) { r = hi; }
    return r;
}

void dy_auto_apply_anneal_mode(dy_auto_cfg_t *a, uint8_t mode,
                               int16_t def_cool_c, uint8_t hold_x10)
{
    dy_geom_t g;
    const dy_material_t *m;
    uint16_t qh;
    int16_t base_ann;
    uint8_t cat_type;
    uint8_t alpha;
    int16_t ann_c;
    uint16_t ann_min;
    int16_t cool_c;
    int16_t iso_c = 680;
    uint16_t iso_min = 60U;

    if (!a) {
        return;
    }
    if (mode >= DY_ANN_COUNT) {
        mode = DY_ANN_FULL;
    }
    a->mat_idx     = clamp_mat(a->mat_idx);
    a->anneal_mode = mode;

    m        = &DY_MATS[a->mat_idx];
    base_ann = dy_mat_anneal_c(a->mat_idx);
    cat_type = dy_mat_anneal_type(a->mat_idx);
    alpha    = m->alpha_x10;
    dy_calc_geom(a, &g);
    qh       = calc_base_quench_min(a, &g, m);
    cool_c   = (def_cool_c >= 150 && def_cool_c <= 650)
                   ? def_cool_c : dy_mat_anneal_cool_c(a->mat_idx);

    switch (mode) {
    case DY_ANN_SPHER:
        ann_c   = (cat_type == DY_ANN_SPHER) ? base_ann : ((alpha >= 15U) ? 760 : 750);
        ann_min = dy_calc_anneal_hold_min(qh, (hold_x10 > 20U) ? hold_x10 : 20U);
        if (ann_min < 45U) { ann_min = 45U; }
        if (cool_c > 500) { cool_c = 500; }
        break;
    case DY_ANN_SOFT:
        ann_c   = (cat_type == DY_ANN_SOFT) ? base_ann : 680;
        ann_min = dy_calc_anneal_hold_min(qh, hold_x10);
        if (ann_min < 45U) { ann_min = 45U; }
        if (cool_c > 450) { cool_c = 450; }
        break;
    case DY_ANN_STRESS:
        ann_c   = (m->cat_idx == 13U) ? base_ann
                                      : ((alpha >= 20U) ? 620 : ((alpha >= 15U) ? 600 : 580));
        ann_min = dy_calc_anneal_hold_min(qh, 10U);
        if (ann_min < 60U) { ann_min = 60U; }
        if (cool_c > 300) { cool_c = 300; }
        break;
    case DY_ANN_RECRYS:
        ann_c   = (alpha >= 15U) ? 680 : 650;
        ann_min = dy_calc_anneal_hold_min(qh, 10U);
        if (ann_min < 45U) { ann_min = 45U; }
        if (cool_c > 350) { cool_c = 350; }
        break;
    case DY_ANN_ISO:
        ann_c   = (cat_type == DY_ANN_STRESS) ? 840 : base_ann;
        ann_min = dy_calc_anneal_hold_min(qh, 12U);
        iso_c   = (alpha >= 20U) ? 720 : ((alpha >= 15U) ? 680 : 650);
        if (iso_c > (int16_t)(ann_c - 60)) {
            iso_c = (int16_t)(ann_c - 60);
        }
        if (iso_c < 400) { iso_c = 400; }
        iso_min = dy_calc_anneal_hold_min(qh, hold_x10);
        if (iso_min < 60U) { iso_min = 60U; }
        if (cool_c > 500) { cool_c = 500; }
        if (cool_c > (int16_t)(iso_c - 50)) {
            cool_c = (iso_c > 200) ? (int16_t)(iso_c - 50) : 150;
        }
        break;
    case DY_ANN_FULL:
    default:
        ann_c   = (cat_type == DY_ANN_FULL) ? base_ann
                                            : ((m->cat_idx == 13U) ? 850
                                               : clamp_5c((int16_t)(m->quench_c - 20), 780, 900));
        ann_min = dy_calc_anneal_hold_min(qh, hold_x10);
        break;
    }

    if (cool_c > (int16_t)(ann_c - 50)) {
        cool_c = (ann_c > 200) ? (int16_t)(ann_c - 50) : 150;
    }
    a->anneal_c      = ann_c;
    a->anneal_min    = ann_min;
    a->anneal_cool_c = cool_c;
    a->iso_c         = iso_c;
    a->iso_min       = iso_min;
}

void dy_auto_apply_anneal_defaults(dy_auto_cfg_t *a, int16_t def_cool_c, uint8_t hold_x10)
{
    if (!a) {
        return;
    }
    dy_auto_apply_anneal_mode(a, dy_mat_anneal_type(a->mat_idx), def_cool_c, hold_x10);
}

void dy_auto_apply_defaults(dy_auto_cfg_t *a, int8_t hrc_corr)
{
    int16_t t0;
    if (!a) {
        return;
    }
    a->mat_idx = clamp_mat(a->mat_idx);
    t0 = DY_MATS[a->mat_idx].def_temper_c;
    dy_auto_apply_anneal_defaults(a, dy_mat_anneal_cool_c(a->mat_idx), 15U);

    if (a->proc_type == DY_PROC_ANNEAL) {
        a->do_temper = 0U;
        return;
    }
    a->do_temper = (a->proc_type > DY_PROC_QUENCH_ONLY) ? 1U : 0U;
    if (a->proc_type == DY_PROC_QT) {
        a->temper_c = (t0 >= 500) ? t0 : 580;
    } else {
        a->temper_c = (t0 <= 500) ? t0 : 500;
    }
    dy_auto_on_temper_changed(a, hrc_corr);
    dy_auto_update_temper_hold(a);
}

void dy_calc_auto_process_ex(const dy_auto_cfg_t *a, int8_t hrc_corr,
                             uint8_t anneal_hold_x10, uint16_t anneal_cool_rate,
                             dy_proc_params_t *out)
{
    const dy_material_t *m;
    uint16_t qh;

    if (!a || !out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->mat_idx       = clamp_mat(a->mat_idx);
    out->anneal_type   = (a->proc_type == DY_PROC_ANNEAL && a->anneal_mode < DY_ANN_COUNT)
                             ? a->anneal_mode : dy_mat_anneal_type(out->mat_idx);
    out->cool_rate_c_h = 0U;
    out->iso_c         = 0;
    out->iso_min       = 0U;

    m = &DY_MATS[out->mat_idx];
    dy_calc_geom(a, &out->geom);

    out->preheat     = (out->geom.d_mm >= 50U || m->alpha_x10 >= 20U) ? 1U : 0U;
    out->preheat_c   = 600;
    out->preheat_min = (uint16_t)((out->geom.d_mm + 1U) >> 1);
    if (out->preheat_min < 20U) {
        out->preheat_min = 20U;
    }

    qh = calc_base_quench_min(a, &out->geom, m);
    out->rate_c_min = 0U;
    out->proc_type  = a->proc_type;

    if (a->proc_type == DY_PROC_ANNEAL) {
        int16_t ann_c  = (a->anneal_c >= 300 && a->anneal_c <= 950)
                             ? a->anneal_c : dy_mat_anneal_c(out->mat_idx);
        uint16_t ann_m = (a->anneal_min >= 15U && a->anneal_min <= 600U)
                             ? a->anneal_min : dy_calc_anneal_hold_min(qh, anneal_hold_x10);
        int16_t cool_c = (a->anneal_cool_c >= 150 && a->anneal_cool_c <= 650)
                             ? a->anneal_cool_c : dy_mat_anneal_cool_c(out->mat_idx);
        if (out->anneal_type == DY_ANN_ISO) {
            int16_t ic   = (a->iso_c >= 400 && a->iso_c <= 750) ? a->iso_c : 680;
            uint16_t im  = (a->iso_min >= 15U && a->iso_min <= 600U)
                               ? a->iso_min : dy_calc_anneal_hold_min(qh, anneal_hold_x10);
            /* 等温退火要求奥氏体化温度高于等温温度至少 50℃（>=450℃），避免 iso_c > ann_c 倒置 */
            if (ann_c < 450) {
                ann_c = 450;
            }
            if (ic > (int16_t)(ann_c - 50)) {
                ic = (int16_t)(ann_c - 50);
            }
            if (cool_c > (int16_t)(ic - 30)) {
                cool_c = (ic > 180) ? (int16_t)(ic - 30) : 150;
            }
            out->iso_c   = ic;
            out->iso_min = im;
        } else if (cool_c > (int16_t)(ann_c - 50)) {
            cool_c = (ann_c > 200) ? (int16_t)(ann_c - 50) : 150;
        }
        /* 去应力退火/再结晶等 <=650C 工艺不需要 600C 预热阶梯 */
        if (ann_c <= 650) {
            out->preheat = 0U;
        }
        out->quench_c      = ann_c;
        out->quench_min    = ann_m;
        out->do_temper     = 0U;
        out->temper_c      = cool_c;
        out->temper_min    = 0U;
        out->cool_rate_c_h = anneal_cool_rate;
        out->est_hrc       = 0;
        return;
    }

    out->quench_c   = m->quench_c;
    out->quench_min = qh;
    out->do_temper  = a->do_temper;
    out->temper_c   = a->temper_c;
    out->temper_min = a->temper_min;
    out->est_hrc    = (int16_t)((a->proc_type > 0U ? dy_mat_hrc_of_temp(a->mat_idx, a->temper_c)
                                                   : dy_mat_quench_hrc(a->mat_idx)) + hrc_corr);
}

void dy_calc_auto_process(const dy_auto_cfg_t *a, int8_t hrc_corr, dy_proc_params_t *out)
{
    dy_calc_auto_process_ex(a, hrc_corr, 15U, 0U, out);
}

void dy_calc_manual_process(const dy_manual_cfg_t *m, dy_proc_params_t *out)
{
    if (!m || !out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->preheat       = m->preheat;
    out->preheat_c     = m->preheat_c;
    out->preheat_min   = m->preheat_min;
    out->quench_c      = m->quench_c;
    out->rate_c_min    = m->rate_c_min;
    out->quench_min    = m->quench_min;
    out->do_temper     = m->do_temper;
    out->temper_c      = m->temper_c;
    out->temper_min    = m->temper_min;
    out->proc_type     = m->do_temper ? DY_PROC_QUENCH_TEMPER : DY_PROC_QUENCH_ONLY;
    out->est_hrc       = 0;
    out->geom.d_mm     = 0U;
    out->geom.k_x100   = 100U;
    out->geom.weight_g = 0UL;
    out->cool_rate_c_h = 0U;
    out->mat_idx       = 0U;
    out->anneal_type   = 0U;
    out->iso_c         = 0;
    out->iso_min       = 0U;
}

uint16_t dy_est_cool_min(int16_t quench_c, int16_t temper_c)
{
    int32_t x = (int32_t)quench_c - 25;
    int32_t g = (int32_t)temper_c - 25;
    uint16_t m = 0U;

    if (g < 1) {
        g = 1;
    }
    while (x > g && m < 600U) {
        x = (x * 1565) / 1625;
        m++;
    }
    return m;
}

uint16_t dy_est_total_min(const dy_proc_params_t *p)
{
    uint32_t r;
    uint32_t total = 0UL;
    int32_t from_c = 25;

    if (!p) {
        return 0U;
    }
    r = (p->rate_c_min > 0U) ? (uint32_t)p->rate_c_min : 12UL;

    if (p->preheat) {
        if (p->preheat_c > from_c) {
            total += (uint32_t)(p->preheat_c - from_c) / r;
        }
        total += p->preheat_min;
        from_c = p->preheat_c;
    }
    if (p->quench_c > from_c) {
        total += (uint32_t)(p->quench_c - from_c) / r;
    }
    total += p->quench_min;

    if (p->proc_type == DY_PROC_ANNEAL) {
        int16_t cool_from = p->quench_c;
        uint32_t cool_m;
        if (p->anneal_type == DY_ANN_ISO && p->iso_min > 0U) {
            total += dy_est_cool_min(p->quench_c, p->iso_c);
            total += p->iso_min;
            cool_from = p->iso_c;
        }
        cool_m = dy_est_cool_min(cool_from, p->temper_c);
        if (p->cool_rate_c_h > 0U && cool_from > p->temper_c) {
            uint32_t rate_m = ((uint32_t)(cool_from - p->temper_c) * 60UL +
                               (uint32_t)p->cool_rate_c_h - 1UL) / (uint32_t)p->cool_rate_c_h;
            if (rate_m > cool_m) {
                cool_m = rate_m;
            }
        }
        total += cool_m;
    } else if (p->do_temper) {
        total += dy_est_cool_min(p->quench_c, p->temper_c);
        total += p->temper_min;
    }
    return (total > 65535UL) ? 65535U : (uint16_t)total;
}
