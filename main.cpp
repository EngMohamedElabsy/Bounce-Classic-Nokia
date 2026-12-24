#include <GL/glut.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// 1. Constants & OOP Classes
int phyWidth = 1000, phyHeight = 650;
const float logWidth = 1000.0f, logHeight = 650.0f;
const float HUD_HEIGHT = 60.0f, PLAYFIELD_TOP = logHeight - HUD_HEIGHT, TILE_SIZE = 36.0f;

struct Vec2 {
    float x, y;
    Vec2(float xV = 0.0f, float yV = 0.0f) { x = xV; y = yV; }
};

struct Color {
    float r, g, b, a;
    Color(float rV = 1.0f, float gV = 1.0f, float bV = 1.0f, float aV = 1.0f) {
        r = rV; g = gV; b = bV; a = aV;
    }
};

struct Matrix3x3 { float m[3][3]; };

enum TileType { TILE_EMPTY = 0, TILE_BRICK, TILE_SPIKE_UP, TILE_SPIKE_DOWN, TILE_BOUNCE_PAD, TILE_WATER, TILE_EXIT };
enum GameState { STATE_MENU = 0, STATE_PLAYING, STATE_PAUSED, STATE_LEVEL_CLEAR, STATE_GAME_OVER, STATE_VICTORY };
enum ButtonAction { BTN_PLAY_PAUSE = 1, BTN_RESET = 2, BTN_HELP = 6 };

struct Ball { Vec2 pos, vel; float radius, angle, invulnTimer, coyoteTimer, jumpBufferTimer; bool onGround, inWater; };
struct Ring { Vec2 pos; float radius; bool collected; };
struct Checkpoint { Vec2 pos; bool activated; };
struct Enemy { Vec2 pos, startPos, endPos; float radius, speed, t, angle; int dir; };
struct TempSpring { bool active; Vec2 pos; float timeLeft; };
struct HUDButton { float x, y, w, h; const char* label; int actionId; };

class Level {
public:
    int index, cols, rows;
    string name;
    vector<vector<TileType>> grid;
    Vec2 spawnPoint;
    vector<Ring> rings;
    vector<Checkpoint> checkpoints;
    vector<Enemy> enemies;
    vector<vector<Vec2>> bezierHills;
    Color skyTop, skyBottom, brickMain, brickLight;

    float getWorldWidth() const { return cols * TILE_SIZE; }
    TileType getTile(int r, int c) const {
        if (r < 0 || r >= rows || c < 0 || c >= cols) return TILE_BRICK;
        return grid[r][c];
    }
    bool isSolid(int r, int c) const {
        TileType t = getTile(r, c);
        return (t == TILE_BRICK || t == TILE_BOUNCE_PAD);
    }
};

Level gLevel;
Ball gBall;
TempSpring gTempSpring;
GameState gState = STATE_MENU;
int gCurrentLevel = 1, gMaxLevel = 0, gScore = 0, gLives = 3, gTotalRings = 0, gCollectedRings = 0;
float gLevelTimer = 0.0f, gGlobalTime = 0.0f, gCamX = 0.0f, gZoom = 1.0f;
bool gFullscreen = false, gShowHelp = false, gLoadError = false;
bool gKeyLeft = false, gKeyRight = false, gKeyJump = false, gKeyDown = false;
string gErrorMsg;
Vec2 gRespawnPos;
vector<HUDButton> gButtons;

// 2. Manual Graphics Algorithms (R2, R3, Bezier)
void drawBresenhamLine(int x1, int y1, int x2, int y2, float size = 2.0f) {
    int dx = abs(x2 - x1), dy = abs(y2 - y1);
    int sx = (x1 < x2) ? 1 : -1, sy = (y1 < y2) ? 1 : -1, err = dx - dy;
    glPointSize(size);
    glBegin(GL_POINTS);
    while (true) {
        glVertex2i(x1, y1);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x1 += sx; }
        if (e2 < dx)  { err += dx; y1 += sy; }
    }
    glEnd();
}

void plotCirclePoints(int xc, int yc, int x, int y) {
    glVertex2i(xc + x, yc + y); glVertex2i(xc - x, yc + y);
    glVertex2i(xc + x, yc - y); glVertex2i(xc - x, yc - y);
    glVertex2i(xc + y, yc + x); glVertex2i(xc - y, yc + x);
    glVertex2i(xc + y, yc - x); glVertex2i(xc - y, yc - x);
}

void drawMidpointCircle(int xc, int yc, int r, float size = 2.0f) {
    if (r <= 0) return;
    int x = 0, y = r, p = 1 - r;
    glPointSize(size);
    glBegin(GL_POINTS);
    plotCirclePoints(xc, yc, x, y);
    while (x < y) {
        x++;
        if (p < 0) p += 2 * x + 1;
        else { y--; p += 2 * (x - y) + 1; }
        plotCirclePoints(xc, yc, x, y);
    }
    glEnd();
}

Matrix3x3 identityMatrix() { return { { {1, 0, 0}, {0, 1, 0}, {0, 0, 1} } }; }
Matrix3x3 translationMatrix(float tx, float ty) { Matrix3x3 m = identityMatrix(); m.m[0][2] = tx; m.m[1][2] = ty; return m; }
Matrix3x3 scalingMatrix(float sx, float sy) { Matrix3x3 m = identityMatrix(); m.m[0][0] = sx; m.m[1][1] = sy; return m; }
Matrix3x3 rotationMatrix(float deg) {
    float r = deg * (float)M_PI / 180.0f;
    Matrix3x3 m = identityMatrix();
    m.m[0][0] = cos(r); m.m[0][1] = -sin(r);
    m.m[1][0] = sin(r); m.m[1][1] =  cos(r);
    return m;
}
Matrix3x3 multiplyMatrix(Matrix3x3 a, Matrix3x3 b) {
    Matrix3x3 res = { { {0, 0, 0}, {0, 0, 0}, {0, 0, 0} } };
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 3; k++) res.m[i][j] += a.m[i][k] * b.m[k][j];
    return res;
}
Vec2 transformPoint(Matrix3x3 m, Vec2 p) {
    return Vec2(m.m[0][0] * p.x + m.m[0][1] * p.y + m.m[0][2],
                m.m[1][0] * p.x + m.m[1][1] * p.y + m.m[1][2]);
}

