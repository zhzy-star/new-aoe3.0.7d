# -*- coding: utf-8 -*-
"""用 Pillow 绘制 newAOE 的 UML 类图（三张：界面与核心 / 单位与资源 / AI 与辅助）。"""
import math
import os
from PIL import Image, ImageDraw, ImageFont

SS = 2
F_REG = r"C:\Windows\Fonts\msyh.ttc"
F_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"
TITLE_SIZE = 30
MEM_SIZE = 24
PAD = 12
LINE_H = int(MEM_SIZE * 1.5)
EDGE_LINE = 2
ARROW = "#1F3864"


class Canvas:
    def __init__(self, w, h, bg="white"):
        self.w, self.h = w, h
        self.img = Image.new("RGB", (w * SS, h * SS), bg)
        self.d = ImageDraw.Draw(self.img)
        self.f_title = ImageFont.truetype(F_BOLD, TITLE_SIZE * SS)
        self.f_mem = ImageFont.truetype(F_REG, MEM_SIZE * SS)
        self.f_small = ImageFont.truetype(F_REG, 22 * SS)
        self.f_smallb = ImageFont.truetype(F_BOLD, 22 * SS)
        self.boxes = {}

    def text_w(self, text, font):
        return self.d.textlength(text, font=font) / SS

    def box(self, key, x, y, title, members, w_min=200,
            title_fill="#DCE6F1", body_fill="#FFFFFF", border="#2E5C8A"):
        tw = self.text_w(title, self.f_title)
        bw = max([self.text_w(m, self.f_mem) for m in members] + [tw])
        w = max(w_min, int(bw) + 2 * PAD + 8)
        header_h = TITLE_SIZE + 16
        body_h = (len(members) * LINE_H + 2 * PAD) if members else 2 * PAD
        h = header_h + body_h
        self.d.rounded_rectangle([x * SS, y * SS, (x + w) * SS, (y + h) * SS],
                                 radius=8 * SS, fill=body_fill, outline=border,
                                 width=EDGE_LINE * SS)
        self.d.rounded_rectangle([x * SS, y * SS, (x + w) * SS, (y + header_h) * SS],
                                 radius=8 * SS, fill=title_fill, outline=border,
                                 width=EDGE_LINE * SS)
        self.d.rectangle([x * SS, (y + header_h - 8) * SS,
                          (x + w) * SS, (y + header_h) * SS], fill=title_fill)
        self.d.text(((x + w / 2) * SS, (y + header_h / 2) * SS), title,
                    font=self.f_title, fill="#17365D", anchor="mm")
        ty = y + header_h + PAD
        for m in members:
            self.d.text(((x + PAD) * SS, ty * SS), m, font=self.f_mem,
                        fill="#000000", anchor="la")
            ty += LINE_H
        self.boxes[key] = (x, y, w, h)
        return key

    def wrap(self, text, w, font):
        out = []
        limit = w - 2 * PAD
        seps = " 、，；;:：/（()）"
        for raw in text.split("\n"):
            cur = ""
            for ch in raw:
                if self.text_w(cur + ch, font) <= limit:
                    cur += ch
                    continue
                cut = max(cur.rfind(s) for s in seps)
                if cut > 0 and len(cur) - cut <= 14:      # 尽量不在英文单词中间断开
                    if cur[cut] == " ":
                        out.append(cur[:cut])
                    else:
                        out.append(cur[:cut + 1])
                    cur = cur[cut + 1:] + ch
                else:
                    out.append(cur)
                    cur = ch
            out.append(cur)
        return out

    def note(self, x, y, w, text, fill="#FFF7E0", border="#BF8F00"):
        lines = self.wrap(text, w, self.f_small)
        h = len(lines) * 30 + 2 * PAD
        self.d.rectangle([x * SS, y * SS, (x + w) * SS, (y + h) * SS],
                         fill=fill, outline=border, width=EDGE_LINE * SS)
        ty = y + PAD
        for ln in lines:
            self.d.text(((x + PAD) * SS, ty * SS), ln, font=self.f_small,
                        fill="#3F3000", anchor="la")
            ty += 30
        return h

    def title(self, text, x=None, y=28):
        x = self.w / 2 if x is None else x
        self.d.text((x * SS, y * SS), text, font=self.f_smallb,
                    fill="#000000", anchor="ma")

    def anchor(self, key, side, t=0.5):
        x, y, w, h = self.boxes[key]
        if side == "top":
            return (x + w * t, y)
        if side == "bottom":
            return (x + w * t, y + h)
        if side == "left":
            return (x, y + h * t)
        return (x + w, y + h * t)

    def _dir(self, p_from, p_to):
        dx, dy = p_to[0] - p_from[0], p_to[1] - p_from[1]
        L = math.hypot(dx, dy) or 1.0
        return dx / L, dy / L

    def triangle(self, p_from, p_tip, size=13):
        ux, uy = self._dir(p_from, p_tip)
        px, py = -uy, ux
        p2 = (p_tip[0] - ux * size + px * size * 0.62,
              p_tip[1] - uy * size + py * size * 0.62)
        p3 = (p_tip[0] - ux * size - px * size * 0.62,
              p_tip[1] - uy * size - py * size * 0.62)
        pts = [(int(a * SS), int(b * SS)) for a, b in (p_tip, p2, p3)]
        self.d.polygon(pts, fill="white", outline="#000000", width=EDGE_LINE * SS)

    def diamond(self, p_from, p_at, size=9):
        ux, uy = self._dir(p_from, p_at)
        px, py = -uy, ux
        p1 = p_at
        p2 = (p_at[0] + ux * size * 0.8 + px * size * 0.55,
              p_at[1] + uy * size * 0.8 + py * size * 0.55)
        p3 = (p_at[0] + ux * size * 1.8, p_at[1] + uy * size * 1.8)
        p4 = (p_at[0] + ux * size * 0.8 - px * size * 0.55,
              p_at[1] + uy * size * 0.8 - py * size * 0.55)
        pts = [(int(a * SS), int(b * SS)) for a, b in (p1, p2, p3, p4)]
        self.d.polygon(pts, fill="#000000", outline="#000000")
        return p3

    def arrow_head(self, p_from, p_tip, size=12):
        ux, uy = self._dir(p_from, p_tip)
        px, py = -uy, ux
        p2 = (p_tip[0] - ux * size + px * size * 0.5,
              p_tip[1] - uy * size + py * size * 0.5)
        p3 = (p_tip[0] - ux * size - px * size * 0.5,
              p_tip[1] - uy * size - py * size * 0.5)
        self.d.line([(p2[0] * SS, p2[1] * SS), (p_tip[0] * SS, p_tip[1] * SS),
                     (p3[0] * SS, p3[1] * SS)], fill="#000000",
                    width=EDGE_LINE * SS, joint="curve")

    def polyline(self, pts, dash=False):
        p = [(x * SS, y * SS) for x, y in pts]
        if not dash:
            self.d.line(p, fill="#000000", width=EDGE_LINE * SS, joint="curve")
            return
        for i in range(len(p) - 1):
            x1, y1 = p[i]
            x2, y2 = p[i + 1]
            L = math.hypot(x2 - x1, y2 - y1) or 1.0
            n = max(1, int(L / (11 * SS)))
            for k in range(n):
                t0 = k / n
                t1 = min(1.0, t0 + 0.55 / n)
                self.d.line([(x1 + (x2 - x1) * t0, y1 + (y2 - y1) * t0),
                             (x1 + (x2 - x1) * t1, y1 + (y2 - y1) * t1)],
                            fill="#000000", width=EDGE_LINE * SS)

    def rel(self, a, side_a, b, side_b, kind="inherit", via=None, dash=False):
        pa = self.anchor(a, side_a)
        pb = self.anchor(b, side_b)
        pts = [pa] + list(via or []) + [pb]
        if kind == "inherit":
            back = self._dir(pts[-2], pb)
            pts[-1] = (pb[0] - back[0] * 12, pb[1] - back[1] * 12)
            self.polyline(pts, dash=dash)
            self.triangle(pts[-2], pb, 13)
        elif kind == "compose":
            fwd = self._dir(pa, pts[1])
            pts[0] = (pa[0] + fwd[0] * 16, pa[1] + fwd[1] * 16)
            self.polyline(pts, dash=dash)
            self.diamond(pts[0], pa, 9)
        elif kind == "arrow":
            back = self._dir(pts[-2], pb)
            pts[-1] = (pb[0] - back[0] * 10, pb[1] - back[1] * 10)
            self.polyline(pts, dash=dash)
            self.arrow_head(pts[-2], pb, 12)
        else:
            self.polyline(pts, dash=dash)

    def legend(self, x, y, w=430):
        h = 160
        self.d.rectangle([x * SS, y * SS, (x + w) * SS, (y + h) * SS],
                         fill="#FFFFFF", outline="#808080", width=EDGE_LINE * SS)
        self.d.text(((x + 14) * SS, (y + 10) * SS), "图例", font=self.f_smallb,
                    fill="#000000", anchor="la")
        b1 = y + 62
        self.d.line([(x + 20) * SS, b1 * SS, (x + 92) * SS, b1 * SS],
                    fill="#000000", width=EDGE_LINE * SS)
        self.triangle((x + 20, b1), (x + 92, b1), 12)
        self.d.text(((x + 112) * SS, b1 * SS), "继承 / 泛化", font=self.f_small,
                    fill="#000000", anchor="lm")
        b2 = y + 102
        self.d.line([(x + 38) * SS, b2 * SS, (x + 92) * SS, b2 * SS],
                    fill="#000000", width=EDGE_LINE * SS)
        self.diamond((x + 92, b2), (x + 20, b2), 8)
        self.d.text(((x + 112) * SS, b2 * SS), "组合 / 持有", font=self.f_small,
                    fill="#000000", anchor="lm")
        b3 = y + 140
        self.polyline([(x + 20, b3), (x + 90, b3)], dash=True)
        self.arrow_head((x + 20, b3), (x + 92, b3), 11)
        self.d.text(((x + 112) * SS, b3 * SS), "依赖 / 使用", font=self.f_small,
                    fill="#000000", anchor="lm")

    def save(self, path):
        out = self.img.resize((self.w, self.h), Image.LANCZOS)
        out.save(path, "PNG")
        print("saved", os.path.basename(path), out.size)


