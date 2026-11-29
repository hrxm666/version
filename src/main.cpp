// ============================================================================
//  Backrooms —— 程序化生成的后室第一视角探索 Demo
//  C++ / OpenGL 3.3 Core / GLFW / GLAD / GLM
//
//  硬性约束对应关系：
//   * 全部几何由代码生成的顶点数据构成，无任何外部模型/图片；
//   * 墙纸、地毯、天花板、灯管的纹理全部在运行时用噪声与周期函数算出来；
//   * 顶点/片元着色器是独立的 .vert / .frag 文件，运行时从磁盘读取编译；
//   * 每次启动随机生成迷宫布局，含坡道（上坡/下坡）、平地、多条走廊、
//     多个转角与分支，全空间连通；
//   * 第一人称相机 + WASD + 圆周碰撞检测，不会穿墙、掉地、穿天花板；
//   * 指数雾 + 与场景灯管位置一一对应的点光源（距离衰减）；
//   * 标题栏周期刷新 FPS 与相机坐标，右上角俯视小地图。
// ============================================================================

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")   // 定时器精度，让自己写的 60 帧限速真正准
#endif

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Shader.h"
#include "Camera.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <queue>
#include <random>
#include <string>
#include <thread>
#include <vector>

// ---------------------------------------------------------------------------
//  常量
// ---------------------------------------------------------------------------
const int   GRID     = 17;       // 迷宫单元数（17 x 17，单元 3m，总 51m）
const float CELL     = 3.0f;     // 单元边长
const float WALL_H   = 3.25f;    // 走廊净高
const float EYE_H    = 1.62f;    // 眼睛高度
const float PLAYER_R = 0.34f;    // 玩家碰撞半径
const float WORLD    = GRID * CELL;

const int   SCR_W    = 1280;
const int   SCR_H    = 720;

// ---------------------------------------------------------------------------
//  顶点格式：位置 / 法线 / UV
// ---------------------------------------------------------------------------
struct Vertex { float x, y, z, nx, ny, nz, u, v; };

static inline Vertex mk(glm::vec3 p, glm::vec3 n, glm::vec2 t)
{
    return Vertex{ p.x, p.y, p.z, n.x, n.y, n.z, t.x, t.y };
}

// 加一个四边形（两个三角形），并按法线自动修正绕序，保证背面剔除正确
static void addQuad(std::vector<Vertex>& out,
                    glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d,
                    glm::vec3 n, glm::vec2 ta, glm::vec2 tb, glm::vec2 tc, glm::vec2 td)
{
    if (glm::dot(glm::cross(b - a, d - a), n) < 0.0f) {
        std::swap(b, d);
        std::swap(tb, td);
    }
    out.push_back(mk(a, n, ta)); out.push_back(mk(b, n, tb)); out.push_back(mk(c, n, tc));
    out.push_back(mk(a, n, ta)); out.push_back(mk(c, n, tc)); out.push_back(mk(d, n, td));
}

// 轴对齐盒子（用于椅子和黑影人体）
static void addBox(std::vector<Vertex>& out, glm::vec3 center, glm::vec3 half)
{
    glm::vec3 mn = center - half;
    glm::vec3 mx = center + half;
    float u0 = 0.0f, u1 = 0.6f, v0 = 0.0f, v1 = 0.6f;

    // +X
    addQuad(out, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z},
            {1,0,0}, {u0,v0},{u1,v0},{u1,v1},{u0,v1});
    // -X
    addQuad(out, {mn.x, mn.y, mx.z}, {mn.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mn.x, mx.y, mx.z},
            {-1,0,0}, {u0,v0},{u1,v0},{u1,v1},{u0,v1});
    // +Z
    addQuad(out, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z},
            {0,0,1}, {u0,v0},{u1,v0},{u1,v1},{u0,v1});
    // -Z
    addQuad(out, {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z},
            {0,0,-1}, {u0,v0},{u1,v0},{u1,v1},{u0,v1});
    // +Y
    addQuad(out, {mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z},
            {0,1,0}, {u0,v0},{u1,v0},{u1,v1},{u0,v1});
    // -Y
    addQuad(out, {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z},
            {0,-1,0}, {u0,v0},{u1,v0},{u1,v1},{u0,v1});
}

// ---------------------------------------------------------------------------
 //  运行时噪声（纹理与布局都用它）
// ---------------------------------------------------------------------------
static inline float hash2(int x, int y)
{
    unsigned int h = (unsigned int)(x) * 374761393u + (unsigned int)(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0x00FFFFFFu) / 16777215.0f;
}

static float vnoise(float x, float y)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);
    float a = hash2(xi, yi),     b = hash2(xi + 1, yi);
    float c = hash2(xi, yi + 1), d = hash2(xi + 1, yi + 1);
    return (a * (1 - ux) + b * ux) * (1 - uy) + (c * (1 - ux) + d * ux) * uy;
}

static float fbm(float x, float y, int octaves)
{
    float sum = 0.0f, amp = 0.5f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise(x * freq, y * freq);
        freq *= 2.0f;
        amp *= 0.5f;
    }
    return sum;
}

// ---------------------------------------------------------------------------
//  世界（迷宫 / 高度 / 灯光 / 道具）
// ---------------------------------------------------------------------------
struct LightSource
{
    glm::vec3 pos;
    glm::vec3 color;
    float baseIntensity;
    int   mode;        // 0 稳定 1 呼吸 2 将坏（偶尔暗下去）
    float phase;
    float cur;         // 当前强度（每帧更新）
};

struct World
{
    std::mt19937 rng;
    unsigned int seed = 1;

    // 墙（单元边界）
    bool wallV[GRID + 1][GRID];    // x = i*CELL 处的竖墙，z 属单元列
    bool wallH[GRID][GRID + 1];    // z = j*CELL 处的横墙

    int   cellDist[GRID][GRID];
    float cellH[GRID][GRID];       // 每个单元中心的地面高度
    float gridH[GRID + 1][GRID + 1]; // 网格顶点高度（渲染/碰撞共用）

    glm::ivec2 start{ GRID / 2, GRID / 2 };
    glm::ivec2 figure{ -1, -1 };
    int figureLead = 0;          // 黑影所在的直走廊长度（用于截图机位）

    std::vector<glm::ivec2> lightCells;
    std::vector<LightSource> lights;

    void removeWall(glm::ivec2 a, glm::ivec2 b)
    {
        if (b.x - a.x == 1)      wallV[a.x + 1][a.y] = false;
        else if (b.x - a.x == -1) wallV[a.x][a.y] = false;
        else if (b.y - a.y == 1)  wallH[a.x][a.y + 1] = false;
        else if (b.y - a.y == -1) wallH[a.x][a.y] = false;
    }

    bool isOpen(glm::ivec2 c, int dir) const
    {
        // dir: 0=+x 1=-x 2=+z 3=-z
        if (dir == 0) return c.x < GRID - 1 && !wallV[c.x + 1][c.y];
        if (dir == 1) return c.x > 0        && !wallV[c.x][c.y];
        if (dir == 2) return c.y < GRID - 1 && !wallH[c.x][c.y + 1];
        return c.y > 0 && !wallH[c.x][c.y];
    }

    glm::ivec2 neighbor(glm::ivec2 c, int dir) const
    {
        if (dir == 0) return { c.x + 1, c.y };
        if (dir == 1) return { c.x - 1, c.y };
        if (dir == 2) return { c.x, c.y + 1 };
        return { c.x, c.y - 1 };
    }

    int openCount(glm::ivec2 c) const
    {
        int n = 0;
        for (int d = 0; d < 4; ++d) if (isOpen(c, d)) ++n;
        return n;
    }

    std::vector<int> openDirs(glm::ivec2 c) const
    {
        std::vector<int> r;
        for (int d = 0; d < 4; ++d) if (isOpen(c, d)) r.push_back(d);
        return r;
    }

