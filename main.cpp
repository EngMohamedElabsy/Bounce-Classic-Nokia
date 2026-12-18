/*
 * Bounce Classic (Nokia) - OpenGL Course Project (Code::Blocks)
 *
 * Sections:
 *  1. Constants & Data Structures
 *  2. Manual Algorithms (Bresenham, Midpoint Circle, 3x3 Matrix, Bezier)
 *  3. Level Loader (levels/level1.txt .. level3.txt)
 *  4. Physics & Collision Resolution
 *  5. Scene & HUD Rendering
 *  6. GLUT Callbacks (Keyboard, Mouse, Timer)
 */

#include <GL/glut.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// Window & World Constants (Lab 2 Convention)
// ============================================================================
int phyWidth = 1000;
int phyHeight = 650;
const float logWidth = 1000.0f;
const float logHeight = 650.0f;
const float HUD_HEIGHT = 60.0f;
const float PLAYFIELD_TOP = logHeight - HUD_HEIGHT; // 590.0f
const float TILE_SIZE = 36.0f;

// ============================================================================
// Basic Data Structures
// ============================================================================
struct Vec2 {
    float x, y;
    Vec2() : x(0.0f), y(0.0f) {}
    Vec2(float xVal, float yVal) : x(xVal), y(yVal) {}
};

struct Color {
    float r, g, b, a;
    Color() : r(1.0f), g(1.0f), b(1.0f), a(1.0f) {}
    Color(float rV, float gV, float bV, float aV = 1.0f)
        : r(rV), g(gV), b(bV), a(aV) {}
};

// Manual 3x3 Homogeneous Matrix (R3)
struct Matrix3x3 {
    float m[3][3];
};

enum TileType {
    TILE_EMPTY = 0,
    TILE_BRICK = 1,
    TILE_SPIKE_UP = 2,
    TILE_SPIKE_DOWN = 3,
    TILE_BOUNCE_PAD = 4,
    TILE_WATER = 5,
    TILE_EXIT = 6
};

enum GameState {
    STATE_MENU = 0,
    STATE_PLAYING = 1,
    STATE_PAUSED = 2,
    STATE_LEVEL_CLEAR = 3,
    STATE_GAME_OVER = 4,
    STATE_VICTORY = 5
};

struct Ball {
    Vec2 pos;
    Vec2 vel;
    float radius;
    bool onGround;
    bool inWater;
    float invulnTimer;
    float coyoteTimer;
    float jumpBufferTimer;
};

struct Ring {
    Vec2 pos;
    float radius;
    bool collected;
};

struct Checkpoint {
    Vec2 pos;
    bool activated;
};

struct Enemy {
    Vec2 pos;
    Vec2 startPos;
    Vec2 endPos;
    float radius;
    float speed;
    float t;
    int dir;
    float angle;
};

struct TempSpring {
    bool active;
    Vec2 pos;
    float timeLeft;
};

struct HUDButton {
    float x, y, w, h;
    const char* label;
    int actionId;
};

enum ButtonAction {
    BTN_PLAY_PAUSE = 1,
    BTN_RESET = 2,
    BTN_LEVEL_1 = 3,
    BTN_LEVEL_2 = 4,
    BTN_LEVEL_3 = 5,
    BTN_HELP = 6
};

struct Level {
    int index;
    std::string name;
    int cols;
    int rows;
    std::vector<std::vector<TileType>> grid;
    Vec2 spawnPoint;
    std::vector<Ring> rings;
    std::vector<Checkpoint> checkpoints;
    std::vector<Enemy> enemies;
    std::vector<std::vector<Vec2>> bezierClouds;
    Color skyTop;
    Color skyBottom;
    Color brickMain;
    Color brickLight;

    float getWorldWidth() const { return cols * TILE_SIZE; }
    TileType getTile(int row, int col) const {
        if (row < 0 || row >= rows || col < 0 || col >= cols) {
            return TILE_BRICK;
        }
        return grid[row][col];
    }
    bool isSolid(int row, int col) const {
        TileType t = getTile(row, col);
        return (t == TILE_BRICK || t == TILE_BOUNCE_PAD);
    }
};

// ============================================================================
// Global Game State
// ============================================================================
Level gLevel;
Ball gBall;
TempSpring gTempSpring;
GameState gState = STATE_MENU;

int gCurrentLevelIndex = 1;
int gMaxLevel = 3;
int gScore = 0;
int gLives = 3;
int gTotalRings = 0;
int gCollectedRings = 0;
float gLevelTimer = 0.0f;
float gGlobalTime = 0.0f;
float gCamX = 0.0f;
float gZoom = 1.0f;
bool gIsFullscreen = false;
Vec2 gRespawnPos;
bool gShowHelp = false;

bool gKeyLeft = false;
bool gKeyRight = false;
bool gKeyJump = false;
bool gKeyDown = false;

std::vector<HUDButton> gHudButtons;

void rebuildHudButtons() {
    gHudButtons.clear();
    float x = 505.0f;
    gHudButtons.push_back({x, PLAYFIELD_TOP + 15.0f, 65.0f, 30.0f, "PLAY", BTN_PLAY_PAUSE});
    x += 71.0f;
    gHudButtons.push_back({x, PLAYFIELD_TOP + 15.0f, 65.0f, 30.0f, "RESET", BTN_RESET});
    x += 74.0f;

    static const char* stageLabels[9] = {"S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8", "S9"};
    for (int i = 1; i <= gMaxLevel && i <= 9; ++i) {
        gHudButtons.push_back({x, PLAYFIELD_TOP + 15.0f, 36.0f, 30.0f, stageLabels[i - 1], 100 + i});
        x += 41.0f;
    }

    gHudButtons.push_back({x + 6.0f, PLAYFIELD_TOP + 15.0f, 70.0f, 30.0f, "RULES", BTN_HELP});
}

int detectAvailableLevels() {
    int count = 0;
    for (int i = 1; i <= 9; ++i) {
        char path[64];
        std::snprintf(path, sizeof(path), "levels/level%d.txt", i);
        std::ifstream f(path);
        if (f.is_open()) {
            count = i;
            f.close();
        } else {
            break;
        }
    }
    return (count >= 3) ? count : 3;
}

// ============================================================================
// Manual Rasterization Algorithms (R2) - Using GL_POINTS
// ============================================================================
void drawBresenhamLine(int x1, int y1, int x2, int y2, float pointSize = 2.0f) {
    int dx = std::abs(x2 - x1);
    int dy = std::abs(y2 - y1);
    int sx = (x1 < x2) ? 1 : -1;
    int sy = (y1 < y2) ? 1 : -1;
    int err = dx - dy;

    glPointSize(pointSize);
    glBegin(GL_POINTS);
    while (true) {
        glVertex2i(x1, y1);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x1 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y1 += sy;
        }
    }
    glEnd();
}

void plotCircleOctants(int xc, int yc, int x, int y) {
    glVertex2i(xc + x, yc + y);
    glVertex2i(xc - x, yc + y);
    glVertex2i(xc + x, yc - y);
    glVertex2i(xc - x, yc - y);
    glVertex2i(xc + y, yc + x);
    glVertex2i(xc - y, yc + x);
    glVertex2i(xc + y, yc - x);
    glVertex2i(xc - y, yc - x);
}

void drawMidpointCircle(int xc, int yc, int r, float pointSize = 2.0f) {
    if (r <= 0) return;
    int x = 0;
    int y = r;
    int p = 1 - r;

    glPointSize(pointSize);
    glBegin(GL_POINTS);
    plotCircleOctants(xc, yc, x, y);
    while (x < y) {
        x++;
        if (p < 0) {
            p += 2 * x + 1;
        } else {
            y--;
            p += 2 * (x - y) + 1;
        }
        plotCircleOctants(xc, yc, x, y);
    }
    glEnd();
}

// ============================================================================
// Manual 2D Homogeneous Matrix 3x3 (R3)
// ============================================================================
Matrix3x3 makeIdentity3x3() {
    Matrix3x3 res = {{{1.0f, 0.0f, 0.0f},
                      {0.0f, 1.0f, 0.0f},
                      {0.0f, 0.0f, 1.0f}}};
    return res;
}

