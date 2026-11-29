# -*- coding: utf-8 -*-
"""生成《项目说明.docx》"""
import os
from docx import Document
from docx.shared import Pt, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.oxml.ns import qn

ROOT = os.path.dirname(os.path.abspath(__file__))
SHOTS = os.path.join(ROOT, 'screenshots')

doc = Document()

# 页边距
for s in doc.sections:
    s.left_margin = Cm(2.0)
    s.right_margin = Cm(2.0)
    s.top_margin = Cm(2.2)
    s.bottom_margin = Cm(2.2)

# 中文字体
style = doc.styles['Normal']
style.font.name = '宋体'
style.font.size = Pt(11)
style.element.rPr.rFonts.set(qn('w:eastAsia'), '宋体')
style.paragraph_format.line_spacing = 1.4
style.paragraph_format.space_after = Pt(6)

for i in range(1, 4):
    h = doc.styles['Heading %d' % i]
    h.font.name = '微软雅黑'
    h.element.rPr.rFonts.set(qn('w:eastAsia'), '微软雅黑')
    h.font.color.rgb = RGBColor(0x22, 0x22, 0x22)


def para(text, size=11, bold=False, indent=False, color=None, space_after=6):
    p = doc.add_paragraph()
    run = p.add_run(text)
    run.font.size = Pt(size)
    run.bold = bold
    run.font.name = '宋体'
    run._element.rPr.rFonts.set(qn('w:eastAsia'), '宋体')
    if color:
        run.font.color.rgb = color
    if indent:
        p.paragraph_format.first_line_indent = Pt(22)
    p.paragraph_format.space_after = Pt(space_after)
    return p


def caption(text):
    p = doc.add_paragraph()
    run = p.add_run(text)
    run.font.size = Pt(9)
    run.font.name = '宋体'
    run._element.rPr.rFonts.set(qn('w:eastAsia'), '宋体')
    run.font.color.rgb = RGBColor(0x66, 0x66, 0x66)
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_after = Pt(12)


def shot(fname, cap, width=16.0):
    path = os.path.join(SHOTS, fname)
    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(6)
    p.paragraph_format.space_after = Pt(2)
    p.add_run().add_picture(path, width=Cm(width))
    caption(cap)


# ---------------------------------------------------------------- 封面
t = doc.add_paragraph()
t.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = t.add_run('计算机图形图像处理 · 上机作业')
r.bold = True
r.font.size = Pt(18)
r.font.name = '微软雅黑'
r._element.rPr.rFonts.set(qn('w:eastAsia'), '微软雅黑')

t2 = doc.add_paragraph()
t2.alignment = WD_ALIGN_PARAGRAPH.CENTER
r2 = t2.add_run('后室背面（The Backrooms）第一视角场景')
r2.bold = True
r2.font.size = Pt(15)
r2.font.name = '微软雅黑'
r2._element.rPr.rFonts.set(qn('w:eastAsia'), '微软雅黑')

t3 = doc.add_paragraph()
t3.alignment = WD_ALIGN_PARAGRAPH.CENTER
r3 = t3.add_run('C++ / OpenGL 3.3 Core / GLFW / GLAD / GLM —— 全程序化几何与纹理')
r3.font.size = Pt(10.5)
r3.font.color.rgb = RGBColor(0x55, 0x55, 0x55)

doc.add_paragraph()

# ---------------------------------------------------------------- 一、概述
doc.add_heading('一、项目概述', level=1)
para('本项目用 C++ 直接调用 OpenGL 3.3 Core，手工搭建一套第一人称漫游管线，做了一个"低恐"版本的后室场景。'
     '每次启动都会随机生成一份新布局：单元化的迷宫走廊、随路径深度起伏的地面、若干盏会明暗漂移的荧光灯，'
     '玩家用 WASD 在其中行走，画面右上角有一张俯视小地图。')
para('工程里没有引入任何游戏引擎、渲染框架或模型/场景加载库，也不需要任何外部图片、模型、贴图、音频文件。'
     '墙面、地面、天花板、灯管面板上的所有纹理，都是程序在运行时用哈希值噪声、fbm 叠加、条纹与网格函数'
     '逐像素算出来再上传成 GL 纹理的；顶点与片元着色器是独立的 .vert / .frag 文件，程序启动时从磁盘读取并现场编译。')
para('这套做法带来的一个好处是：整个场景是一个"参数化"的空间。改动一个随机种子，走廊的走向、'
     '坡道的位置、灯与暗区的分布就全部换一套，而代码本身不需要改。文档中所有截图都固定使用种子 20261128，'
     '可以原样复现。')

# ---------------------------------------------------------------- 二、场景搭建
doc.add_heading('二、场景的搭建', level=1)

