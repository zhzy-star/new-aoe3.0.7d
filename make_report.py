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
ALGO = [
    ("p", "本人完成的算法集中在 UsrAI.cpp（少量辅助声明在 UsrAI.h）中，按“农民基础动作 → 选地 → 狩猎 → 祭司探路 → 防御 → 寻路 → 进攻”的顺序组织，"
          "各模块通过全局变量（my_map、center_x/center_y、now_stage、rally_x/rally_y 等）共享进度，由 processData → manage → 各模块逐帧驱动。"),
    ("p", "下面先给出关键函数一览，再逐个说明算法流程、数据结构、复杂度和边界处理。"),
    ("tbl", [
        ["序号", "算法 / 模块", "关键函数（UsrAI.cpp 行号）", "完成方式"],
        ["1", "农民基本采集与建造", "collect_fruit(633)、cut_tree(714)、dig_stone(736)、dig_gold(758)、build(780)、farm(819)、recycle(347)", "本人完成"],
        ["2", "基于 BFS 的选地", "find_land(221)、mmap(176)、find_object(322)", "本人完成"],
        ["3", "基于有限状态机的捕猎", "hunt_gazelle(466)、find_corpse_center(415)", "本人完成"],
        ["4", "祭司探路逻辑", "explore(3481)、get_explore_point(3363)、explore_build_points(3415)、priest_guard(2513)、priest_survive_step(2794)", "本人完成"],
        ["5", "基于优先级的防御", "defend(3216)、find_enemy(3181)、is_restricted(312/318)", "本人完成"],
        ["6", "基于 A* 的寻路", "astar_plan_path(1916)、astar_gather_move(2024)、seg_pass_ratio(1900)", "本人完成"],
        ["7", "进攻", "attack(3866)、run_skirmisher(2191)、gather_open_loop(2105)、choose_rally_point(1637)、tank_enemy_towers_for_priest(2906)", "由 AI 生成，本人调试修改"],
    ]),

    ("sp", "1.4.1 农民基本采集函数与建造函数"),
    ("p", "功能：把“空闲农民”按岗位分配到浆果、树木、石头、黄金、羚羊和农田上，并负责交资源、造建筑、补人口。"
          "农民采用“列表 + 每帧刷新”的管理方式，七个列表分别保存各岗位农民的副本，刷新函数用 SN 与内核给的最新数据对齐，"
          "新出现的农民（新造的农民）自动进入空闲列表，被删除的农民自动从列表中移除。"),
    ("p", "关键数据结构：std::vector<tagFarmer> 七个岗位列表；std::unordered_map<int,int> recycle_wait 记录“交资源指令发出后等了多少帧”；"
          "my_map[100][100] 记录建筑（100 + 类型）、资源（200）、农民（300）、士兵（400）的占用，供选地和走位判断使用。"),
    ("p", "算法流程（以 collect_fruit 为例，其余采集函数同构）："),
    ("code",
     "collect_fruit(num):\n"
     "    统计可见浆果丛数量 bush_cnt，并置 fruit_flag；若一丛都没有：\n"
     "        手里有物资的农民 → recycle() 送回谷仓/市镇中心；手里没货的 → 退回 idleFarmer\n"
     "        return\n"
     "    while collectFarmer.size() < num 且 idleFarmer 非空: 从空闲池取人\n"
     "    while collectFarmer.size() > num 且 collectFarmer 非空: 把人还回空闲池\n"
     "    few_bush = (bush_cnt <= 1)；limit = few_bush ? 3 : collectFarmer.size()\n"
     "    room = limit - 已经在采浆果的人数        # 避免一堆人挤同一丛\n"
     "    for 每个处于 HUMAN_STATE_IDLE 的采集农民:\n"
     "        if room > 0:  bush = find_object(farmer, RESOURCE_BUSH, 最近可见)\n"
     "                      HumanAction(farmer.SN, bush); room--\n"
     "        else if few_bush: tree = find_object(farmer, RESOURCE_TREE)\n"
     "                      HumanAction(farmer.SN, tree)   # 不下岗，先砍树攒木头"),
    ("p", "建造函数 build(type, aim_x, aim_y, k, num, wood)：先判断该类型建筑数量是否已达标，再从 buildFarmer 取一个空闲建造工，"
          "调用 find_land 在目标点附近找 k×k 的空地，并检查木材是否足够，满足则 HumanBuild(farmer.SN, type, x, y)。"
          "farm() 则把“农田”这一特殊建筑拆成三步：① 把空闲农民安排到已建成且没人占用的农田上；② 找出进度为 0%、"
          "没人在管（地基放下去后农民阵亡或被抽走）的“空田”，派一个农民去接管；③ 农田数量不够时在谷仓附近继续放田，"
          "木头不够就让农民先去砍树，但人仍留在采集列表里，避免岗位人数失控。"),
    ("p", "边界处理：① 所有“派活”只针对 HUMAN_STATE_IDLE 的农民，一帧最多给一个农民下一条指令（farm 中用 busy 集合去重），"
          "避免打断正在执行的采集；② 资源搜索限定在离市镇中心 25 格以内（is_restricted），防止农民跑到地图另一头；"
          "③ 交资源用 recycle() 实现：第一次直接下令，之后每 20 帧检查一次 WorkObjectSN 是否生效，没生效就补发，"
          "解决了“命令被引擎吞掉、农民抱着资源罚站”的问题；④ keep_builder() 保证 buildFarmer 永不为空，"
          "建造工阵亡时从空闲池（必要时从金矿农民里）补一个。"),
    ("p", "复杂度：每次调度只遍历农民列表和资源列表，find_object 为 O(R)（R 为可见资源数），整体 O(n + R)，每帧调用一次，开销可忽略。"),

    ("sp", "1.4.2 find_land —— 基于 BFS 的选地函数"),
    ("p", "功能：给出一块“起点附近、满足建筑尺寸和地形要求”的落脚点，供造房、造田、造仓库等使用；同时也被祭司探路、"
          "进攻集结点等复用（思路相同，都用“由近到远”展开）。"),
    ("p", "算法：把 (a, b) 作为 BFS 起点，按四邻域逐层向外扩展。每出队一个格子 (ci, cj)，就以它为左上角检查一个 (k+2)×(k+2) 的矩形区域，"
          "要求区域内每一格都满足：不越界、地形是草地（MAPPATTERN_GRASS）、高度与起点一致（不能跨河岸/斜坡）、my_map 为 0（没有建筑、资源或单位占用）。"
          "第一个满足条件的格子即可用，返回它内部偏移 (ci+1, cj+1) 作为建筑落点。visited 数组防止重复入队。"),
    ("code",
     "find_land(a, b, &x, &y, k):\n"
     "    vis[][] = false; q.push((a,b)); vis[a][b] = true\n"
     "    while q 非空:\n"
     "        (ci, cj) = q.pop()\n"
     "        flag = 0; height = 地图[ci][cj].height\n"
     "        for m in [ci, ci + k + 2):\n"
     "            for n in [cj, cj + k + 2):\n"
     "                if 越界( safe(m)!=m 或 safe(n)!=n ):               flag = -1; break\n"
     "                if 地图[m][n].type != MAPPATTERN_GRASS:           flag = -1; break\n"
     "                if 地图[m][n].height != height:                   flag = -1; break\n"
     "                if my_map[m][n] != 0:                             flag = -1; break\n"
     "        if flag == 0: x = ci + 1; y = cj + 1; return 1\n"
     "        for d in 4 个方向: 若 (ni,nj) 未访问且在界内: vis=true; q.push((ni,nj))\n"
     "    return 0"),
    ("p", "复杂度：最坏情况遍历 100×100 个格子，每个格子检查约 k² 次，即 O(N²·k²)（N = 100）；实际使用时起点通常已经在目标区域附近，"
          "往往几十次循环就返回，开销很小。"),
    ("p", "边界处理：① my_map 由 mmap() 每帧重建，建筑按实际占地（3×3 或 2×2）标记、树木/石矿/金矿/鱼按 2×2 保守标记、"
          "会移动的羚羊按 1 格标记，宁可多绕一格也不让落点踩进资源里；② 越界用 safe() 收敛后会与原坐标比较，"
          "只要变了就直接判该点不可用，避免在地图边缘把越界格误当成可用格；③ previsit（visited）用静态数组 + memset，"
          "避免每帧重复分配内存；④ 找不到空地时返回 0，调用方打印“没空地”并跳过本次建造，不会死循环。"),

    ("sp", "1.4.3 hunt_gazelle —— 基于有限状态机的捕猎流程"),
    ("p", "功能：派 2～5 个农民成组猎杀羚羊，杀完后在尸体中位数位置建仓库并转为采肉。之所以写成状态机，"
          "是因为打猎是“先一起走过去 → 到齐才开始打 → 打死一只换下一只 → 全部清空再建仓库”的多阶段过程，"
          "用状态机描述比一堆 if 嵌套更清晰，也更容易在被打断后恢复到正确的阶段。"),
    ("p", "状态定义：HUNT_IDLE（等人齐）、HUNT_MOVING（一起走到羚羊旁）、HUNT_READY（选目标并下发攻击）、"
          "HUNT_ATTACKING（盯住当前目标，死了就回 READY 换目标）、HUNT_DONE（羚羊清空，建仓库并转采集）。"),
    ("tbl", [
        ["状态", "进入条件", "本状态动作", "转出条件"],
        ["HUNT_IDLE", "初始 / 又出现活羚羊", "把猎手数量调整为 num", "猎手 ≥ 2 → HUNT_MOVING"],
        ["HUNT_MOVING", "人已派出", "对每个非行走状态的猎手下 HumanMove(gazelle)", "2 人进入羚羊 30 格² 内 → HUNT_READY"],
        ["HUNT_READY", "人到齐", "找最近的活羚羊，对全部猎手下 HumanAction", "无条件 → HUNT_ATTACKING"],
        ["HUNT_ATTACKING", "已下攻击令", "检查当前目标 Blood 是否为 0", "目标死亡 → HUNT_READY；全部清空 → HUNT_DONE"],
        ["HUNT_DONE", "羚羊全清", "求尸体几何中位数 → 选地建仓库 → 猎手转为采肉", "又出现活羚羊 → HUNT_IDLE"],
    ]),
    ("p", "其中“选仓库位置”用 Weiszfeld 迭代求几何中位数：先取所有尸体坐标的平均值作为初值，再反复迭代 "
          "p ← Σ(w_i·p_i) / Σ(w_i)（w_i = 1/|p − p_i|），最多 50 次或相邻两次位移小于 1e-3 停止，"
          "得到“到所有尸体距离之和最小”的点，再交给 find_land 找一个 3×3 空地建仓库，使农民跑动距离最短。"),
    ("code",
     "hunt_gazelle(num):\n"
     "    扫描可见羚羊：有活的 gazelle_alive_flag = 1，没有则把猎手送回仓库/空闲池\n"
     "    调整 huntFarmer 人数到 num\n"
     "    switch (hunt_state):\n"
     "        HUNT_IDLE:      if size >= 2: 全部 HumanMove 到羚羊 → HUNT_MOVING\n"
     "        HUNT_MOVING:    统计距离 < sqrt(30) 的人数，>= 2 人 → HUNT_READY\n"
     "        HUNT_READY:     找最近活羚羊 → 全部 HumanAction → HUNT_ATTACKING\n"
     "        HUNT_ATTACKING: 当前目标 Blood == 0 ？ → HUNT_READY\n"
     "                        全部羚羊死光 ？     → HUNT_DONE\n"
     "        HUNT_DONE:      仓库 < 2 座 ? 用 find_corpse_center() + find_land() 建仓库\n"
     "                        猎手 HumanAction 最近的羚羊尸体，转为采肉"),
    ("p", "边界处理：① 猎手数量与空闲池之间“借还”成对出现，保证不会凭空多出或少掉农民；② 猎手被攻击、羚羊跑动导致目标丢失时，"
          "靠 HUNT_ATTACKING → HUNT_READY 的循环重新选目标；③ 没有羚羊时把清空标志 hunt_final 置 1，"
          "让 manage() 的分人逻辑改走“采集+伐木”分支，不会一直空等；④ 建仓库前检查木材和已有仓库数量，"
          "木头不够时不下令，避免指令失败后状态卡死。"),
    ("p", "复杂度：每帧 O(H·R)（H 猎手数、R 资源数），状态转移只与当前状态有关，属于常数级的状态机推进。"),

    ("sp", "1.4.4 祭司探路逻辑"),
    ("p", "祭司是唯一的胜利手段（转化敌方攻城武器场），因此祭司的走位分成“开局探路”和“中期自保、进攻期跟随”两条线，"
          "两条线都要求祭司不能乱跑、不能送死。"),
    ("p", "（1）开局探路 explore()：以市镇中心为圆心，半径 EXPLORE_RADIUS = 12 格取 8 个方向点作为巡逻点，"
          "并按“东南西北”4 个方向先走一圈；巡逻点如果不可站（不是草地或被占用）就顺时针换下一个点，8 个都不可用就回中心。"
          "走到距目标 3 格以内就算到达并切换下一个点。为了避免每帧重复下令，用 explore_last_x / explore_last_y 记录上一次目标，"
          "目标没变且祭司已经在走就不再重复下指令；如果祭司被打断停在原地，则补发一次。"),
    ("p", "（2）资源群遍历：explore_build_points() 把当前可见资源按“同类型且相距 ≤ CLUSTER_RADIUS(4) 格”连成群，"
          "每群只取左上角和右下角两个顶点作为巡逻点，站不住就用 explore_adjust_point() 在半径 1～2 圈里就近挪到可站的一格。"
          "这样祭司能贴着资源群边缘走，探路效率高又不至于卡在资源里。"),
    ("p", "（3）范围硬约束：所有探路点都要过 in_explore_range()（离市镇中心 ≤ EXPLORE_MAX_R = 16 格），"
          "超出就由 clamp_explore_point() 沿“中心→目标”方向拉回到圈上，保证祭司前期不会走丢、被野怪或敌军抓死。"),
    ("p", "（4）防守/进攻期的祭司：priest_guard() 是统一入口，按优先级处理——射程内能转化就转化（防守时投石车优先，"
          "其评分额外加 1000，且允许超出射程 4 格先压过去）；否则躲到“敌人 → 箭塔 → 祭司”一条直线上（箭塔身后 3 格）；"
          "箭塔没了就回市镇中心；站到位后再给附近残血队友回血。priest_survive_step() 负责保命：只要“有人正瞄着祭司、"
          "敌人贴到 PRIEST_FLEE_R 以内、或祭司血量比上一帧少”，就打断当前动作重新下令撤退，"
          "撤退点由 priest_flee_target() 按三级优先选择：① 退到威胁它的那座箭塔射程外 3 格；② 退到集结点；"
          "③ 朝远离最近敌人、偏向我方市镇中心的方向退 10 格，选出的点还要过 find_standable() 校验，站不住就作废。"),
    ("code",
     "explore():\n"
     "    找到我方祭司（没有就 return）\n"
     "    (tx, ty) = get_explore_point(explore_index)          # 8 个巡逻点之一\n"
     "    while 该点不可站 且 尝试 < 8: explore_index = (explore_index+1) % 8; 取新点\n"
     "    if 8 次都不可用: (tx, ty) = 市镇中心\n"
     "    if 离当前点 <= 3: explore_index = (explore_index+1) % 8; 取下一个点\n"
     "    if 与上次目标相同: 若祭司空闲则补发 HumanMove；return\n"
     "    HumanMove(祭司.SN, tx*35.5, ty*35.5)；记录本次目标\n"
     "\n"
     "priest_survive_step(priest):\n"
     "    danger = 被人瞄准 or 敌人贴身 or 血量下降\n"
     "    if danger: 刷新“撤退保持帧”（避免刚退一步就回头）\n"
     "    if !danger and 不在保持期: return false\n"
     "    if danger and 距上次撤退指令 >= PRIEST_FLEE_REDO_FRAMES:\n"
     "        if priest_flee_target() 找到合法落点 and 距离 > 1.5:\n"
     "            HumanMove(祭司.SN, 落点)；记录帧号\n"
     "    return true        # 本帧不再转化/治疗/跟队"),
    ("p", "边界处理：① 探路点、撤退点都必须通过地图校验（can_pass / find_standable），防止“点在河里、人过不去”造成卡死；"
          "② 祭司撤退后设一个保持窗口（PRIEST_FLEE_HOLD_MS），危险解除也不立刻回头，避免在敌人面前来回抖动；"
          "③ 祭司在转化/治疗/行走中遇到危险一律打断，优先保命；④ 所有“等近战扛塔”的逻辑都有超时兜底，不会无限等待。"),
    ("p", "复杂度：探路每帧只做常数次距离计算与地图查询，O(R) 的资源群构建，资源数不多时开销很小；"
          "祭司自保每帧 O(E + B)（E 敌军数、B 建筑数）。"),

    ("sp", "1.4.5 基于优先级的 defend 防御函数"),
    ("p", "功能：在敌军进攻时统一指挥箭塔、军队和祭司。核心思想是“用优先级评分选目标”，而不是简单地打最近的敌人，"
          "这样既能保住祭司和箭塔，又能把投石车留给祭司转化，避免把敌人打死后反而少了一个兵。"),
    ("p", "第一步先判断“是否有人在打祭司”：遍历所有可见敌军，如果敌人的工作目标 WorkObjectSN 就是祭司的 SN，"
          "则 protect_priest = 1（打祭司的是远程）或 2（近战）；如果视野里有远程敌人但不是冲祭司来的，则 protect_priest = 3。"),
    ("p", "第二步是箭塔的索敌优先级。对每座建成（Percent = 100）的箭塔，遍历射程（DIS_ARROWTOWER）内的敌人，"
          "同时记下四个候选：正在打祭司的普通敌人（prime）、射程内最近的普通敌人（fallback）、正在打祭司的投石车（siege_prime）、"
          "最近的投石车（siege_fallback）。最终按 prime → fallback → siege_prime → siege_fallback 的顺序选一个目标下发 HumanAction；"
          "如果箭塔当前正在攻击的目标（Project）还在射程内就不再重复下令（保持锁定），只有“锁着投石车而射程里有更该打的敌人”才换目标；"
          "目标全部离开射程则用 BuildingAction(tower.SN, 0) 撤销瞄准。"),
    ("p", "第三步是军队的优先级：只考虑“离市镇中心 DEFEND_SEARCH_R = 60 格以内”的敌人，避免整支部队被远处露头的敌人钓走。"
          "再按 protect_priest 分三档筛选：1 → 只打正在攻击祭司的远程敌人；2 → 打所有正在攻击祭司的敌人；3 → 打范围内的任意敌人。"
          "投石车（AT_STONE_THROWER）被单独记到底部候选，只有在没有别的目标时才会去打，因为它是祭司最值得转化的目标。"
          "军队只在 HUMAN_STATE_IDLE 时才下命令，正在执行的攻击不打断。"),
    ("p", "第四步兜底：如果范围内没有可打敌人，则让弓箭手调用 find_enemy() 外出探路；其余单位以祭司为中心，"
          "在上下左右 4 个格子里各站一个（距离小于 6 格的不派），形成护卫圈；最后把祭司交给 priest_guard() 统一处理。"),
    ("tbl", [
        ["优先级", "箭塔目标", "军队目标", "说明"],
        ["1", "正在攻击祭司的敌人", "正在攻击祭司的远程敌人", "祭司是胜利手段，必须优先保"],
        ["2", "射程内最近的敌人", "正在攻击祭司的任意敌人", "就近输出，减少受击面"],
        ["3", "正在攻击祭司的投石车", "范围内的任意敌人", "不挑目标时的默认档"],
        ["4", "最近的投石车", "投石车（仅当没有其他目标）", "投石车留给祭司转化"],
    ]),
    ("code",
     "defend():\n"
     "    统计 protect_priest（1/2/3，含义见上表）\n"
     "    for 每座建成的箭塔:\n"
     "        扫描射程内敌人，选出 prime / fallback / siege_prime / siege_fallback\n"
     "        if 当前锁定目标仍在射程内 且 不是“锁着投石车而另有更优目标”: continue\n"
     "        target = prime ?: fallback ?: siege_prime ?: siege_fallback\n"
     "        target != -1 ? HumanAction(箭塔.SN, target) : BuildingAction(箭塔.SN, 0)\n"
     "    for 每个空闲的己方军队（跳过祭司）:\n"
     "        for 射程/范围内敌人: 按 protect_priest 档次筛选，投石车放最后\n"
     "        HumanAction(军队.SN, target)\n"
     "    if 范围内没有敌人:\n"
     "        弓箭手 → find_enemy()（外出探路）\n"
     "        其余空闲单位 → HumanMove 到祭司四周 4 个格子（距离 < 6 的不派）\n"
     "    if 不是“第一阶段且人口 < 16”: priest_guard()"),
    ("p", "边界处理：① 只对 IDLE 单位下命令，不打断正在进行的攻击，避免指令抖动；② 箭塔的锁定判定包含“目标是否还在射程内”，"
          "目标跑出射程才撤销，减少无谓的重复指令；③ DEFEND_SEARCH_R 限制反击范围，防止部队被诱饵拉出防御圈；"
          "④ 所有数组下标、SN 都做有效性检查，目标 SN 为 -1 时不下令。"),
    ("p", "复杂度：O(T·E + A·E)，T 箭塔数、A 军队数、E 可见敌军数；由于射程过滤，实际循环很短，每帧开销很小。"),

    ("sp", "1.4.6 基于 A* 的探路函数"),
    ("p", "功能：进攻和集结时，单位从当前位置走到集结点常常要绕开河流、树林、建筑和拥堵的己方单位，"
          "原来“直接朝目标点连线走”的做法会卡在障碍上（提交记录里的“越界抓不到”“想跳楼”多与此有关）。"
          "为此实现了粗格 A*：把地图按块坐标离散成节点，邻居取 8 个方向、步长 6/9/12 格，"
          "步长大意味着搜索节点少、路径不细腻但足够让单位沿大方向绕开障碍，再由引擎的局部寻路完成小范围避障。"),
    ("p", "代价函数：一条边的代价 = 两点的欧氏距离 × (1 + 3 × (1 − 可通行比例))。"
          "可通行比例由 seg_pass_ratio() 沿线段每约 2 格采一个点，统计 can_pass() 通过的比例得到，"
          "因此“穿过障碍越多”的边代价越高，A* 会自己绕开障碍。启发函数 h 用起点到终点的欧氏距离乘以权重 ASTAR_H_WEIGHT，"
          "满足可采纳性与一致性，保证优先队列最优性。"),
    ("p", "数据结构与实现要点：① 用三个静态数组 stamp / gbest / parent 保存“本轮的访问标记、当前最优 g 值、父节点”，"
          "配一个自增的 stamp_id 实现 O(1) 清空，避免每次搜索都 memset 100×100 的表；② 优先队列保存 (f 值, key)，"
          "key = x*100 + y 把二维坐标压成一个 long long，取用时再拆开；③ 起点、终点先做合法性检查，"
          "终点不合法（水上、资源上、贴着建筑）就用 find_standable() 在 4 格内就近挪到能站的地方；④ 终点单独作为一个邻居，"
          "保证路径能精确停在目标；⑤ 搜索展开次数超过 ASTAR_MAX_EXPAND 就放弃，回溯路径超过 256 个点也判失败，防止死循环和内存失控。"),
    ("p", "上层封装 astar_gather_move()：为每个兵保存一条 GatherPath（目标点、路点表、当前下标、上次规划帧、卡住计数）。"
          "目标变了就丢旧路径重新规划；路点走完就按 ASTAR_REPLAN_GAP 的间隔重规划，并用 (frame + SN) & 3 错开各兵的规划帧，"
          "避免几十个兵同一帧一起搜路；连续两次卡住就丢掉整条路径重新规划；A* 失败则退回原来的直连长命令 open_loop_move_to()，"
          "过一段时间再重试 A*，保证“最多是走得不聪明，不会停下来不动”。"),
    ("code",
     "astar_plan_path(sx, sy, gx, gy, out):\n"
     "    终点不合法 → find_standable() 就近挪一格；起点 == 终点 → 直接返回\n"
     "    stamp_id++；stamp[起点] = stamp_id；gbest[起点] = 0；parent[起点] = -1\n"
     "    pq.push((H_WEIGHT * h(起点), key(起点)))            # 小顶堆\n"
     "    while pq 非空 and 展开次数 <= ASTAR_MAX_EXPAND:\n"
     "        (cx, cy) = 取出 f 最小的节点\n"
     "        if (cx, cy) == (gx, gy): found = true; break\n"
     "        for d in 8 个方向:\n"
     "            for len in {6, 9, 12}:\n"
     "                (nx, ny) = (cx, cy) + 方向[d] * len\n"
     "                if !army_can_stand(nx, ny, 1): continue\n"
     "                初始化 stamp/gbest/parent（若本轮首次访问）\n"
     "                ratio = seg_pass_ratio(cx, cy, nx, ny)\n"
     "                cost  = dist * (1 + 3 * (1 - ratio))\n"
     "                if gbest[cx][cy] + cost < gbest[nx][ny]:\n"
     "                    gbest[nx][ny] = 新 g；parent[nx][ny] = key(cx, cy)\n"
     "                    pq.push((新 g + H_WEIGHT * h(nx, ny), key(nx, ny)))\n"
     "        若终点在一步范围内：把终点也作为一个邻居更新\n"
     "    if !found: return false\n"
     "    沿 parent 从终点回溯到起点（超过 256 点则失败），反转后写入 out"),
    ("p", "边界处理：① 静态表 + 自增 stamp_id 避免每帧大数组清零；② stamp_id 溢出（变负）时自动 memset 复位；"
          "③ 路径失败、路点反复卡住、规划超时都有明确的回退分支（退回直连移动并延后重试），不会出现“站着不动”或死循环；"
          "④ 目标点每次规划前都用 army_can_stand() 校验，地图变化（新盖了建筑、敌人进入视野）也不会走到非法格。"),
    ("p", "复杂度：V ≤ 10⁴ 个块节点、每节点 24 条边（8 方向 × 3 步长），理论 O(E log V)；实际还有展开上限与分帧规划，"
          "单帧开销被限制在可接受范围内，多个单位同帧分散规划进一步削峰。"),

    ("sp", "1.4.7 进攻函数（由 AI 生成，本人负责提示词设计与调试修改）"),
    ("p", "进攻模块（attack 及其配套的 run_skirmisher、gather_open_loop、choose_rally_point、advance_rally_point、"
          "tank_enemy_towers_for_priest、priest_priority_convert 等）由 AI 编程助手按算法描述式提示词生成，"
          "本人负责给出需求与结构描述、联调、参数调整和缺陷修复（对应 1.5 的交互记录）。这里说明其算法结构。"),
    ("p", "（1）进攻状态机。进攻不是一个动作，而是一串状态：AP_SEEK（找敌情）、AP_GATHER（集结）、AP_ADVANCE（推进）、"
          "AP_RETREAT（后撤诱敌）、AP_FIGHT（交战）。触发条件为：仓库科技达标（stock_advance）且军队数量 ≥ ASSAULT_MIN_ARMY(16) 且"
          "已经记录到敌方接触点 → 进入集结；集结完成 → 推进；看到敌方来兵或己方受伤 → 后撤/勾引；敌人贴上来且队形齐 → 交战。"),
    ("p", "（2）集结与集结区。集结点取“本轮目标（先锁定敌方武器场，其次建筑，最后部队）向我方市镇中心方向退 RALLY_BACKOFF = 28 格”"
          "的一个位置；因为内核有“附近站满人则视为不可达”的特性，单一集结点会导致后到的兵不动，所以集结不是发一条命令，"
          "而是用 unit_goal() 把集结点周围 3×3～5×5 的格子逐一分给每个兵，各走各的落点；到位比例达到 GATHER_RATIO = 0.60 视为集结完成，"
          "等人超过 RALLY_WAIT_MS = 3000 ms 则放弃等待按现状推进（防止路被堵死时卡住）。集结完成后由探针确认兵线清空，"
          "每 RALLY_ADVANCE_MS = 400 ms 把集结点往敌营方向前移一步，最多压到距敌营 RALLY_STOP_DIST = 6 格。"),
    ("p", "（3）勾引与拉扯。整队硬冲敌方基地会被 31 个守军和 5 座箭塔淹没，所以采用“勾引 + 拉扯”："
          "看到兵线（队长 BAIT_SIGHT_R = 22 格内出现敌军）时，先派 1～2 个离敌人最近的非祭司、非投石车单位后退 LURE_RETREAT_STEP = 2 格诱敌，"
          "其余单位继续进攻，把敌人从营地拉到集结区；正式进攻时选择最靠近敌方角落的兵作为“突击者”，记录其初始坐标，"
          "附近没有敌人就向敌方移动，被攻击或看到敌人就退回初始位置，其余部队向敌方角落移动 1～2 格，回到初始位置后取消突击者身份作为普通单位参战，"
          "突击者阵亡则重新选一个。"),
    ("p", "（4）集火与投石车。交战时全队集火同一个目标，评分规则是：正在攻击祭司的敌人 +200 分、远程单位 +50 分、距离越近分越高；"
          "祭司不参与围殴，走自己的转化路线。己方投石车由 pinpoint_enemy_siege() 对最近的敌方投石车做定点打击（有最短间隔限制）。"
          "祭司挨打时（PRIEST_GUARD_HURT_MS = 2000 ms 内）全队改为优先攻击“打祭司的那个人”。"),
    ("p", "（5）最后阶段。当视野里只剩敌方建筑时，走“猛推拆家”分支：不再后撤、不再勾引，全队前压优先拆箭塔；"
          "同时 tank_enemy_towers_for_priest() 给每座威胁武器场的敌箭塔派 3 个血厚、离塔近的近战兵贴上去扛伤，"
          "祭司随后进入射程转化敌方武器场，转化成功即取得胜利。转化目标的选择由 priest_priority_convert() 按评分决定："
          "投石车 +10000 分、敌方祭司 +500 分、正在打祭司的 +100 分、远程 +30 分、距离越近分越高，超出射程 4 格以内的投石车也允许先压过去。"),
    ("tbl", [
        ["参数", "取值", "含义"],
        ["ASSAULT_MIN_ARMY", "16", "发动进攻所需的最少军队数量"],
        ["RALLY_BACKOFF", "28 格", "集结点相对敌方目标向我方后退的距离"],
        ["GATHER_RATIO", "0.60", "判定“集结完成”的到位比例"],
        ["LINE_CLEAR_MS", "600 ms", "连续多久不接敌才算这条兵线被清空"],
        ["RALLY_ADVANCE_MS / RALLY_STOP_DIST", "400 ms / 6 格", "集结点前移间隔 / 距离敌营的最近停止距离"],
        ["LURE_RETREAT_STEP / LURE_BAIT_N", "2 格 / 2 个", "勾引后撤步长 / 派出诱敌的单位数"],
        ["TANK_PER_TOWER / TANK_MIN_HP", "3 个 / 0.5", "每座威胁箭塔派出的近战数 / 可派出的最低血量比例"],
        ["PRIEST_GUARD_HURT_MS", "2000 ms", "祭司挨打后全队优先反击的持续时间"],
    ]),
    ("p", "本人对 AI 生成模块的修改与加固：① 给所有“等待”加上超时兜底（集结超时、后撤超时、等近战扛塔超时），"
          "避免条件不满足时整支部队停在原地；② 加入卡住诊断 scan_stuck_armies()，把原地不动的单位每帧打印出来定位问题；"
          "③ 把“集结点前移”的判定从含队长的集合改为不含队长的 army_massed()，避免派出去探路的突击者把整队推进卡住；"
          "④ 残血单位不再撤回换人、祭司改为直接转化、挨打只退到箭塔射程外等，是按实战录像反复调参后改的；"
          "⑤ 用 Git 每次改动单独提交，方便对比与回退（如“A*无敌”“勾引改轻量版”“只剩敌建筑时单独走猛推拆家分支”等提交）。"),
]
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