float binomialCoeff(int n, int k) {
    float res = 1.0f;
    for (int i = 1; i <= k; i++) res = res * (n - i + 1) / i;
    return res;
}
Vec2 evaluateBezier(vector<Vec2>& pts, float t) {
    int n = (int)pts.size() - 1;
    Vec2 res(0.0f, 0.0f);
    for (int i = 0; i <= n; i++) {
        float b = binomialCoeff(n, i) * pow(t, i) * pow(1.0f - t, n - i);
        res.x += pts[i].x * b; res.y += pts[i].y * b;
    }
    return res;
}

// 3. Level Loader & Color Themes
void buildHudButtons() {
    gButtons.clear();
    float x = 505.0f, y = PLAYFIELD_TOP + 15.0f;
    gButtons.push_back({x, y, 65, 30, "PLAY", BTN_PLAY_PAUSE}); x += 71;
    gButtons.push_back({x, y, 65, 30, "RESET", BTN_RESET});     x += 74;
    const char* labels[9] = {"S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8", "S9"};
    for (int i = 1; i <= gMaxLevel && i <= 9; i++) {
        gButtons.push_back({x, y, 36, 30, labels[i - 1], 100 + i}); x += 41;
    }
    gButtons.push_back({x + 6, y, 70, 30, "RULES", BTN_HELP});
}

int countLevels() {
    int count = 0;
    for (int i = 1; i <= 9; i++) {
        char path[64];
        sprintf(path, "levels/level%d.txt", i);
        ifstream f(path);
        if (f.is_open()) { count = i; f.close(); } else break;
    }
    return count;
}

void applyTheme(string theme, int idx) {
    if (theme == "day" || (theme.empty() && idx % 3 == 1)) {
        gLevel.skyTop = Color(0.52f, 0.80f, 0.98f);    gLevel.skyBottom = Color(0.80f, 0.93f, 1.00f);
        gLevel.brickMain = Color(0.76f, 0.18f, 0.14f); gLevel.brickLight = Color(0.92f, 0.34f, 0.26f);
    } else if (theme == "cave" || (theme.empty() && idx % 3 == 2)) {
        gLevel.skyTop = Color(0.20f, 0.32f, 0.56f);    gLevel.skyBottom = Color(0.42f, 0.58f, 0.80f);
        gLevel.brickMain = Color(0.62f, 0.24f, 0.19f); gLevel.brickLight = Color(0.78f, 0.38f, 0.30f);
    } else if (theme == "forest") {
        gLevel.skyTop = Color(0.32f, 0.72f, 0.68f);    gLevel.skyBottom = Color(0.72f, 0.92f, 0.84f);
        gLevel.brickMain = Color(0.48f, 0.32f, 0.20f); gLevel.brickLight = Color(0.66f, 0.46f, 0.30f);
    } else {
        gLevel.skyTop = Color(0.10f, 0.16f, 0.34f);    gLevel.skyBottom = Color(0.22f, 0.32f, 0.54f);
        gLevel.brickMain = Color(0.32f, 0.42f, 0.58f); gLevel.brickLight = Color(0.48f, 0.58f, 0.76f);
    }
}

void loadLevel(int idx) {
    if (idx < 1) idx = 1;
    if (gMaxLevel > 0 && idx > gMaxLevel) idx = gMaxLevel;
    gLevel.index = idx; gLevel.name = "Level";
    gLevel.rings.clear(); gLevel.checkpoints.clear();
    gLevel.enemies.clear(); gLevel.bezierHills.clear(); gLevel.grid.clear();
    gLevel.spawnPoint = Vec2(2.5f * TILE_SIZE, 2.5f * TILE_SIZE);
    gLoadError = false; gErrorMsg = "";

    char path[64];
    sprintf(path, "levels/level%d.txt", idx);
    ifstream file(path);
    vector<string> lines;
    string theme, line;
    if (file.is_open()) {
        while (getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (line.compare(0, 5, "NAME ") == 0) gLevel.name = line.substr(5);
            else if (line.compare(0, 6, "THEME:") == 0 || line.compare(0, 6, "THEME ") == 0) {
                theme = line.substr(6);
                while (!theme.empty() && (theme[0] == ' ' || theme[0] == ':')) theme.erase(0, 1);
            } else lines.push_back(line);
        }
        file.close();
    } else { gLoadError = true; gErrorMsg = string("Missing file: ") + path; }

    applyTheme(theme, idx);
    if (lines.empty()) {
        if (!gLoadError) { gLoadError = true; gErrorMsg = string("Empty level: ") + path; }
        gLevel.rows = 16; gLevel.cols = 28;
        gLevel.grid.assign(gLevel.rows, vector<TileType>(gLevel.cols, TILE_EMPTY));
        return;
    }

    gLevel.rows = (int)lines.size(); gLevel.cols = 0;
    for (int i = 0; i < gLevel.rows; i++) gLevel.cols = max(gLevel.cols, (int)lines[i].size());
    gLevel.grid.assign(gLevel.rows, vector<TileType>(gLevel.cols, TILE_EMPTY));

    for (int fr = 0; fr < gLevel.rows; fr++) {
        int r = gLevel.rows - 1 - fr;
        for (int c = 0; c < (int)lines[fr].size(); c++) {
            char ch = lines[fr][c];
            float cx = (c + 0.5f) * TILE_SIZE, cy = (r + 0.5f) * TILE_SIZE;
            if      (ch == '#') gLevel.grid[r][c] = TILE_BRICK;
            else if (ch == '^') gLevel.grid[r][c] = TILE_SPIKE_UP;
            else if (ch == 'v') gLevel.grid[r][c] = TILE_SPIKE_DOWN;
            else if (ch == 'B') gLevel.grid[r][c] = TILE_BOUNCE_PAD;
            else if (ch == '~') gLevel.grid[r][c] = TILE_WATER;
            else if (ch == 'E') gLevel.grid[r][c] = TILE_EXIT;
            else if (ch == 'S') gLevel.spawnPoint = Vec2(cx, cy);
            else if (ch == 'O') gLevel.rings.push_back({Vec2(cx, cy), 15.0f, false});
            else if (ch == 'C') gLevel.checkpoints.push_back({Vec2(cx, cy), false});
            else if (ch == 'H') gLevel.enemies.push_back({Vec2(cx, cy), Vec2(cx - 2.4f * TILE_SIZE, cy), Vec2(cx + 2.4f * TILE_SIZE, cy), 14, 0.55f, 0.5f, 0, 1});
            else if (ch == 'V') gLevel.enemies.push_back({Vec2(cx, cy), Vec2(cx, cy - 2.0f * TILE_SIZE), Vec2(cx, cy + 2.0f * TILE_SIZE), 14, 0.65f, 0.5f, 0, 1});
        }
    }
    for (float x = 0; x < gLevel.getWorldWidth(); x += 500.0f)
        gLevel.bezierHills.push_back({Vec2(x, 40), Vec2(x + 140, 210), Vec2(x + 360, 210), Vec2(x + 500, 40)});
}