    // 地面高度（双线性插值，与渲染的网格完全一致）
    float heightAt(float x, float z) const
    {
        float px = glm::clamp(x / CELL, 0.0f, (float)GRID);
        float pz = glm::clamp(z / CELL, 0.0f, (float)GRID);
        int i = (int)std::floor(px); if (i >= GRID) i = GRID - 1;
        int j = (int)std::floor(pz); if (j >= GRID) j = GRID - 1;
        float tx = px - i, tz = pz - j;
        float h00 = gridH[i][j],     h10 = gridH[i + 1][j];
        float h01 = gridH[i][j + 1], h11 = gridH[i + 1][j + 1];
        return (h00 * (1 - tx) + h10 * tx) * (1 - tz) + (h01 * (1 - tx) + h11 * tx) * tz;
    }

    glm::vec3 cellCenter(glm::ivec2 c) const
    {
        float x = (c.x + 0.5f) * CELL, z = (c.y + 0.5f) * CELL;
        return glm::vec3(x, heightAt(x, z), z);
    }

    // === 生成 ===
    void generate(unsigned int newSeed)
    {
        seed = newSeed;
        rng.seed(seed);

        for (int i = 0; i <= GRID; ++i)
            for (int j = 0; j < GRID; ++j) wallV[i][j] = true;
        for (int i = 0; i < GRID; ++i)
            for (int j = 0; j <= GRID; ++j) wallH[i][j] = true;

        // --- 1. 深度优先挖出一条连通迷宫（保证全空间可走通） ---
        bool vis[GRID][GRID] = {};
        std::vector<glm::ivec2> stk;
        start = { GRID / 2 + (int)(rng() % 2) - 1, GRID / 2 + (int)(rng() % 2) - 1 };
        stk.push_back(start);
        vis[start.x][start.y] = true;

        int guard = 0;
        while (!stk.empty() && guard++ < 100000)
        {
            glm::ivec2 c = stk.back();
            std::vector<int> cand;
            for (int d = 0; d < 4; ++d) {
                glm::ivec2 n = neighbor(c, d);
                if (n.x < 0 || n.y < 0 || n.x >= GRID || n.y >= GRID) continue;
                if (!vis[n.x][n.y]) cand.push_back(d);
            }
            if (cand.empty()) { stk.pop_back(); continue; }
            int d = cand[rng() % cand.size()];
            glm::ivec2 n = neighbor(c, d);
            removeWall(c, n);
            vis[n.x][n.y] = true;
            stk.push_back(n);
        }

        // --- 2. 额外打开一些内墙，制造环路与分支（不是纯树状） ---
        int extra = 14;
        for (int k = 0; k < extra; ++k)
        {
            if (rng() % 2 == 0) {
                int x = 1 + (int)(rng() % (GRID - 1));
                int z = (int)(rng() % GRID);
                wallV[x][z] = false;
            } else {
                int x = (int)(rng() % GRID);
                int z = 1 + (int)(rng() % (GRID - 1));
                wallH[x][z] = false;
            }
        }

        // --- 3. 从起点做 BFS，得到每个单元的路径深度 ---
        for (int i = 0; i < GRID; ++i)
            for (int j = 0; j < GRID; ++j) cellDist[i][j] = -1;
        std::queue<glm::ivec2> q;
        q.push(start);
        cellDist[start.x][start.y] = 0;
        while (!q.empty())
        {
            glm::ivec2 c = q.front(); q.pop();
            for (int d = 0; d < 4; ++d)
            {
                if (!isOpen(c, d)) continue;
                glm::ivec2 n = neighbor(c, d);
                if (cellDist[n.x][n.y] != -1) continue;
                cellDist[n.x][n.y] = cellDist[c.x][c.y] + 1;
                q.push(n);
            }
        }

        // --- 4. 依据路径深度给出起伏地面：正弦高度场 => 连续的上下坡与平地 ---
        for (int i = 0; i < GRID; ++i)
            for (int j = 0; j < GRID; ++j)
            {
                int d = std::max(cellDist[i][j], 0);
                float rampIn = std::min(1.0f, d / 2.0f);
                cellH[i][j] = 0.85f * std::sin(0.30f * (float)d) * rampIn;
            }

        // 网格顶点高度 = 相邻单元中心高度的平均 => 平滑坡面，无台阶、无裂缝
        for (int i = 0; i <= GRID; ++i)
            for (int j = 0; j <= GRID; ++j)
            {
                float sum = 0.0f; int cnt = 0;
                for (int di = -1; di <= 0; ++di)
                    for (int dj = -1; dj <= 0; ++dj)
                    {
                        int ci = i + di, cj = j + dj;
                        if (ci < 0 || cj < 0 || ci >= GRID || cj >= GRID) continue;
                        sum += cellH[ci][cj]; ++cnt;
                    }
                gridH[i][j] = sum / (float)std::max(cnt, 1);
            }

        // --- 5. 选择灯位：整体铺开，但刻意留出一块照不到的死角 ---
        lightCells.clear();
        lights.clear();

        std::vector<glm::ivec2> all;
        for (int i = 0; i < GRID; ++i)
            for (int j = 0; j < GRID; ++j)
                if (cellDist[i][j] >= 0) all.push_back({ i, j });

        // 第一盏灯放在离起点 3~8 步、从起点看得见的位置
        glm::ivec2 first = start;
        float bestScore = -1e9f;
        for (auto& c : all)
        {
            int d = cellDist[c.x][c.y];
            if (d < 3 || d > 8) continue;
            if (openCount(c) < 2) continue;
            // 靠近起点但不要太近
            float s = -std::fabs((float)d - 4.5f);
            if (s > bestScore) { bestScore = s; first = c; }
        }
        lightCells.push_back(first);

        // 其余灯用最远点采样，保证走廊里隔一段就有光
        int wantLights = 8;
        while ((int)lightCells.size() < wantLights)
        {
            glm::ivec2 best = all[0];
            float bestD = -1.0f;
            for (auto& c : all)
            {
                float mind = 1e9f;
                for (auto& L : lightCells)
                {
                    float dx = (float)(c.x - L.x), dz = (float)(c.y - L.y);
                    mind = std::min(mind, dx * dx + dz * dz);
                }
                if (mind > bestD) { bestD = mind; best = c; }
            }
            lightCells.push_back(best);
        }

        // 灯属性：颜色偏暖白；其中两盏"将坏"，一盏偏橙（应急灯）
        for (int k = 0; k < (int)lightCells.size(); ++k)
        {
            LightSource L;
            glm::vec3 c3 = cellCenter(lightCells[k]);
            L.pos = glm::vec3(c3.x, c3.y + WALL_H - 0.30f, c3.z);
            L.color = glm::vec3(1.0f, 0.93f, 0.76f);
            L.baseIntensity = 1.90f;
            L.mode = 0;
            L.phase = (float)(rng() % 1000) * 0.01f;
            L.cur = 1.0f;

            if (k == 2 || k == 5) { L.mode = 2; }                 // 接触不良的灯
            if (k == 6) { L.mode = 1; L.color = glm::vec3(1.0f, 0.55f, 0.26f); L.baseIntensity = 0.95f; } // 应急灯
            lights.push_back(L);
        }

        // --- 6. 死胡同尽头的黑影：挑"离得远、而且前面有一条长直走廊"的死角 ---
        figure = { -1, -1 };
        figureLead = 0;
        float figScore = -1e9f;
        for (int i = 0; i < GRID; ++i)
            for (int j = 0; j < GRID; ++j)
            {
                glm::ivec2 c(i, j);
                if (openCount(c) != 1) continue;
                int d = openDirs(c)[0];
                int lead = 0;
                glm::ivec2 cur = c;
                while (lead < 6 && isOpen(cur, d)) { cur = neighbor(cur, d); ++lead; }
                float score = (float)lead * 4.0f + (float)cellDist[i][j] * 0.15f;
                if (score > figScore) { figScore = score; figure = c; figureLead = lead; }
            }
        if (figureLead <= 0) figure = { -1, -1 };
    }
};

// ---------------------------------------------------------------------------
//  CPU 侧几何构建
// ---------------------------------------------------------------------------
struct SceneMesh
{
    std::vector<Vertex> floor, wall, ceil, panel, door, prop, dark;
};