Matrix3x3 makeTranslation3x3(float tx, float ty) {
    Matrix3x3 res = makeIdentity3x3();
    res.m[0][2] = tx;
    res.m[1][2] = ty;
    return res;
}

Matrix3x3 makeRotation3x3(float angleDeg) {
    float rad = angleDeg * static_cast<float>(M_PI) / 180.0f;
    float c = std::cos(rad);
    float s = std::sin(rad);
    Matrix3x3 res = makeIdentity3x3();
    res.m[0][0] = c;  res.m[0][1] = -s;
    res.m[1][0] = s;  res.m[1][1] = c;
    return res;
}

Matrix3x3 makeScaling3x3(float sx, float sy) {
    Matrix3x3 res = makeIdentity3x3();
    res.m[0][0] = sx;
    res.m[1][1] = sy;
    return res;
}

Matrix3x3 multiplyMatrix3x3(const Matrix3x3& a, const Matrix3x3& b) {
    Matrix3x3 res = {{{0.0f, 0.0f, 0.0f},
                      {0.0f, 0.0f, 0.0f},
                      {0.0f, 0.0f, 0.0f}}};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                res.m[i][j] += a.m[i][k] * b.m[k][j];
    return res;
}

Vec2 transformPoint2D(const Matrix3x3& mat, const Vec2& pt) {
    return Vec2(
        mat.m[0][0] * pt.x + mat.m[0][1] * pt.y + mat.m[0][2],
        mat.m[1][0] * pt.x + mat.m[1][1] * pt.y + mat.m[1][2]
    );
}

// ============================================================================
// Bezier Curve Evaluation (Lecture 7 / Lab 10)
// ============================================================================
float binomialCoeff(int n, int k) {
    float res = 1.0f;
    for (int i = 1; i <= k; ++i) {
        res = res * static_cast<float>(n - i + 1) / static_cast<float>(i);
    }
    return res;
}

Vec2 evaluateBezier(const std::vector<Vec2>& pts, float t) {
    int n = static_cast<int>(pts.size()) - 1;
    Vec2 result(0.0f, 0.0f);
    for (int i = 0; i <= n; ++i) {
        float blend = binomialCoeff(n, i) * std::pow(t, i) * std::pow(1.0f - t, n - i);
        result.x += pts[i].x * blend;
        result.y += pts[i].y * blend;
    }
    return result;
}

void drawBezierCurve(const std::vector<Vec2>& pts, int segments = 24) {
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= segments; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(segments);
        Vec2 p = evaluateBezier(pts, t);
        glVertex2f(p.x, p.y);
    }
    glEnd();
}

// ============================================================================
// Level Loading (levels/levelN.txt with built-in fallback)
// ============================================================================
std::vector<std::string> getFallbackLevel(int idx, std::string& outName) {
    if (idx == 1) {
        outName = "Stage 1 - Classic Courtyard";
        return {
            "############################################################",
            "#..........................................................#",
            "#.........................O.......O........................#",
            "#........................###.....###.......................#",
            "#..........................................................#",
            "#.............O...............................O............#",
            "#............###.............C...............###...........#",
            "#...........................###...........................#",
            "#......O............................................O.....#",
            "#..S..###....O....^^.......B.......^^.......O......###..E.#",
            "############################################################",
            "############################################################"
        };
    } else if (idx == 2) {
        outName = "Stage 2 - Water Basin";
        return {
            "############################################################",
            "#......vvvv......................................vvvv......#",
            "#..............O...............O...............O...........#",
            "#.............###.............###.............###..........#",
            "#..........................................................#",
            "#.......O.............C..............B..............O.....#",
            "#......###...........###............###............###....#",
            "#..........................................................#",
            "#.............~~~.............H..............~~~...........#",
            "#..S....O.....~~~.....^^.............^^......~~~.....O...E.#",
            "#############~~~############################~~~###########",
            "#############~~~############################~~~###########"
        };
    } else {
        outName = "Stage 3 - Spike Gauntlet";
        return {
            "############################################################",
            "#.........####...................####......................#",
            "#.........vvvv...................vvvv......................#",
            "#......................O...................O...............#",
            "#....................#####...............#####.............#",
            "#......O.............................................O.....#",
            "#.....###......B.......C........V........B..........###....#",
            "#............###.....###......###......###................#",
            "#..........................................................#",
            "#........O..........H..................H..........O.......#",
            "#.......###......................................###......#",
            "#..S..........^^....O.....^^.......~~~.....^^.........E...#",
            "###################################~~~####################",
            "###################################~~~####################"
        };
    }
}

void applyTheme(const std::string& themeName, int fallbackIndex) {
    if (themeName == "day" || (themeName.empty() && (fallbackIndex % 3 == 1))) {
        gLevel.skyTop = Color(0.52f, 0.80f, 0.98f);
        gLevel.skyBottom = Color(0.80f, 0.93f, 1.00f);
        gLevel.brickMain = Color(0.76f, 0.18f, 0.14f);
        gLevel.brickLight = Color(0.92f, 0.34f, 0.26f);
    } else if (themeName == "cave" || (themeName.empty() && (fallbackIndex % 3 == 2))) {
        gLevel.skyTop = Color(0.20f, 0.32f, 0.56f);
        gLevel.skyBottom = Color(0.42f, 0.58f, 0.80f);
        gLevel.brickMain = Color(0.62f, 0.24f, 0.19f);
        gLevel.brickLight = Color(0.78f, 0.38f, 0.30f);
    } else if (themeName == "forest") {
        gLevel.skyTop = Color(0.32f, 0.72f, 0.68f);
        gLevel.skyBottom = Color(0.72f, 0.92f, 0.84f);
        gLevel.brickMain = Color(0.48f, 0.32f, 0.20f);
        gLevel.brickLight = Color(0.66f, 0.46f, 0.30f);
    } else {
        // "night" or fallback
        gLevel.skyTop = Color(0.10f, 0.16f, 0.34f);
        gLevel.skyBottom = Color(0.22f, 0.32f, 0.54f);
        gLevel.brickMain = Color(0.32f, 0.42f, 0.58f);
        gLevel.brickLight = Color(0.48f, 0.58f, 0.76f);
    }
}

