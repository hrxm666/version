# Backrooms —— 程序化生成的后室第一视角场景

计算机图形图像处理课程的上机作业。C++ + OpenGL 3.3 Core（GLFW / GLAD / GLM），
场景里没有任何外部模型、图片、贴图、音频：几何全部由代码生成的顶点数据构成，
墙纸、地毯、天花板、灯管面板的纹理在运行时用噪声和周期函数算出，
顶点 / 片元着色器是独立的 `.vert` / `.frag` 文件，运行时从磁盘读取并编译。

**项目的完整自述、实现细节、硬性要求对照、每张截图的设计意图，都在说明文档里：**

- `docs/项目说明.docx`（Word 版，含全部场景截图）
- `docs/项目说明.pdf`（同内容 PDF，便于直接查看）

![起点走廊](docs/screenshots/01_start.png)

## 运行

已经编译好的可执行文件：`build/bin/Backrooms.exe`（需在 `build/bin` 目录下运行，着色器在同目录的 `shaders` 里）。构建产物不入库，clone 下来需要按下节自己编译一次。

```bat
cd build\bin
Backrooms.exe
```

| 按键 | 作用 |
| --- | --- |
| W / A / S / D | 前后左右移动（沿地面走，不会飞起来） |
| 鼠标 | 转向（第一人称，俯仰限制 ±89°） |
| Shift | 加速行走 |
| 滚轮 | 视场角缩放 |
| F5 | 立刻换一张新的随机布局 |
| ESC | 退出 |

标题栏每 0.25 秒刷新一次：`FPS`、`X / Y / Z` 相机坐标、当前随机种子。

截图模式（用来复现说明文档里的场景图，不需要人手操作）：

```bat
Backrooms.exe --shots ..\..\docs\screenshots --seed 20261128
```

程序会在固定随机种子下自动算出 8 个机位（起点、上坡、下坡、岔路口、最长直走廊、
最暗区域、灯管仰视、尽头黑影），逐个渲染成图片后退出。

## 自己编译

依赖：Visual Studio 2022/2026（含 C++ 桌面开发）、CMake ≥ 3.20、Ninja（或直接用 VS 打开 CMake 工程）。

仓库里只放自己写的代码和文档，两个第三方库不随仓库分发，编译前先补上（版本与作业时一致）：

1. GLFW 3.4：下载 <https://www.glfw.org/download.html> 的 Source 包（`glfw-3.4.zip`），解压后把里面的 `glfw-3.4` 文件夹改名放到 `external/glfw`，即 `external/glfw/CMakeLists.txt` 存在。
2. GLM 0.9.8.5：下载 <https://github.com/g-truc/glm/releases/tag/0.9.8.5> 的 `glm-0.9.8.5.zip`，解压后把里面的 `glm` 文件夹放到 `external/glm/glm`，即 `external/glm/glm/glm/glm.hpp` 存在。

缺这两个库时 CMake 会直接报错并提示缺哪个。补齐后：

```bat
:: 在项目根目录执行
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

也可以直接双击 `build_all.bat`（会自己调用 `vcvars64.bat` 并配置 + 编译）。
GLAD 生成的文件已经随仓库一起放在 `include/glad` 与 `src/glad.c`，不需要重新生成。

## 目录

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
├─ external/glfw, external/glm        编译前自行放入：GLFW 3.4 源码、GLM 0.9.8.5（见上，不入库）
├─ docs/
│  ├─ 项目说明.docx / 项目说明.pdf      项目说明文档（含全部场景截图与设计意图）
│  └─ screenshots/                    9 张运行截图
└─ README.md
```

## 备注

- 场景为程序化生成，同一个种子必然得到同一张地图，换种子（或按 F5）就是另一张。
- 说明文档中的截图使用种子 `20261128`，可用上面的 `--shots` 命令原样复现。
