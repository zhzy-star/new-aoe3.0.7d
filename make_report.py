# -*- coding: utf-8 -*-
"""用模板生成《C++课程设计报告》填写版 docx。"""
import os
import subprocess

from docx import Document
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Pt, RGBColor, Cm
from algo_content import ALGO_SHORT

TPL = r"C:\Users\zh\Desktop\C++课程设计报告模板.docx"
OUT = os.path.join(os.getcwd(), "C++课程设计报告-填写版.docx")
WARN = RGBColor(0xC0, 0x00, 0x00)

doc = Document(TPL)


# ---------------------------------------------------------------- 基础工具
def style_run(run, size=12, bold=False, cn="宋体", en="Times New Roman", color=None):
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.name = en
    if color is not None:
        run.font.color.rgb = color
    rPr = run._element.get_or_add_rPr()
    rFonts = rPr.find(qn("w:rFonts"))
    if rFonts is None:
        rFonts = OxmlElement("w:rFonts")
        rPr.insert(0, rFonts)
    rFonts.set(qn("w:ascii"), en)
    rFonts.set(qn("w:hAnsi"), en)
    rFonts.set(qn("w:eastAsia"), cn)
    rFonts.set(qn("w:cs"), en)


def clear_runs(par):
    for r in list(par.runs):
        r._element.getparent().remove(r._element)


def make_par(text, size=12, bold=False, indent=True, spacing=1.5,
             mono=False, align=None, color=None, left_indent=0.0):
    p = doc.add_paragraph()
    pf = p.paragraph_format
    pf.line_spacing = spacing
    pf.space_before = Pt(0)
    pf.space_after = Pt(0)
    if indent:
        pf.first_line_indent = Pt(size * 2)
    if left_indent:
        pf.left_indent = Pt(left_indent)
    if align is not None:
        p.alignment = align
    run = p.add_run(text)
    if mono:
        style_run(run, size=size, bold=bold, en="Consolas", color=color)
    else:
        style_run(run, size=size, bold=bold, color=color)
    return p


def anchor_par(par):
    return par


def insert_after(anchor, par):
    anchor._p.addnext(par._p)
    return par


def insert_table_after(anchor, table):
    anchor._p.addnext(table._tbl)
    return table


def three_line_borders(table, header_rows=1):
    def insert_ordered(parent, elem, after_tags):
        """按 OOXML schema 顺序插入：放在第一个 after_tags 子元素之前。"""
        for child in parent.iterchildren():
            if child.tag.split("}")[1] in after_tags:
                child.addprevious(elem)
                return
        parent.append(elem)

    tblPr = table._tbl.tblPr
    borders = OxmlElement("w:tblBorders")
    spec = [("top", 12, "single"), ("bottom", 12, "single"),
            ("left", 0, "none"), ("right", 0, "none"),
            ("insideH", 0, "none"), ("insideV", 0, "none")]
    for tag, sz, val in spec:
        e = OxmlElement("w:" + tag)
        e.set(qn("w:val"), val)
        e.set(qn("w:sz"), str(sz))
        e.set(qn("w:space"), "0")
        e.set(qn("w:color"), "000000")
        borders.append(e)
    insert_ordered(tblPr, borders,
                   {"shd", "tblLayout", "tblCellMar", "tblLook",
                    "tblCaption", "tblDescription"})
    for cell in table.rows[header_rows - 1].cells:
        tcPr = cell._tc.get_or_add_tcPr()
        tcB = OxmlElement("w:tcBorders")
        b = OxmlElement("w:bottom")
        b.set(qn("w:val"), "single")
        b.set(qn("w:sz"), "6")
        b.set(qn("w:space"), "0")
        b.set(qn("w:color"), "000000")
        tcB.append(b)
        insert_ordered(tcPr, tcB,
                       {"shd", "noWrap", "tcMar", "textDirection",
                        "tcFitText", "vAlign", "hideMark"})


def make_table(data, header_rows=1, size=10.5):
    rows = len(data)
    cols = len(data[0])
    t = doc.add_table(rows=rows, cols=cols)
    t.autofit = True
    for i, row in enumerate(data):
        for j, text in enumerate(row):
            cell = t.cell(i, j)
            cell.text = ""
            p = cell.paragraphs[0]
            p.paragraph_format.line_spacing = 1.0
            p.paragraph_format.space_before = Pt(1)
            p.paragraph_format.space_after = Pt(1)
            run = p.add_run(str(text))
            style_run(run, size=size, bold=(i < header_rows))
    three_line_borders(t, header_rows)
    return t