// 4. Game Physics & Collisions
void resetBall(Vec2 pos) {
    gBall = {pos, Vec2(0, 0), 14.0f, 0.0f, 1.2f, 0.0f, 0.0f, false, false};
}
void setPlaying() { gState = STATE_PLAYING; gButtons[0].label = "PAUSE"; }

void startLevel(int idx, bool resetAll) {
    gCurrentLevel = idx; loadLevel(idx);
    gTotalRings = (int)gLevel.rings.size(); gCollectedRings = 0; gLevelTimer = 0.0f;
    gRespawnPos = gLevel.spawnPoint; gTempSpring = {false, Vec2(0, 0), 0.0f};
    if (resetAll) { gScore = 0; gLives = 3; }
    resetBall(gRespawnPos); gBall.invulnTimer = 0.0f; gCamX = 0.0f;
}

void initGame() {
    gMaxLevel = countLevels(); buildHudButtons(); startLevel(1, true); gState = STATE_MENU;
}

void hurtBall() {
    if (gBall.invulnTimer > 0.0f) return;
    if (--gLives <= 0) { gLives = 0; gState = STATE_GAME_OVER; gButtons[0].label = "PLAY"; }
    else resetBall(gRespawnPos);
}

void checkCollisions() {
    gBall.onGround = false;
    for (int pass = 0; pass < 2; pass++) {
        int minC = (int)floor((gBall.pos.x - gBall.radius) / TILE_SIZE) - 1;
        int maxC = (int)floor((gBall.pos.x + gBall.radius) / TILE_SIZE) + 1;
        int minR = (int)floor((gBall.pos.y - gBall.radius) / TILE_SIZE) - 1;
        int maxR = (int)floor((gBall.pos.y + gBall.radius) / TILE_SIZE) + 1;
        for (int r = minR; r <= maxR; r++) {
            for (int c = minC; c <= maxC; c++) {
                if (!gLevel.isSolid(r, c)) continue;
                float cx = max(c * TILE_SIZE, min(gBall.pos.x, (c + 1) * TILE_SIZE));
                float cy = max(r * TILE_SIZE, min(gBall.pos.y, (r + 1) * TILE_SIZE));
                float dx = gBall.pos.x - cx, dy = gBall.pos.y - cy, d2 = dx * dx + dy * dy, rad = gBall.radius;
                if (d2 >= (rad + 1.5f) * (rad + 1.5f)) continue;
                float d = sqrt(d2), nx = (d > 0.0001f) ? dx / d : 0.0f, ny = (d > 0.0001f) ? dy / d : 1.0f;
                if (ny > 0.5f && gBall.vel.y <= 5.0f) gBall.onGround = true;
                if (d2 < rad * rad) {
                    float push = (d > 0.0001f) ? (rad - d) : rad;
                    gBall.pos.x += nx * push; gBall.pos.y += ny * push;
                    if (ny > 0.5f) {
                        gBall.onGround = true;
                        if (gLevel.getTile(r, c) == TILE_BOUNCE_PAD) { gBall.vel.y = 700.0f; gBall.onGround = false; }
                        else if (gBall.vel.y < -170.0f && !gKeyDown) gBall.vel.y = -gBall.vel.y * 0.42f;
                        else if (gBall.vel.y < 0.0f) gBall.vel.y = 0.0f;
                    } else if (ny < -0.5f && gBall.vel.y > 0.0f) gBall.vel.y = 0.0f;
                    else if (fabs(nx) > 0.5f && ((nx > 0 && gBall.vel.x < 0) || (nx < 0 && gBall.vel.x > 0))) gBall.vel.x = 0.0f;
                }
            }
        }
    }

    float maxX = gLevel.getWorldWidth() - TILE_SIZE - gBall.radius;
    if (gBall.pos.x < TILE_SIZE + gBall.radius) gBall.pos.x = TILE_SIZE + gBall.radius;
    if (gBall.pos.x > maxX) gBall.pos.x = maxX;
    if (gBall.pos.y < TILE_SIZE + gBall.radius) { gBall.pos.y = TILE_SIZE + gBall.radius; gBall.vel.y = 0.0f; gBall.onGround = true; }

    if (gTempSpring.active && gBall.vel.y <= 0.0f &&
        fabs(gBall.pos.x - gTempSpring.pos.x) < 22.0f + gBall.radius * 0.5f &&
        gBall.pos.y >= gTempSpring.pos.y && gBall.pos.y - gTempSpring.pos.y < 10.0f + gBall.radius) {
        gBall.vel.y = 620.0f; gBall.onGround = false;
    }

    gBall.inWater = false;
    int cr = (int)floor(gBall.pos.y / TILE_SIZE), cc = (int)floor(gBall.pos.x / TILE_SIZE);
    for (int r = cr - 1; r <= cr + 1; r++) {
        for (int c = cc - 1; c <= cc + 1; c++) {
            TileType t = gLevel.getTile(r, c);
            float tx = (c + 0.5f) * TILE_SIZE, ty = (r + 0.5f) * TILE_SIZE;
            if (t == TILE_WATER && fabs(gBall.pos.x - tx) < TILE_SIZE * 0.5f + gBall.radius * 0.3f &&
                fabs(gBall.pos.y - ty) < TILE_SIZE * 0.5f + gBall.radius * 0.3f) gBall.inWater = true;
            else if ((t == TILE_SPIKE_UP || t == TILE_SPIKE_DOWN) &&
                     fabs(gBall.pos.x - tx) < TILE_SIZE * 0.36f + gBall.radius * 0.45f &&
                     fabs(gBall.pos.y - ty) < TILE_SIZE * 0.34f + gBall.radius * 0.45f) hurtBall();
            else if (t == TILE_EXIT && gCollectedRings >= gTotalRings &&
                     fabs(gBall.pos.x - tx) < TILE_SIZE * 0.5f + gBall.radius &&
                     fabs(gBall.pos.y - (ty + 8.0f)) < TILE_SIZE * 0.7f + gBall.radius) {
                gScore += 500 + gLives * 100;
                gState = (gCurrentLevel < gMaxLevel) ? STATE_LEVEL_CLEAR : STATE_VICTORY;
                gButtons[0].label = "PLAY";
            }
        }
    }

    for (int i = 0; i < (int)gLevel.rings.size(); i++) {
        Ring& rg = gLevel.rings[i];
        float dx = gBall.pos.x - rg.pos.x, dy = gBall.pos.y - rg.pos.y, hr = gBall.radius + rg.radius;
        if (!rg.collected && dx * dx + dy * dy <= hr * hr) { rg.collected = true; gCollectedRings++; gScore += 100; }
    }
    for (int i = 0; i < (int)gLevel.checkpoints.size(); i++) {
        Checkpoint& cp = gLevel.checkpoints[i];
        float dx = gBall.pos.x - cp.pos.x, dy = gBall.pos.y - cp.pos.y, hr = gBall.radius + 14.0f;
        if (!cp.activated && dx * dx + dy * dy <= hr * hr) { cp.activated = true; gRespawnPos = cp.pos; gScore += 50; }
    }
    for (int i = 0; i < (int)gLevel.enemies.size(); i++) {
        Enemy& en = gLevel.enemies[i];
        float dx = gBall.pos.x - en.pos.x, dy = gBall.pos.y - en.pos.y, hr = gBall.radius + en.radius * 0.85f;
        if (dx * dx + dy * dy <= hr * hr) hurtBall();
    }
}