void loadLevel(int levelIndex) {
    if (levelIndex < 1) levelIndex = 1;
    if (levelIndex > gMaxLevel) levelIndex = gMaxLevel;
    gLevel.index = levelIndex;
    gLevel.rings.clear();
    gLevel.checkpoints.clear();
    gLevel.enemies.clear();
    gLevel.bezierClouds.clear();
    gLevel.grid.clear();
    gLevel.spawnPoint = Vec2(2.5f * TILE_SIZE, 2.5f * TILE_SIZE);

    char path[64];
    std::snprintf(path, sizeof(path), "levels/level%d.txt", levelIndex);
    std::ifstream file(path);
    std::vector<std::string> rawLines;
    gLevel.name = "Level";
    std::string themeName;

    if (file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (line.rfind("NAME ", 0) == 0) {
                gLevel.name = line.substr(5);
            } else if (line.rfind("THEME:", 0) == 0 || line.rfind("THEME ", 0) == 0) {
                themeName = line.substr(6);
                while (!themeName.empty() && (themeName[0] == ' ' || themeName[0] == ':')) {
                    themeName.erase(0, 1);
                }
            } else {
                rawLines.push_back(line);
            }
        }
        file.close();
    }

    applyTheme(themeName, levelIndex);

    if (rawLines.empty()) {
        rawLines = getFallbackLevel(levelIndex, gLevel.name);
    }

    gLevel.rows = static_cast<int>(rawLines.size());
    gLevel.cols = 0;
    for (const auto& l : rawLines) {
        if (static_cast<int>(l.size()) > gLevel.cols) {
            gLevel.cols = static_cast<int>(l.size());
        }
    }

    gLevel.grid.assign(gLevel.rows, std::vector<TileType>(gLevel.cols, TILE_EMPTY));

    for (int fileRow = 0; fileRow < gLevel.rows; ++fileRow) {
        int r = gLevel.rows - 1 - fileRow;
        const std::string& line = rawLines[fileRow];
        for (int c = 0; c < static_cast<int>(line.size()); ++c) {
            char ch = line[c];
            float cx = (c + 0.5f) * TILE_SIZE;
            float cy = (r + 0.5f) * TILE_SIZE;

            if (ch == '#') gLevel.grid[r][c] = TILE_BRICK;
            else if (ch == '^') gLevel.grid[r][c] = TILE_SPIKE_UP;
            else if (ch == 'v') gLevel.grid[r][c] = TILE_SPIKE_DOWN;
            else if (ch == 'B') gLevel.grid[r][c] = TILE_BOUNCE_PAD;
            else if (ch == '~') gLevel.grid[r][c] = TILE_WATER;
            else if (ch == 'E') gLevel.grid[r][c] = TILE_EXIT;
            else if (ch == 'S') gLevel.spawnPoint = Vec2(cx, cy);
            else if (ch == 'O') {
                Ring ring;
                ring.pos = Vec2(cx, cy);
                ring.radius = 15.0f;
                ring.collected = false;
                gLevel.rings.push_back(ring);
            } else if (ch == 'C') {
                Checkpoint cp;
                cp.pos = Vec2(cx, cy);
                cp.activated = false;
                gLevel.checkpoints.push_back(cp);
            } else if (ch == 'H') {
                Enemy en;
                en.pos = Vec2(cx, cy);
                en.startPos = Vec2(cx - 2.4f * TILE_SIZE, cy);
                en.endPos = Vec2(cx + 2.4f * TILE_SIZE, cy);
                en.radius = 14.0f;
                en.speed = 0.55f;
                en.t = 0.5f;
                en.dir = 1;
                en.angle = 0.0f;
                gLevel.enemies.push_back(en);
            } else if (ch == 'V') {
                Enemy en;
                en.pos = Vec2(cx, cy);
                en.startPos = Vec2(cx, cy - 2.0f * TILE_SIZE);
                en.endPos = Vec2(cx, cy + 2.0f * TILE_SIZE);
                en.radius = 14.0f;
                en.speed = 0.65f;
                en.t = 0.5f;
                en.dir = 1;
                en.angle = 0.0f;
                gLevel.enemies.push_back(en);
            }
        }
    }

    // Smooth decorative Bezier hills along the lower background
    for (float x = 0.0f; x < gLevel.getWorldWidth(); x += 500.0f) {
        std::vector<Vec2> hill;
        hill.push_back(Vec2(x, 40.0f));
        hill.push_back(Vec2(x + 140.0f, 210.0f));
        hill.push_back(Vec2(x + 360.0f, 210.0f));
        hill.push_back(Vec2(x + 500.0f, 40.0f));
        gLevel.bezierClouds.push_back(hill);
    }
}

// ============================================================================
// Game Initialization & Reset
// ============================================================================
void resetBallTo(const Vec2& pos) {
    gBall.pos = pos;
    gBall.vel = Vec2(0.0f, 0.0f);
    gBall.radius = 14.0f;
    gBall.onGround = false;
    gBall.inWater = false;
    gBall.invulnTimer = 1.2f;
    gBall.coyoteTimer = 0.0f;
    gBall.jumpBufferTimer = 0.0f;
}

void startLevel(int levelIndex, bool resetAll) {
    gCurrentLevelIndex = levelIndex;
    loadLevel(levelIndex);
    gTotalRings = static_cast<int>(gLevel.rings.size());
    gCollectedRings = 0;
    gLevelTimer = 0.0f;
    gRespawnPos = gLevel.spawnPoint;
    gTempSpring.active = false;
    gTempSpring.timeLeft = 0.0f;

    if (resetAll) {
        gScore = 0;
        gLives = 3;
    }

    resetBallTo(gRespawnPos);
    gBall.invulnTimer = 0.0f;
    gCamX = 0.0f;
}

void initGame() {
    gMaxLevel = detectAvailableLevels();
    rebuildHudButtons();
    startLevel(1, true);
    gState = STATE_MENU;
}

void damageBall() {
    if (gBall.invulnTimer > 0.0f) return;
    gLives--;
    if (gLives <= 0) {
        gLives = 0;
        gState = STATE_GAME_OVER;
        gHudButtons[0].label = "PLAY";
    } else {
        resetBallTo(gRespawnPos);
    }
}