def fig_core(path):
    c = Canvas(2000, 1320)
    UI = "#FFF2CC"
    CR = "#DEEBF7"
    c.title("图 1-1  newAOE 类图（一）：界面层与核心层", y=24)
    c.box("main", 80, 120, "MainWidget", [
        "- mainMap: Map*    core: Core*",
        "- player[2]: Player*",
        "- usrAi / enemyAi: AI*",
        "+ HandleGameOver() / getUsrAI()",
    ], w_min=440, title_fill=UI)
    c.box("game", 80, 360, "GameWidget", [
        "- gameState: GameState",
        "+ paintEvent()",
        "+ 屏幕坐标与 DR/UR 互转",
    ], w_min=440, title_fill=UI)
    c.box("select", 80, 570, "SelectWidget / ActWidget", [
        "+ 操作按钮与图标（建造/训练/攻击）",
        "+ doActs(actName, nowobject)",
    ], w_min=440, title_fill=UI)
    c.box("view", 80, 770, "ViewWidget", [
        "+ paintEvent()：绘制单位与资源",
    ], w_min=440, title_fill=UI)
    c.box("core", 800, 120, "Core", [
        "- theMap: Map*    player[2]: Player*",
        "- interactionList: Core_List*",
        "+ gameUpdate() / manageOrder()",
        "+ infoShare() / PostDataToServer()",
    ], w_min=470, title_fill=CR)
    c.box("clist", 800, 420, "Core_List", [
        "- relate_AllObject：对象→行动目标/阶段",
        "+ addRelation() / suspendRelation()",
    ], w_min=470, title_fill=CR)
    c.box("condi", 800, 650, "Core_CondiFunc", [
        "- pathNode / treeNode",
        "+ condition_*()：可达性与胜负条件",
    ], w_min=470, title_fill=CR)
    c.box("player", 800, 880, "Player", [
        "- wood / meat / stone / gold",
        "- build[] / human[] / missile[]",
        "+ changeResource() / addArmy()",
    ], w_min=470, title_fill=CR)
    c.box("dev", 800, 1120, "Development", [
        "- 科技树节点与等级",
        "+ get_rate_*() / get_addition_*()",
    ], w_min=470, title_fill=CR)
    c.box("map", 1460, 120, "Map", [
        "- block[MAP_L][MAP_U]: Block",
        "+ isBarrier() / isFlat()",
        "+ findBlock_Free() / loadfindPathMap()",
    ], w_min=450, title_fill=CR)
    c.box("block", 1460, 380, "Block", [
        "- type：地形      - height：高度",
        "+ getSort()",
    ], w_min=450, title_fill=CR)
    c.rel("main", "right", "core", "left", "compose")
    c.rel("core", "bottom", "clist", "top", "compose")
    c.rel("clist", "bottom", "condi", "top", "compose")
    c.rel("player", "bottom", "dev", "top", "compose")
    c.rel("core", "right", "map", "left", "compose")
    c.rel("map", "bottom", "block", "top", "compose")
    c.rel("core", "left", "player", "left", "compose",
          via=[(700, 210), (700, 970), (800, 970)])
    c.rel("block", "right", "condi", "right", "depend",
          via=[(1950, 480), (1950, 930), (1360, 930), (1360, 760)], dash=True)
    c.rel("main", "left", "game", "left", "assoc",
          via=[(40, 200), (40, 420)])
    c.rel("game", "left", "select", "left", "assoc",
          via=[(40, 430), (40, 640)])
    c.rel("select", "left", "view", "left", "assoc",
          via=[(40, 650), (40, 830)])
    c.note(1460, 620, 450,
           "说明：\n"
           "1. MainWidget 持有 Map、Player[2] 与两个 AI 线程；\n"
           "2. Core 是每帧逻辑核心，经 Core_List 维护"
           "“对象→当前行动目标”的关系表；\n"
           "3. Block 继承 Coordinate（见类图 1-2）；\n"
           "4. Development 被 Human / Building 引用，"
           "用于把科技等级换算成最终属性。")
    c.note(80, 950, 620,
           "每帧流程：MainWidget 定时器 → Core::gameUpdate() →"
           "更新单位 / 处理鼠标与 AI 指令 / 推进关系表 →"
           "同步 tagInfo 给 AI → GameWidget::paintEvent() 绘制 → 帧号 +1")
    c.legend(1460, 1090)
    c.save(path)