static void buildGeometry(const World& w, SceneMesh& m)
{
    m.floor.clear(); m.wall.clear(); m.ceil.clear();
    m.panel.clear(); m.door.clear(); m.prop.clear(); m.dark.clear();

    // --- 地板 / 天花板：每单元一块，四角取自网格高度，天然连续坡面 ---
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j < GRID; ++j)
        {
            float x0 = i * CELL, x1 = (i + 1) * CELL;
            float z0 = j * CELL, z1 = (j + 1) * CELL;

            glm::vec3 fa(x0, w.gridH[i][j], z0);
            glm::vec3 fb(x0, w.gridH[i][j + 1], z1);
            glm::vec3 fc(x1, w.gridH[i + 1][j + 1], z1);
            glm::vec3 fd(x1, w.gridH[i + 1][j], z0);
            addQuad(m.floor, fa, fb, fc, fd, {0,1,0},
                    {x0 / 2.6f, z0 / 2.6f}, {x0 / 2.6f, z1 / 2.6f},
                    {x1 / 2.6f, z1 / 2.6f}, {x1 / 2.6f, z0 / 2.6f});

            // 天花板与地面平行，走廊净高恒定
            addQuad(m.ceil,
                    {x0, w.gridH[i][j] + WALL_H, z0},
                    {x0, w.gridH[i][j + 1] + WALL_H, z1},
                    {x1, w.gridH[i + 1][j + 1] + WALL_H, z1},
                    {x1, w.gridH[i + 1][j] + WALL_H, z0},
                    {0,-1,0},
                    {x0 / 2.4f, z0 / 2.4f}, {x0 / 2.4f, z1 / 2.4f},
                    {x1 / 2.4f, z1 / 2.4f}, {x1 / 2.4f, z0 / 2.4f});
        }

    // --- 墙：每面墙双面几何。墙顶取两侧单元中较高的天花板高度，墙底伸到较低地面以下，
    //     这样相邻区域地面高度不同时也不会出现缝隙或"半截墙" ---
    for (int i = 0; i <= GRID; ++i)
        for (int j = 0; j < GRID; ++j)
        {
            if (!w.wallV[i][j]) continue;
            float wx = i * CELL;
            float z0 = j * CELL - 0.02f, z1 = (j + 1) * CELL + 0.02f;

            float hA = (i > 0)    ? w.cellH[i - 1][j] : w.cellH[i][j];
            float hB = (i < GRID) ? w.cellH[i][j]     : w.cellH[i - 1][j];
            float yTop = std::max(hA, hB) + WALL_H + 0.10f;
            float yBot = std::min(hA, hB) - 0.70f;

            // 朝 -x
            addQuad(m.wall,
                    {wx, yBot, z0}, {wx, yBot, z1}, {wx, yTop, z1}, {wx, yTop, z0},
                    {-1,0,0},
                    {z0 / 2.2f, yBot / 2.2f}, {z1 / 2.2f, yBot / 2.2f},
                    {z1 / 2.2f, yTop / 2.2f}, {z0 / 2.2f, yTop / 2.2f});
            // 朝 +x
            addQuad(m.wall,
                    {wx, yBot, z1}, {wx, yBot, z0}, {wx, yTop, z0}, {wx, yTop, z1},
                    {1,0,0},
                    {z1 / 2.2f, yBot / 2.2f}, {z0 / 2.2f, yBot / 2.2f},
                    {z0 / 2.2f, yTop / 2.2f}, {z1 / 2.2f, yTop / 2.2f});
        }

    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j <= GRID; ++j)
        {
            if (!w.wallH[i][j]) continue;
            float wz = j * CELL;
            float x0 = i * CELL - 0.02f, x1 = (i + 1) * CELL + 0.02f;

            float hA = (j > 0)    ? w.cellH[i][j - 1] : w.cellH[i][j];
            float hB = (j < GRID) ? w.cellH[i][j]     : w.cellH[i][j - 1];
            float yTop = std::max(hA, hB) + WALL_H + 0.10f;
            float yBot = std::min(hA, hB) - 0.70f;

            // 朝 -z
            addQuad(m.wall,
                    {x1, yBot, wz}, {x0, yBot, wz}, {x0, yTop, wz}, {x1, yTop, wz},
                    {0,0,-1},
                    {x1 / 2.2f, yBot / 2.2f}, {x0 / 2.2f, yBot / 2.2f},
                    {x0 / 2.2f, yTop / 2.2f}, {x1 / 2.2f, yTop / 2.2f});
            // 朝 +z
            addQuad(m.wall,
                    {x0, yBot, wz}, {x1, yBot, wz}, {x1, yTop, wz}, {x0, yTop, wz},
                    {0,0,1},
                    {x0 / 2.2f, yBot / 2.2f}, {x1 / 2.2f, yBot / 2.2f},
                    {x1 / 2.2f, yTop / 2.2f}, {x0 / 2.2f, yTop / 2.2f});
        }

    // --- 荧光灯面板：贴在天花板下 8cm，和点光源位置一一对应 ---
    for (auto& c : w.lightCells)
    {
        glm::vec3 cc = w.cellCenter(c);
        float y = cc.y + WALL_H - 0.08f;
        float hw = 0.85f, hd = 0.28f;
        addQuad(m.panel,
                {cc.x - hw, y, cc.z - hd}, {cc.x - hw, y, cc.z + hd},
                {cc.x + hw, y, cc.z + hd}, {cc.x + hw, y, cc.z - hd},
                {0,-1,0}, {0,0}, {0,1}, {1,1}, {1,0});
    }

    // --- 死胡同里的门：稍内缩的一扇深色门板，暗示"到这里就断了" ---
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j < GRID; ++j)
        {
            glm::ivec2 c(i, j);
            if (w.openCount(c) != 1) continue;
            if ((i * 7 + j * 13) % 3 != 0) continue;  // 只挑一部分死胡同

            int openDir = w.openDirs(c)[0];
            int doorDir = -1;
            // 优先选与走廊相对的墙，其次任一面有邻格的内墙
            int opposite = (openDir == 0) ? 1 : (openDir == 1) ? 0 : (openDir == 2) ? 3 : 2;
            if (!w.isOpen(c, opposite)) doorDir = opposite;
            else {
                for (int d = 0; d < 4; ++d)
                    if (d != openDir && !w.isOpen(c, d)) { doorDir = d; break; }
            }
            if (doorDir < 0) continue;

            glm::vec3 cc = w.cellCenter(c);
            float base = cc.y;
            if (doorDir == 1) {          // 门在 -x 侧的墙
                float wx = c.x * CELL + 0.03f;
                addQuad(m.door,
                        {wx, base, cc.z + 0.65f}, {wx, base, cc.z - 0.65f},
                        {wx, base + 2.15f, cc.z - 0.65f}, {wx, base + 2.15f, cc.z + 0.65f},
                        {1,0,0}, {0,0}, {1,0}, {1,1}, {0,1});
            } else if (doorDir == 0) {   // +x 侧
                float wx = (c.x + 1) * CELL - 0.03f;
                addQuad(m.door,
                        {wx, base, cc.z - 0.65f}, {wx, base, cc.z + 0.65f},
                        {wx, base + 2.15f, cc.z + 0.65f}, {wx, base + 2.15f, cc.z - 0.65f},
                        {-1,0,0}, {0,0}, {1,0}, {1,1}, {0,1});
            } else if (doorDir == 3) {   // -z 侧
                float wz = c.y * CELL + 0.03f;
                addQuad(m.door,
                        {cc.x - 0.65f, base, wz}, {cc.x + 0.65f, base, wz},
                        {cc.x + 0.65f, base + 2.15f, wz}, {cc.x - 0.65f, base + 2.15f, wz},
                        {0,0,1}, {0,0}, {1,0}, {1,1}, {0,1});
            } else {                     // +z 侧
                float wz = (c.y + 1) * CELL - 0.03f;
                addQuad(m.door,
                        {cc.x + 0.65f, base, wz}, {cc.x - 0.65f, base, wz},
                        {cc.x - 0.65f, base + 2.15f, wz}, {cc.x + 0.65f, base + 2.15f, wz},
                        {0,0,-1}, {0,0}, {1,0}, {1,1}, {0,1});
            }
        }

    // --- 道具：走廊里一把被人留下的椅子（低恐细节：有人来过，但人不见了） ---
    {
        glm::ivec2 c = w.start;
        glm::ivec2 prev = c;
        for (int step = 0; step < 2; ++step)
        {
            std::vector<int> od = w.openDirs(c);
            if (od.empty()) break;
            int d = od[(c.x + c.y + step) % (int)od.size()];
            prev = c;
            c = w.neighbor(c, d);
            if (w.openCount(c) < 2) break;
        }
        glm::vec3 cc = w.cellCenter(c);
        float cx2 = cc.x - 0.75f, cz2 = cc.z + 0.55f;
        glm::vec3 base(cx2, w.heightAt(cx2, cz2), cz2);
        addBox(m.prop, base + glm::vec3(0, 0.45f, 0), {0.21f, 0.02f, 0.21f});        // 坐面
        addBox(m.prop, base + glm::vec3(0, 0.22f, -0.18f), {0.022f, 0.22f, 0.022f}); // 椅腿
        addBox(m.prop, base + glm::vec3(0, 0.22f, 0.18f), {0.022f, 0.22f, 0.022f});
        addBox(m.prop, base + glm::vec3(-0.18f, 0.22f, -0.18f), {0.022f, 0.22f, 0.022f});
        addBox(m.prop, base + glm::vec3(-0.18f, 0.22f, 0.18f), {0.022f, 0.22f, 0.022f});
        addBox(m.prop, base + glm::vec3(-0.18f, 0.70f, 0.00f), {0.022f, 0.24f, 0.19f}); // 靠背
    }

    // --- 死胡同尽头的黑影：只占一个人形轮廓，不动、不带任何血腥元素 ---
    if (w.figure.x >= 0)
    {
        glm::vec3 cc = w.cellCenter(w.figure);
        float gy = cc.y;
        glm::vec3 o(cc.x, gy, cc.z);
        addBox(m.dark, o + glm::vec3(-0.075f, 0.44f, 0), {0.052f, 0.44f, 0.055f});   // 左腿
        addBox(m.dark, o + glm::vec3(0.155f, 0.44f, 0), {0.052f, 0.44f, 0.055f});   // 右腿
        addBox(m.dark, o + glm::vec3(0.04f, 1.06f, 0), {0.165f, 0.30f, 0.095f});    // 躯干
        addBox(m.dark, o + glm::vec3(0.04f, 1.46f, 0), {0.095f, 0.115f, 0.085f});   // 头
        addBox(m.dark, o + glm::vec3(-0.155f, 1.02f, 0), {0.038f, 0.26f, 0.042f});  // 左臂
        addBox(m.dark, o + glm::vec3(0.235f, 1.02f, 0), {0.038f, 0.26f, 0.042f});   // 右臂
    }
}