// ============================================================================
// Rock-Solid Physics & Circle-vs-Tile Collision Resolution
// ============================================================================
void resolveCollisions() {
    // 2-pass closest-point circle-vs-AABB resolution prevents falling through
    // floors or sticking on brick seams/corners!
    gBall.onGround = false;

    for (int pass = 0; pass < 2; ++pass) {
        int minCol = static_cast<int>(std::floor((gBall.pos.x - gBall.radius) / TILE_SIZE)) - 1;
        int maxCol = static_cast<int>(std::floor((gBall.pos.x + gBall.radius) / TILE_SIZE)) + 1;
        int minRow = static_cast<int>(std::floor((gBall.pos.y - gBall.radius) / TILE_SIZE)) - 1;
        int maxRow = static_cast<int>(std::floor((gBall.pos.y + gBall.radius) / TILE_SIZE)) + 1;

        for (int r = minRow; r <= maxRow; ++r) {
            for (int c = minCol; c <= maxCol; ++c) {
                if (!gLevel.isSolid(r, c)) continue;

                float left = c * TILE_SIZE;
                float right = (c + 1) * TILE_SIZE;
                float bottom = r * TILE_SIZE;
                float top = (r + 1) * TILE_SIZE;

                float closestX = std::max(left, std::min(gBall.pos.x, right));
                float closestY = std::max(bottom, std::min(gBall.pos.y, top));

                float dx = gBall.pos.x - closestX;
                float dy = gBall.pos.y - closestY;
                float distSq = dx * dx + dy * dy;

                if (distSq < (gBall.radius + 1.5f) * (gBall.radius + 1.5f)) {
                    float dist = std::sqrt(distSq);
                    float nx = 0.0f, ny = 1.0f;

                    if (dist > 0.0001f) {
                        nx = dx / dist;
                        ny = dy / dist;
                    }

                    // Ground detection within 1.5px tolerance so standing still keeps onGround = true
                    if (ny > 0.5f && gBall.vel.y <= 5.0f) {
                        gBall.onGround = true;
                    }

                    if (distSq < gBall.radius * gBall.radius) {
                        float penetration = (dist > 0.0001f) ? (gBall.radius - dist) : gBall.radius;

                        // Push ball out of tile
                        gBall.pos.x += nx * penetration;
                        gBall.pos.y += ny * penetration;

                        // Landing on top of a tile
                        if (ny > 0.5f) {
                            gBall.onGround = true;
                            if (gLevel.getTile(r, c) == TILE_BOUNCE_PAD) {
                                gBall.vel.y = 700.0f;
                                gBall.onGround = false;
                            } else if (gBall.vel.y < -170.0f && !gKeyDown) {
                                gBall.vel.y = -gBall.vel.y * 0.42f;
                            } else if (gBall.vel.y < 0.0f) {
                                gBall.vel.y = 0.0f;
                            }
                        } else if (ny < -0.5f) {
                            // Hitting ceiling
                            if (gBall.vel.y > 0.0f) gBall.vel.y = 0.0f;
                        } else if (std::abs(nx) > 0.5f) {
                            // Hitting side wall
                            if ((nx > 0.0f && gBall.vel.x < 0.0f) || (nx < 0.0f && gBall.vel.x > 0.0f)) {
                                gBall.vel.x = 0.0f;
                            }
                        }
                    }
                }
            }
        }
    }

    // Clamp inside world bounds just in case
    float maxWorldX = gLevel.getWorldWidth() - TILE_SIZE - gBall.radius;
    if (gBall.pos.x < TILE_SIZE + gBall.radius) gBall.pos.x = TILE_SIZE + gBall.radius;
    if (gBall.pos.x > maxWorldX) gBall.pos.x = maxWorldX;
    if (gBall.pos.y < TILE_SIZE + gBall.radius) {
        gBall.pos.y = TILE_SIZE + gBall.radius;
        gBall.vel.y = 0.0f;
        gBall.onGround = true;
    }

    // Check mouse-placed temporary spring pad
    if (gTempSpring.active && gBall.vel.y <= 0.0f) {
        if (std::abs(gBall.pos.x - gTempSpring.pos.x) < 22.0f + gBall.radius * 0.5f &&
            gBall.pos.y >= gTempSpring.pos.y &&
            gBall.pos.y - gTempSpring.pos.y < 10.0f + gBall.radius) {
            gBall.vel.y = 620.0f;
            gBall.onGround = false;
        }
    }

    // Check water, spikes, and exit gate
    gBall.inWater = false;
    int cr = static_cast<int>(std::floor(gBall.pos.y / TILE_SIZE));
    int cc = static_cast<int>(std::floor(gBall.pos.x / TILE_SIZE));

    for (int r = cr - 1; r <= cr + 1; ++r) {
        for (int c = cc - 1; c <= cc + 1; ++c) {
            TileType tile = gLevel.getTile(r, c);
            float tx = (c + 0.5f) * TILE_SIZE;
            float ty = (r + 0.5f) * TILE_SIZE;

            if (tile == TILE_WATER) {
                if (std::abs(gBall.pos.x - tx) < TILE_SIZE * 0.5f + gBall.radius * 0.3f &&
                    std::abs(gBall.pos.y - ty) < TILE_SIZE * 0.5f + gBall.radius * 0.3f) {
                    gBall.inWater = true;
                }
            } else if (tile == TILE_SPIKE_UP || tile == TILE_SPIKE_DOWN) {
                if (std::abs(gBall.pos.x - tx) < TILE_SIZE * 0.36f + gBall.radius * 0.45f &&
                    std::abs(gBall.pos.y - ty) < TILE_SIZE * 0.34f + gBall.radius * 0.45f) {
                    damageBall();
                }
            } else if (tile == TILE_EXIT && gCollectedRings >= gTotalRings) {
                if (std::abs(gBall.pos.x - tx) < TILE_SIZE * 0.5f + gBall.radius &&
                    std::abs(gBall.pos.y - (ty + 8.0f)) < TILE_SIZE * 0.7f + gBall.radius) {
                    gScore += 500 + gLives * 100;
                    if (gCurrentLevelIndex < gMaxLevel) {
                        gState = STATE_LEVEL_CLEAR;
                    } else {
                        gState = STATE_VICTORY;
                    }
                    gHudButtons[0].label = "PLAY";
                }
            }
        }
    }

    // Collect Golden Rings
    for (auto& ring : gLevel.rings) {
        if (ring.collected) continue;
        float dx = gBall.pos.x - ring.pos.x;
        float dy = gBall.pos.y - ring.pos.y;
        float hitR = gBall.radius + ring.radius;
        if (dx * dx + dy * dy <= hitR * hitR) {
            ring.collected = true;
            gCollectedRings++;
            gScore += 100;
        }
    }

    // Activate Checkpoints
    for (auto& cp : gLevel.checkpoints) {
        if (cp.activated) continue;
        float dx = gBall.pos.x - cp.pos.x;
        float dy = gBall.pos.y - cp.pos.y;
        if (dx * dx + dy * dy <= (gBall.radius + 14.0f) * (gBall.radius + 14.0f)) {
            cp.activated = true;
            gRespawnPos = cp.pos;
            gScore += 50;
        }
    }

    // Enemy Collisions
    for (const auto& en : gLevel.enemies) {
        float dx = gBall.pos.x - en.pos.x;
        float dy = gBall.pos.y - en.pos.y;
        float hitR = gBall.radius + en.radius * 0.85f;
        if (dx * dx + dy * dy <= hitR * hitR) {
            damageBall();
        }
    }
}

void updateGame(float dt) {
    gGlobalTime += dt;
    if (gState != STATE_PLAYING) return;

    gLevelTimer += dt;
    if (gBall.invulnTimer > 0.0f) {
        gBall.invulnTimer -= dt;
        if (gBall.invulnTimer < 0.0f) gBall.invulnTimer = 0.0f;
    }

    // Horizontal movement
    float accel = gBall.onGround ? 1300.0f : 900.0f;
    float maxSpeed = gBall.inWater ? 185.0f : 265.0f;

    if (gKeyLeft) {
        gBall.vel.x -= accel * dt;
    } else if (gKeyRight) {
        gBall.vel.x += accel * dt;
    } else {
        gBall.vel.x *= (gBall.onGround ? 0.84f : 0.96f);
        if (std::abs(gBall.vel.x) < 4.0f) gBall.vel.x = 0.0f;
    }
    if (gBall.vel.x > maxSpeed) gBall.vel.x = maxSpeed;
    if (gBall.vel.x < -maxSpeed) gBall.vel.x = -maxSpeed;

    // Gravity & jumping with coyote time + jump buffer for crisp response
    if (gBall.onGround) {
        gBall.coyoteTimer = 0.12f;
    } else if (gBall.coyoteTimer > 0.0f) {
        gBall.coyoteTimer -= dt;
    }

    if (gKeyJump) {
        gBall.jumpBufferTimer = 0.12f;
    } else if (gBall.jumpBufferTimer > 0.0f) {
        gBall.jumpBufferTimer -= dt;
    }

    if (gBall.inWater) {
        if (gKeyDown) {
            gBall.vel.y -= 920.0f * dt;
            if (gBall.vel.y < -280.0f) gBall.vel.y = -280.0f;
        } else {
            gBall.vel.y += 180.0f * dt;
            gBall.vel.y *= 0.96f;
            if (gKeyJump && gBall.vel.y < 240.0f) {
                gBall.vel.y = 260.0f;
            }
        }
    } else {
        gBall.vel.y -= (gKeyDown ? 1900.0f : 960.0f) * dt;
        if (gBall.jumpBufferTimer > 0.0f && gBall.coyoteTimer > 0.0f) {
            gBall.vel.y = 540.0f;
            gBall.onGround = false;
            gBall.coyoteTimer = 0.0f;
            gBall.jumpBufferTimer = 0.0f;
        }
    }

    // Sub-step movement in 2 small steps so the ball never tunnels through tiles
    for (int step = 0; step < 2; ++step) {
        gBall.pos.x += gBall.vel.x * (dt * 0.5f);
        gBall.pos.y += gBall.vel.y * (dt * 0.5f);
        resolveCollisions();
    }

    // Update patrolling enemies
    for (auto& en : gLevel.enemies) {
        en.t += en.dir * en.speed * dt;
        if (en.t >= 1.0f) { en.t = 1.0f; en.dir = -1; }
        else if (en.t <= 0.0f) { en.t = 0.0f; en.dir = 1; }
        en.pos.x = en.startPos.x + (en.endPos.x - en.startPos.x) * en.t;
        en.pos.y = en.startPos.y + (en.endPos.y - en.startPos.y) * en.t;
        en.angle += 120.0f * dt;
    }

    // Update temporary spring pad
    if (gTempSpring.active) {
        gTempSpring.timeLeft -= dt;
        if (gTempSpring.timeLeft <= 0.0f) gTempSpring.active = false;
    }

    // Smooth camera follow
    float targetCamX = gBall.pos.x - logWidth * 0.42f;
    float maxCamX = std::max(0.0f, gLevel.getWorldWidth() - logWidth);
    if (targetCamX < 0.0f) targetCamX = 0.0f;
    if (targetCamX > maxCamX) targetCamX = maxCamX;
    gCamX += (targetCamX - gCamX) * 0.15f;
}

// ============================================================================
// Simple & Authentic Nokia Bounce Rendering
// ============================================================================
void drawBitmapText(float x, float y, const char* text, void* font = GLUT_BITMAP_HELVETICA_18) {
    glRasterPos2f(x, y);
    for (int i = 0; text[i] != '\0'; ++i) {
        glutBitmapCharacter(font, text[i]);
    }
}