def fill(anchor, blocks, style_reset=True):
    """把 blocks 内容写到 anchor 段落（第一块替换原文，其余依次插在后面）。"""
    if style_reset:
        anchor.style = doc.styles["Normal"]
    cur = anchor
    first = True
    for kind, payload in blocks:
        if kind == "p":
            if first:
                clear_runs(cur)
                run = cur.add_run(payload)
                style_run(run, size=12)
                pf = cur.paragraph_format
                pf.line_spacing = 1.5
                pf.space_before = Pt(0)
                pf.space_after = Pt(0)
                pf.first_line_indent = Pt(24)
                cur = cur
            else:
                cur = insert_after(cur, make_par(payload))
        elif kind == "warn":
            cur = insert_after(cur, make_par(payload, color=WARN))
        elif kind == "sp":
            cur = insert_after(cur, make_par(payload, bold=True, indent=False))
        elif kind == "li":
            cur = insert_after(cur, make_par(payload, indent=False, left_indent=24))
        elif kind == "cap":
            cur = insert_after(cur, make_par(payload, size=10.5, indent=False,
                                              align=WD_ALIGN_PARAGRAPH.CENTER,
                                              color=WARN))
        elif kind == "code":
            cur = insert_after(cur, make_par(payload, size=10.5, indent=False,
                                             spacing=1.0, mono=True))
        elif kind == "tbl":
            tb = make_table(payload)
            insert_table_after(cur, tb)
            after = make_par("", indent=False)
            tb._tbl.addnext(after._p)
            cur = after
        elif kind == "fig":
            fig_name, fig_caption = payload
            fig_path = os.path.join(os.getcwd(), fig_name)
            if os.path.exists(fig_path):
                img_par = doc.add_paragraph()
                img_par.alignment = WD_ALIGN_PARAGRAPH.CENTER
                img_par.paragraph_format.line_spacing = 1.0
                img_par.paragraph_format.space_before = Pt(6)
                img_par.paragraph_format.space_after = Pt(0)
                img_par.add_run().add_picture(fig_path, width=Cm(11.5))
                insert_after(cur, img_par)
                cur = img_par
                cap_par = make_par(fig_caption, size=10.5, indent=False,
                                   spacing=1.0, align=WD_ALIGN_PARAGRAPH.CENTER)
                insert_after(cur, cap_par)
                cur = cap_par
            else:
                print("缺少图片:", fig_name)
        first = False
    return cur


def fill_with_table(anchor, blocks):
    """与 fill 相同，但支持表格块（表格插在当前段之后，后续段落追加在表格后）。"""
    anchor.style = doc.styles["Normal"]
    cur = anchor
    first = True
    for kind, payload in blocks:
        if kind == "p":
            if first:
                clear_runs(cur)
                run = cur.add_run(payload)
                style_run(run, size=12)
                pf = cur.paragraph_format
                pf.line_spacing = 1.5
                pf.space_before = Pt(0)
                pf.space_after = Pt(0)
                pf.first_line_indent = Pt(24)
            else:
                cur = insert_after(cur, make_par(payload))
        elif kind == "warn":
            cur = insert_after(cur, make_par(payload, color=WARN))
        elif kind == "sp":
            cur = insert_after(cur, make_par(payload, bold=True, indent=False))
        elif kind == "li":
            cur = insert_after(cur, make_par(payload, indent=False, left_indent=24))
        elif kind == "cap":
            cur = insert_after(cur, make_par(payload, size=10.5, indent=False,
                                             align=WD_ALIGN_PARAGRAPH.CENTER,
                                             color=WARN))
        elif kind == "code":
            cur = insert_after(cur, make_par(payload, size=10.5, indent=False,
                                             spacing=1.0, mono=True))
        elif kind == "tbl":
            tb = make_table(payload)
            insert_table_after(cur, tb)
            after = make_par("", indent=False)
            tb._tbl.addnext(after._p)
            cur = after
        elif kind == "fig":
            fig_name, fig_caption = payload
            fig_path = os.path.join(os.getcwd(), fig_name)
            if os.path.exists(fig_path):
                img_par = doc.add_paragraph()
                img_par.alignment = WD_ALIGN_PARAGRAPH.CENTER
                img_par.paragraph_format.line_spacing = 1.0
                img_par.paragraph_format.space_before = Pt(6)
                img_par.paragraph_format.space_after = Pt(0)
                img_par.add_run().add_picture(fig_path, width=Cm(11.5))
                insert_after(cur, img_par)
                cur = img_par
                cap_par = make_par(fig_caption, size=10.5, indent=False,
                                   spacing=1.0, align=WD_ALIGN_PARAGRAPH.CENTER)
                insert_after(cur, cap_par)
                cur = cap_par
            else:
                print("缺少图片:", fig_name)
        first = False
    return cur


def add_figures(cursor, figures, width_cm=15.0):
    """在 cursor 段落之后依次插入 图片 + 图名（图名在图下方，五号宋体居中）。"""
    clear_runs(cursor)
    for fig_name, fig_caption in figures:
        fig_path = os.path.join(os.getcwd(), fig_name)
        if not os.path.exists(fig_path):
            print("缺少图片:", fig_name)
            continue
        img_par = doc.add_paragraph()
        img_par.alignment = WD_ALIGN_PARAGRAPH.CENTER
        img_par.paragraph_format.line_spacing = 1.0
        img_par.paragraph_format.space_before = Pt(6)
        img_par.paragraph_format.space_after = Pt(0)
        img_par.add_run().add_picture(fig_path, width=Cm(width_cm))
        insert_after(cursor, img_par)
        cursor = img_par
        cap_par = make_par(fig_caption, size=10.5, indent=False,
                           spacing=1.0, align=WD_ALIGN_PARAGRAPH.CENTER)
        insert_after(cursor, cap_par)
        cursor = cap_par
    return cursor