// ---------------------------------------------------------------------------
//  GPU 上传
// ------------------------------------------------------------------------------------------------------------------------------------------
struct GpuMesh
{
    GLuint vao = 0, vbo = 0;
    GLsizei count = 0;
};

static void uploadMesh(GpuMesh& m, const std::vector<Vertex>& verts)
{
    m.count = (GLsizei)verts.size();
    if (m.count == 0) return;
    if (!m.vao) { glGenVertexArrays(1, &m.vao); glGenBuffers(1, &m.vbo); }
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);
}

// ---------------------------------------------------------------------------
//  纹理：全部在运行时由算法生成
// ---------------------------------------------------------------------------
static GLuint makeTexture(int size, const std::vector<unsigned char>& pixels)
{
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

static GLuint genWallpaperTex(int N)
{
    std::vector<unsigned char> px(N * N * 3);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            float clouds = fbm(x * 0.010f, y * 0.010f, 4);
            float fine   = fbm(x * 0.35f, y * 0.35f, 2);
            float stripes = std::sin(x * (2.0f * 3.1415926f / 32.0f));
            float stain  = fbm(x * 0.0045f + 31.0f, y * 0.0038f + 17.0f, 4);
            float stainMask = std::max(0.0f, std::min(1.0f, (stain - 0.52f) / 0.28f));

            float base = 0.72f + stripes * 0.030f + (clouds - 0.5f) * 0.13f + (fine - 0.5f) * 0.045f;
            base -= stainMask * 0.16f;      // 墙纸上的旧渍
            base = std::max(0.10f, base);

            float r = base * 1.12f, g = base * 1.03f, b = base * 0.74f;
            int k = (y * N + x) * 3;
            px[k + 0] = (unsigned char)std::min(255.0f, r * 255.0f);
            px[k + 1] = (unsigned char)std::min(255.0f, g * 255.0f);
            px[k + 2] = (unsigned char)std::min(255.0f, b * 255.0f);
        }
    return makeTexture(N, px);
}

static GLuint genCarpetTex(int N)
{
    std::vector<unsigned char> px(N * N * 3);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            float grain = fbm(x * 0.55f, y * 0.55f, 3);
            float blot  = fbm(x * 0.006f + 5.0f, y * 0.006f + 9.0f, 4);
            float wet   = std::max(0.0f, std::min(1.0f, (blot - 0.58f) / 0.25f));

            float base = 0.40f + (grain - 0.5f) * 0.20f + (blot - 0.5f) * 0.22f;
            base -= wet * 0.13f;            // 地毯上的深色水渍
            base = std::max(0.06f, base);

            int k = (y * N + x) * 3;
            px[k + 0] = (unsigned char)std::min(255.0f, base * 1.28f * 255.0f);
            px[k + 1] = (unsigned char)std::min(255.0f, base * 1.10f * 255.0f);
            px[k + 2] = (unsigned char)std::min(255.0f, base * 0.68f * 255.0f);
        }
    return makeTexture(N, px);
}

static GLuint genCeilingTex(int N)
{
    std::vector<unsigned char> px(N * N * 3);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            float n = fbm(x * 0.020f, y * 0.020f, 3);
            float grid = ((std::fmod((float)x, 128.0f) < 3.0f) || (std::fmod((float)y, 128.0f) < 3.0f)) ? -0.11f : 0.0f;
            float stain = fbm(x * 0.0035f + 3, y * 0.0035f + 11, 4);
            float stainMask = std::max(0.0f, std::min(1.0f, (stain - 0.60f) / 0.22f));

            float base = 0.78f + (n - 0.5f) * 0.10f + grid - stainMask * 0.18f;
            base = std::max(0.12f, base);

            int k = (y * N + x) * 3;
            px[k + 0] = (unsigned char)std::min(255.0f, base * 1.00f * 255.0f);
            px[k + 1] = (unsigned char)std::min(255.0f, base * 0.98f * 255.0f);
            px[k + 2] = (unsigned char)std::min(255.0f, base * 0.86f * 255.0f);
        }
    return makeTexture(N, px);
}

static GLuint genPanelTex(int N)
{
    std::vector<unsigned char> px(N * N * 3);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            // 灯管格栅：横向细条纹 + 四边略暗
            float ribs = (std::fmod((float)y, 64.0f) < 6.0f) ? 0.72f : 1.0f;
            float u = (float)x / (float)N, v = (float)y / (float)N;
            float edge = std::min(std::min(u, 1.0f - u), std::min(v, 1.0f - v));
            float fade = 0.78f + 0.22f * std::min(1.0f, edge * 8.0f);
            float k = ribs * fade * 1.0f;

            int i3 = (y * N + x) * 3;
            px[i3 + 0] = (unsigned char)std::min(255.0f, 255.0f * k);
            px[i3 + 1] = (unsigned char)std::min(255.0f, 250.0f * k);
            px[i3 + 2] = (unsigned char)std::min(255.0f, 228.0f * k);
        }
    return makeTexture(N, px);
}

static GLuint genWoodTex(int N)
{
    std::vector<unsigned char> px(N * N * 3);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            float grain = fbm(x * 0.012f, y * 0.30f, 3);
            float fine  = fbm(x * 0.25f, y * 0.9f, 2);
            float base = 0.26f + (grain - 0.5f) * 0.16f + (fine - 0.5f) * 0.05f;
            base = std::max(0.06f, base);

            int k = (y * N + x) * 3;
            px[k + 0] = (unsigned char)std::min(255.0f, base * 1.32f * 255.0f);
            px[k + 1] = (unsigned char)std::min(255.0f, base * 1.06f * 255.0f);
            px[k + 2] = (unsigned char)std::min(255.0f, base * 0.74f * 255.0f);
        }
    return makeTexture(N, px);
}