void drawFilledCircle(float cx, float cy, float r, int segments = 24) {
    glBegin(GL_POLYGON);
    for (int i = 0; i < segments; ++i) {
        float theta = 2.0f * static_cast<float>(M_PI) * i / segments;
        glVertex2f(cx + r * std::cos(theta), cy + r * std::sin(theta));
    }
    glEnd();
}

void drawSkyAndClouds() {
    glDisable(GL_BLEND);
    glBegin(GL_QUADS);
    glColor3f(gLevel.skyBottom.r, gLevel.skyBottom.g, gLevel.skyBottom.b);
    glVertex2f(0.0f, 0.0f);
    glVertex2f(logWidth, 0.0f);
    glColor3f(gLevel.skyTop.r, gLevel.skyTop.g, gLevel.skyTop.b);
    glVertex2f(logWidth, PLAYFIELD_TOP);
    glVertex2f(0.0f, PLAYFIELD_TOP);
    glEnd();

    // Rolling Bezier hills in the background (solid color, no alpha bleeding)
    glPushMatrix();
    glTranslatef(-gCamX * 0.25f, 0.0f, 0.0f);
    if (gLevel.index == 1) glColor3f(0.55f, 0.82f, 0.60f);
    else if (gLevel.index == 2) glColor3f(0.26f, 0.42f, 0.66f);
    else glColor3f(0.14f, 0.22f, 0.42f);
    for (const auto& hill : gLevel.bezierClouds) {
        glBegin(GL_POLYGON);
        for (int i = 0; i <= 20; ++i) {
            float t = static_cast<float>(i) / 20.0f;
            Vec2 p = evaluateBezier(hill, t);
            glVertex2f(p.x, p.y);
        }
        glEnd();
    }
    glPopMatrix();
}

void drawBrickTile(float x, float y) {
    glColor3f(gLevel.brickMain.r, gLevel.brickMain.g, gLevel.brickMain.b);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + TILE_SIZE, y);
    glVertex2f(x + TILE_SIZE, y + TILE_SIZE);
    glVertex2f(x, y + TILE_SIZE);
    glEnd();

    // Simple classic Nokia mortar lines (GL_LINES)
    glColor3f(0.22f, 0.08f, 0.06f);
    glBegin(GL_LINES);
    glVertex2f(x, y + TILE_SIZE * 0.5f);
    glVertex2f(x + TILE_SIZE, y + TILE_SIZE * 0.5f);
    glVertex2f(x + TILE_SIZE * 0.5f, y + TILE_SIZE * 0.5f);
    glVertex2f(x + TILE_SIZE * 0.5f, y + TILE_SIZE);
    glVertex2f(x + TILE_SIZE * 0.25f, y);
    glVertex2f(x + TILE_SIZE * 0.25f, y + TILE_SIZE * 0.5f);
    glVertex2f(x + TILE_SIZE * 0.75f, y);
    glVertex2f(x + TILE_SIZE * 0.75f, y + TILE_SIZE * 0.5f);
    glEnd();

    // Subtle top highlight
    glColor3f(gLevel.brickLight.r, gLevel.brickLight.g, gLevel.brickLight.b);
    glBegin(GL_LINES);
    glVertex2f(x, y + TILE_SIZE - 1);
    glVertex2f(x + TILE_SIZE, y + TILE_SIZE - 1);
    glEnd();
}

void drawSpikeTile(float x, float y, bool up) {
    float half = TILE_SIZE * 0.5f;
    for (int i = 0; i < 2; ++i) {
        float sx = x + i * half;
        // Crisp metallic spike body
        glColor3f(0.84f, 0.86f, 0.90f);
        glBegin(GL_TRIANGLES);
        if (up) {
            glVertex2f(sx + 2.0f, y);
            glVertex2f(sx + half - 2.0f, y);
            glVertex2f(sx + half * 0.5f, y + TILE_SIZE * 0.82f);
        } else {
            glVertex2f(sx + 2.0f, y + TILE_SIZE);
            glVertex2f(sx + half - 2.0f, y + TILE_SIZE);
            glVertex2f(sx + half * 0.5f, y + TILE_SIZE * 0.18f);
        }
        glEnd();

        // Dark outline so spikes pop against any sky
        glColor3f(0.20f, 0.12f, 0.14f);
        glBegin(GL_LINE_LOOP);
        if (up) {
            glVertex2f(sx + 2.0f, y);
            glVertex2f(sx + half - 2.0f, y);
            glVertex2f(sx + half * 0.5f, y + TILE_SIZE * 0.82f);
        } else {
            glVertex2f(sx + 2.0f, y + TILE_SIZE);
            glVertex2f(sx + half - 2.0f, y + TILE_SIZE);
            glVertex2f(sx + half * 0.5f, y + TILE_SIZE * 0.18f);
        }
        glEnd();
    }
}

void drawBouncePadTile(float x, float y) {
    // Simple classic Nokia bounce pad: dark base + spring line + yellow top
    glColor3f(0.25f, 0.25f, 0.32f);
    glBegin(GL_QUADS);
    glVertex2f(x + 2, y);
    glVertex2f(x + TILE_SIZE - 2, y);
    glVertex2f(x + TILE_SIZE - 2, y + 10.0f);
    glVertex2f(x + 2, y + 10.0f);
    glEnd();

    // Simple zigzag spring (GL_LINE_STRIP)
    glColor3f(0.90f, 0.90f, 0.95f);
    glLineWidth(2.0f);
    glBegin(GL_LINE_STRIP);
    glVertex2f(x + 10, y + 10);
    glVertex2f(x + 30, y + 17);
    glVertex2f(x + 10, y + 23);
    glVertex2f(x + 30, y + 30);
    glEnd();
    glLineWidth(1.0f);

    // Yellow bounce top
    glColor3f(0.98f, 0.82f, 0.15f);
    glBegin(GL_QUADS);
    glVertex2f(x + 2, y + 30.0f);
    glVertex2f(x + TILE_SIZE - 2, y + 30.0f);
    glVertex2f(x + TILE_SIZE - 2, y + TILE_SIZE);
    glVertex2f(x + 2, y + TILE_SIZE);
    glEnd();
}

void drawWaterTile(float x, float y, bool hasWaterAbove) {
    float topY = hasWaterAbove ? (y + TILE_SIZE) : (y + TILE_SIZE - 4.0f);
    glEnable(GL_BLEND);
    glColor4f(0.18f, 0.65f, 0.98f, 0.48f);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + TILE_SIZE, y);
    glVertex2f(x + TILE_SIZE, topY);
    glVertex2f(x, topY);
    glEnd();

    if (!hasWaterAbove) {
        glColor4f(0.75f, 0.94f, 1.00f, 0.85f);
        glLineWidth(2.0f);
        glBegin(GL_LINES);
        glVertex2f(x, topY);
        glVertex2f(x + TILE_SIZE, topY);
        glEnd();
        glLineWidth(1.0f);
    }
    glDisable(GL_BLEND);
}

void drawExitGate(float x, float y, bool unlocked) {
    glColor3f(0.22f, 0.24f, 0.30f);
    glBegin(GL_QUADS);
    glVertex2f(x + 2, y);
    glVertex2f(x + TILE_SIZE - 2, y);
    glVertex2f(x + TILE_SIZE - 2, y + TILE_SIZE * 1.4f);
    glVertex2f(x + 2, y + TILE_SIZE * 1.4f);
    glEnd();

    if (unlocked) glColor3f(0.15f, 0.82f, 0.35f);
    else glColor3f(0.55f, 0.15f, 0.15f);

    glBegin(GL_QUADS);
    glVertex2f(x + 7, y + 2);
    glVertex2f(x + TILE_SIZE - 7, y + 2);
    glVertex2f(x + TILE_SIZE - 7, y + TILE_SIZE * 1.4f - 5);
    glVertex2f(x + 7, y + TILE_SIZE * 1.4f - 5);
    glEnd();

    // Gate bars using manual Bresenham Line Algorithm (R2)
    if (!unlocked) {
        glColor3f(0.88f, 0.88f, 0.92f);
        for (int bx = 12; bx <= 28; bx += 8) {
            drawBresenhamLine(static_cast<int>(x + bx), static_cast<int>(y + 3),
                              static_cast<int>(x + bx), static_cast<int>(y + TILE_SIZE * 1.4f - 6), 2.0f);
        }
    }

    // Clear "EXIT" label above the gate (R7)
    glColor3f(1.0f, 1.0f, 1.0f);
    drawBitmapText(x + 5.0f, y + TILE_SIZE * 1.4f + 5.0f, "EXIT", GLUT_BITMAP_HELVETICA_12);
}

