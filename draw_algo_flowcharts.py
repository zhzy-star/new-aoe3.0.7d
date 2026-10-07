# -*- coding: utf-8 -*-
"""1.4 算法详细设计：每个算法一张精简流程图（主流程在左，分支在右）。"""
import os
from PIL import Image, ImageChops
from draw_flowchart import Flow

MX, MW = 60, 560          # 主流程列
SX, SW = 680, 380         # 分支列
CH = 1090                 # 右侧回环通道
GAP = 46


def trim(path, pad=26):
    im = Image.open(path).convert("RGB")
    bbox = ImageChops.difference(im, Image.new("RGB", im.size, "white")).getbbox()
    if bbox:
        im.crop((0, 0, im.width, min(im.height, bbox[3] + pad))).save(path)


def main_node(c, key, y, text, **kw):
    return y + c.node(key, MX, y, MW, text, **kw) + GAP


def main_term(c, key, y, text, **kw):
    return y + c.term(key, MX, y, MW, text, **kw) + GAP


def decide(c, key, y, text, h=150):
    c.dec(key, MX + MW / 2, y + h / 2, 500, h, text)
    return y, h


def side(c, key, y, text, color="warn"):
    kw = {"fill": "#FCE4D6", "border": "#C55A11", "text_color": "#833C00"} \
        if color == "warn" else {"fill": "#E2EFDA", "border": "#548235", "text_color": "#375623"}
    return c.node(key, SX, y, SW, text, **kw)


def yes_no(c, dkey, dy, dh, dword="是", sword="否"):
    c.label(MX + MW / 2 + 26, dy + dh + 26, dword)
    c.label(SX - 60, dy + dh / 2 - 30, sword)


def loop_back(c, from_key, to_key, label, to_t=0.5):
    pa = c.anchor(from_key, "right")
    pb = c.anchor(to_key, "right", to_t)
    c.polyline([pa, (CH, pa[1]), (CH, pb[1]), pb], dash=True)
    c.arrow_head((CH, pb[1]), pb, 12)
    c.label(CH - 150, (pa[1] + pb[1]) / 2 - 26, label)