// ---------------------------------------------------------------------------
//  小地图（右上角俯视）
// ---------------------------------------------------------------------------
struct FlatBatch
{
    GLuint vao = 0, vbo = 0;
    GLsizei count = 0;
};

static void uploadFlat(FlatBatch& b, const std::vector<Vertex>& v)
{
    b.count = (GLsizei)v.size();
    if (b.count == 0) return;
    glGenVertexArrays(1, &b.vao);
    glGenBuffers(1, &b.vbo);
    glBindVertexArray(b.vao);
    glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Vertex), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

static inline float mapX(float wx) { return (wx / WORLD) * 2.0f - 1.0f; }
static inline float mapY(float wz) { return -((wz / WORLD) * 2.0f - 1.0f); }

static void addFlatQuad(std::vector<Vertex>& out, float x0, float z0, float x1, float z1)
{
    Vertex a{ mapX(x0), mapY(z0), 0, 0, 0, 0, 0, 0 };
    Vertex b{ mapX(x1), mapY(z0), 0, 0, 0, 0, 0, 0 };
    Vertex c{ mapX(x1), mapY(z1), 0, 0, 0, 0, 0, 0 };
    Vertex d{ mapX(x0), mapY(z1), 0, 0, 0, 0, 0, 0 };
    out.push_back(a); out.push_back(b); out.push_back(c);
    out.push_back(a); out.push_back(c); out.push_back(d);
}

// ------------------------------------------------------------------------------------------------------------------------------------------
 //  着色器 uniform 句柄
// ------------------------------------------------------------------------------------------------------------------------------------------
struct SceneUniforms
{
    GLint mvp = -1, texture = -1, useTexture = -1, baseColor = -1, tint = -1, emissive = -1;
    GLint cameraPos = -1, ambient = -1, lightCount = -1, lightPos = -1, lightColor = -1, lightIntensity = -1;
    GLint fogColor = -1, fogDensity = -1, resolution = -1;
};

static SceneUniforms querySceneUniforms(GLuint prog)
{
    SceneUniforms u;
    u.mvp = glGetUniformLocation(prog, "uMVP");
    u.texture = glGetUniformLocation(prog, "uTexture");
    u.useTexture = glGetUniformLocation(prog, "uUseTexture");
    u.baseColor = glGetUniformLocation(prog, "uBaseColor");
    u.tint = glGetUniformLocation(prog, "uTint");
    u.emissive = glGetUniformLocation(prog, "uEmissive");
    u.cameraPos = glGetUniformLocation(prog, "uCameraPos");
    u.ambient = glGetUniformLocation(prog, "uAmbient");
    u.lightCount = glGetUniformLocation(prog, "uLightCount");
    u.lightPos = glGetUniformLocation(prog, "uLightPos");
    u.lightColor = glGetUniformLocation(prog, "uLightColor");
    u.lightIntensity = glGetUniformLocation(prog, "uLightIntensity");
    u.fogColor = glGetUniformLocation(prog, "uFogColor");
    u.fogDensity = glGetUniformLocation(prog, "uFogDensity");
    u.resolution = glGetUniformLocation(prog, "uResolution");
    return u;
}