doc.add_heading('2.1 布局：从一棵迷宫长成一栋楼', level=2)
para('世界是一张 17×17 的单元网格，每个单元 3m × 3m，整层约 51m × 51m。生成流程是：', indent=True)
para('（1）用深度优先搜索在单元网格上"挖"出一棵生成树。每挖通一面墙就在两个单元之间记一条通路，'
     '这样得到的空间天然是连通的——任意两个单元之间都能走过去，不会出现孤岛。', indent=True)
para('（2）在生成树上额外随机打通 14 道内部隔墙，把树状结构变成带环的结构。'
     '这一步直接保证了"多个转角 + 至少 1 个分支 + 不少于 6 条走廊"：打通之后，平均每格有 2~3 个开口，'
     '四通八达的岔口和又细又长的死胡同都会自然出现。', indent=True)
para('（3）从起点做一次 BFS，记录每个单元到起点的路径深度。这个深度后面既用来生成地面高度，'
     '也用来挑选灯位和摆放黑影的死胡同。', indent=True)
para('起点选在网格中部，玩家出生在单元中心，初始视线朝向"能看最远"的那条走廊，避免一睁眼就贴着脸看墙。')

doc.add_heading('2.2 地形：上坡、下坡与平地', level=2)
para('地面高度完全由路径深度驱动：每个单元的基准高度取 0.85 × sin(0.30 × 深度)。正弦函数意味着'
     '随着你往深处走，地面会先抬起来、再落下去、再抬起来，坡段之间自然出现平台；深度每增加一格，'
     '高差最多约 0.24m，走起来是明显的缓坡而不是台阶。', indent=True)
para('为了避免"一格一格跳"的楼梯感，渲染与碰撞用的并不是单元中心的离散高度，而是把网格顶点的高度'
     '取成相邻单元中心高度的平均值，再用双线性插值算出任意点的地面高度。这样整片地面就是一张连续曲面：'
     '地板、天花板、墙体底部、玩家脚下的高度全部来自同一个高度场，不会出现地板裂缝、墙体悬空，'
     '也不会出现"脚陷进地里"或"头顶穿出天花板"的情况（天花板始终与地面平行，走廊净高恒为 3.25m）。', indent=True)

doc.add_heading('2.3 材质：所有纹理都在运行时算出来', level=2)
para('四张主材质各有一组生成函数，输入只有像素坐标，不读任何文件：', indent=True)
para('· 墙纸：以偏黄的基色为底，叠一层 32 像素周期的竖条纹（模拟老式墙纸的竖纹），'
     '再用 fbm 生成大块的斑驳和更深色的旧渍；', indent=True)
para('· 地毯：高频颗粒噪声 + 低频斑块，深色斑块被解释成"潮了的地毯"；', indent=True)
para('· 天花板：以 128 像素为周期的网格线画出矿棉板的拼缝，再叠薄噪声与浅色水渍；', indent=True)
para('· 灯管面板：横向细肋条 + 边缘渐暗，看起来像格栅荧光灯的灯罩。', indent=True)
para('UV 坐标直接用世界坐标除以一个固定尺寸（墙 2.2m、地 2.6m、天花 2.4m），所以纹理在空间里是连续铺开的，'
     '走到墙边不会看到接缝错位。墙体的 UV 竖向坐标也取自世界高度，坡道上的墙纸不会被拉伸。')

doc.add_heading('2.4 光照与雾', level=2)
para('场景里有 8 盏荧光灯，位置用"最远点采样"铺满整层：先放一盏在离起点几步远的位置保证开局有光，'
     '再不断挑选离已有灯最远的单元，让走廊里隔一段就有一盏灯。每盏灯同时对应一块天花板下的发光灯板，'
     '光源位置就在灯板下方，来源在画面上是明确的。', indent=True)
para('着色器里对每盏灯做漫反射累加，衰减用 1 / (1 + 0.085d + 0.035d²)，另外叠一项很小的全向补光，'
     '模拟封闭走廊里灯光的多次反射——不然天花板和背光面会直接黑掉，看起来像漏光的盒子。', indent=True)
para('雾用指数雾：1 − exp(−ρ·d)，ρ = 0.028。走廊尽头因此不是"一堵墙"，而是一团比近处更亮的雾；'
     '长直走廊能看到远处亮着灯却走不到头的效果，基本就靠这一项。', indent=True)

doc.add_heading('2.5 交互、碰撞与画面输出', level=2)
para('移动方向取相机 yaw 的水平投影，鼠标只改变视线，因此不会出现"抬头往前走就飞起来"的情况。'
     '碰撞用圆-轴对齐矩形推出：玩家半径 0.34m，每帧检查所在单元及周围 8 个单元的墙体，'
     '发现穿入就把玩家沿墙的法线方向推出来，迭代两遍以处理墙角。相机高度每帧都重新贴到高度场上，'
     '再加 1.62m 的视高，所以爬坡时视线是跟着地面走的。', indent=True)