# ---------------------------------------------------------------- 定位锚点
P = doc.paragraphs
COVER_TIME = P[15]
A_11, A_12 = P[32], P[34]
A_CLASS, A_FLOW = P[37], P[40]
A_ALGO, A_AI = P[42], P[44]
A_PLAT, A_VER, A_SUM = P[47], P[50], P[52]

# 封面：起止时间按 git 首次/末次提交推断，可自行修改
clear_runs(COVER_TIME)
r1 = COVER_TIME.add_run("起止时间")
style_run(r1, size=16, bold=True, cn="仿宋_GB2312")
r2 = COVER_TIME.add_run("   2026.9.22 - 2026.10.7")
style_run(r2, size=16, bold=True, cn="仿宋_GB2312")
r2.font.underline = True

# ---------------------------------------------------------------- 1.1
fill(A_11, [
    ("p", "本课题在课程提供的《帝国时代》风格即时战略游戏内核（newAOE，版本 v3.0.7h，Qt 5.9.2 + C++14）之上编写玩家方 AI 程序（UsrAI.cpp），"
          "使 AI 能够在 100×100 的地图上，从“1 座市镇中心、4 个农民、200 木材”的初始局面出发，独立完成采集资源、建造建筑、升级时代与科技、训练军队、"
          "防守敌军三波进攻，并在后期集结军队主动进攻、用祭司转化敌方攻城武器场取得胜利的完整对局。"),
    ("p", "课题要解决的核心问题有三个。一是经济效率问题：农民总数被限制在 20 个左右，必须把有限的农民合理分配到浆果、树木、石头、黄金、羚羊和农田上，"
          "保证升级和造兵所需的食物、木材、黄金不断档，且尽量避免农民挤撞、罚站。二是生存问题：敌军按帧数在第 1/2/3 波（约 6000/13500/21000 帧）发动进攻，"
          "我方在前期兵力不足，只能依靠箭塔和祭司防守，因此必须保护好祭司这一唯一的胜利手段。三是进攻问题：敌方基地有三十余个守军和 5 座箭塔，实力强于玩家，"
          "只能先集结、再用拉扯和勾引把敌人引出营地逐个消耗，最后才能推进拆塔、转化武器场。"),
    ("p", "本 AI 实现的主要功能如下："),
    ("li", "（1）农民采集与建造：浆果采集 collect_fruit、伐木 cut_tree、采石 dig_stone、采金 dig_gold、狩猎 hunt_gazelle、造田与农田管理 farm，"
           "以及房屋、仓库、谷仓、市场、兵营、靶场、马厩、箭塔、学院等建筑的选址与建造 build。"),
    ("li", "（2）农民调度与人口管理：用 idleFarmer、collectFarmer、huntFarmer、cutFarmer、stoneFarmer、goldFarmer、buildFarmer 七个列表管理农民岗位，"
           "每帧刷新对齐（refreshFarmerList），按阶段动态调整各岗位人数，保证至少留 1 个专职建造工（keep_builder），农民总数控制在 20 个左右。"),
    ("li", "（3）时代升级与科技研发：石器→工具→铜器→铁器的时代演进；仓库的工具使用与金属加工、步兵/弓兵/骑兵护甲与鳞甲、青铜盾；"
           "市场的木材加工、金矿开采、工艺、车轮、犁；靶场的复合弓；兵营的阔剑兵与后勤。"),
    ("li", "（4）造兵与人口控制：按阶段给出兵种配额（复合弓兵、骑兵、阔剑兵、战车弓箭手、四马战车、方阵兵各 4 个），第三阶段改为各兵种轮流下单，"
           "避免同帧多条指令被内核按 self 去重、只剩最后一条的问题；后期补充投石车。"),
    ("li", "（5）祭司 AI：开局用 8 个巡逻点和资源群顶点遍历进行探路；中期躲到箭塔后面；防守时按优先级转化敌方单位（投石车最优先）；"
           "进攻时跟随大部队、遇险自保，最终转化敌方攻城武器场取得胜利。"),
    ("li", "（6）防御 AI：箭塔按“打祭司的敌人 > 射程内最近敌人 > 投石车”索敌；军队只反击进入市镇中心一定范围内的敌人，并按“保护祭司”的优先级选目标；"
           "没有敌人可打时围绕祭司待命，弓兵则外出探路。"),
    ("li", "（7）进攻 AI：集结（集结点 + 集结区落点分配）→ 勾引/后撤 → 开环推进 → A* 粗路径移动 → 拉扯突击 → 集火与投石车定点打击 → 祭司转化武器场获胜。"),
    ("p", "课题使用的辅助工具：Qt 5.9.2 与 Qt Creator / Cursor 编辑器；qmake + mingw32-make 构建；Git 做过程性版本管理；Logger、ai.DebugText、GameLog.log 做日志调试；"
          "课程提供的《AI 接口使用指南》《游戏编程玩法》《快速升级和取得胜利 2026》作为接口与策略参考；AI 编程助手用于部分代码生成（见 1.5）；"
          "帝国作业平台用于提交与评测（见 1.6）。"),
])