void updateGame(float dt) {
    gGlobalTime += dt;
    if (gState != STATE_PLAYING || gLoadError) return;
    gLevelTimer += dt;
    gBall.invulnTimer = max(0.0f, gBall.invulnTimer - dt);

    float accel = gBall.onGround ? 1300.0f : 900.0f, maxSpd = gBall.inWater ? 185.0f : 265.0f;
    if (gKeyLeft) gBall.vel.x -= accel * dt;
    else if (gKeyRight) gBall.vel.x += accel * dt;
    else { gBall.vel.x *= (gBall.onGround ? 0.84f : 0.96f); if (fabs(gBall.vel.x) < 4.0f) gBall.vel.x = 0.0f; }
    gBall.vel.x = max(-maxSpd, min(maxSpd, gBall.vel.x));

    gBall.coyoteTimer = gBall.onGround ? 0.12f : max(0.0f, gBall.coyoteTimer - dt);
    gBall.jumpBufferTimer = gKeyJump ? 0.12f : max(0.0f, gBall.jumpBufferTimer - dt);

    if (gBall.inWater) {
        if (gKeyDown) gBall.vel.y = max(-280.0f, gBall.vel.y - 920.0f * dt);
        else { gBall.vel.y = (gBall.vel.y + 180.0f * dt) * 0.96f; if (gKeyJump && gBall.vel.y < 240.0f) gBall.vel.y = 260.0f; }
    } else {
        gBall.vel.y -= (gKeyDown ? 1900.0f : 960.0f) * dt;
        if (gBall.jumpBufferTimer > 0.0f && gBall.coyoteTimer > 0.0f) {
            gBall.vel.y = 540.0f; gBall.onGround = false; gBall.coyoteTimer = 0.0f; gBall.jumpBufferTimer = 0.0f;
        }
    }

    for (int step = 0; step < 2; step++) {
        gBall.pos.x += gBall.vel.x * (dt * 0.5f); gBall.pos.y += gBall.vel.y * (dt * 0.5f);
        checkCollisions();
    }
    gBall.angle -= (gBall.vel.x * dt / gBall.radius) * (180.0f / (float)M_PI);

    for (int i = 0; i < (int)gLevel.enemies.size(); i++) {
        Enemy& en = gLevel.enemies[i];
        en.t += en.dir * en.speed * dt;
        if (en.t >= 1.0f) { en.t = 1.0f; en.dir = -1; } else if (en.t <= 0.0f) { en.t = 0.0f; en.dir = 1; }
        en.pos.x = en.startPos.x + (en.endPos.x - en.startPos.x) * en.t;
        en.pos.y = en.startPos.y + (en.endPos.y - en.startPos.y) * en.t;
        en.angle += 120.0f * dt;
    }
    if (gTempSpring.active && (gTempSpring.timeLeft -= dt) <= 0.0f) gTempSpring.active = false;
    float targetCam = max(0.0f, min(gBall.pos.x - logWidth * 0.42f, max(0.0f, gLevel.getWorldWidth() - logWidth)));
    gCamX += (targetCam - gCamX) * 0.15f;
}