def fig_units(path):
    c = Canvas(1760, 1210)
    UN = "#E2EFDA"
    c.title("图 1-2  newAOE 类图（二）：人、动物与投射物", y=24)
    c.box("coord", 620, 110, "Coordinate", [
        "- DR / UR: Double（细节坐标）",
        "- playerRepresent：所属玩家",
        "+ getSort() / nextframe() / getVision()",
        "+ setAction() / getSound_Click()",
    ], w_min=540, title_fill="#D9D9D9")
    c.box("move", 560, 430, "MoveObject", [
        "- speed / angle / state",
        "- path：路点栈",
        "+ move() / get_isActionEnd()",
    ], w_min=440, title_fill=UN)
    c.box("human", 60, 700, "Human", [
        "- playerScience: Development*",
        "+ getATK() / getDEF()",
        "+ setPreAttack() / isAttacking()",
    ], w_min=440, title_fill=UN)
    c.box("animal", 620, 700, "Animal", [
        "- Num：羚羊 / 象 / 狮",
        "+ 可被猎杀，死后作为资源",
    ], w_min=430, title_fill="#DEEBF7")
    c.box("missile", 1180, 700, "Missile", [
        "- 抛物线飞行与命中判定",
        "+ 记录攻击者，命中后回写",
    ], w_min=340, title_fill="#DEEBF7")
    c.box("farmer", 60, 970, "Farmer", [
        "- state：站立 / 行走 / 工作 / 攻击",
        "+ 采集、建造、携带资源",
    ], w_min=430, title_fill="#DEEBF7")
    c.box("army", 500, 970, "Army", [
        "- Num：兵种     - level：等级",
        "+ getDis_attack() / getATK()",
    ], w_min=430, title_fill="#DEEBF7")
    c.box("blood", 1000, 970, "BloodHaver", [
        "- blood / maxBlood",
        "- atk / defence / attackType",
        "+ getATK() / getDEF() / init_Blood()",
    ], w_min=460, title_fill="#FCE4D6")
    c.rel("move", "top", "coord", "bottom", "inherit")
    c.rel("human", "top", "move", "bottom", "inherit")
    c.rel("farmer", "top", "human", "bottom", "inherit")
    c.rel("army", "top", "human", "bottom", "inherit")
    c.rel("animal", "top", "move", "bottom", "inherit", via=None)
    c.rel("missile", "top", "move", "bottom", "inherit")
    c.rel("animal", "top", "move", "bottom", "inherit") if False else None
    c.rel("blood", "top", "animal", "bottom", "inherit",
          via=[(1161, 930), (835, 930)])
    c.rel("blood", "top", "human", "bottom", "inherit",
          via=[(1046, 930), (103, 930)])
    c.note(1160, 110, 570,
           "多继承说明：\n"
           "· Human / Building / Animal 同时继承 BloodHaver；\n"
           "· Missile 也继承 MoveObject；\n"
           "· Building 与资源的关系见图 1-3。")
    c.note(40, 110, 520,
           "Farmer 与 Army 是 Human 的两个子类："
           "农民负责采集、建造与携带资源；"
           "军队按兵种 Num 与等级 level 计算属性。")
    c.save(path)


