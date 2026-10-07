# -*- coding: utf-8 -*-
"""用 Pillow 绘制 newAOE 的总体流程图与 AI 阶段调度流程图。"""
import os
from draw_class_diagram import Canvas, LINE_H, PAD
from PIL import ImageFont

F_REG = r"C:\Windows\Fonts\msyh.ttc"
F_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"


class Flow(Canvas):
    def node(self, key, x, y, w, text, fill="#DEEBF7", border="#2E5C8A",
             text_color="#17365D", size=24, radius=10):
        font = ImageFont.truetype(F_REG, size * 2)
        lines = self.wrap(text, w, font)
        line_h = int(size * 1.5)
        h = len(lines) * line_h + 2 * PAD
        r = min(radius, h // 2)
        self.d.rounded_rectangle([x * 2, y * 2, (x + w) * 2, (y + h) * 2],
                                 radius=r * 2, fill=fill, outline=border, width=4)
        ty = y + PAD
        for ln in lines:
            self.d.text(((x + w / 2) * 2, (ty + line_h / 2 - 2) * 2), ln,
                        font=font, fill=text_color, anchor="mm")
            ty += line_h
        self.boxes[key] = (x, y, w, h)
        return h

    def term(self, key, x, y, w, text, fill="#FFF2CC", border="#BF8F00",
             text_color="#7F4F00", size=24):
        font = ImageFont.truetype(F_BOLD, 24 * 2)
        lines = self.wrap(text, w, font)
        line_h = 36
        h = len(lines) * line_h + 2 * PAD
        self.d.rounded_rectangle([x * 2, y * 2, (x + w) * 2, (y + h) * 2],
                                 radius=h, fill=fill, outline=border, width=4)
        ty = y + PAD
        for ln in lines:
            self.d.text(((x + w / 2) * 2, (ty + line_h / 2 - 2) * 2), ln,
                        font=font, fill=text_color, anchor="mm")
            ty += line_h
        self.boxes[key] = (x, y, w, h)
        return h

    def dec(self, key, cx, cy, w, h, text, fill="#E2EFDA", border="#548235",
            size=23):
        font = ImageFont.truetype(F_REG, size * 2)
        lines = self.wrap(text, int(w * 0.66), font)
        pts = [(cx * 2, (cy - h / 2) * 2), ((cx + w / 2) * 2, cy * 2),
               (cx * 2, (cy + h / 2) * 2), ((cx - w / 2) * 2, cy * 2)]
        self.d.polygon(pts, fill=fill, outline=border, width=4)
        line_h = int(size * 1.5)
        ty = cy - len(lines) * line_h / 2
        for ln in lines:
            self.d.text((cx * 2, (ty + line_h / 2 - 2) * 2), ln, font=font,
                        fill="#375623", anchor="mm")
            ty += line_h
        self.boxes[key] = (cx - w / 2, cy - h / 2, w, h)
        return h

    def label(self, x, y, text, size=22):
        font = ImageFont.truetype(F_BOLD, size * 2)
        tw = self.d.textlength(text, font=font) / 2
        self.d.rectangle([(x - 4) * 2, (y - 16) * 2,
                          (x + tw + 4) * 2, (y + 16) * 2], fill="white")
        self.d.text((x * 2, y * 2), text, font=font, fill="#000000", anchor="lm")

    def freearrow(self, pts, dash=False, head=True, label=None, label_at=0.5):
        self.polyline(pts, dash=dash)
        if head:
            self.arrow_head(pts[-2], pts[-1], 12)
        if label:
            i = min(len(pts) - 2, int((len(pts) - 1) * label_at))
            x1, y1 = pts[i]
            x2, y2 = pts[i + 1]
            self.label((x1 + x2) / 2 + 8, (y1 + y2) / 2 - 18, label)


def fig_main(path):
    c = Flow(1540, 1760)
    c.title("图 1-5  newAOE 总体流程图", y=26)
    c.term("s1", 110, 60, 620, "开始：运行 newAOE.exe")
    c.node("s2", 110, 176, 620,
           "初始化：Qt 应用、Logger、NetworkPlugin、EventFilter；"
           "解析命令行参数（-l/-last、-s/select、--exam、--id、--api）")
    c.node("s3", 110, 350, 620,
           "加载地图（按 MapJudge 与命令行参数决定上次或指定地图），"
           "显示 MainWidget 主菜单（开始游戏 / 选图 / 选项 / 编辑器）")
    c.node("s4", 110, 540, 620,
           "开始对局：创建 Map、Player[2]、Core、GameWidget / SelectWidget，"
           "载入地图文件（*.njust）与资源，启动 UsrAI 与 EnemyAI 两个 AI 线程")
    c.node("s5", 110, 750, 620,
           "每帧定时器触发（TimePerFrame = 40 ms，约 25 帧/秒）", fill="#FFF2CC",
           border="#BF8F00", text_color="#7F4F00")
    c.node("s6", 110, 880, 620,
           "Core::gameUpdate()：更新单位 → 处理鼠标操作与 AI 指令队列 → "
           "推进关系表（Core_List）→ 碰撞与运输判断 → 同步 tagInfo 给 AI → "
           "按 DataPostIntervalFrame 上报状态")
    c.dec("s7", 420, 1130, 420, 170, "游戏是否结束？")
    c.node("s8", 110, 1270, 620,
           "GameWidget::paintEvent() 绘制画面 → 帧号 +1 → 等待下一次定时器",
           fill="#FFF2CC", border="#BF8F00", text_color="#7F4F00")
    c.node("s9", 110, 1440, 620,
           "结束：广播 GameOverBroadCast → 停止 AI 线程（usrAI_onGameOver）→ 退出进程")
    c.node("ai", 830, 700, 610,
           "UsrAI::processData()：AI 独立线程，每帧执行一次", fill="#FCE4D6",
           border="#C55A11", text_color="#833C00")
    c.node("a1", 830, 830, 610,
           "getInfo()：取得 tagInfo（农民 / 军队 / 建筑 / 资源 / 敌军 / 资源量 / ins_ret）")
    c.node("a2", 830, 990, 610,
           "mmap()：按建筑占地与资源占地重建 my_map 占用地图")
    c.node("a3", 830, 1120, 610,
           "record_enemy_contact() / update_walk_ok()：记录敌人接触点、"
           "记下己方走过的格子")
    c.node("a4", 830, 1270, 610,
           "refreshFarmerList() / update_blood_watch()：刷新农民列表、记录各兵血量")
    c.node("a5", 830, 1420, 610,
           "manage()：按阶段调度（见图 1-6）→ CommitInstruction() 提交本帧指令")
    c.d.rounded_rectangle([800 * 2, 640 * 2, 1470 * 2, 1540 * 2],
                          radius=16, outline="#C55A11", width=4)
    c.freearrow([(730, 790), (780, 790), (780, 748), (828, 748)])
    for a, b in (("a1", "a2"), ("a2", "a3"), ("a3", "a4"), ("a4", "a5")):
        c.rel(a, "bottom", b, "top", kind="arrow")
    c.rel("s1", "bottom", "s2", "top", kind="arrow")
    c.rel("s2", "bottom", "s3", "top", kind="arrow")
    c.rel("s3", "bottom", "s4", "top", kind="arrow")
    c.rel("s4", "bottom", "s5", "top", kind="arrow")
    c.rel("s5", "bottom", "s6", "top", kind="arrow")
    c.rel("s6", "bottom", "s7", "top", kind="arrow")
    c.rel("s7", "bottom", "s8", "top", kind="arrow", via=None)
    c.freearrow([(110, 1330), (60, 1330), (60, 780), (108, 780)], label="下一帧")
    c.note(830, 1580, 610,
           "说明：本帧提交的指令由内核在下一帧 Core::manageOrder() 中执行；"
           "AI 与内核通过全局 tagInfo 交换状态，两个线程不直接共享容器。",
           fill="#FFF7E0", border="#BF8F00")
    c.freearrow([(630, 1130), (780, 1130), (780, 1480), (732, 1480)], label="是")
    c.label(452, 1215, "否")
    c.save(path)


def fig_ai(path):
    c = Flow(1780, 1700)
    c.title("图 1-6  AI 阶段调度流程图（UsrAI::manage）", y=26)
    c.term("start", 600, 60, 560, "manage()：每帧被 processData 调用")
    c.dec("stage", 880, 250, 520, 170, "当前所处的文明阶段 now_stage ？")
    c.freearrow([(880, 136), (880, 165)])

    # ---------- 第一阶段 ----------
    c.term("f0", 60, 400, 480, "第一阶段：开局 — 铜器时代")
    c.node("f1", 60, 520, 480,
           "① 优先升级时代（食物 ≥ 800）\n"
           "② 造房屋（上限 5 → 7 座）\n"
           "③ 人口管理：≤9 人 4 浆果 + 4 伐木；≤16 人 6 浆果 + 打猎；"
           ">16 人 6 浆果/农田 + 5 打猎 + 伐木 + 补建造工\n"
           "④ 造农民（总数 ≤ 20）")
    c.node("f2", 60, 830, 480,
           "⑤ 祭司探路 explore()（人口 < 16）或 dodge() 躲箭塔\n"
           "⑥ 谷仓研发箭塔，补第二座箭塔\n"
           "⑦ 造市场 → 兵营 → 靶场，升级木材加工\n"
           "⑧ 造 1 个弓箭手外出探路\n"
           "⑨ defend() 防御敌军")
    c.dec("f3", 300, 1130, 440, 170, "文明阶段已升到铜器时代？")
    c.node("f4", 60, 1290, 480,
           "转入第二阶段（now_stage = STAGE_SECOND）", fill="#E2EFDA",
           border="#548235", text_color="#375623")

    # ---------- 第二阶段 ----------
    c.term("m0", 640, 400, 480, "第二阶段：铜器时代 — 第三波结束")
    c.node("m1", 640, 520, 480,
           "① 按黄金 / 木材存量重新分配农民岗位（浆果、农田、伐木、金矿）\n"
           "② 仓库科技（护甲 / 青铜盾）、市场科技、靶场复合弓、"
           "兵营阔剑兵与后勤\n③ army_prepare() 造兵\n"
           "④ defend() 防御、dodge() 祭司自保")
    c.node("m2", 640, 830, 480,
           "⑤ build_finish() 补建未完成的建筑\n"
           "⑥ resource_stock() 补建谷仓与仓库")
    c.dec("m3", 880, 1130, 460, 170, "detect_wave()：第三波已结束？")
    c.node("m4", 640, 1290, 480,
           "转入第三阶段（now_stage = STAGE_THIRD）", fill="#E2EFDA",
           border="#548235", text_color="#375623")

    # ---------- 第三阶段 ----------
    c.term("t0", 1220, 400, 480, "第三阶段：第三波之后")
    c.node("t1", 1220, 520, 480,
           "① 继续造兵与升级科技（各兵种轮流下单）\n"
           "② 未进入总攻前仍用 defend() 防守")
    c.dec("t2", 1460, 800, 440, 160, "人口 ≥ 50 ？")
    c.node("t3", 1220, 940, 480, "fight = 1：进入总攻阶段", fill="#E2EFDA",
           border="#548235", text_color="#375623")
    c.dec("t4", 1460, 1130, 440, 160, "军队数量 ≥ 16 ？")
    c.node("t5", 1220, 1270, 480,
           "attack()：选队长 → 锁定目标（武器场 > 建筑 > 部队）→ 集结 → "
           "勾引 / 后撤 → A* 粗路径推进 → 拉扯与集火 → "
           "近战扛箭塔 + 祭司转化敌方武器场")
    c.term("t6", 1220, 1500, 480, "胜利：祭司转化敌方武器场")

    c.freearrow([(620, 320), (300, 320), (300, 396)])
    c.freearrow([(880, 320), (880, 396)])
    c.freearrow([(1120, 320), (1460, 320), (1460, 396)])
    c.label(430, 300, "第一阶段")
    c.label(900, 300, "第二阶段")
    c.label(1230, 300, "第三阶段")
    c.rel("f0", "bottom", "f1", "top", kind="arrow")
    c.rel("f1", "bottom", "f2", "top", kind="arrow")
    c.rel("f2", "bottom", "f3", "top", kind="arrow")
    c.rel("f3", "bottom", "f4", "top", kind="arrow", via=None)
    c.freearrow([(60, 1350), (30, 1350), (30, 640), (58, 640)], label="否")
    c.freearrow([(540, 1330), (580, 1330), (580, 430), (638, 430)])
    c.rel("m0", "bottom", "m1", "top", kind="arrow")
    c.rel("m1", "bottom", "m2", "top", kind="arrow")
    c.rel("m2", "bottom", "m3", "top", kind="arrow")
    c.rel("m3", "bottom", "m4", "top", kind="arrow", via=None)
    c.freearrow([(640, 1350), (610, 1350), (610, 640), (638, 640)], label="否")
    c.freearrow([(1120, 1330), (1160, 1330), (1160, 430), (1218, 430)])
    c.rel("t0", "bottom", "t1", "top", kind="arrow")
    c.rel("t1", "bottom", "t2", "top", kind="arrow")
    c.rel("t2", "bottom", "t3", "top", kind="arrow", via=None)
    c.rel("t3", "bottom", "t4", "top", kind="arrow", via=None)
    c.rel("t4", "bottom", "t5", "top", kind="arrow", via=None)
    c.rel("t5", "bottom", "t6", "top", kind="arrow")
    c.freearrow([(1220, 1010), (1190, 1010), (1190, 620), (1218, 620)], label="否")
    c.freearrow([(1220, 1200), (1190, 1200), (1190, 620), (1218, 620)])
    c.label(1180, 1150, "否")
    c.note(60, 1470, 1080,
           "说明：三个阶段的切换条件是“文明时代”与“波次 / 人口 / 军队数量”，"
           "全部由 manage() 每帧判断；进攻与防御不是互斥的 —— 未开战时用 defend() 守家，"
           "进入总攻后由 attack() 接替军队指挥，祭司仍走 priest_guard() 的自保与转化逻辑。")
    c.save(path)


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    fig_main(os.path.join(here, "flow_main.png"))
    fig_ai(os.path.join(here, "flow_ai.png"))