// 5. Drawing Helpers & Scene (R1, R3, R7)
void drawRect(float x1, float y1, float x2, float y2) {
    glBegin(GL_QUADS); glVertex2f(x1, y1); glVertex2f(x2, y1); glVertex2f(x2, y2); glVertex2f(x1, y2); glEnd();
}
void drawRectOutline(float x1, float y1, float x2, float y2) {
    glBegin(GL_LINE_LOOP); glVertex2f(x1, y1); glVertex2f(x2, y1); glVertex2f(x2, y2); glVertex2f(x1, y2); glEnd();
}
void drawText(float x, float y, const char* text, void* font = GLUT_BITMAP_HELVETICA_18) {
    glRasterPos2f(x, y);
    for (int i = 0; text[i] != '\0'; i++) glutBitmapCharacter(font, text[i]);
}
void drawFilledCircle(float cx, float cy, float r, int segs = 24) {
    glBegin(GL_POLYGON);
    for (int i = 0; i < segs; i++) {
        float a = 2.0f * (float)M_PI * i / segs;
        glVertex2f(cx + r * cos(a), cy + r * sin(a));
    }
    glEnd();
}

void drawSkyAndHills() {
    glDisable(GL_BLEND);
    glBegin(GL_QUADS);
    glColor3f(gLevel.skyBottom.r, gLevel.skyBottom.g, gLevel.skyBottom.b); glVertex2f(0, 0); glVertex2f(logWidth, 0);
    glColor3f(gLevel.skyTop.r, gLevel.skyTop.g, gLevel.skyTop.b); glVertex2f(logWidth, PLAYFIELD_TOP); glVertex2f(0, PLAYFIELD_TOP);
    glEnd();

    glPushMatrix();
    glTranslatef(-gCamX * 0.25f, 0.0f, 0.0f);
    if (gLevel.index == 1) glColor3f(0.55f, 0.82f, 0.60f);
    else if (gLevel.index == 2) glColor3f(0.26f, 0.42f, 0.66f);
    else glColor3f(0.14f, 0.22f, 0.42f);
    for (int h = 0; h < (int)gLevel.bezierHills.size(); h++) {
        glBegin(GL_POLYGON);
        for (int i = 0; i <= 20; i++) { Vec2 p = evaluateBezier(gLevel.bezierHills[h], i / 20.0f); glVertex2f(p.x, p.y); }
        glEnd();
    }
    glPopMatrix();
}

void drawTile(TileType t, float x, float y, bool waterAbove, bool exitOpen) {
    if (t == TILE_BRICK) {
        glColor3f(gLevel.brickMain.r, gLevel.brickMain.g, gLevel.brickMain.b); drawRect(x, y, x + TILE_SIZE, y + TILE_SIZE);
        glColor3f(0.22f, 0.08f, 0.06f);
        glBegin(GL_LINES);
        glVertex2f(x, y + 18); glVertex2f(x + TILE_SIZE, y + 18);
        glVertex2f(x + 18, y + 18); glVertex2f(x + 18, y + TILE_SIZE);
        glVertex2f(x + 9, y); glVertex2f(x + 9, y + 18);
        glVertex2f(x + 27, y); glVertex2f(x + 27, y + 18);
        glEnd();
        glColor3f(gLevel.brickLight.r, gLevel.brickLight.g, gLevel.brickLight.b);
        glBegin(GL_LINES); glVertex2f(x, y + TILE_SIZE - 1); glVertex2f(x + TILE_SIZE, y + TILE_SIZE - 1); glEnd();
    } else if (t == TILE_SPIKE_UP || t == TILE_SPIKE_DOWN) {
        float half = TILE_SIZE * 0.5f, bY = (t == TILE_SPIKE_UP) ? y : y + TILE_SIZE, tY = (t == TILE_SPIKE_UP) ? y + TILE_SIZE * 0.82f : y + TILE_SIZE * 0.18f;
        for (int i = 0; i < 2; i++) {
            float sx = x + i * half;
            glColor3f(0.84f, 0.86f, 0.90f);
            glBegin(GL_TRIANGLES); glVertex2f(sx + 2, bY); glVertex2f(sx + half - 2, bY); glVertex2f(sx + half * 0.5f, tY); glEnd();
            glColor3f(0.20f, 0.12f, 0.14f);
            glBegin(GL_LINE_LOOP); glVertex2f(sx + 2, bY); glVertex2f(sx + half - 2, bY); glVertex2f(sx + half * 0.5f, tY); glEnd();
        }
    } else if (t == TILE_BOUNCE_PAD) {
        glColor3f(0.25f, 0.25f, 0.32f); drawRect(x + 2, y, x + TILE_SIZE - 2, y + 10);
        glColor3f(0.90f, 0.90f, 0.95f); glLineWidth(2.0f);
        glBegin(GL_LINE_STRIP); glVertex2f(x + 10, y + 10); glVertex2f(x + 30, y + 17); glVertex2f(x + 10, y + 23); glVertex2f(x + 30, y + 30); glEnd();
        glLineWidth(1.0f);
        glColor3f(0.98f, 0.82f, 0.15f); drawRect(x + 2, y + 30, x + TILE_SIZE - 2, y + TILE_SIZE);
    } else if (t == TILE_WATER) {
        float topY = waterAbove ? y + TILE_SIZE : y + TILE_SIZE - 4.0f;
        glEnable(GL_BLEND); glColor4f(0.18f, 0.65f, 0.98f, 0.48f); drawRect(x, y, x + TILE_SIZE, topY);
        if (!waterAbove) {
            glColor4f(0.75f, 0.94f, 1.00f, 0.85f); glLineWidth(2.0f);
            glBegin(GL_LINES); glVertex2f(x, topY); glVertex2f(x + TILE_SIZE, topY); glEnd(); glLineWidth(1.0f);
        }
        glDisable(GL_BLEND);
    } else if (t == TILE_EXIT) {
        glColor3f(0.22f, 0.24f, 0.30f); drawRect(x + 2, y, x + TILE_SIZE - 2, y + TILE_SIZE * 1.4f);
        if (exitOpen) glColor3f(0.15f, 0.82f, 0.35f); else glColor3f(0.55f, 0.15f, 0.15f);
        drawRect(x + 7, y + 2, x + TILE_SIZE - 7, y + TILE_SIZE * 1.4f - 5);
        if (!exitOpen) {
            glColor3f(0.88f, 0.88f, 0.92f);
            for (int bx = 12; bx <= 28; bx += 8) drawBresenhamLine((int)(x + bx), (int)(y + 3), (int)(x + bx), (int)(y + TILE_SIZE * 1.4f - 6), 2.0f);
        }
        glColor3f(1, 1, 1); drawText(x + 5, y + TILE_SIZE * 1.4f + 5, "EXIT", GLUT_BITMAP_HELVETICA_12);
    }
}

