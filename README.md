# Backrooms —— 程序化生成的后室第一视角场景（计算机图形图像处理上机作业）

用 C++（OpenGL 3.3 Core + GLAD + GLFW + GLM）从零搭出来的第一视角后室场景。
场景里**没有任何外部模型、图片、贴图、音频**：几何全部由代码生成的顶点数据构成，
墙纸、地毯、天花板、灯管面板的纹理全部在运行时用噪声和周期函数算出来，
顶点 / 片元着色器是独立的 `.vert` / `.frag` 文件，运行时从磁盘读取并编译。

![起点走廊](docs/screenshots/01_start.png)

## 1. 运行

已经编译好的可执行文件：`build/bin/Backrooms.exe`（需在 `build/bin` 目录下运行，着色器在同目录的 `shaders` 里）。构建产物不入库，clone 下来需要按第 2 节自己编译一次。

```bat
cd build\bin
Backrooms.exe
```

操作：

| 按键 | 作用 |
| --- | --- |
| W / A / S / D | 前后左右移动（沿地面走，不会飞起来） |
| 鼠标 | 转向（第一人称，俯仰限制 ±89°） |
| Shift | 加速行走 |
| 滚轮 | 视场角缩放 |
| F5 | 立刻换一张新的随机布局 |
| ESC | 退出 |

标题栏每 0.25 秒刷新一次：`FPS`、`X / Y / Z` 相机坐标、当前随机种子。

截图模式（用于生成说明文档里的场景图，不需要人手操作）：

```bat
Backrooms.exe --shots ..\..\docs\screenshots --seed 20261128
```

程序会在固定随机种子下自动算出 8 个机位（起点、上坡、下坡、岔路口、最长直走廊、
最暗区域、灯管仰视、尽头黑影），逐个渲染成图片后退出。

## 2. 自己编译

依赖：Visual Studio 2022/2026（含 C++ 桌面开发）、CMake ≥ 3.20、Ninja（或直接用 VS 打开 CMake 工程）。

仓库里只放了自己写的代码和文档，两个第三方库不随仓库分发，编译前先补上（版本与作业时一致）：

1. GLFW 3.4：下载 <https://www.glfw.org/download.html> 的 Source 包（`glfw-3.4.zip`），解压后把里面的 `glfw-3.4` 文件夹改名放到 `external/glfw`，即 `external/glfw/CMakeLists.txt` 存在。
2. GLM 0.9.8.5：下载 <https://github.com/g-truc/glm/releases/tag/0.9.8.5> 的 `glm-0.9.8.5.zip`，解压后把里面的 `glm` 文件夹放到 `external/glm/glm`，即 `external/glm/glm/glm.hpp` 存在。

缺这两个库时 CMake 会直接报错并提示缺哪个。补齐后：

```bat
:: 在项目根目录执行
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

也可以直接双击 `build_all.bat`（会自己调用 `vcvars64.bat` 并配置 + 编译）。
GLAD 生成的文件已经随仓库一起放在 `include/glad` 与 `src/glad.c`，不需要重新生成。

## 3. 目录

```
BackroomsProject/
├─ CMakeLists.txt
├─ build_all.bat / rebuild.bat        一键配置 / 增量编译
├─ src/
│  ├─ main.cpp                        世界生成、几何构建、纹理、渲染、碰撞、小地图、截图
│  ├─ glad.c                          GLAD 加载器（自动生成，非手写）
│  ├─ Shader.h / Camera.h             课程提供的着色器与相机封装
├─ shaders/
│  ├─ scene.vert / scene.frag         场景：点光源、指数雾、晕影、高光压缩
│  ├─ flat.vert  / flat.frag          小地图 2D 绘制
├─ include/glad, include/KHR           GLAD 头文件（随仓库）
├─ external/glfw, external/glm        编译前自行放入：GLFW 3.4 源码、GLM 0.9.8.5（见第 2 节，不入库）
├─ docs/
│  ├─ 项目说明.docx / 项目说明.pdf      项目说明文档（含全部场景截图与设计意图）
│  └─ screenshots/                    9 张运行截图
└─ README.md
```

## 4. 硬性约束是怎么落地的

| 要求 | 实现 |
| --- | --- |
| C++ + OpenGL，不用引擎 / 渲染框架 / assimp | 只用 GLFW（窗口与上下文）+ GLAD（函数加载）+ GLM（数学库），几何与渲染管线全部手写 |
| 着色器必须是独立 .vert/.frag 文件，运行时读盘编译 | `Shader` 类用 `ifstream` 读取 `shaders/*.vert/*.frag`，`glCreateShader` 现场编译；`.cpp` 里没有内联 GLSL |
| 禁止外部图片/模型/贴图 | 墙纸、地毯、天花板、灯板、木纹全部在 `gen*Tex()` 里用 hash 值噪声 + fbm + 条纹/网格公式实时算出像素，`glTexImage2D` 上传 |
| 每次启动随机布局，有上坡下坡、平地、≥6 条走廊、多个转角、≥1 个分支，连通可走通 | 17×17 单元、单元 3m 的深度优先迷宫 + 额外打通 14 道内墙形成环路与分支；地面高度由"起点 BFS 深度"驱动的正弦场给出连续坡面 |
| 第一人称 + WASD | `Camera` + 手写水平移动（前后方向取 yaw 的水平投影，WASD 不会飞天） |
| 碰撞 / 边界，不穿墙不掉地不穿天花板 | 网格墙的圆-矩形推出碰撞（半径 0.34m）+ 相机高度始终贴合地面高度场 |
| 雾 | 片元着色器里的指数雾 `1 - exp(-density * dist)`，雾色为暖灰黄 |
| ≥2 个来源明确的点光源，按距离衰减 | 8 盏荧光灯，位置与天花板灯板一一对应，`1/(1+0.085d+0.035d²)` 衰减 |
| 标题栏显示 FPS 与相机坐标，周期刷新 | `glfwSetWindowTitle`，0.25s 一次，附当前随机种子 |
| 右上角俯视小地图 | 第二次渲染，scissor + 独立正交投影，画出墙体轮廓、灯位与玩家红点 |
| 禁止全屏强闪、血腥、强恐 | 只做灯管缓慢的明暗起伏（最暗 10%），无频闪、无血、无肢体、无追逐 |

## 5. 低恐设计（详见 docs/项目说明.docx）

- **灯**：8 盏里 2 盏"接触不良"，缓慢明暗；1 盏换成橙色应急灯，语义上像"这层楼出过事"。
- **光**：灯与灯之间刻意留出照不到的死角，走到那里画面会明显变暗。
- **雾**：长直走廊看不到尽头，只有一团更亮的雾。
- **人迹**：走廊里一把摆正的椅子、死胡同里一扇没有声音的门。
- **黑影**：远端正对着门站着一个人形轮廓，只有剪影，没有细节，也不做任何动作。
- **镜头**：轻微晕影 + 行走时 2cm 的上下起伏，制造"人在呼吸 / 在走"的体感。

## 6. 备注

- 场景为程序化生成，同一个种子必然得到同一张地图，换种子（或按 F5）就是另一张。
- 说明文档中的截图使用种子 `20261128`，可用上面的 `--shots` 命令原样复现。