VER = [
    ("p", "本课题使用 Git 做过程性版本管理，仓库中共有 %d 次提交，从 2026-09-22 开始到 2026-10-07，"
          "记录了从“开局经济”到“三波防御”再到“集结进攻”的完整迭代过程。每次修改独立提交，"
          "出现问题时可以回退到最近一个可用的版本，这也是本课题能持续调优的重要原因。" % len(log)),
    ("tbl", [["序号", "提交号", "时间", "提交说明"]] +
            [[str(i + 1), h, d, m] for i, (h, d, m) in enumerate(
                [ln.split("|", 2) for ln in log])]),
    ("p", "几个关键节点：① “祭司大人寻路完成”（2026-09-24）——祭司探路与寻路打通；② “第一阶段顺利通过”“三轮防守通过”"
          "（2026-09-24、2026-10-03）——经济与三波防御稳定；③ “A*无敌”（2026-10-07 20:13）——粗格 A* 寻路替换直连移动，"
          "集结不再卡住；④ “集结区前进改用 army_massed（不含队长）”“只剩敌建筑时单独走猛推拆家分支”“勾引改轻量版”"
          "“建筑推进更激进”（2026-10-07）——进攻阶段的连续调参，最终能够推进到敌方武器场。"),
    ("warn", "【待填：若已推送到 Gitee 或开放原子平台，请补充仓库网址与页面截图；当前本地 Git 仓库未配置远程地址"
             "（git remote 为空），需要先 push 再填写】"),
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