def algo1(path):
    c = Flow(1120, 900)
    c.title("图 1-7  农民采集与建造流程", y=24)
    y = 70
    y = main_term(c, "s", y, "某岗位需要 num 个农民（采浆果 / 伐木 / 采石 / 采金 / 打猎 / 造田 / 建造）")
    y = main_node(c, "n1", y, "调整岗位人数：人不够就从空闲池借，超编的人还回空闲池")
    dy, dh = decide(c, "d1", y, "找到合法的目标了吗？\n（最近的资源点 / 空地、在 25 格内、且没人占用）")
    y = dy + dh + GAP
    c.node("n2", MX, y, MW, "派这个空闲农民去干活：\nHumanAction(采集 / 上交) 或 HumanBuild(建造)",
           fill="#E2EFDA", border="#548235", text_color="#375623")
    c.node("s1", SX, y, SW, "先不下岗：改去砍树攒资源，或提示“没空地”，等下一帧再试",
           fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    h = max(c.boxes["n2"][3], c.boxes["s1"][3])
    y = y + h + GAP
    y = main_term(c, "e", y, "结束：每帧最多给一个空闲农民下指令，不打断正在干活的人")
    c.rel("s", "bottom", "n1", "top", kind="arrow")
    c.rel("n1", "bottom", "d1", "top", kind="arrow")
    c.rel("d1", "bottom", "n2", "top", kind="arrow")
    c.rel("d1", "right", "s1", "left", kind="arrow")
    c.rel("n2", "bottom", "e", "top", kind="arrow")
    c.rel("s1", "bottom", "e", "right", kind="arrow",
          via=[(SX + SW / 2, c.boxes["e"][1] + c.boxes["e"][3] / 2)])
    yes_no(c, "d1", dy, dh)
    c.save(path)
    trim(path)


def algo2(path):
    c = Flow(1120, 1000)
    c.title("图 1-8  基于 BFS 的选地流程（find_land）", y=24)
    y = 70
    y = main_term(c, "s", y, "输入：起点 (a, b) 与建筑边长 k")
    y = main_node(c, "n1", y, "把起点入队，并标记已访问")
    y = main_node(c, "n2", y, "取队首 (ci, cj)，检查以它为左上角的 (k+2)×(k+2) 区域")
    dy, dh = decide(c, "d1", y, "整块区域都满足吗？\n（全是草地 + 同一高度 + 无占用 + 不越界）")
    y = dy + dh + GAP
    c.node("n3", MX, y, MW, "返回区域中心点 (ci+1, cj+1)", fill="#E2EFDA",
           border="#548235", text_color="#375623")
    c.node("s1", SX, y, SW, "把四邻域中没访问过的格子入队，继续向外扩一层，回到“取队首”")
    h = max(c.boxes["n3"][3], c.boxes["s1"][3])
    y = y + h + GAP
    c.term("e1", MX, y, MW, "结束：返回可用空地")
    c.term("s2", SX, y, SW, "队列空了 → 返回“没找到”")
    y = y + max(c.boxes["e1"][3], c.boxes["s2"][3]) + GAP
    c.rel("s", "bottom", "n1", "top", kind="arrow")
    c.rel("n1", "bottom", "n2", "top", kind="arrow")
    c.rel("n2", "bottom", "d1", "top", kind="arrow")
    c.rel("d1", "bottom", "n3", "top", kind="arrow")
    c.rel("d1", "right", "s1", "left", kind="arrow")
    c.rel("n3", "bottom", "e1", "top", kind="arrow")
    c.rel("s1", "bottom", "s2", "top", kind="arrow")
    loop_back(c, "s1", "n2", "继续搜索")
    yes_no(c, "d1", dy, dh)
    c.save(path)
    trim(path)


def algo3(path):
    c = Flow(1120, 1400)
    c.title("图 1-9  基于有限状态机的捕猎流程（hunt_gazelle）", y=24)
    y = 70
    y = main_term(c, "s", y, "开始：扫描视野内的羚羊")
    dy, dh = decide(c, "d0", y, "还有活着（Blood > 0）的羚羊吗？")
    y = dy + dh + GAP
    c.node("s0", SX, y, SW, "猎手先把身上的资源送回仓库，没货的直接退回空闲池，本帧结束",
           fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    y = main_node(c, "n1", y, "是：调整猎手人数到 num（约定 2~5 人一起打一只）")
    y = main_node(c, "st1", y, "HUNT_IDLE：等人齐，猎手 ≥ 2 人进入下一状态")
    y = main_node(c, "st2", y, "HUNT_MOVING：对每个猎手下 HumanMove，一起走向羚羊")
    y = main_node(c, "st3", y, "HUNT_READY：找最近的活羚羊，对全部猎手下 HumanAction")
    y = main_node(c, "st4", y, "HUNT_ATTACKING：盯住当前这一只，直到把它打死",
                  )
    yb = y - GAP - c.boxes["st4"][3]
    c.polyline([(MX + MW, yb + c.boxes["st4"][3] / 2), (1040, yb + c.boxes["st4"][3] / 2),
                (1040, yb + c.boxes["st4"][3] - 18), (MX + MW + 4, yb + c.boxes["st4"][3] - 18)],
               dash=True)
    c.arrow_head((1040, yb + c.boxes["st4"][3] - 18), (MX + MW + 4, yb + c.boxes["st4"][3] - 18), 11)
    c.label(760, yb + c.boxes["st4"][3] + 8, "目标死亡 → 回到 READY 换下一只")
    y = main_node(c, "st5", y, "HUNT_DONE：全部清空后，用 Weiszfeld 迭代求所有尸体的几何中位数，"
                               "在中位数附近用 find_land 选点建仓库，猎手转为采肉",
                  fill="#E2EFDA", border="#548235", text_color="#375623")
    y = main_term(c, "e", y, "结束（以后又出现活羚羊就回到 HUNT_IDLE）")
    c.rel("s", "bottom", "d0", "top", kind="arrow")
    c.rel("d0", "bottom", "n1", "top", kind="arrow")
    c.rel("d0", "right", "s0", "left", kind="arrow")
    for a, b in (("n1", "st1"), ("st1", "st2"), ("st2", "st3"), ("st3", "st4"), ("st4", "st5")):
        c.rel(a, "bottom", b, "top", kind="arrow")
    c.rel("st5", "bottom", "e", "top", kind="arrow")
    yes_no(c, "d0", dy, dh, "有", "没有")
    c.save(path)
    trim(path)


def algo4(path):
    c = Flow(1120, 1720)
    c.title("图 1-10  祭司探路与自保流程", y=24)
    y = 70
    y = main_term(c, "s", y, "开始：找到我方祭司（唯一能转化敌方武器场的单位）")
    y = main_node(c, "n1", y, "取第 idx 个巡逻点：以市镇中心为圆心、半径 12 格，共 8 个方向点")
    dy, dh = decide(c, "d1", y, "这个点能站吗？\n（草地且没有建筑、资源、单位占用）")
    y = dy + dh + GAP
    c.node("n2", MX, y, MW, "加上范围硬约束：目标点离市镇中心必须 ≤ 16 格，超出就沿半径拉回圈上",
           fill="#E2EFDA", border="#548235", text_color="#375623")
    c.node("s1", SX, y, SW, "顺时针换下一个点，最多试 8 次；8 个都不行就先回市镇中心",
           fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    h = max(c.boxes["n2"][3], c.boxes["s1"][3])
    y = y + h + GAP
    dy2, dh2 = decide(c, "d2", y, "已经走到这个点了吗？\n（距离 ≤ 3 格）")
    y = dy2 + dh2 + GAP
    c.node("n3", MX, y, MW, "否：目标点变化时才下发 HumanMove；目标没变就不重复下令，"
                            "只在下令后被打断时补一次")
    c.node("s2", SX, y, SW, "是：切换探路下标 idx，去下一个巡逻点",
           fill="#E2EFDA", border="#548235", text_color="#375623")
    h = max(c.boxes["n3"][3], c.boxes["s2"][3])
    y = y + h + GAP
    y = main_node(c, "n4", y, "中后期改用 priest_guard()：射程内能转化就转化（投石车最优先），"
                              "否则躲到“敌人 → 箭塔 → 祭司”这条线上（箭塔身后 3 格），箭塔没了就回市镇中心")
    y = main_node(c, "n5", y, "遇险自保：被人瞄准 / 敌人贴身 / 血量下降时立刻撤退，"
                              "撤退点依次取 ① 威胁箭塔射程外 ② 集结点 ③ 远离敌人退 10 格",
                  fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    y = main_term(c, "e", y, "结束：每帧只走一条分支，祭司不重复下令、不来回抖动")
    c.rel("s", "bottom", "n1", "top", kind="arrow")
    c.rel("n1", "bottom", "d1", "top", kind="arrow")
    c.rel("d1", "bottom", "n2", "top", kind="arrow")
    c.rel("d1", "right", "s1", "left", kind="arrow")
    c.rel("n2", "bottom", "d2", "top", kind="arrow")
    c.rel("d2", "bottom", "n3", "top", kind="arrow")
    c.rel("d2", "right", "s2", "left", kind="arrow")
    c.rel("n3", "bottom", "n4", "top", kind="arrow")
    c.rel("n4", "bottom", "n5", "top", kind="arrow")
    c.rel("n5", "bottom", "e", "top", kind="arrow")
    c.label(MX + MW / 2 + 26, dy + dh + 26, "能站")
    c.label(SX - 60, dy + dh / 2 - 30, "不能站")
    c.label(MX + MW / 2 + 26, dy2 + dh2 + 26, "否")
    c.label(SX - 46, dy2 + dh2 / 2 - 30, "是")
    loop_back(c, "s1", "n1", "试下一个方向")
    loop_back(c, "s2", "n1", "换点后继续探路")
    c.save(path)
    trim(path)


def algo5(path):
    c = Flow(1180, 1000)
    c.title("图 1-11  基于优先级的防御流程（defend）", y=24)
    y = 70
    y = main_term(c, "s", y, "开始：遍历所有可见敌军，看谁在攻击我方祭司")
    c.node("n1", 60, y, 1060, "得到保护祭司的优先级 protect_priest：1 = 打祭司的远程；"
                              "2 = 打祭司的近战；3 = 视野里有远程但不是冲祭司来的")
    y = y + c.boxes["n1"][3] + 60
    y0 = y
    h1 = c.node("b1", 60, y0, 340, "箭塔索敌：\n正在打祭司的敌人 > 射程内最近敌人 > "
                                   "打祭司的投石车 > 最近投石车；锁定目标还在射程内就不重复下令，"
                                   "出射程才撤销瞄准", fill="#DEEBF7")
    h2 = c.node("b2", 420, y0, 340, "军队反击：\n只打市镇中心 60 格以内的敌人，按 protect_priest "
                                    "档位筛目标，投石车放最后（留给祭司转化）；只在单位空闲时下令，"
                                    "不打断正在打的仗", fill="#FFF2CC", border="#BF8F00",
                text_color="#7F4F00")
    h3 = c.node("b3", 780, y0, 340, "没有可打的目标：\n弓箭手外出探路 find_enemy()；"
                                    "其余单位以祭司为中心在上下左右四格待命", fill="#E2EFDA",
                border="#548235", text_color="#375623")
    c.label(230, y0 - 28, "① 箭塔")
    c.label(590, y0 - 28, "② 军队")
    c.label(950, y0 - 28, "③ 无敌人")
    y = y0 + max(h1, h2, h3) + GAP
    y = main_node(c, "n2", y, "祭司统一交给 priest_guard()：能转化就转化，否则躲箭塔背后，遇险先撤退",
                  )
    y = main_term(c, "e", y, "结束：本轮防御指令全部下发完毕")
    c.rel("s", "bottom", "n1", "top", kind="arrow")
    c.rel("n1", "bottom", "b1", "top", kind="arrow")
    c.rel("n1", "bottom", "b2", "top", kind="arrow")
    c.rel("n1", "bottom", "b3", "top", kind="arrow")
    for b in ("b1", "b2", "b3"):
        c.rel(b, "bottom", "n2", "top", kind="arrow")
    c.rel("n2", "bottom", "e", "top", kind="arrow")
    c.save(path)
    trim(path)


def algo6(path):
    c = Flow(1120, 1580)
    c.title("图 1-12  基于 A* 的寻路流程（astar_plan_path）", y=24)
    y = 70
    y = main_term(c, "s", y, "输入起点与终点（都是块坐标）")
    y = main_node(c, "n1", y, "终点不合法（水上 / 资源上 / 贴着建筑）时，先在附近就近挪到能站的一格")
    dy, dh = decide(c, "d1", y, "起点和终点重合吗？")
    row = dy + dh + GAP
    hs = c.term("s0", SX, row, SW, "是：返回空路径（不需要移动）",
                fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    hm = c.node("n2", MX, row, MW, "否：起点入优先队列，估价 f = h（欧氏距离，可采纳且一致）")
    y = row + max(hs, hm) + GAP
    dy2, dh2 = decide(c, "d2", y, "队列为空 或 展开次数超过上限吗？")
    row = dy2 + dh2 + GAP
    hs = c.term("s1", SX, row, SW, "是：返回失败 → 退回直连移动（下一帧再试 A*）",
                fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    hm = c.node("n3", MX, row, MW, "否：取 f 最小的节点；如果它是终点，就沿 parent 回溯输出路点",
                fill="#E2EFDA", border="#548235", text_color="#375623")
    y = row + max(hs, hm) + GAP
    y = main_node(c, "n4", y, "按 8 个方向 × 步长 6 / 9 / 12 展开邻居，落点必须能站（army_can_stand）")
    y = main_node(c, "n5", y, "边代价 = 实际距离 ×（1 + 3 × 穿障碍比例）；算出更小的 g 就更新父节点并入队")
    y = main_node(c, "n6", y, "静态表 + 自增标记实现 O(1) 清空；各兵按（帧号 + SN）错开规划；"
                              "路点连续卡住两次就重新规划", fill="#FCE4D6", border="#C55A11",
                  text_color="#833C00")
    y = main_term(c, "e", y, "结束：输出路点表，逐点下发 HumanMove")
    c.rel("s", "bottom", "n1", "top", kind="arrow")
    c.rel("n1", "bottom", "d1", "top", kind="arrow")
    c.rel("d1", "bottom", "n2", "top", kind="arrow")
    c.rel("d1", "right", "s0", "left", kind="arrow")
    c.rel("n2", "bottom", "d2", "top", kind="arrow")
    c.rel("d2", "bottom", "n3", "top", kind="arrow")
    c.rel("d2", "right", "s1", "left", kind="arrow")
    c.rel("n3", "bottom", "n4", "top", kind="arrow")
    c.rel("n4", "bottom", "n5", "top", kind="arrow")
    c.rel("n5", "bottom", "n6", "top", kind="arrow")
    c.rel("n6", "bottom", "e", "top", kind="arrow")
    c.label(MX + MW / 2 + 26, dy + dh + 26, "否")
    c.label(SX - 46, dy + dh / 2 - 30, "是")
    c.label(MX + MW / 2 + 26, dy2 + dh2 + 26, "否")
    c.label(SX - 46, dy2 + dh2 / 2 - 30, "是")
    loop_back(c, "n5", "d2", "取下一个节点")
    c.save(path)
    trim(path)


def algo7(path):
    c = Flow(1120, 2020)
    c.title("图 1-13  进攻流程（attack）", y=24)
    y = 70
    y = main_term(c, "s", y, "开始条件：仓库科技达标 + 军队数量 ≥ 16 + 已经探到敌方接触点")
    y = main_node(c, "n1", y, "锁定本轮目标：敌方武器场 > 敌方建筑 > 敌方部队（锁定后不再因视野刷新改向）")
    y = main_node(c, "n2", y, "集结：集结点取目标向我方市镇中心退 28 格；用 3×3~5×5 的格子逐一分给每个兵"
                              "（内核认为附近站满人即不可达）；到位率 ≥ 60% 算集结完成")
    dy, dh = decide(c, "d1", y, "视野里出现敌方兵线吗？")
    y = dy + dh + GAP
    c.node("s1", SX, y, SW, "是：先派 1~2 个离敌人最近的兵后退 2 格诱敌，"
                            "其余继续进攻，把敌人从营地拉到集结区",
           fill="#FCE4D6", border="#C55A11", text_color="#833C00")
    y = main_node(c, "n3", y, "否：按 A* 粗路径推进；一条兵线清空后，集结点每次往敌营方向前移 4 格")
    dy2, dh2 = decide(c, "d2", y, "敌人已经贴上来，而且队形齐了吗？")
    y = dy2 + dh2 + GAP
    c.node("s2", SX, y, SW, "否：先把落单的兵往队形锚点收拢，别一个个上去送人头")
    y = main_node(c, "n4", y, "是：交战 —— 全队集火同一目标（正在打祭司的敌人优先），投石车做定点打击，"
                              "祭司按“武器场 > 投石车 > 敌方祭司 > 远程 > 离得近”的顺序转化",
                  fill="#E2EFDA", border="#548235", text_color="#375623")
    dy3, dh3 = decide(c, "d3", y, "视野里只剩敌方建筑了吗？")
    y = dy3 + dh3 + GAP
    c.node("s3", SX, y, SW, "否：按当前节奏继续推进，把兵线处理完再判断")
    y = main_node(c, "n5", y, "是：猛推拆家 —— 不再后撤、不勾引，全队前压先拆箭塔，"
                              "近战兵贴到敌箭塔下扛伤", fill="#E2EFDA", border="#548235",
                  text_color="#375623")
    y = main_term(c, "e", y, "祭司进入射程转化敌方武器场 → 取得胜利")
    c.rel("s", "bottom", "n1", "top", kind="arrow")
    c.rel("n1", "bottom", "n2", "top", kind="arrow")
    c.rel("n2", "bottom", "d1", "top", kind="arrow")
    c.rel("d1", "right", "s1", "left", kind="arrow")
    c.rel("d1", "bottom", "n3", "top", kind="arrow")
    c.rel("n3", "bottom", "d2", "top", kind="arrow")
    c.rel("d2", "right", "s2", "left", kind="arrow")
    c.rel("d2", "bottom", "n4", "top", kind="arrow")
    c.rel("s2", "bottom", "n4", "right", kind="arrow",
          via=[(SX + SW / 2, c.boxes["n4"][1] + c.boxes["n4"][3] / 2)])
    c.rel("n4", "bottom", "d3", "top", kind="arrow")
    c.rel("d3", "right", "s3", "left", kind="arrow")
    c.rel("d3", "bottom", "n5", "top", kind="arrow")
    c.rel("n5", "bottom", "e", "top", kind="arrow")
    c.label(MX + MW / 2 + 26, dy + dh + 26, "否")
    c.label(SX - 36, dy + dh / 2 - 30, "是")
    c.label(MX + MW / 2 + 26, dy2 + dh2 + 26, "是")
    c.label(SX - 36, dy2 + dh2 / 2 - 30, "否")
    c.label(MX + MW / 2 + 26, dy3 + dh3 + 26, "是")
    c.label(SX - 36, dy3 + dh3 / 2 - 30, "否")
    loop_back(c, "s1", "n2", "重新集结")
    loop_back(c, "s3", "n3", "继续推进")
    c.save(path)
    trim(path)


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    for i, fn in enumerate([algo1, algo2, algo3, algo4, algo5, algo6, algo7], start=1):
        fn(os.path.join(here, "algo%d.png" % i))