para('渲染走一条离屏路径：4×MSAA 的帧缓冲先画场景，blit 解析到一张纹理，再贴到窗口；'
     '小地图用 scissor + 独立的正交投影在右上角画第二遍（墙线、灯位、玩家红点），不影响主场景的视口与深度。'
     '这样截图模式下读回像素的尺寸也就固定为 1280×720，和窗口 DPI 无关。', indent=True)
para('标题栏每 0.25 秒刷新一次，内容为 FPS、相机 X/Y/Z 与当前随机种子；按 F5 立刻换一张新地图。', indent=True)

# ---------------------------------------------------------------- 三、低恐设计
doc.add_heading('三、低恐氛围设计与设计意图', level=1)
para('"低恐"的难点在于：既要让人不舒服，又不能靠突然的全屏强闪、血腥或怪物追逐。'
     '这个场景里所有恐怖感都由"空间的秩序被轻微破坏"来提供——灯是坏的，走廊比该有的长，'
     '有人来过但人不见了。下面逐项说明每个氛围元素的做法和意图。')

rows = [
    ('荧光灯会"将坏"',
     '8 盏灯中有 2 盏的强度随时间缓慢起伏，偶尔掉到 10% 亮度后再回来；没有频闪、没有全屏闪白。',
     '日光灯接触不良是日常经验里最普通的异常。它把"照明"从背景变成一件不可依靠的事：你看得见，但不确定下一秒还看得见。'),
    ('一盏橙色应急灯',
     '第 7 盏灯换成低强度的橙色光，位置在一段侧廊里。',
     '在一整层暖白荧光灯里，橙色是唯一的"异色"。它暗示这层楼曾经触发过某种状态，但没有任何解释——留白比说明更吓人。'),
    ('灯与灯之间的暗区',
     '灯位用最远点采样铺开，故意在几个单元留下照不到的死角；玩家走进去画面会明显暗下来。',
     '亮度本身成了地图：你会在潜意识里往有光的地方走，而黑暗的区域正好是布局里最偏僻的部分。'),
    ('长直走廊 + 指数雾',
     '雾密度 0.028，走廊尽头被雾吃掉，只剩下更亮的一团。',
     '视线的尽头是可见的，但走不到。后室最典型的压迫感来自"看起来有出路，实际上只是另一段相同的走廊"。'),
    ('死胡同里的门',
     '部分只有一个人口的单元，在背影墙上放一扇 1.3m × 2.15m 的深色木门，稍微内缩。',
     '门意味着"另一边"和"出口"，但这扇门永远打不开，也没有任何声音。它是希望的替代品。'),
    ('被摆正的椅子',
     '起点走廊两格处摆着一把正对着走廊的椅子，木纹与门同材质。',
     '一个正对着走廊的座位，说明有人曾经坐在这里面朝这边等待或观察。人不在了，椅子还在，这比出现一个怪物更让人不安。'),
    ('尽头的黑影',
     '在最远、且有最长直走廊的死胡同里放一个 1.7m 高的人形剪影（几个深色盒子拼成，无贴图、无动作、无碰撞），'
     '玩家沿走廊走近时它始终只有轮廓。',
     '只给轮廓不给细节，剩下的由观看者自己补全。它站在门前面朝走廊，不做任何事——静止比扑过来更难解释。'),
    ('镜头与体感',
     '轻微晕影（边缘压暗）+ 行走时约 2cm 的上下起伏，停下即消失。',
     '晕影把注意力收到画面中心，也让走廊边缘显得更暗；起伏提供"人在走"的体感，而不是一台摄像机在平移。'),
    ('小地图作为对照',
     '右上角俯视小地图只画墙体轮廓、灯位与自己的红点，不画黑影、不画门。',
     '地图是"理性"的，场景是"非理性"的：地图告诉你这里没有别的东西，而你刚刚看见了东西。'),
]

tbl = doc.add_table(rows=1, cols=3)
tbl.style = 'Table Grid'
tbl.alignment = WD_TABLE_ALIGNMENT.CENTER
hdr = tbl.rows[0].cells
for i, txt in enumerate(['氛围元素', '怎么做的', '设计意图']):
    hdr[i].text = ''
    p = hdr[i].paragraphs[0]
    r = p.add_run(txt)
    r.bold = True
    r.font.size = Pt(10)
    r.font.name = '微软雅黑'
    r._element.rPr.rFonts.set(qn('w:eastAsia'), '微软雅黑')