# ---------------------------------------------------------------- 1.2
fill(A_12, [
    ("p", "操作系统：Windows 10 / 11（64 位）。"),
    ("p", "开发环境：Qt 5.9.2（mingw53_32 版本），MinGW 5.3.0 32 位编译器；使用 Qt 的 core、gui、widgets、multimedia 模块，"
          "工程文件为 newAOE.pro，配置 CONFIG += c++14。"),
    ("p", "编程语言：C++（C++14 标准），使用 Qt 信号槽与 QThread 多线程（AI 在独立线程中运行，通过全局结构体与主线程交换信息）。"),
    ("p", "构建方式：命令行 qmake newAOE.pro 与 mingw32-make（也可在 Qt Creator 或 Cursor / VS Code 的构建任务中完成），"
          "生成并运行 debug/newAOE.exe 或 release/newAOE.exe。"),
    ("p", "运行与调试环境：程序支持 -l/-last、-s/-select、--exam、--indices、--id、--api 等命令行参数；运行参数集中在 config.json（本工程共 485 项），"
          "包括窗口尺寸、地图规模（MAP_L = MAP_U = 100）、块边长 BLOCKSIDELENGTH = 35.777 像素、每帧时长 TimePerFrame = 40 ms（约 25 帧/秒）、"
          "初始资源、考试模式开关 IsExamining、状态上报地址 GameServerAddr、上报间隔 DataPostIntervalFrame 等，游戏启动时读取，"
          "因此调参不需要重新编译。调试时用 Logger 把 qDebug 输出重定向到日志文件，在 AI 中用 ai.DebugText 打印阶段切换、波次判断、锁定目标、"
          "卡住诊断等信息，便于定位问题。"),
    ("p", "提交与评测平台：帝国作业平台（游戏内按 DataPostIntervalFrame 定时向 GameServerAddr 上报对局状态，考试/评测模式由 IsExamining 与命令行参数控制）。"),
])

# ---------------------------------------------------------------- 1.3.1 类图
class_tail = fill_with_table(A_CLASS, [
    ("p", "程序采用“Qt Widgets 界面 + 游戏内核 + 单位/资源系统 + 玩家与 AI”的分层设计。主要类的继承与包含关系是："
          "Coordinate 是所有“能放在地图上的对象”的抽象基类；MoveObject 继承 Coordinate，再派生出 Human、Animal、Missile；"
          "Human 又派生出 Farmer（农民）和 Army（军队）；Building 继承 Coordinate 与 BloodHaver，Building_Resource 再继承 Building 和 Resource；"
          "Resource 派生出 StaticRes 和 Building_Resource；Block 继承 Coordinate 表示地图格子。"
          "Map 由 100×100 个 Block 组成；Core 持有 Map、Player 数组和关系表 Core_List，Player 持有建筑/人口/导弹列表与科技树 Development；"
          "AI 继承 QThread，派生出 UsrAI（我方）和 EnemyAI（敌方）；界面部分的 MainWidget 持有 Map、Core、GameWidget、SelectWidget 等。"
          "主要类及其职责见下表，完整类图见图 1-1 ～ 图 1-4。"),
    ("tbl", [
        ["类名", "基类 / 关系", "主要职责"],
        ["Coordinate", "基类", "所有地图对象的抽象基类，定义 getSort、nextframe、getVision、setAction 等虚函数"],
        ["MoveObject", "继承 Coordinate", "可移动对象基类：速度、角度、路径栈、移动/站立/攻击状态、碰撞检测"],
        ["BloodHaver", "被 Human/Building/Animal 多继承", "血量、攻击力、防御力、攻击类型、冷却与受击记录"],
        ["Human", "继承 MoveObject、BloodHaver", "人类单位基类，与科技树 Development 绑定计算最终属性"],
        ["Farmer / Army", "继承 Human", "农民（采集、建造）与军队（各兵种战斗、寻路）"],
        ["Animal", "继承 MoveObject、Resource、BloodHaver", "野生动物（羚羊、大象、狮子），可被猎杀后作为肉资源"],
        ["Building", "继承 Coordinate、BloodHaver", "建筑基类：类型、时代、建造进度、训练与升级、箭塔防御"],
        ["Building_Resource", "继承 Building、Resource", "仓库、谷仓等可存放/产出资源的建筑"],
        ["Resource / StaticRes", "基类 / 继承 Resource", "资源抽象（木、肉、石、金）与地图上的固定资源点"],
        ["Block / Map", "继承 Coordinate / 持有 Block 网格", "地图格子（地形、高度）与整张地图数据、寻路障碍图和视野"],
        ["Core", "持有 Map、Player[]、Core_List", "游戏核心：每帧 gameUpdate、指令与关系推进、碰撞与运输、状态同步与上报"],
        ["Core_List", "被 Core 持有", "关系表：对象→当前行动目标/阶段，addRelation、suspendRelation、寻路辅助"],
        ["Core_CondiFunc", "被 Core_List 持有", "条件判断与寻路数据结构（pathNode、treeNode）、可达性判断"],
        ["Player", "持有建筑/人口/导弹列表、Development", "玩家数据：资源增减、单位增删、科技树、开战提示"],
        ["Development", "被 Human/Building 引用", "科技树与时代：各科技等级、属性加成与采集效率倍率"],
        ["AI / UsrAI / EnemyAI", "AI 继承 QThread", "AI 线程基类（HumanMove、HumanAction、HumanBuild、BuildingAction 等封装接口）"
                                      "与我方、敌方 AI 的 processData 实现"],
        ["EventFilter / AreaSelected", "EventFilter 持有 EventFilterBase 列表", "全局鼠标键盘事件分发；区域选择基类派生出矩形、圆形、线段区域"],
        ["MainWidget / GameWidget / SelectWidget / ActWidget", "Qt Widgets 窗口与控件", "主菜单与对局窗口、绘制与交互、操作面板与按钮"],
        ["Logger / NetworkPlugin / soudplaythread", "Qt QObject / QThread", "日志、网络上报、音效播放等辅助功能"],
    ]),
    ("cap", "【此处插入 1.3.1 类图：建议按上表用 StarUML、draw.io 或 IDE 插件绘制后截图粘贴】"),
])