void drawEntities() {
    for (int i = 0; i < (int)gLevel.checkpoints.size(); i++) {
        Checkpoint& cp = gLevel.checkpoints[i];
        float x = cp.pos.x, y = cp.pos.y - 16.0f;
        glColor3f(0.90f, 0.90f, 0.95f); glLineWidth(3.0f);
        glBegin(GL_LINES); glVertex2f(x, y); glVertex2f(x, y + 34); glEnd(); glLineWidth(1.0f);
        if (cp.activated) glColor3f(0.20f, 0.88f, 0.30f); else glColor3f(0.20f, 0.60f, 1.0f);
        glBegin(GL_TRIANGLES); glVertex2f(x, y + 34); glVertex2f(x + 20, y + 26); glVertex2f(x, y + 18); glEnd();
    }
    for (int i = 0; i < (int)gLevel.rings.size(); i++) {
        Ring& rg = gLevel.rings[i];
        if (rg.collected) continue;
        glPushMatrix();
        glTranslatef(rg.pos.x, rg.pos.y, 0.0f); glScalef(0.65f, 1.0f, 1.0f);
        glColor3f(1.0f, 0.84f, 0.10f); glLineWidth(4.0f);
        glBegin(GL_LINE_LOOP);
        for (int j = 0; j < 20; j++) { float a = 2.0f * (float)M_PI * j / 20.0f; glVertex2f(rg.radius * cos(a), rg.radius * sin(a)); }
        glEnd(); glLineWidth(1.0f);
        glPopMatrix();
    }
    // Rotate spiky enemies with manual 3x3 matrix (R3)
    for (int i = 0; i < (int)gLevel.enemies.size(); i++) {
        Enemy& en = gLevel.enemies[i];
        Matrix3x3 M = multiplyMatrix(translationMatrix(en.pos.x, en.pos.y), rotationMatrix(en.angle));
        glColor3f(0.95f, 0.20f, 0.20f);
        glBegin(GL_TRIANGLES);
        for (int j = 0; j < 4; j++) {
            float a = j * (float)M_PI * 0.5f, rIn = en.radius * 0.65f, rOut = en.radius * 1.25f;
            Vec2 p1 = transformPoint(M, Vec2(rIn * cos(a - 0.35f), rIn * sin(a - 0.35f)));
            Vec2 p2 = transformPoint(M, Vec2(rOut * cos(a), rOut * sin(a)));
            Vec2 p3 = transformPoint(M, Vec2(rIn * cos(a + 0.35f), rIn * sin(a + 0.35f)));
            glVertex2f(p1.x, p1.y); glVertex2f(p2.x, p2.y); glVertex2f(p3.x, p3.y);
        }
        glEnd();
        glColor3f(0.35f, 0.10f, 0.25f); drawFilledCircle(en.pos.x, en.pos.y, en.radius * 0.72f, 16);
        glColor3f(1.0f, 0.85f, 0.20f); drawMidpointCircle((int)en.pos.x, (int)en.pos.y, (int)(en.radius * 0.72f), 1.5f);
    }
    if (gTempSpring.active) {
        glColor3f(0.98f, 0.82f, 0.15f); drawRect(gTempSpring.pos.x - 22, gTempSpring.pos.y - 4, gTempSpring.pos.x + 22, gTempSpring.pos.y + 4);
        glColor3f(1, 1, 1); drawRectOutline(gTempSpring.pos.x - 22, gTempSpring.pos.y - 4, gTempSpring.pos.x + 22, gTempSpring.pos.y + 4);
    }
    if (!(gBall.invulnTimer > 0.0f && (int)(gGlobalTime * 14.0f) % 2 == 0)) {
        glPushMatrix();
        glTranslatef(gBall.pos.x, gBall.pos.y, 0.0f); glRotatef(gBall.angle, 0.0f, 0.0f, 1.0f);
        glColor3f(0.92f, 0.12f, 0.12f); drawFilledCircle(0, 0, gBall.radius, 24);
        glColor3f(1.0f, 0.78f, 0.78f); drawFilledCircle(-gBall.radius * 0.35f, gBall.radius * 0.35f, gBall.radius * 0.25f, 12);
        glPopMatrix();
        glColor3f(0.25f, 0.02f, 0.02f); drawMidpointCircle((int)gBall.pos.x, (int)gBall.pos.y, (int)gBall.radius, 2.0f);
    }
}

// 6. HUD, Rules Panel & State Overlays
void drawHeart(float cx, float cy, float s) {
    glColor3f(0.95f, 0.14f, 0.22f);
    drawFilledCircle(cx - s * 0.45f, cy + s * 0.25f, s * 0.50f, 12);
    drawFilledCircle(cx + s * 0.45f, cy + s * 0.25f, s * 0.50f, 12);
    glBegin(GL_TRIANGLES); glVertex2f(cx - s * 0.92f, cy + s * 0.10f); glVertex2f(cx + s * 0.92f, cy + s * 0.10f); glVertex2f(cx, cy - s * 0.95f); glEnd();
}