// ---------------------------------------------------------------------------
//  灯光闪烁（低恐氛围：只让灯变化，不出现全屏闪白）
// ------------------------------------------------------------------------------------------------------------------------------------------
static void updateLights(std::vector<LightSource>& lights, float t)
{
    for (auto& L : lights)
    {
        float I = 1.0f;
        if (L.mode == 0)
            I = 0.97f + 0.03f * std::sin(t * 3.0f + L.phase);
        else if (L.mode == 1)
            I = 0.72f + 0.28f * (0.5f + 0.5f * std::sin(t * 0.55f + L.phase));
        else
        {
            float p = std::sin(t * 2.6f + L.phase) * std::sin(t * 0.63f + L.phase * 2.0f);
            I = 0.55f + 0.45f * (0.5f + 0.5f * std::max(-1.0f, std::min(1.0f, p * 1.6f)));
            if (p < -0.90f) I = 0.10f;     // 偶尔暗一下，幅度有限，不刺眼
        }
        L.cur = I;
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------------
 //  场景绘制
// ------------------------------------------------------------------------------------------------------------------------------------------
static void drawSceneMesh(Shader& sh, const SceneUniforms& u, const GpuMesh& mesh,
                          GLuint tex, int useTex, glm::vec3 tint, float emissive,
                          const glm::mat4& vp,
                          const std::vector<LightSource>& lights,
                          glm::vec3 camPos, glm::vec3 fogColor, float fogDensity)
{
    if (mesh.count == 0) return;
    sh.use();

    float lpos[8 * 3], lcol[8 * 3], lint[8];
    int n = 0;
    for (auto& L : lights)
    {
        if (n >= 8) break;
        lpos[n * 3 + 0] = L.pos.x; lpos[n * 3 + 1] = L.pos.y; lpos[n * 3 + 2] = L.pos.z;
        lcol[n * 3 + 0] = L.color.r; lcol[n * 3 + 1] = L.color.g; lcol[n * 3 + 2] = L.color.b;
        lint[n] = L.baseIntensity * L.cur;
        ++n;
    }

    glUniformMatrix4fv(u.mvp, 1, GL_FALSE, glm::value_ptr(vp));
    glUniform3fv(u.baseColor, 1, glm::value_ptr(tint));
    glUniform3fv(u.tint, 1, glm::value_ptr(tint));
    glUniform1i(u.useTexture, useTex);
    glUniform1f(u.emissive, emissive);
    glUniform3fv(u.cameraPos, 1, glm::value_ptr(camPos));
    glUniform1f(u.ambient, 0.26f);
    glUniform1i(u.lightCount, n);
    glUniform3fv(u.lightPos, n, lpos);
    glUniform3fv(u.lightColor, n, lcol);
    glUniform1fv(u.lightIntensity, n, lint);
    glUniform3fv(u.fogColor, 1, glm::value_ptr(fogColor));
    glUniform1f(u.fogDensity, fogDensity);
    glUniform2f(u.resolution, (float)SCR_W, (float)SCR_H);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(u.texture, 0);

    glBindVertexArray(mesh.vao);
    glDrawArrays(GL_TRIANGLES, 0, mesh.count);
    glBindVertexArray(0);
}

static void drawFlat(const FlatBatch& b, Shader& sh, glm::vec2 offset, float scale, glm::vec4 color)
{
    if (b.count == 0) return;
    sh.use();
    glUniform2f(glGetUniformLocation(sh.ID, "uOffset"), offset.x, offset.y);
    glUniform1f(glGetUniformLocation(sh.ID, "uScale"), scale);
    glUniform4f(glGetUniformLocation(sh.ID, "uColor"), color.r, color.g, color.b, color.a);
    glBindVertexArray(b.vao);
    glDrawArrays(GL_TRIANGLES, 0, b.count);
    glBindVertexArray(0);
}

// 单位方块（给玩家小地图标记用）
static FlatBatch gMarkerQuad;

// ------------------------------------------------------------------------------------------------------------------------------------------
 //  相机碰撞
// ------------------------------------------------------------------------------------------------------------------------------------------
static void resolveCollision(glm::vec3& p, const World& w)
{
    int cx = (int)std::floor(p.x / CELL);
    int cz = (int)std::floor(p.z / CELL);

    for (int pass = 0; pass < 2; ++pass)
    {
        for (int x = cx - 1; x <= cx + 1; ++x)
        {
            if (x < 0 || x > GRID) continue;
            for (int z = cz - 1; z <= cz + 1; ++z)
            {
                if (z < 0 || z >= GRID) continue;
                // 竖向墙：x 固定，z 覆盖 [z*CELL, (z+1)*CELL]
                if (w.wallV[x][z])
                {
                    float wx = x * CELL;
                    float zmin = z * CELL - PLAYER_R, zmax = (z + 1) * CELL + PLAYER_R;
                    if (p.z > zmin && p.z < zmax && std::fabs(p.x - wx) < PLAYER_R)
                        p.x = wx + (p.x > wx ? PLAYER_R : -PLAYER_R);
                }
            }
        }
        for (int z = cz - 1; z <= cz + 1; ++z)
        {
            if (z < 0 || z > GRID) continue;
            for (int x = cx - 1; x <= cx + 1; ++x)
            {
                if (x < 0 || x >= GRID) continue;
                if (w.wallH[x][z])
                {
                    float wz = z * CELL;
                    float xmin = x * CELL - PLAYER_R, xmax = (x + 1) * CELL + PLAYER_R;
                    if (p.x > xmin && p.x < xmax && std::fabs(p.z - wz) < PLAYER_R)
                        p.z = wz + (p.z > wz ? PLAYER_R : -PLAYER_R);
                }
            }
        }
        cx = (int)std::floor(p.x / CELL);
        cz = (int)std::floor(p.z / CELL);
    }

    p.x = glm::clamp(p.x, 0.02f, WORLD - 0.02f);
    p.z = glm::clamp(p.z, 0.02f, WORLD - 0.02f);
}

// ------------------------------------------------------------------------------------------------------------------------------------------
 //  相机预设（截图模式用）
// ------------------------------------------------------------------------------------------------------------------------------------------
struct Shot { std::string name; glm::vec3 pos; float yaw; float pitch; };

static float yawForDir(int dir)
{
    // dir: 0=+x 1=-x 2=+z 3=-z ；yaw 约定 Front.x = cos(yaw), Front.z = sin(yaw)
    if (dir == 0) return 0.0f;
    if (dir == 1) return 180.0f;
    if (dir == 2) return 90.0f;
    return -90.0f;
}

// 相反方向：0<->1, 2<->3
static int oppositeDir(int d) { return d ^ 1; }

static Shot makeCellShot(const World& w, glm::ivec2 c, int dir, const char* name, float pitch = 0.0f)
{
    glm::vec3 cc = w.cellCenter(c);
    Shot s;
    s.name = name;
    s.pos = glm::vec3(cc.x, cc.y + EYE_H, cc.z);
    s.yaw = yawForDir(dir);
    s.pitch = pitch;
    return s;
}

// 在给定单元里挑"看得最远"的开口方向，用作初始视线
static int bestViewDir(const World& w, glm::ivec2 c)
{
    int best = 2, bestRun = -1;
    for (int d : w.openDirs(c))
    {
        int run = 0;
        glm::ivec2 cur = c;
        while (run < 10 && w.isOpen(cur, d)) { cur = w.neighbor(cur, d); ++run; }
        if (run > bestRun) { bestRun = run; best = d; }
    }
    return best;
}

static std::vector<Shot> buildShots(const World& w)
{
    std::vector<Shot> shots;

    // 1. 起点：朝向走廊深处
    int sd = w.openDirs(w.start).empty() ? 0 : bestViewDir(w, w.start);
    shots.push_back(makeCellShot(w, w.start, sd, "01_start"));

    // 2. 上坡 / 3. 下坡：按 3 格走廊内的高差挑最明显的坡道
    int upCellX = w.start.x, upCellZ = w.start.y, upDir = 0, dnCellX = w.start.x, dnCellZ = w.start.y, dnDir = 0;
    float maxUp = -1e9f, maxDn = 1e9f;
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j < GRID; ++j)
            for (int d = 0; d < 4; ++d)
            {
                if (!w.isOpen({ i, j }, d)) continue;
                float h0 = w.cellH[i][j];
                glm::ivec2 cur(i, j);
                float hEnd = h0;
                int run = 0;
                for (int k = 0; k < 3; ++k)
                {
                    if (!w.isOpen(cur, d)) break;
                    cur = w.neighbor(cur, d);
                    hEnd = w.cellH[cur.x][cur.y];
                    ++run;
                }
                if (run < 2) continue;
                float dh = hEnd - h0;
                if (dh > maxUp) { maxUp = dh; upCellX = i; upCellZ = j; upDir = d; }
                if (dh < maxDn) { maxDn = dh; dnCellX = i; dnCellZ = j; dnDir = d; }
            }
    shots.push_back(makeCellShot(w, { upCellX, upCellZ }, upDir, "02_uphill", 0.10f));
    shots.push_back(makeCellShot(w, { dnCellX, dnCellZ }, dnDir, "03_downhill", -0.12f));

    // 4. 岔路口：开口数最多，朝向视野最长的方向
    int jx = w.start.x, jz = w.start.y, jd = 0, jOpen = -1;
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j < GRID; ++j)
        {
            int oc = w.openCount({ i, j });
            if (oc > jOpen) { jOpen = oc; jx = i; jz = j; }
        }
    {
        int bestLen = -1;
        for (int d : w.openDirs({ jx, jz }))
        {
            int len = 0;
            glm::ivec2 c(jx, jz);
            while (w.isOpen(c, d) && len < 12) { c = w.neighbor(c, d); ++len; }
            if (len > bestLen) { bestLen = len; jd = d; }
        }
    }
    shots.push_back(makeCellShot(w, { jx, jz }, jd, "04_junction"));

    // 5. 最长直走廊（体现雾的纵深）
    int lx = w.start.x, lz = w.start.y, ld = 0, bestRun = -1;
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j < GRID; ++j)
            for (int d = 0; d < 4; ++d)
            {
                int run = 0;
                glm::ivec2 c(i, j);
                while (w.isOpen(c, d) && run < 20) { c = w.neighbor(c, d); ++run; }
                if (run > bestRun) { bestRun = run; lx = i; lz = j; ld = d; }
            }
    shots.push_back(makeCellShot(w, { lx, lz }, ld, "05_long_corridor"));

    // 6. 最暗的区域：离所有灯最远的单元
    {
        glm::ivec2 dark = w.start;
        float best = -1.0f;
        for (int i = 0; i < GRID; ++i)
            for (int j = 0; j < GRID; ++j)
            {
                if (w.cellDist[i][j] < 0) continue;
                float mind = 1e9f;
                for (auto& L : w.lightCells)
                {
                    float dx = (float)(i - L.x), dz = (float)(j - L.y);
                    mind = std::min(mind, dx * dx + dz * dz);
                }
                if (mind > best && w.openCount({ i, j }) >= 1) { best = mind; dark = { i, j }; }
            }
        int dd = w.openDirs(dark).empty() ? 0 : w.openDirs(dark)[0];
        shots.push_back(makeCellShot(w, dark, dd, "06_dark_zone", 0.05f));
    }

    // 7. 灯管仰视：站在荧光灯下偏出一点，抬头看灯板与天花板
    {
        glm::ivec2 lc = w.lightCells[0];
        glm::vec3 cc = w.cellCenter(lc);
        int od = w.openDirs(lc).empty() ? 0 : w.openDirs(lc)[0];
        glm::vec3 dirVec = (od == 0) ? glm::vec3(1, 0, 0)
                          : (od == 1) ? glm::vec3(-1, 0, 0)
                          : (od == 2) ? glm::vec3(0, 0, 1)
                                      : glm::vec3(0, 0, -1);
        glm::vec3 p = cc - dirVec * 0.95f;
        p.y = w.heightAt(p.x, p.z) + EYE_H;
        float panelY = cc.y + WALL_H - 0.08f;
        float horiz = 0.95f;
        Shot s;
        s.name = "07_lamp";
        s.pos = p;
        s.yaw = yawForDir(od);
        s.pitch = glm::degrees((float)std::atan2(panelY - p.y, horiz));
        shots.push_back(s);
    }

    // 8. 尽头黑影：沿同一条直走廊退后 2~3 格，回望死胡同
    if (w.figure.x >= 0)
    {
        glm::ivec2 cur = w.figure;
        int dir = w.openDirs(w.figure)[0];
        for (int step = 0; step < 3; ++step)
        {
            if (!w.isOpen(cur, dir)) break;
            cur = w.neighbor(cur, dir);
            if (!w.isOpen(cur, dir)) break;   // 遇到拐角就停，保证视线直达黑影
        }
        glm::vec3 cc = w.cellCenter(cur);
        Shot s;
        s.name = "08_figure";
        s.pos = glm::vec3(cc.x, cc.y + EYE_H, cc.z);
        s.yaw = yawForDir(oppositeDir(dir));
        s.pitch = -0.03f;
        shots.push_back(s);
    }

    return shots;
}