void drawRings() {
    for (const auto& ring : gLevel.rings) {
        if (ring.collected) continue;

        // Classic Nokia vertical golden hoop (simple GL_LINE_LOOP)
        glPushMatrix();
        glTranslatef(ring.pos.x, ring.pos.y, 0.0f);
        glScalef(0.65f, 1.0f, 1.0f);

        glColor3f(1.0f, 0.84f, 0.10f);
        glLineWidth(4.0f);
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 20; ++i) {
            float a = 2.0f * static_cast<float>(M_PI) * i / 20.0f;
            glVertex2f(ring.radius * std::cos(a), ring.radius * std::sin(a));
        }
        glEnd();
        glLineWidth(1.0f);
        glPopMatrix();
    }
}

void drawCheckpoints() {
    // Simple Flagpole + Triangle Flag (immediately recognizable as a Checkpoint)
    for (const auto& cp : gLevel.checkpoints) {
        float x = cp.pos.x;
        float y = cp.pos.y - 16.0f;

        // Flagpole (GL_LINES)
        glColor3f(0.90f, 0.90f, 0.95f);
        glLineWidth(3.0f);
        glBegin(GL_LINES);
        glVertex2f(x, y);
        glVertex2f(x, y + 34.0f);
        glEnd();
        glLineWidth(1.0f);

        // Flag triangle (GL_TRIANGLES): blue before, gold/green when reached
        if (cp.activated) glColor3f(0.20f, 0.88f, 0.30f);
        else glColor3f(0.20f, 0.60f, 1.0f);

        glBegin(GL_TRIANGLES);
        glVertex2f(x, y + 34.0f);
        glVertex2f(x + 20.0f, y + 26.0f);
        glVertex2f(x, y + 18.0f);
        glEnd();
    }
}

void drawEnemies() {
    // Simple Spiky Hazard Ball rotated by Manual 3x3 Homogeneous Matrix (R3)
    for (const auto& en : gLevel.enemies) {
        Matrix3x3 T = makeTranslation3x3(en.pos.x, en.pos.y);
        Matrix3x3 R = makeRotation3x3(en.angle);
        Matrix3x3 M = multiplyMatrix3x3(T, R);

        // 4 outer spike triangles
        glColor3f(0.95f, 0.20f, 0.20f);
        glBegin(GL_TRIANGLES);
        for (int i = 0; i < 4; ++i) {
            float a = static_cast<float>(i) * static_cast<float>(M_PI) * 0.5f;
            float rIn = en.radius * 0.65f;
            float rOut = en.radius * 1.25f;
            Vec2 p1 = transformPoint2D(M, Vec2(rIn * std::cos(a - 0.35f), rIn * std::sin(a - 0.35f)));
            Vec2 p2 = transformPoint2D(M, Vec2(rOut * std::cos(a), rOut * std::sin(a)));
            Vec2 p3 = transformPoint2D(M, Vec2(rIn * std::cos(a + 0.35f), rIn * std::sin(a + 0.35f)));
            glVertex2f(p1.x, p1.y);
            glVertex2f(p2.x, p2.y);
            glVertex2f(p3.x, p3.y);
        }
        glEnd();

        // Dark purple/red hazard body + Midpoint Circle outline (R2)
        glColor3f(0.35f, 0.10f, 0.25f);
        drawFilledCircle(en.pos.x, en.pos.y, en.radius * 0.72f, 16);
        glColor3f(1.0f, 0.85f, 0.20f);
        drawMidpointCircle(static_cast<int>(en.pos.x), static_cast<int>(en.pos.y),
                           static_cast<int>(en.radius * 0.72f), 1.5f);
    }
}

void drawBall() {
    if (gBall.invulnTimer > 0.0f && static_cast<int>(gGlobalTime * 14.0f) % 2 == 0) {
        return;
    }

    // Classic simple Nokia red ball
    glColor3f(0.92f, 0.12f, 0.12f);
    drawFilledCircle(gBall.pos.x, gBall.pos.y, gBall.radius, 24);

    // Simple glossy highlight dot
    glColor3f(1.0f, 0.78f, 0.78f);
    drawFilledCircle(gBall.pos.x - gBall.radius * 0.35f,
                     gBall.pos.y + gBall.radius * 0.35f,
                     gBall.radius * 0.25f, 12);

    // Crisp outline using Manual Midpoint Circle Algorithm (R2)
    glColor3f(0.25f, 0.02f, 0.02f);
    drawMidpointCircle(static_cast<int>(gBall.pos.x),
                       static_cast<int>(gBall.pos.y),
                       static_cast<int>(gBall.radius), 2.0f);
}

void drawHeart(float cx, float cy, float size) {
    glColor3f(0.95f, 0.14f, 0.22f);
    drawFilledCircle(cx - size * 0.45f, cy + size * 0.25f, size * 0.50f, 12);
    drawFilledCircle(cx + size * 0.45f, cy + size * 0.25f, size * 0.50f, 12);
    glBegin(GL_TRIANGLES);
    glVertex2f(cx - size * 0.92f, cy + size * 0.10f);
    glVertex2f(cx + size * 0.92f, cy + size * 0.10f);
    glVertex2f(cx, cy - size * 0.95f);
    glEnd();
}