void drawHUD() {
    glColor3f(0.11f, 0.13f, 0.18f); drawRect(0, PLAYFIELD_TOP, logWidth, logHeight);
    glColor3f(0.95f, 0.75f, 0.15f); drawBresenhamLine(0, (int)PLAYFIELD_TOP, (int)logWidth, (int)PLAYFIELD_TOP, 2.0f);
    char buf[128];
    glColor3f(1, 1, 1); sprintf(buf, "LVL %d: %s", gLevel.index, gLevel.name.c_str()); drawText(15, PLAYFIELD_TOP + 34, buf, GLUT_BITMAP_HELVETICA_18);
    glColor3f(1.0f, 0.85f, 0.25f); sprintf(buf, "RINGS: %d/%d   SCORE: %d   TIME: %.0fs", gCollectedRings, gTotalRings, gScore, gLevelTimer);
    drawText(15, PLAYFIELD_TOP + 12, buf, GLUT_BITMAP_HELVETICA_12);
    glColor3f(0.95f, 0.95f, 0.95f); drawText(355, PLAYFIELD_TOP + 34, "LIVES:", GLUT_BITMAP_HELVETICA_12);
    for (int i = 0; i < gLives; i++) drawHeart(415 + i * 26.0f, PLAYFIELD_TOP + 38, 9.0f);
    for (int i = 0; i < (int)gButtons.size(); i++) {
        HUDButton& b = gButtons[i];
        glColor3f(0.22f, 0.27f, 0.36f); drawRect(b.x, b.y, b.x + b.w, b.y + b.h);
        glColor3f(0.65f, 0.75f, 0.92f); drawRectOutline(b.x, b.y, b.x + b.w, b.y + b.h);
        glColor3f(1, 1, 1); drawText(b.x + 8, b.y + 10, b.label, GLUT_BITMAP_HELVETICA_12);
    }
}

void drawRulesPanel() {
    glEnable(GL_BLEND); glColor4f(0.06f, 0.08f, 0.14f, 0.92f); drawRect(140, 95, 860, 515); glDisable(GL_BLEND);
    glColor3f(1.0f, 0.82f, 0.18f); glLineWidth(2.0f); drawRectOutline(140, 95, 860, 515); glLineWidth(1.0f);
    glColor3f(1.0f, 0.86f, 0.22f); drawText(355, 475, "CONTROLS & GAME RULES", GLUT_BITMAP_TIMES_ROMAN_24);

    const char* controls[8] = {
        "- Move Left / Right :  Left / Right Arrows (or A / D in EN)",
        "- Jump / Float Up   :  Up Arrow / Space (or W in EN)",
        "- Dive / Fast-Fall  :  Down Arrow (or S in EN)",
        "- Pause / Restart   :  P (Pause)  |  R (Restart Stage)",
        "- Switch Stage      :  1 - 9  (or click S1 - S9)",
        "- Fullscreen / Zoom :  F11 Fullscreen  |  + / - Zoom",
        "- Mouse Spring Pad  :  Left-Click playfield (Right-Click remove)",
        "- Close / Exit      :  F1 or RULES to close  |  Esc to Quit"
    };
    const char* rules[6] = {
        "1. Golden Ring  : Collect all rings (+100 pts)",
        "2. Blue Flag    : Checkpoint (saves respawn)",
        "3. EXIT Gate    : Opens green when all rings collected",
        "4. Spikes/Star  : Hazard! Moving spiky star hurts you",
        "5. Yellow Pad   : High Bounce Spring",
        "6. Blue Water   : Ball floats upward gently"
    };
    glColor3f(0.45f, 0.85f, 1.0f); drawText(170, 430, "CONTROLS:", GLUT_BITMAP_HELVETICA_18);
    glColor3f(0.45f, 0.85f, 1.0f); drawText(565, 430, "OBJECTS & RULES:", GLUT_BITMAP_HELVETICA_18);
    glColor3f(0.95f, 0.95f, 0.98f);
    for (int i = 0; i < 8; i++) drawText(170, 395 - i * 27.0f, controls[i], GLUT_BITMAP_HELVETICA_12);
    for (int i = 0; i < 6; i++) drawText(565, 395 - i * 27.0f, rules[i], GLUT_BITMAP_HELVETICA_12);
    glColor3f(1.0f, 0.86f, 0.22f); drawText(320, 135, "Press F1 or Click RULES to return to the game", GLUT_BITMAP_HELVETICA_18);
}