for a, b, c in rows:
    cells = tbl.add_row().cells
    for cell, txt, w in ((cells[0], a, 2.6), (cells[1], b, 5.6), (cells[2], c, 7.4)):
        cell.text = ''
        p = cell.paragraphs[0]
        r = p.add_run(txt)
        r.font.size = Pt(9.5)
        r.font.name = '宋体'
        r._element.rPr.rFonts.set(qn('w:eastAsia'), '宋体')
        cell.width = Cm(w)

doc.add_paragraph()

# ---------------------------------------------------------------- 四、截图
doc.add_heading('四、场景截图', level=1)
para('以下截图全部由程序自身的截图模式（--shots）在种子 20261128 下渲染，1280×720，含 4×MSAA。'
     '每张对应布局里不同的区域与不同的光照条件。')

shot('01_start.png', '图 1  起点走廊：暖白荧光灯下的墙纸竖纹、地毯斑块与天花板拼缝，右上角为俯视小地图')
shot('02_uphill.png', '图 2  上坡段：地面与天花板同时向上抬升，走廊尽头收窄后向右转')
shot('03_downhill.png', '图 3  下坡走廊：嵌套式的连续下沉，尽头左前方的拐角处是一扇打不开的木门')
shot('04_junction.png', '图 4  岔路口：多个开口同时可见，转角处被灯照出明暗分界')
shot('05_long_corridor.png', '图 5  最长直走廊：雾把尽头吃掉，只剩更亮的一团光')
shot('06_dark_zone.png', '图 6  暗区：离所有灯最远的单元，墙面只剩环境光，地毯几乎看不出来')
shot('07_lamp.png', '图 7  灯管仰视：格栅灯板、天花板矿棉板与灯下的高光压缩')
shot('08_figure.png', '图 8  死胡同：走廊尽头的人形剪影站在门前，只有轮廓没有细节')
shot('09_window.png', '图 9  运行界面：标题栏显示 FPS、相机坐标与随机种子，右上角小地图，走廊里的椅子')

# ---------------------------------------------------------------- 五、结论
doc.add_heading('五、对照硬性要求的自检', level=1)
checks = [
    'C++ + OpenGL 3.3 Core，只用 GLFW（窗口）、GLAD（加载）与 GLM（数学），没有引擎、渲染框架与 assimp。',
    '顶点/片元着色器是 shaders/*.vert 与 *.frag，运行时用 ifstream 读盘并编译，.cpp 中没有内联 GLSL。',
    '场景几何全部是代码生成的顶点数组；墙纸、地毯、天花板、灯板、木纹纹理均在运行时由噪声与周期函数算出，无任何外部图像/模型/音频。',
    '每次启动随机布局：17×17 单元、深度优先迷宫 + 额外打通内墙，含上坡、下坡、平地、十余条走廊、多个转角与多个分支，全空间连通可走通。',
    '第一人称 + WASD；圆-矩形推出碰撞，相机高度贴合高度场，不穿墙、不掉地、不穿天花板。',
    '指数雾；8 盏与灯板一一对应的点光源，按 1/(1+0.085d+0.035d²) 衰减。',
    '标题栏周期刷新 FPS 与相机坐标；右上角有俯视小地图。',
    '无全屏强闪、无血腥与肢体、无强恐追逐，恐怖感来自氛围而非惊吓。',
]
for c in checks:
    para('· ' + c, indent=False)

doc.add_heading('六、运行与复现', level=1)
para('可执行文件在 build/bin/Backrooms.exe，需在该目录下运行（着色器在旁边的 shaders 目录）。'
     'WASD 移动、鼠标转向、Shift 加速、滚轮缩放、F5 换布局、ESC 退出。', indent=True)
para('自己编译：在项目根目录执行 cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release，'
     '再 cmake --build build --parallel；也可以直接运行 build_all.bat。'
     'GLFW 3.4 以源码形式随工程编译，GLM 为 header-only。', indent=True)
para('截图复现：在 build/bin 目录下执行 Backrooms.exe --shots <输出目录> --seed 20261128，'
     '程序会自动选取 8 个机位渲染后退出。', indent=True)

doc.add_heading('七、可以继续打磨的地方', level=1)
para('· 目前所有墙面共用一个材质批次，没有做阴影贴图；给每盏灯加一张简单的位置阴影，会让灯下的明暗层次更可信。')
para('· 布局是"全连通迷宫"，如果再加几段被封死的区域（只能看见、走不进去），空间会更有层次。')
para('· 黑影目前是静态几何，如果让它只在玩家的视锥边缘出现、并且永不靠近，恐怖感会更克制。')

out = os.path.join(ROOT, '项目说明.docx')
doc.save(out)
print('saved', out, os.path.getsize(out))