// ------------------------------------------------------------------------------------------------------------------------------------------
 //  PPM 截图输出
// ------------------------------------------------------------------------------------------------------------------------------------------
static void writePPM(const std::string& path, const std::vector<unsigned char>& rgb, int w, int h)
{
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y)   // OpenGL 自下而上，翻转为常规图像顺序
        f.write((const char*)&rgb[(size_t)y * w * 3], w * 3);
}

// ------------------------------------------------------------------------------------------------------------------------------------------
 //  主程序
// ------------------------------------------------------------------------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    std::string shotDir;
    unsigned int seed = (unsigned int)std::time(nullptr);
    std::string shaderDir = "shaders";

    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        if (a == "--shots" && i + 1 < argc) shotDir = argv[++i];
        else if (a == "--seed" && i + 1 < argc) seed = (unsigned int)std::atoi(argv[++i]);
        else if (a == "--shaders" && i + 1 < argc) shaderDir = argv[++i];
    }

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(SCR_W, SCR_H, "Backrooms", nullptr, nullptr);
    if (!window)
    {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(0);   // 垂直同步关掉，改由主循环自己限帧到 60

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    std::cout << "OpenGL: " << glGetString(GL_VERSION) << "\n";
    std::cout << "Renderer: " << glGetString(GL_RENDERER) << "\n";
    std::cout << "Seed: " << seed << "\n";

    Shader sceneShader((shaderDir + "/scene.vert").c_str(), (shaderDir + "/scene.frag").c_str());
    Shader flatShader((shaderDir + "/flat.vert").c_str(), (shaderDir + "/flat.frag").c_str());
    SceneUniforms su = querySceneUniforms(sceneShader.ID);

    World world;
    world.generate(seed);

    SceneMesh smesh;
    buildGeometry(world, smesh);

    GpuMesh floorM, wallM, ceilM, panelM, doorM, propM, darkM;
    uploadMesh(floorM, smesh.floor);
    uploadMesh(wallM, smesh.wall);
    uploadMesh(ceilM, smesh.ceil);
    uploadMesh(panelM, smesh.panel);
    uploadMesh(doorM, smesh.door);
    uploadMesh(propM, smesh.prop);
    uploadMesh(darkM, smesh.dark);

    GLuint texWall = genWallpaperTex(512);
    GLuint texCarpet = genCarpetTex(512);
    GLuint texCeil = genCeilingTex(512);
    GLuint texPanel = genPanelTex(256);
    GLuint texWood = genWoodTex(512);

    // --- 小地图几何 ---
    std::vector<Vertex> mapCells, mapWalls, mapLights;
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j < GRID; ++j)
            addFlatQuad(mapCells, i * CELL, j * CELL, (i + 1) * CELL, (j + 1) * CELL);
    for (int i = 0; i <= GRID; ++i)
        for (int j = 0; j < GRID; ++j)
            if (world.wallV[i][j])
                addFlatQuad(mapWalls, i * CELL - 0.07f, j * CELL, i * CELL + 0.07f, (j + 1) * CELL);
    for (int i = 0; i < GRID; ++i)
        for (int j = 0; j <= GRID; ++j)
            if (world.wallH[i][j])
                addFlatQuad(mapWalls, i * CELL, j * CELL - 0.07f, (i + 1) * CELL, j * CELL + 0.07f);
    for (auto& L : world.lightCells)
    {
        float cx = (L.x + 0.5f) * CELL, cz = (L.y + 0.5f) * CELL;
        addFlatQuad(mapLights, cx - 0.5f, cz - 0.5f, cx + 0.5f, cz + 0.5f);
    }
    FlatBatch mapCellB, mapWallB, mapLightB;
    uploadFlat(mapCellB, mapCells);
    uploadFlat(mapWallB, mapWalls);
    uploadFlat(mapLightB, mapLights);

    // 玩家标记单位方块
    {
        std::vector<Vertex> q;
        q.push_back(Vertex{-1, -1, 0, 0,0,0, 0,0});
        q.push_back(Vertex{ 1, -1, 0, 0,0,0, 0,0});
        q.push_back(Vertex{ 1,  1, 0, 0,0,0, 0,0});
        q.push_back(Vertex{-1, -1, 0, 0,0,0, 0,0});
        q.push_back(Vertex{ 1,  1, 0, 0,0,0, 0,0});
        q.push_back(Vertex{-1,  1, 0, 0,0,0, 0,0});
        uploadFlat(gMarkerQuad, q);
    }

    // --- 离屏 MSAA 帧缓冲（固定内部分辨率，保证截图尺寸稳定） ---
    GLuint msFBO, msColor, msDepth, resolveFBO, resolveTex;
    glGenFramebuffers(1, &msFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, msFBO);
    glGenRenderbuffers(1, &msColor);
    glBindRenderbuffer(GL_RENDERBUFFER, msColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, SCR_W, SCR_H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor);
    glGenRenderbuffers(1, &msDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, msDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH24_STENCIL8, SCR_W, SCR_H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, msDepth);

    glGenFramebuffers(1, &resolveFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, resolveFBO);
    glGenTextures(1, &resolveTex);
    glBindTexture(GL_TEXTURE_2D, resolveTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SCR_W, SCR_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolveTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cout << "FBO incomplete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // --- 相机 ---
    glm::vec3 startPos = world.cellCenter(world.start) + glm::vec3(0, EYE_H, 0);
    Camera camera(startPos);
    int startDir = world.openDirs(world.start).empty() ? 2 : bestViewDir(world, world.start);
    camera.Yaw = yawForDir(startDir);
    camera.Pitch = 0.0f;
    camera.ProcessMouseMovement(0.0f, 0.0f);

    const glm::vec3 fogColor(0.105f, 0.100f, 0.082f);
    const float fogDensity = 0.028f;

    // 渲染一帧的闭包
    auto renderFrame = [&](const Camera& cam, float t)
    {
        glm::mat4 proj = glm::perspective(glm::radians(cam.Zoom), (float)SCR_W / (float)SCR_H, 0.05f, 90.0f);
        glm::mat4 view = glm::lookAt(cam.Position, cam.Position + cam.Front, cam.Up);
        glm::mat4 vp = proj * view;

        updateLights(world.lights, t);

        glBindFramebuffer(GL_FRAMEBUFFER, msFBO);
        glViewport(0, 0, SCR_W, SCR_H);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glDisable(GL_BLEND);
        glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        drawSceneMesh(sceneShader, su, floorM, texCarpet, 1, glm::vec3(1.0f), 0.0f, vp, world.lights, cam.Position, fogColor, fogDensity);
        drawSceneMesh(sceneShader, su, ceilM,  texCeil,   1, glm::vec3(1.0f), 0.0f, vp, world.lights, cam.Position, fogColor, fogDensity);
        drawSceneMesh(sceneShader, su, wallM,  texWall,   1, glm::vec3(1.0f), 0.0f, vp, world.lights, cam.Position, fogColor, fogDensity);
        drawSceneMesh(sceneShader, su, doorM,  texWood,   1, glm::vec3(1.0f), 0.0f, vp, world.lights, cam.Position, fogColor, fogDensity);
        drawSceneMesh(sceneShader, su, propM,  texWood,   1, glm::vec3(1.0f), 0.0f, vp, world.lights, cam.Position, fogColor, fogDensity);
        drawSceneMesh(sceneShader, su, panelM, texPanel,  1, glm::vec3(1.0f), 1.15f, vp, world.lights, cam.Position, fogColor, fogDensity);
        drawSceneMesh(sceneShader, su, darkM,  0,         0, glm::vec3(0.055f), 0.0f, vp, world.lights, cam.Position, fogColor, fogDensity);

        // --- 右上角小地图 ---
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_SCISSOR_TEST);
        int mw = 220, mh = 220;
        int mx = SCR_W - mw - 16, my = SCR_H - mh - 16;
        glScissor(mx, my, mw, mh);
        glViewport(mx, my, mw, mh);
        glClearColor(0.05f, 0.05f, 0.045f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        drawFlat(mapCellB, flatShader, glm::vec2(0.0f), 1.0f, glm::vec4(0.16f, 0.16f, 0.14f, 1.0f));
        drawFlat(mapWallB, flatShader, glm::vec2(0.0f), 1.0f, glm::vec4(0.62f, 0.60f, 0.44f, 1.0f));
        drawFlat(mapLightB, flatShader, glm::vec2(0.0f), 1.0f, glm::vec4(1.0f, 0.94f, 0.72f, 1.0f));

        {
            glm::vec2 ndc(mapX(cam.Position.x), mapY(cam.Position.z));
            drawFlat(gMarkerQuad, flatShader, ndc, 0.012f, glm::vec4(0.95f, 0.35f, 0.25f, 1.0f));
        }

        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, SCR_W, SCR_H);

        // 解析 MSAA
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msFBO);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFBO);
        glBlitFramebuffer(0, 0, SCR_W, SCR_H, 0, 0, SCR_W, SCR_H, GL_COLOR_BUFFER_BIT, GL_NEAREST);

        // 贴到默认帧缓冲
        glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFBO);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        int fbw, fbh;
        glfwGetFramebufferSize(glfwGetCurrentContext(), &fbw, &fbh);
        glBlitFramebuffer(0, 0, SCR_W, SCR_H, 0, 0, fbw, fbh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    };

    // ================= 截图模式 =================
    if (!shotDir.empty())
    {
        std::vector<Shot> shots = buildShots(world);
        std::vector<unsigned char> pixels(SCR_W * SCR_H * 3);

        for (const Shot& s : shots)
        {
            Camera cam(s.pos);
            cam.Yaw = s.yaw;
            cam.Pitch = s.pitch;
            cam.ProcessMouseMovement(0.0f, 0.0f);

            renderFrame(cam, 2.0f);
            glFinish();

            glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFBO);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glReadPixels(0, 0, SCR_W, SCR_H, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            glBindFramebuffer(GL_FRAMEBUFFER, 0);

            std::string path = shotDir + "/" + s.name + ".ppm";
            writePPM(path, pixels, SCR_W, SCR_H);
            std::cout << "saved " << path << std::endl;

            glfwSwapBuffers(window);
            glfwPollEvents();
        }
        std::cout << "shots done." << std::endl;
        glfwTerminate();
        return 0;
    }

    // ================= 交互模式 =================
    glfwSetWindowUserPointer(window, &camera);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported())
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_RAW_MOUSE_MOTION);

    glfwSetCursorPosCallback(window, [](GLFWwindow* win, double xpos, double ypos) {
        static double lastX = 640.0, lastY = 360.0;
        static bool first = true;
        if (first) { lastX = xpos; lastY = ypos; first = false; return; }
        float dx = (float)(xpos - lastX), dy = (float)(lastY - ypos);
        lastX = xpos; lastY = ypos;
        Camera* cam = (Camera*)glfwGetWindowUserPointer(win);
        if (cam) cam->ProcessMouseMovement(dx, dy);
    });

    glfwSetScrollCallback(window, [](GLFWwindow* win, double xo, double yo) {
        Camera* cam = (Camera*)glfwGetWindowUserPointer(win);
        if (cam) cam->ProcessMouseScroll((float)yo);
    });

    std::cout << "WASD 移动 / Shift 加速 / 鼠标转向 / 滚轮缩放 / F5 重新生成布局 / ESC 退出\n";

    double lastTime = glfwGetTime();
    float bob = 0.0f;
    double titleTimer = 0.0;
    int frameCount = 0;

    while (!glfwWindowShouldClose(window))
    {
        auto frameStart = std::chrono::steady_clock::now();
        double now = glfwGetTime();
        float dt = (float)std::min(0.05, now - lastTime);
        lastTime = now;

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        // F5：换一张新的随机布局
        if (glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS)
        {
            unsigned int newSeed = (unsigned int)std::time(nullptr) + (unsigned int)(rand() % 1000);
            world.generate(newSeed);
            buildGeometry(world, smesh);
            uploadMesh(floorM, smesh.floor);
            uploadMesh(wallM, smesh.wall);
            uploadMesh(ceilM, smesh.ceil);
            uploadMesh(panelM, smesh.panel);
            uploadMesh(doorM, smesh.door);
            uploadMesh(propM, smesh.prop);
            uploadMesh(darkM, smesh.dark);

            mapCells.clear(); mapWalls.clear(); mapLights.clear();
            for (int i = 0; i < GRID; ++i)
                for (int j = 0; j < GRID; ++j)
                    addFlatQuad(mapCells, i * CELL, j * CELL, (i + 1) * CELL, (j + 1) * CELL);
            for (int i = 0; i <= GRID; ++i)
                for (int j = 0; j < GRID; ++j)
                    if (world.wallV[i][j])
                        addFlatQuad(mapWalls, i * CELL - 0.07f, j * CELL, i * CELL + 0.07f, (j + 1) * CELL);
            for (int i = 0; i < GRID; ++i)
                for (int j = 0; j <= GRID; ++j)
                    if (world.wallH[i][j])
                        addFlatQuad(mapWalls, i * CELL, j * CELL - 0.07f, (i + 1) * CELL, j * CELL + 0.07f);
            for (auto& L : world.lightCells)
            {
                float cx = (L.x + 0.5f) * CELL, cz = (L.y + 0.5f) * CELL;
                addFlatQuad(mapLights, cx - 0.5f, cz - 0.5f, cx + 0.5f, cz + 0.5f);
            }
            uploadFlat(mapCellB, mapCells);
            uploadFlat(mapWallB, mapWalls);
            uploadFlat(mapLightB, mapLights);

            glm::vec3 p = world.cellCenter(world.start) + glm::vec3(0, EYE_H, 0);
            camera.Position = p;
            int dd = world.openDirs(world.start).empty() ? 2 : bestViewDir(world, world.start);
            camera.Yaw = yawForDir(dd);
            camera.Pitch = 0.0f;
            camera.ProcessMouseMovement(0.f, 0.f);
            std::cout << "new layout, seed " << newSeed << "\n";
            glfwPollEvents();
        }

        // --- 移动 ---
        float speed = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ? 4.2f : 2.55f;
        float v = speed * dt;
        glm::vec3 fwd(std::cos(glm::radians(camera.Yaw)), 0.0f, std::sin(glm::radians(camera.Yaw)));
        fwd = glm::normalize(fwd);
        glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));

        glm::vec3 pos = camera.Position;
        float moving = 0.0f;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) { pos += fwd * v; moving = 1.0f; }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) { pos -= fwd * v; moving = 1.0f; }
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) { pos -= right * v; moving = 1.0f; }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) { pos += right * v; moving = 1.0f; }

        resolveCollision(pos, world);
        pos.y = world.heightAt(pos.x, pos.z) + EYE_H;

        // 走路时的轻微上下起伏（脚步感，不晃眼）
        bob += dt * 6.0f * moving;
        float bobOffset = (moving > 0.0f) ? std::sin(bob) * 0.022f : 0.0f;
        pos.y += bobOffset;

        camera.Position = pos;

        renderFrame(camera, (float)glfwGetTime());
        glfwSwapBuffers(window);
        glfwPollEvents();

        // 标题栏：FPS + 相机坐标，每 0.25s 刷新一次
        ++frameCount;
        titleTimer += dt;
        if (titleTimer >= 0.25)
        {
            float fps = (float)frameCount / (float)titleTimer;
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "Backrooms  |  FPS %.1f  |  X %.2f  Y %.2f  Z %.2f  |  seed %u  |  WASD 移动  F5 重生成",
                          fps, camera.Position.x, camera.Position.y, camera.Position.z, seed);
            glfwSetWindowTitle(window, buf);
            frameCount = 0;
            titleTimer = 0.0;
        }

        // 帧率上限 60，避免 GPU 空转（winmm 的 1ms 定时器精度让 sleep 不再超时）
        const double target = 1.0 / 60.0;
        double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - frameStart).count();
        if (elapsed < target) {
            double remain = target - elapsed;
            if (remain > 0.002)
                std::this_thread::sleep_for(std::chrono::duration<double>(remain - 0.0015));
            while (std::chrono::duration<double>(std::chrono::steady_clock::now() - frameStart).count() < target)
                ;  // 最后 1~2ms 空转，保证帧间隔稳定
        }
    }

    glfwTerminate();
    return 0;
}