def fig_build(path):
    c = Canvas(1760, 1120)
    c.title("图 1-3  newAOE 类图（三）：建筑与资源", y=24)
    c.box("coord", 600, 110, "Coordinate", [
        "- DR / UR：所属格子与细节坐标",
        "+ getSort() / getVision()",
    ], w_min=520, title_fill="#D9D9D9")
    c.box("build", 80, 430, "Building", [
        "- Type / 时代 / 建造进度 Percent",
        "- 敌我标识 / vision / 血量",
        "+ 训练单位 / 科技升级 / 箭塔射击",
    ], w_min=470, title_fill="#FFF2CC")
    c.box("res", 700, 430, "Resource", [
        "- Type：木 / 肉 / 石 / 金",
        "- Cnt：剩余数量",
        "+ updateCnt_byGather()",
        "+ get_ReturnBuildingType()",
    ], w_min=450, title_fill="#E2EFDA")
    c.box("bres", 80, 800, "Building_Resource", [
        "- gatherer：当前采集者",
        "+ isGathererAsLandlord()",
    ], w_min=470, title_fill="#EDEDED")
    c.box("sres", 700, 800, "StaticRes", [
        "- Cnt：剩余量 / 可采集性",
        "+ 采集与腐烂",
    ], w_min=450, title_fill="#EDEDED")
    c.rel("build", "top", "coord", "bottom", "inherit")
    c.rel("res", "top", "coord", "bottom", "inherit")
    c.rel("bres", "top", "build", "bottom", "inherit")
    c.rel("sres", "top", "res", "bottom", "inherit")
    c.rel("bres", "right", "res", "bottom", "inherit",
          via=[(660, 850), (660, 630), (925, 630)])
    c.note(80, 130, 470,
           "说明：\n"
           "· Building 同时继承 Coordinate 与 BloodHaver"
           "（见图 1-2）；\n"
           "· Building_Resource 同时继承 Building 与 Resource，"
           "既能存放资源又能产出资源；\n"
           "· StaticRes 同时继承 Coordinate 与 Resource；\n"
           "· 实心菱形表示“持有”关系。")
    c.save(path)