# 插入四张类图（图 1-1 ～ 图 1-4），图名在图下方
FIGURES = [
    ("class_core.png", "图 1-1  newAOE 类图（一）：界面层与核心层"),
    ("class_units.png", "图 1-2  newAOE 类图（二）：人、动物与投射物"),
    ("class_build.png", "图 1-3  newAOE 类图（三）：建筑与资源"),
    ("class_ai.png", "图 1-4  newAOE 类图（四）：AI 与辅助模块"),
]
add_figures(class_tail, FIGURES)     # 占位文字换成真实类图

# ---------------------------------------------------------------- 1.3.2 总体流程图
flow_tail = fill(A_FLOW, [
    ("p", "程序总体思路如下（完整流程图见图 1-5 与图 1-6）："),
    ("li", "① 启动：main.cpp 初始化 Qt 应用、Logger、NetworkPlugin、EventFilter，解析命令行参数，按 MapJudge 决定加载的地图，显示 MainWidget 主菜单。"),
    ("li", "② 进入对局：MainWidget 创建 Map、两个 Player、Core、SelectWidget / GameWidget，载入地图文件（*.njust）和资源，启动 UsrAI 与 EnemyAI 两个 AI 线程。"),
    ("li", "③ 每帧循环：定时器触发一次 → Core::gameUpdate() 推进逻辑（更新单位、处理鼠标操作与 AI 指令队列、推进关系表、碰撞与运输判断、"
          "同步 tagInfo 给 AI、按间隔上报状态）→ GameWidget::paintEvent 绘制画面 → 帧号 +1。"),
    ("li", "④ 我方 AI（UsrAI::processData，每帧一次）：getInfo() 取当前对局状态 → mmap() 重建“建筑/资源/单位”占用地图 → 记录敌方接触点、己方走过的格子 → "
          "刷新农民列表、记录各兵血量 → manage() 按阶段调度 → CommitInstruction() 把本帧指令提交给内核。"),
    ("li", "⑤ manage() 的阶段流程："),
    ("li", "　　第一阶段（开局—铜器时代）：优先升级时代 → 造房屋 → 人口管理（4 浆果 + 4 伐木 → 6 浆果 + 打猎 + 3 伐木）→ 造农民（上限 20）→ "
           "祭司探路（人口 < 16 时 explore()，否则 dodge() 躲箭塔）→ 谷仓研发箭塔并补第二座箭塔 → 建市场、兵营、靶场 → 升级木材加工 → 造 1 个弓箭手探路 → defend() 防御。"),
    ("li", "　　第二阶段（铜器时代—第三波结束）：农民岗位按黄金/木材存量再分配 → 仓库与市场、靶场、兵营科技研发 → army_prepare() 造兵 → defend() 防御 → "
           "dodge() 祭司自保 → detect_wave() 用“帧数 + 视野接敌证据”判断第三波是否结束，结束则转第三阶段。"),
    ("li", "　　第三阶段（第三波之后）：继续造兵与升级科技 → 人口 ≥ 50 时置 fight = 1 进入总攻 → attack() 集结与进攻；未进入总攻前仍用 defend() 防守。"),
    ("li", "⑥ 结束：祭司转化敌方攻城武器场 → MainWidget 判定胜利并通过 GameOverBroadCast 广播 → UsrAI 收到广播后停止 AI 线程（usrAI_onGameOver），进程退出。"),
    ("cap", "【此处插入 1.3.2 总体流程图】"),
])
add_figures(flow_tail, [
    ("flow_main.png", "图 1-5  newAOE 总体流程图"),
    ("flow_ai.png", "图 1-6  AI 阶段调度流程图（UsrAI::manage）"),
])

# ---------------------------------------------------------------- 1.4 算法详细设计
fill_with_table(A_ALGO, ALGO_SHORT)

print("1.4 done")