void drawOverlayBox(const char* title, const char* line1, const char* line2) {
    glEnable(GL_BLEND); glColor4f(0.06f, 0.08f, 0.14f, 0.86f); drawRect(200, 180, 800, 430); glDisable(GL_BLEND);
    glColor3f(1.0f, 0.82f, 0.18f); glLineWidth(2.0f); drawRectOutline(200, 180, 800, 430); glLineWidth(1.0f);
    glColor3f(1.0f, 0.86f, 0.22f); drawText(340, 370, title, GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(0.95f, 0.95f, 0.98f); drawText(235, 305, line1, GLUT_BITMAP_HELVETICA_18);
    glColor3f(0.70f, 0.88f, 1.0f);  drawText(235, 240, line2, GLUT_BITMAP_HELVETICA_12);
}

// 7. Keyboard Input (R4)
void togglePlayPause() {
    if (gState == STATE_MENU || gState == STATE_PAUSED) setPlaying();
    else if (gState == STATE_PLAYING) { gState = STATE_PAUSED; gButtons[0].label = "PLAY"; }
}
void keyboard(unsigned char key, int, int) {
    if (key == 27) exit(0);
    if (key == 'a' || key == 'A') gKeyLeft = true;
    if (key == 'd' || key == 'D') gKeyRight = true;
    if (key == 's' || key == 'S') gKeyDown = true;
    if (key == 'w' || key == 'W' || key == ' ') { gKeyJump = true; gBall.jumpBufferTimer = 0.15f; }
    if (key == '+' || key == '=') gZoom = min(1.6f, gZoom + 0.15f);
    if (key == '-' || key == '_') gZoom = max(0.85f, gZoom - 0.15f);
    if (key == 'p' || key == 'P') togglePlayPause();
    else if (key == 'r' || key == 'R') { bool all = (gState == STATE_GAME_OVER || gState == STATE_VICTORY); startLevel(all ? 1 : gCurrentLevel, all); setPlaying(); }
    else if (key >= '1' && key <= '0' + gMaxLevel) { startLevel(key - '0', false); setPlaying(); }
    else if (key == ' ' || key == 13) {
        if (gState == STATE_MENU) setPlaying();
        else if (gState == STATE_LEVEL_CLEAR) { startLevel(gCurrentLevel + 1, false); setPlaying(); }
        else if (gState == STATE_GAME_OVER || gState == STATE_VICTORY) { startLevel(1, true); setPlaying(); }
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
    if (key == GLUT_KEY_UP) { gKeyJump = true; gBall.jumpBufferTimer = 0.15f; }
    if (key == GLUT_KEY_F1) gShowHelp = !gShowHelp;
    if (key == GLUT_KEY_F11) {
        gFullscreen = !gFullscreen;
        if (gFullscreen) glutFullScreen(); else { glutReshapeWindow(1000, 650); glutPositionWindow(100, 60); }
    }
    glutPostRedisplay();
}
void specialKeysUp(int key, int, int) {
    if (key == GLUT_KEY_LEFT) gKeyLeft = false;
    if (key == GLUT_KEY_RIGHT) gKeyRight = false;
    if (key == GLUT_KEY_DOWN) gKeyDown = false;
    if (key == GLUT_KEY_UP) gKeyJump = false;
}

// 8. Mouse Input (R5)
void mouse(int button, int state, int x, int y) {
    if (state != GLUT_DOWN) return;
    float logX = ((float)x / phyWidth) * logWidth, logY = ((float)(phyHeight - y) / phyHeight) * logHeight;
    if (button == GLUT_LEFT_BUTTON) {
        for (int i = 0; i < (int)gButtons.size(); i++) {
            HUDButton& b = gButtons[i];
            if (logX >= b.x && logX <= b.x + b.w && logY >= b.y && logY <= b.y + b.h) {
                if (b.actionId == BTN_PLAY_PAUSE) togglePlayPause();
                else if (b.actionId == BTN_RESET) { startLevel(gCurrentLevel, false); setPlaying(); }
                else if (b.actionId > 100 && b.actionId <= 109) { startLevel(b.actionId - 100, false); setPlaying(); }
                else if (b.actionId == BTN_HELP) gShowHelp = !gShowHelp;
                glutPostRedisplay(); return;
            }
        }
        if (gState == STATE_PLAYING && logY < PLAYFIELD_TOP) gTempSpring = {true, Vec2(logX + gCamX, logY), 5.0f};
        else if (gState == STATE_MENU) setPlaying();
    } else if (button == GLUT_RIGHT_BUTTON) gTempSpring.active = false;
    glutPostRedisplay();
}

// 9. Display, Timer, Reshape & main() (R6)
void display() {
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    drawSkyAndHills();

    glPushMatrix();
    if (gZoom != 1.0f) {
        glTranslatef(logWidth * 0.5f, PLAYFIELD_TOP * 0.5f, 0.0f);
        glScalef(gZoom, gZoom, 1.0f);
        glTranslatef(-logWidth * 0.5f, -PLAYFIELD_TOP * 0.5f, 0.0f);
    }
    glTranslatef(-gCamX, 0.0f, 0.0f);
    bool exitOpen = (gCollectedRings >= gTotalRings);
    int startCol = max(0, (int)(gCamX / TILE_SIZE) - 1), endCol = min(gLevel.cols - 1, (int)((gCamX + logWidth) / TILE_SIZE) + 1);
    for (int r = 0; r < gLevel.rows; r++)
        for (int c = startCol; c <= endCol; c++)
            drawTile(gLevel.grid[r][c], c * TILE_SIZE, r * TILE_SIZE, gLevel.getTile(r + 1, c) == TILE_WATER, exitOpen);
    drawEntities();
    glPopMatrix();

    drawHUD();
    if (gLoadError) drawOverlayBox("LEVEL LOAD ERROR", gErrorMsg.c_str(), "Ensure the 'levels/' folder sits next to the executable.");
    else if (gState == STATE_MENU) drawOverlayBox("BOUNCE CLASSIC (NOKIA)", "Rules: Collect all Golden Rings to open the Exit Gate! Avoid Spikes (3 Lives).",
                                                  "Move: A/D or Arrows | Jump: W/Up/Space | Mouse: Buttons & Spring | Press SPACE or Click PLAY");
    else if (gState == STATE_PAUSED) drawOverlayBox("GAME PAUSED", "Rules: Collect all Golden Rings & reach the green Exit Gate.",
                                                    "Press P or Click PLAY to resume | R: Restart | Esc: Exit");
    else if (gState == STATE_LEVEL_CLEAR) drawOverlayBox("LEVEL COMPLETE!", "All rings collected and exit reached!", "Press SPACE or ENTER to start the next level!");
    else if (gState == STATE_GAME_OVER) drawOverlayBox("GAME OVER", "You ran out of lives!", "Press R or SPACE to retry from Level 1");
    else if (gState == STATE_VICTORY) {
        char winMsg[96]; sprintf(winMsg, "You beat all %d levels! Final Score: %d", gMaxLevel, gScore);
        drawOverlayBox("YOU WIN!", winMsg, "Press R or SPACE to play again!");
    }
    if (gShowHelp) drawRulesPanel();
    glutSwapBuffers();
}

void reshape(int w, int h) {
    phyWidth = max(1, w); phyHeight = max(1, h);
    glViewport(0, 0, phyWidth, phyHeight);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0.0, logWidth, 0.0, logHeight);
    glMatrixMode(GL_MODELVIEW);
}
void timer(int) { updateGame(0.016f); glutPostRedisplay(); glutTimerFunc(16, timer, 0); }
void init2D(float r, float g, float b) {
    glClearColor(r, g, b, 1.0f);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0.0, logWidth, 0.0, logHeight);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

int main(int argc, char* argv[]) {
    cout << "Bounce Classic (Nokia) - OpenGL Course Project\n"
         << "Rules: Collect all Golden Rings to open the Exit Gate! Avoid Spikes.\n"
         << "Controls: Arrows or A/D = Move | Up/W/Space = Jump | Down/S = Dive | P = Pause | R = Reset | Esc = Exit\n";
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