def fig_ai(path):
    c = Canvas(1900, 1215)
    c.title("图 1-4  newAOE 类图（四）：AI 与辅助模块", y=24)
    c.box("qthread", 80, 110, "QThread", ["Qt 线程基类"], w_min=420,
          title_fill="#D9D9D9")
    c.box("ai", 80, 330, "AI", [
        "+ HumanMove(SN, DR, UR)",
        "+ HumanAction(SN, obSN)",
        "+ HumanBuild(SN, type, DR, UR)",
        "+ BuildingAction(SN, Action)",
        "+ PinPointStrike(SN, DR, UR)",
    ], w_min=470, title_fill="#FCE4D6")
    c.box("usrai", 80, 700, "UsrAI", [
        "- tagUsrGame / UsrIns",
        "+ processData()：我方 AI 主循环",
        "+ manage()：按阶段调度各模块",
    ], w_min=470, title_fill="#FCE4D6")
    c.box("enemy", 80, 980, "EnemyAI", [
        "- tagEnemyGame / EnemyIns",
        "+ processData()：敌方 AI、三波进攻",
    ], w_min=470, title_fill="#FCE4D6")
    c.box("logger", 780, 110, "Logger", [
        "+ qDebug 重定向到日志文件",
    ], w_min=440, title_fill="#EDEDED")
    c.box("net", 780, 330, "NetworkPlugin", [
        "+ postJson(url, header, json)",
        "+ 向 GameServerAddr 上报状态",
    ], w_min=440, title_fill="#EDEDED")
    c.box("evf", 780, 570, "EventFilterBase", [
        "+ onLeftMouseDown/Up()",
        "+ onMouseMove() / onRightMouseClick()",
    ], w_min=440, title_fill="#EDEDED")
    c.box("area", 780, 800, "AreaSelected", [
        "+ Draw() / relation：区域与单位",
    ], w_min=440, title_fill="#EDEDED")
    c.box("rect", 780, 1010, "RectArea / CircleArea / LineArea", [
        "+ 矩形、圆形、线段三种区域选择",
    ], w_min=440, title_fill="#EDEDED")
    c.box("info", 1360, 110, "tagInfo（AI 可见状态）", [
        "- farmers[] / armies[] / buildings[]",
        "- resources[] / enemy_*[] 等",
        "- Wood / Meat / Stone / Gold",
        "- Human_Num / ins_ret / GameFrame",
    ], w_min=400, title_fill="#DEEBF7")
    c.rel("ai", "top", "qthread", "bottom", "inherit")
    c.rel("usrai", "top", "ai", "bottom", "inherit")
    c.rel("enemy", "top", "usrai", "bottom", "inherit")
    c.rel("area", "top", "evf", "bottom", "inherit")
    c.rel("rect", "top", "area", "bottom", "inherit")
    c.rel("usrai", "right", "info", "left", "depend",
          via=[(1345, 780), (1345, 220)], dash=True)
    c.note(1360, 420, 400,
           "AI 在独立线程中运行：UsrAI::processData() 每帧调用"
           "getInfo() 取回 tagInfo，用上面五个封装函数下指令，"
           "由主线程的 Core::manageOrder() 执行。")
    c.legend(1360, 760)
    c.save(path)


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    fig_core(os.path.join(here, "class_core.png"))
    fig_units(os.path.join(here, "class_units.png"))
    fig_build(os.path.join(here, "class_build.png"))
    fig_ai(os.path.join(here, "class_ai.png"))