# ---------------------------------------------------------------- 1.5 AI 交互记录
AI_BLOCKS = [
    ("p", "本课题使用 AI 编程助手辅助开发。使用的工具、AI 参与范围与交互方式如下，具体记录见各表。"),
    ("sp", "1.5.1 使用的 AI 工具与 AI 率"),
    ("tbl", [
        ["工具类型", "具体工具", "使用方式", "备注"],
        ["代码编辑器 + AI 插件", "Cursor（工程内附《CURSOR_QT_开发指南.md》与 newAOE.code-workspace）",
         "在编辑器内用对话/Agent 模式提交算法描述式提示词，生成或修改代码片段，随后人工审查、编译、运行验证",
         "主要交互方式；对话截图见附件"],
        ["终端 AI 编程助手（CLI/Agent）", "【待填：如 Codex CLI / Claude Code 等，若未使用可写“未使用”】",
         "【待填：用于生成/重构代码或解释代码的命令与提示文件】", "【待填】"],
        ["AI 网站 / 网页对话", "【待填：如 ChatGPT、DeepSeek、通义等，若未使用可写“未使用”】",
         "【待填：用于查阅 API、讨论算法、排查编译错误】", "【待填】"],
    ]),
    ("p", "AI 率估算：本人独立完成 1.4 中的第 1～6 项（农民采集/建造、find_land、hunt_gazelle、祭司探路、defend、A* 寻路），"
          "这部分代码与结构由本人设计编写；第 7 项进攻模块及其配套函数由 AI 生成，本人负责提示词、联调与参数修改。"
          "UsrAI.cpp 共约 4966 行，其中进攻相关代码（attack 及其配套的移动、集结、拉扯、扛塔、转化等函数）约 1600～2000 行，"
          "按行数粗算约占 32%～41%。【待填：请按本人实际记录确认最终 AI 率百分比为 ____%，"
          "若使用 CLI 助手还需说明提示文件（AGENTS.md / REQUIREMENT.md 等）】"),
    ("sp", "1.5.2 提示词与代码段落的对应关系"),
    ("p", "本人给 AI 的提示词采用“算法描述”结构，即先说明模块要解决的问题、输入输出、状态与优先级，再明确要求“不要崩溃、不要死循环、"
          "参数集中定义成常量”，这与课程文档《快速升级和取得胜利 2026》中“交代要尽可能详细，最好写成算法描述的结构”的要求一致。"
          "提示词与生成的代码段落对应关系如下表。"),
    ("tbl", [
        ["代码段落（文件:行）", "对应提示词要点", "关系说明"],
        ["attack() 进攻状态机（UsrAI.cpp:3866 起）",
         "描述五个状态（找敌情/集结/推进/后撤/交战）、进入条件、超时兜底；要求状态只前进不回退、不得死循环",
         "AI 按状态机描述生成骨架，本人核对状态转移并调整触发条件"],
        ["集结与集结区（choose_rally_point:1637、advance_rally_point:1698、rally_positions:1735、unit_goal:1196）",
         "说明“集结点 = 敌方目标向我方退 28 格”“内核附近站满人视为不可达，需要 3×3～5×5 逐格分配落点”“到位比例 0.6 判定集结完成”",
         "AI 生成落点分配与前移逻辑，本人调参并修正队长被误计入集结人数的问题"],
        ["勾引与后撤（run_skirmisher:2191、choose_retreat_point:1490）",
         "描述“派 1～2 个最近的兵后退 2 格诱敌，其余继续进攻”“突击者来回拉扯的四个步骤”",
         "AI 生成实现，本人在实战中发现全队后撤会丢掉进攻节奏，改为轻量勾引"],
        ["A* 与集结移动（astar_plan_path:1916、astar_gather_move:2024）",
         "说明“粗格 A*、8 方向 × 步长 6/9/12、代价含穿障碍惩罚、静态表 + stamp 清空、分帧规划、失败退回直连”",
         "该部分由本人设计算法后交由 AI 辅助实现与改写，本人验证路径效果"],
        ["扛塔与祭司转化（tank_enemy_towers_for_priest:2906、priest_priority_convert:2467、yard_convert_ready:2896）",
         "说明“每座威胁箭塔派 3 个近战贴塔扛伤”“祭司优先级：武器场 > 投石车 > 敌方祭司 > 远程 > 距离近”“有超时兜底”",
         "AI 生成优先级评分与扛塔分配，本人确认胜利条件与超时保护"],
    ]),
    ("sp", "1.5.3 AI 生成代码的验证与修改"),
    ("p", "AI 生成的代码不能直接使用，本人的验证和修改流程是：① 读懂每一段生成代码，确认与算法描述一致，"
          "特别是循环退出条件、数组下标和指针有效性；② 编译通过后先在低倍速对局中观察日志（ai.DebugText 的阶段、波次、"
          "锁定目标、卡住诊断信息）；③ 出现农民罚站、集结卡住、单位绕远等问题时，定位到具体函数后再向 AI 描述现象与本轮已尝试的修改，"
          "让其在原结构上改，而不是推倒重写；④ 每完成一次有效修改就 Git 提交一次，保留可回退的过程版本；"
          "⑤ 最终以“能否在平台上通过三波防守并转化武器场”作为验收标准。"),
    ("warn", "【待填：请补充 1～2 组真实的人机对话截图（提示词 + 生成的代码 + 你的修改）作为 1.5 的证明材料；"
             "若使用 CLI 助手，请一并提供 AGENTS.md / REQUIREMENT.md 等提示文件截图或内容摘录】"),
]
fill_with_table(A_AI, AI_BLOCKS)