void drawHUD() {
    glColor3f(0.11f, 0.13f, 0.18f);
    glBegin(GL_QUADS);
    glVertex2f(0.0f, PLAYFIELD_TOP);
    glVertex2f(logWidth, PLAYFIELD_TOP);
    glVertex2f(logWidth, logHeight);
    glVertex2f(0.0f, logHeight);
    glEnd();

    // Divider drawn with manual Bresenham Line Algorithm (R2)
    glColor3f(0.95f, 0.75f, 0.15f);
    drawBresenhamLine(0, static_cast<int>(PLAYFIELD_TOP),
                      static_cast<int>(logWidth), static_cast<int>(PLAYFIELD_TOP), 2.0f);

    char buf[128];
    glColor3f(1.0f, 1.0f, 1.0f);
    std::snprintf(buf, sizeof(buf), "LVL %d: %s", gLevel.index, gLevel.name.c_str());
    drawBitmapText(15.0f, PLAYFIELD_TOP + 34.0f, buf, GLUT_BITMAP_HELVETICA_18);

    glColor3f(1.0f, 0.85f, 0.25f);
    std::snprintf(buf, sizeof(buf), "RINGS: %d/%d   SCORE: %d   TIME: %.0fs",
                  gCollectedRings, gTotalRings, gScore, gLevelTimer);
    drawBitmapText(15.0f, PLAYFIELD_TOP + 12.0f, buf, GLUT_BITMAP_HELVETICA_12);

    // Heart Life icons
    glColor3f(0.95f, 0.95f, 0.95f);
    drawBitmapText(355.0f, PLAYFIELD_TOP + 34.0f, "LIVES:", GLUT_BITMAP_HELVETICA_12);
    for (int i = 0; i < gLives; ++i) {
        drawHeart(415.0f + i * 26.0f, PLAYFIELD_TOP + 38.0f, 9.0f);
    }

    for (const auto& btn : gHudButtons) {
        glColor3f(0.22f, 0.27f, 0.36f);
        glBegin(GL_QUADS);
        glVertex2f(btn.x, btn.y);
        glVertex2f(btn.x + btn.w, btn.y);
        glVertex2f(btn.x + btn.w, btn.y + btn.h);
        glVertex2f(btn.x, btn.y + btn.h);
        glEnd();

        glColor3f(0.65f, 0.75f, 0.92f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(btn.x, btn.y);
        glVertex2f(btn.x + btn.w, btn.y);
        glVertex2f(btn.x + btn.w, btn.y + btn.h);
        glVertex2f(btn.x, btn.y + btn.h);
        glEnd();

        glColor3f(1.0f, 1.0f, 1.0f);
        drawBitmapText(btn.x + 8.0f, btn.y + 10.0f, btn.label, GLUT_BITMAP_HELVETICA_12);
    }
}

void drawRulesPanel() {
    glEnable(GL_BLEND);
    glColor4f(0.06f, 0.08f, 0.14f, 0.92f);
    glBegin(GL_QUADS);
    glVertex2f(140.0f, 95.0f);
    glVertex2f(860.0f, 95.0f);
    glVertex2f(860.0f, 515.0f);
    glVertex2f(140.0f, 515.0f);
    glEnd();
    glDisable(GL_BLEND);

    glColor3f(1.0f, 0.82f, 0.18f);
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(140.0f, 95.0f);
    glVertex2f(860.0f, 95.0f);
    glVertex2f(860.0f, 515.0f);
    glVertex2f(140.0f, 515.0f);
    glEnd();
    glLineWidth(1.0f);

    glColor3f(1.0f, 0.86f, 0.22f);
    drawBitmapText(355.0f, 475.0f, "CONTROLS & GAME RULES", GLUT_BITMAP_TIMES_ROMAN_24);

    // Left column: Controls
    glColor3f(0.45f, 0.85f, 1.0f);
    drawBitmapText(170.0f, 430.0f, "CONTROLS:", GLUT_BITMAP_HELVETICA_18);
    glColor3f(0.95f, 0.95f, 0.98f);
    drawBitmapText(170.0f, 395.0f, "- Move Left / Right :  Left / Right Arrows (or A / D in EN)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 368.0f, "- Jump / Float Up   :  Up Arrow / Space (or W in EN)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 341.0f, "- Dive / Fast-Fall  :  Down Arrow (or S in EN)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 314.0f, "- Pause / Restart   :  P (Pause)  |  R (Restart Stage)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 287.0f, "- Switch Stage      :  1 - 9  (or click S1 - S9)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 260.0f, "- Fullscreen / Zoom :  F11 Fullscreen  |  + / - Zoom", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 233.0f, "- Mouse Spring Pad  :  Left-Click playfield (Right-Click remove)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(170.0f, 206.0f, "- Close / Exit      :  F1 or RULES to close  |  Esc to Quit", GLUT_BITMAP_HELVETICA_12);

    // Right column: Visual Legend
    glColor3f(0.45f, 0.85f, 1.0f);
    drawBitmapText(565.0f, 430.0f, "OBJECTS & RULES:", GLUT_BITMAP_HELVETICA_18);
    glColor3f(0.95f, 0.95f, 0.98f);
    drawBitmapText(565.0f, 395.0f, "1. Golden Ring  : Collect all rings (+100 pts)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(565.0f, 368.0f, "2. Blue Flag    : Checkpoint (saves respawn)", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(565.0f, 341.0f, "3. EXIT Gate    : Opens green when all rings collected", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(565.0f, 314.0f, "4. Spikes/Star  : Hazard! Moving spiky star hurts you", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(565.0f, 287.0f, "5. Yellow Pad   : High Bounce Spring", GLUT_BITMAP_HELVETICA_12);
    drawBitmapText(565.0f, 260.0f, "6. Blue Water   : Ball floats upward gently", GLUT_BITMAP_HELVETICA_12);

    glColor3f(1.0f, 0.86f, 0.22f);
    drawBitmapText(320.0f, 135.0f, "Press F1 or Click RULES to return to the game", GLUT_BITMAP_HELVETICA_18);
}
void drawOverlayBox(const char* title, const char* line1, const char* line2) {
    glEnable(GL_BLEND);
    glColor4f(0.06f, 0.08f, 0.14f, 0.86f);
    glBegin(GL_QUADS);
    glVertex2f(200.0f, 180.0f);
    glVertex2f(800.0f, 180.0f);
    glVertex2f(800.0f, 430.0f);
    glVertex2f(200.0f, 430.0f);
    glEnd();
    glDisable(GL_BLEND);

    glColor3f(1.0f, 0.82f, 0.18f);
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(200.0f, 180.0f);
    glVertex2f(800.0f, 180.0f);
    glVertex2f(800.0f, 430.0f);
    glVertex2f(200.0f, 430.0f);
    glEnd();
    glLineWidth(1.0f);

    glColor3f(1.0f, 0.86f, 0.22f);
    drawBitmapText(340.0f, 370.0f, title, GLUT_BITMAP_TIMES_ROMAN_24);

    glColor3f(0.95f, 0.95f, 0.98f);
    drawBitmapText(235.0f, 305.0f, line1, GLUT_BITMAP_HELVETICA_18);

    glColor3f(0.70f, 0.88f, 1.0f);
    drawBitmapText(235.0f, 240.0f, line2, GLUT_BITMAP_HELVETICA_12);
}

// ============================================================================
// GLUT Callbacks
// ============================================================================
void display() {
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    drawSkyAndClouds();

    glPushMatrix();
    if (gZoom != 1.0f) {
        glTranslatef(logWidth * 0.5f, PLAYFIELD_TOP * 0.5f, 0.0f);
        glScalef(gZoom, gZoom, 1.0f);
        glTranslatef(-logWidth * 0.5f, -PLAYFIELD_TOP * 0.5f, 0.0f);
    }
    glTranslatef(-gCamX, 0.0f, 0.0f);

    bool exitUnlocked = (gCollectedRings >= gTotalRings);
    int startCol = std::max(0, static_cast<int>(gCamX / TILE_SIZE) - 1);
    int endCol = std::min(gLevel.cols - 1, static_cast<int>((gCamX + logWidth) / TILE_SIZE) + 1);

    for (int r = 0; r < gLevel.rows; ++r) {
        for (int c = startCol; c <= endCol; ++c) {
            TileType t = gLevel.grid[r][c];
            float x = c * TILE_SIZE;
            float y = r * TILE_SIZE;
            if (t == TILE_BRICK) drawBrickTile(x, y);
            else if (t == TILE_SPIKE_UP) drawSpikeTile(x, y, true);
            else if (t == TILE_SPIKE_DOWN) drawSpikeTile(x, y, false);
            else if (t == TILE_BOUNCE_PAD) drawBouncePadTile(x, y);
            else if (t == TILE_WATER) drawWaterTile(x, y, gLevel.getTile(r + 1, c) == TILE_WATER);
            else if (t == TILE_EXIT) drawExitGate(x, y, exitUnlocked);
        }
    }

    drawCheckpoints();
    drawRings();
    drawEnemies();

    if (gTempSpring.active) {
        glColor3f(0.98f, 0.82f, 0.15f);
        glBegin(GL_QUADS);
        glVertex2f(gTempSpring.pos.x - 22.0f, gTempSpring.pos.y - 4.0f);
        glVertex2f(gTempSpring.pos.x + 22.0f, gTempSpring.pos.y - 4.0f);
        glVertex2f(gTempSpring.pos.x + 22.0f, gTempSpring.pos.y + 4.0f);
        glVertex2f(gTempSpring.pos.x - 22.0f, gTempSpring.pos.y + 4.0f);
        glEnd();

        glColor3f(1.0f, 1.0f, 1.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(gTempSpring.pos.x - 22.0f, gTempSpring.pos.y - 4.0f);
        glVertex2f(gTempSpring.pos.x + 22.0f, gTempSpring.pos.y - 4.0f);
        glVertex2f(gTempSpring.pos.x + 22.0f, gTempSpring.pos.y + 4.0f);
        glVertex2f(gTempSpring.pos.x - 22.0f, gTempSpring.pos.y + 4.0f);
        glEnd();
    }

    drawBall();
    glPopMatrix();

    drawHUD();

    if (gState == STATE_MENU) {
        drawOverlayBox("BOUNCE CLASSIC (NOKIA)",
                       "Rules: Collect all Golden Rings to open the Exit Gate! Avoid Spikes (3 Lives).",
                       "Move: A/D or Arrows | Jump: W/Up/Space | Mouse: Buttons & Spring | Press SPACE or Click PLAY");
    } else if (gState == STATE_PAUSED) {
        drawOverlayBox("GAME PAUSED",
                       "Rules: Collect all Golden Rings & reach the green Exit Gate.",
                       "Press P or Click PLAY to resume | R: Restart | Esc: Exit");
    } else if (gState == STATE_LEVEL_CLEAR) {
        drawOverlayBox("LEVEL COMPLETE!",
                       "All rings collected and exit reached!",
                       "Press SPACE or ENTER to start the next level!");
    } else if (gState == STATE_GAME_OVER) {
        drawOverlayBox("GAME OVER",
                       "You ran out of lives!",
                       "Press R or SPACE to retry from Level 1");
    } else if (gState == STATE_VICTORY) {
        char winMsg[96];
        std::snprintf(winMsg, sizeof(winMsg), "You beat all 3 levels! Final Score: %d", gScore);
        drawOverlayBox("YOU WIN!", winMsg, "Press R or SPACE to play again!");
    }

    if (gShowHelp) {
        drawRulesPanel();
    }

    glutSwapBuffers();
}

void reshape(int w, int h) {
    if (w <= 0) w = 1;
    if (h <= 0) h = 1;
    phyWidth = w;
    phyHeight = h;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0.0, logWidth, 0.0, logHeight);
    glMatrixMode(GL_MODELVIEW);
}

void togglePlayPause() {
    if (gState == STATE_MENU || gState == STATE_PAUSED) {
        gState = STATE_PLAYING;
        gHudButtons[0].label = "PAUSE";
    } else if (gState == STATE_PLAYING) {
        gState = STATE_PAUSED;
        gHudButtons[0].label = "PLAY";
    }
}

void keyboard(unsigned char key, int, int) {
    if (key == 27) std::exit(0);
    if (key == 'a' || key == 'A') gKeyLeft = true;
    if (key == 'd' || key == 'D') gKeyRight = true;
    if (key == 's' || key == 'S') gKeyDown = true;
    if (key == 'w' || key == 'W' || key == ' ') {
        gKeyJump = true;
        gBall.jumpBufferTimer = 0.15f;
    }
    if (key == '+' || key == '=') gZoom = std::min(1.6f, gZoom + 0.15f);
    if (key == '-' || key == '_') gZoom = std::max(0.85f, gZoom - 0.15f);

    if (key == 'p' || key == 'P') {
        togglePlayPause();
    } else if (key == 'r' || key == 'R') {
        startLevel((gState == STATE_GAME_OVER || gState == STATE_VICTORY) ? 1 : gCurrentLevelIndex,
                   (gState == STATE_GAME_OVER || gState == STATE_VICTORY));
        gState = STATE_PLAYING;
        gHudButtons[0].label = "PAUSE";
    } else if (key >= '1' && key <= '0' + gMaxLevel) {
        startLevel(key - '0', false);
        gState = STATE_PLAYING;
        gHudButtons[0].label = "PAUSE";
    } else if (key == ' ' || key == 13) {
        if (gState == STATE_MENU) {
            gState = STATE_PLAYING;
            gHudButtons[0].label = "PAUSE";
        } else if (gState == STATE_LEVEL_CLEAR) {
            startLevel(gCurrentLevelIndex + 1, false);
            gState = STATE_PLAYING;
            gHudButtons[0].label = "PAUSE";
        } else if (gState == STATE_GAME_OVER || gState == STATE_VICTORY) {
            startLevel(1, true);
            gState = STATE_PLAYING;
            gHudButtons[0].label = "PAUSE";
        }
    }
    glutPostRedisplay();
}

void keyboardUp(unsigned char key, int, int) {
    if (key == 'a' || key == 'A') gKeyLeft = false;
    if (key == 'd' || key == 'D') gKeyRight = false;
    if (key == 's' || key == 'S') gKeyDown = false;
    if (key == 'w' || key == 'W' || key == ' ') gKeyJump = false;
}

void specialKeys(int key, int, int) {
    if (key == GLUT_KEY_LEFT) gKeyLeft = true;
    if (key == GLUT_KEY_RIGHT) gKeyRight = true;
    if (key == GLUT_KEY_DOWN) gKeyDown = true;
    if (key == GLUT_KEY_UP) {
        gKeyJump = true;
        gBall.jumpBufferTimer = 0.15f;
    }
    if (key == GLUT_KEY_F1) gShowHelp = !gShowHelp;
    if (key == GLUT_KEY_F11) {
        gIsFullscreen = !gIsFullscreen;
        if (gIsFullscreen) {
            glutFullScreen();
        } else {
            glutReshapeWindow(1000, 650);
            glutPositionWindow(100, 60);
        }
    }
    glutPostRedisplay();
}

void specialKeysUp(int key, int, int) {
    if (key == GLUT_KEY_LEFT) gKeyLeft = false;
    if (key == GLUT_KEY_RIGHT) gKeyRight = false;
    if (key == GLUT_KEY_DOWN) gKeyDown = false;
    if (key == GLUT_KEY_UP) gKeyJump = false;
}

void mouse(int button, int state, int x, int y) {
    if (state != GLUT_DOWN) return;

    float logX = (static_cast<float>(x) / static_cast<float>(phyWidth)) * logWidth;
    float logY = (static_cast<float>(phyHeight - y) / static_cast<float>(phyHeight)) * logHeight;

    if (button == GLUT_LEFT_BUTTON) {
        for (const auto& btn : gHudButtons) {
            if (logX >= btn.x && logX <= btn.x + btn.w &&
                logY >= btn.y && logY <= btn.y + btn.h) {
                if (btn.actionId == BTN_PLAY_PAUSE) togglePlayPause();
                else if (btn.actionId == BTN_RESET) {
                    startLevel(gCurrentLevelIndex, false);
                    gState = STATE_PLAYING;
                    gHudButtons[0].label = "PAUSE";
                } else if (btn.actionId > 100 && btn.actionId <= 109) {
                    startLevel(btn.actionId - 100, false);
                    gState = STATE_PLAYING;
                    gHudButtons[0].label = "PAUSE";
                } else if (btn.actionId == BTN_HELP) {
                    gShowHelp = !gShowHelp;
                }
                glutPostRedisplay();
                return;
            }
        }

        if (gState == STATE_PLAYING && logY < PLAYFIELD_TOP) {
            gTempSpring.active = true;
            gTempSpring.pos = Vec2(logX + gCamX, logY);
            gTempSpring.timeLeft = 5.0f;
        } else if (gState == STATE_MENU) {
            gState = STATE_PLAYING;
            gHudButtons[0].label = "PAUSE";
        }
    } else if (button == GLUT_RIGHT_BUTTON) {
        gTempSpring.active = false;
    }
    glutPostRedisplay();
}

void timer(int) {
    updateGame(0.016f);
    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);
}

void init2D(float r, float g, float b) {
    glClearColor(r, g, b, 1.0f);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0.0, logWidth, 0.0, logHeight);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

int main(int argc, char* argv[]) {
    std::cout << "Bounce Classic (Nokia) - OpenGL Course Project\n"
              << "Rules: Collect all Golden Rings to open the Exit Gate! Avoid Spikes.\n"
              << "Controls: Arrows or A/D = Move | Up/W/Space = Jump | P = Pause | R = Reset | Esc = Exit\n";

    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(phyWidth, phyHeight);
    glutInitWindowPosition(100, 60);
    glutCreateWindow("Bounce Classic - Nokia");

    init2D(0.45f, 0.78f, 0.98f);
    initGame();

    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(specialKeys);
    glutSpecialUpFunc(specialKeysUp);
    glutMouseFunc(mouse);
    glutTimerFunc(16, timer, 0);

    glutMainLoop();
    return 0;
}