# ---------------------------------------------------------------- 1.6 平台提交记录
PLAT = [
    ("p", "本课题在帝国作业平台上按版本迭代提交，提交内容大致分为“开局经济与探路”“三波防御”“科技与造兵”“集结与进攻”四个阶段，"
          "每次提交后用平台对局结果（是否通过、多少帧完成、是否胜利）作为改进依据。"),
    ("p", "提交记录按下表整理（截图见附件）。括号内为提交说明与当时的对局表现，供参考："),
    ("tbl", [
        ["序号", "提交时间", "提交版本 / 主要内容", "平台对局结果（帧数 / 胜负）", "截图"],
        ["1", "【待填】", "开局经济：农民采集与建造、祭司探路", "【待填】", "【待填】"],
        ["2", "【待填】", "三波防御：箭塔索敌、军队优先级、祭司自保", "【待填】", "【待填】"],
        ["3", "【待填】", "科技与造兵、人口管理", "【待填】", "【待填】"],
        ["4", "【待填】", "集结与进攻、祭司转化武器场", "【待填】", "【待填】"],
    ]),
    ("warn", "【待填：请在帝国作业平台复制提交记录（提交时间、版本号、提交说明、对局结果）填入上表，并插入平台提交记录截图；"
             "平台上报地址与间隔由 config.json 的 GameServerAddr、DataPostIntervalFrame、IsExamining 控制】"),
]
fill_with_table(A_PLAT, PLAT)

# ---------------------------------------------------------------- 1.7 版本记录
try:
    log = subprocess.run(
        ["git", "log", "--reverse", "--pretty=format:%h|%ad|%s", "--date=format:%Y-%m-%d %H:%M"],
        capture_output=True, text=True, encoding="utf-8", check=True).stdout.strip().splitlines()
except Exception as exc:  # pragma: no cover
    log = []
    print("git log 读取失败:", exc)

first_day = log[0].split("|")[1][:10] if log else "2026-09-22"
last_day = log[-1].split("|")[1][:10] if log else "2026-10-08"

VER = [
    ("p", "本课题使用 Git 做过程性版本管理，仓库中共有 %d 次提交，时间从 %s 到 %s。"
          "每次修改独立提交，出问题时可以回退到上一个可用版本，这是本课题后期能持续调参、"
          "把 AI 从“能跑起来”推到“能打赢”的重要原因。" % (len(log), first_day, last_day)),
    ("p", "按开发顺序可以把这些提交分成四段：① %s ~ 09-24 开局经济与祭司探路（“ok 第一阶段”“第一阶段顺利通过”）；"
          "② 09-29 ~ 10-03 人口管理与三波防御（“三轮防守通过”）；③ 10-05 ~ 10-07 集结与进攻"
          "（A* 寻路、集结区、勾引与拉扯）；④ 10-07 夜间 ~ 10-08 凌晨 进攻细节的连续调参"
          "（集结线改两段式、勾引方式反复调整、祭司后排站位、投石车与远程单位统一）。" % first_day),
    ("sp", "1.7.1 提交记录（git log）"),
    ("tbl", [["序号", "提交号", "时间", "提交说明"]] +
            [[str(i + 1), h, d, m] for i, (h, d, m) in enumerate(
                [ln.split("|", 2) for ln in log])]),
    ("p", "几个关键节点：① “祭司大人寻路完成”（2026-09-24）——祭司探路与寻路打通；"
          "② “第一阶段顺利通过”“三轮防守通过”（2026-09-24、2026-10-03）——经济与三波防御稳定；"
          "③ “A*无敌”（2026-10-07 20:13）——用粗格 A* 替换直连移动，集结不再卡住；"
          "④ “只剩敌建筑时单独走猛推拆家分支”“集结区前进改用 army_massed（不含队长）”“勾引改轻量版”"
          "“建筑推进更激进”（2026-10-07 21:22 ~ 22:10）——进攻阶段连续调参，从“打不进去”推进到能摸到敌方武器场；"
          "⑤ “用引擎 Project 精确判断箭塔在打谁”“投石车与远程单位统一”“第三阶段祭司只待在整个队伍的后排”"
          "（2026-10-08 00:03 / 01:25 / 02:21）——把祭司与投石车统一进队形、集结和推进逻辑，减少无谓掉血。"),
    ("sp", "1.7.2 报告文档的版本"),
    ("p", "报告本身也改了几轮：第一版按模板填入 1.1 ~ 1.7 与心得体会；第二版补充 4 张类图（图 1-1 ~ 图 1-4）；"
          "第三版补充总体流程图与 AI 阶段调度流程图（图 1-5、图 1-6）；第四版按“只讲功能与逻辑、不贴代码”的要求"
          "精简了 1.4 节，并为 7 个算法各配一张流程图（图 1-7 ~ 图 1-13）。"),
    ("warn", "【待填：① 若已推送到 Gitee 或开放原子平台，请补充仓库网址与页面截图——当前本地 Git 仓库还没有配置远程地址"
             "（git remote 为空），需要先 push 再填写；② 当前工作区还有 1 个文件未提交（UsrAI.cpp），"
             "建议先 commit 再截图归档】"),
]
fill_with_table(A_VER, VER)

# ---------------------------------------------------------------- 2 心得体会
SUM = [
    ("p", "这次课程设计让我第一次完整地经历了一个“从能跑起来到能打赢”的 AI 开发过程。刚拿到工程时，我以为把游戏提供的封装函数拼起来就行，"
          "真正做起来才发现难点不在“会不会调用接口”，而在“怎么把有限的资源和人安排在正确的时间做正确的事”。"),
    ("p", "开局阶段最典型的问题是农民管理。最初我只写了“有空闲农民就去采浆果”，结果浆果采完以后一堆人站在原地罚站，"
          "打猎的农民又因为目标羚羊被别人打死而反复重选目标，效率极低。后来参考课程文档的提示，把农民按岗位分成七个列表，"
          "每帧用 SN 与内核数据对齐，新出厂的农民自动进空闲池，各采集函数只负责“调整人数 + 给空闲的人派最近的目标”，"
          "并限制资源搜索半径、优先挑没人采的资源点，罚站和挤撞的问题才基本解决。这让我理解了“数据结构决定了代码能不能写清楚”这句话："
          "如果没有这套列表管理，后面的补人、换岗、狩猎结束转采集都会变成一团乱麻。"),
    ("p", "整个过程中最折磨人的是卡住和越界问题。提交记录里连续几条“有个越界抓不到”“想跳楼”就是当时的真实状态："
          "农民抱着资源不动、军队集结时有人站着发呆、祭司撞进树林出不来。排查之后发现根因是“AI 不知道地图上哪里能站”，"
          "于是用 my_map 把建筑、资源、单位的占用每帧重建一次，所有落点都先过一遍合法性校验，"
          "给“等不到目标、走不到位置”的地方全部加上超时和重试，再用卡住诊断把原地不动的单位打印出来逐个定位。"
          "后来引入粗格 A* 寻路（提交说明写的“A*无敌”），部队终于能自己绕开河流和建筑走到集结点，"
          "那一刻确实很有成就感。"),
    ("p", "策略层面让我印象最深的是“防御要保祭司、进攻要拉扯”。前两波防守时我方兵力不足，一开始让军队见敌就打，"
          "结果部队被敌人拉出箭塔射程全部阵亡，祭司也被远程兵点死。改成“军队只打市镇中心 60 格以内的敌人 + "
          "箭塔优先打正在攻击祭司的敌人 + 投石车留给祭司转化”之后，三波防守就稳定通过了。进攻时更明显："
          "整队硬冲敌方基地必然团灭，必须先用诱饵把兵线引到集结区，再靠突击者来回拉扯、集火一个个消耗，"
          "最后让近战兵贴住箭塔扛伤、祭司进去转化武器场，才拿到胜利。这些经验让我体会到即时战略游戏的胜负往往取决于“节奏”，"
          "而不是单位数值的堆砌。"),
    ("p", "关于 AI 辅助编程，我的体会是：它可以显著提高写代码的速度，但前提是你能把需求讲清楚、并且看得懂它写的东西。"
          "进攻函数是 AI 生成的，我按课程文档的建议把提示词写成算法描述（状态有哪些、什么时候进入、优先级怎么打分、"
          "哪些地方必须有超时兜底），并明确要求“不要崩溃、不要死循环”，生成的结构基本可用；"
          "但参数合不合适、状态转移在实战中会不会抖动、卡住时怎么办，只能靠自己去跑、去看日志、去改。"
          "我也犯过“AI 给的代码没完全看懂就合并”的错，后来出现问题时无从下手，只能重新读一遍代码再定位。"
          "从此我养成习惯：每一段生成代码都要读懂、改一遍、单独提交一次。Git 的过程性提交也帮了大忙，"
          "进攻阶段改崩了好几次，都是靠回退到上一个可用版本重新开始的。"),
    ("p", "这次课设的不足也很明确：进攻阶段的效率还不够高，胜利帧数偏晚；文档里提到的“后期把农民也调去前线冲锋”这招我没有实现；"
          "防御时对敌方投石车的处理还比较被动。后续我打算继续优化集结节奏与兵种搭配，把进攻时间进一步压缩。"
          "总的来说，这次课程设计让我把 C++、Qt、数据结构与算法（BFS、A*、有限状态机、优先级调度）真正用到了一个系统里，"
          "也让我更清楚“能写出代码”和“能写出可靠的代码”之间的距离，收获很大。"),
]
fill(A_SUM, SUM)

# ---------------------------------------------------------------- 保存
doc.save(OUT)
print("saved:", OUT)
