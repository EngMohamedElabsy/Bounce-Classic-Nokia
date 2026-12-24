#include <GL/glut.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
using namespace std;

#define PI 3.14159265f

// 1. Constants & Simple Structs
const int WIN_W = 1000, WIN_H = 620, ROWS = 14, COLS = 42;
const float TILE = 40.0f, HUD_H = 60.0f, TOP_Y = WIN_H - HUD_H;
int phyW = WIN_W, phyH = WIN_H, state = 0; // 0=Menu, 1=Play, 2=Pause, 3=Over, 4=Win

struct Point { float x, y; };
struct Matrix3x3 { float m[3][3]; };
struct Ring { float x, y; bool collected; };
struct Enemy { float x, y, minX, maxX, speed, angle; int dir; };

// Balanced horizontal + vertical map (42x14)
// # = Brick, ^ = Spike Up, v = Spike Down, O = Ring, H = Enemy, S = Start, E = Exit
const char levelMap[ROWS][COLS + 1] = {
    "##########################################",
    "#          v        v        v      v    #",
    "#                                        #",
    "#                                        #",
    "#                 O    O                 #",
    "#               ##########               #",
    "#         O         v          O         #",
    "#       #####                #####       #",
    "#                                        #",
    "#   O               H              O     #",
    "# #####          ######          #####   #",
    "#           O               O            #",
    "# S  O  ^  ###   ^  O   ^  ###  H  O  E  #",
    "##########################################"
};

float ballX = 100, ballY = 100, velX = 0, velY = 0, ballR = 14, ballAngle = 0;
float spawnX = 100, spawnY = 100, camX = 0, gameTime = 0, invuln = 0;
bool onGround = false, keyLeft = false, keyRight = false, keyJump = false;
int score = 0, lives = 3, gotRings = 0, totalRings = 0, enemyCount = 0;
Ring rings[20];
Enemy enemies[10];

// 2. Manual Algorithms (Bresenham, Midpoint Circle, 3x3 Matrix, Bezier)
void drawBresenhamLine(int x1, int y1, int x2, int y2) {
    int dx = abs(x2 - x1), dy = abs(y2 - y1);
    int sx = (x1 < x2) ? 1 : -1, sy = (y1 < y2) ? 1 : -1, err = dx - dy;
    glPointSize(2.0f); glBegin(GL_POINTS);
    while (true) {
        glVertex2i(x1, y1);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x1 += sx; }
        if (e2 < dx)  { err += dx; y1 += sy; }
    }
    glEnd();
}

void plotCircle(int xc, int yc, int x, int y) {
    glVertex2i(xc + x, yc + y); glVertex2i(xc - x, yc + y);
    glVertex2i(xc + x, yc - y); glVertex2i(xc - x, yc - y);
    glVertex2i(xc + y, yc + x); glVertex2i(xc - y, yc + x);
    glVertex2i(xc + y, yc - x); glVertex2i(xc - y, yc - x);
}

void drawMidpointCircle(int xc, int yc, int r) {
    int x = 0, y = r, p = 1 - r;
    glPointSize(2.0f); glBegin(GL_POINTS); plotCircle(xc, yc, x, y);
    while (x < y) { x++; if (p < 0) p += 2 * x + 1; else { y--; p += 2 * (x - y) + 1; } plotCircle(xc, yc, x, y); }
    glEnd();
}

Matrix3x3 makeIdentity() { return {{{1,0,0},{0,1,0},{0,0,1}}}; }
Matrix3x3 makeTranslate(float tx, float ty) { Matrix3x3 m = makeIdentity(); m.m[0][2] = tx; m.m[1][2] = ty; return m; }
Matrix3x3 makeRotate(float deg) {
    float r = deg * PI / 180.0f; Matrix3x3 m = makeIdentity();
    m.m[0][0] = cos(r); m.m[0][1] = -sin(r); m.m[1][0] = sin(r); m.m[1][1] = cos(r); return m;
}
Matrix3x3 multiplyMat(Matrix3x3 a, Matrix3x3 b) {
    Matrix3x3 res = {{{0,0,0},{0,0,0},{0,0,0}}};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) res.m[i][j] += a.m[i][k] * b.m[k][j];
    return res;
}
Point applyMatrix(Matrix3x3 m, Point p) {
    return {m.m[0][0] * p.x + m.m[0][1] * p.y + m.m[0][2], m.m[1][0] * p.x + m.m[1][1] * p.y + m.m[1][2]};
}

Point bezier4(Point p0, Point p1, Point p2, Point p3, float t) {
    float u = 1.0f - t, b0 = u*u*u, b1 = 3*t*u*u, b2 = 3*t*t*u, b3 = t*t*t;
    return {b0*p0.x + b1*p1.x + b2*p2.x + b3*p3.x, b0*p0.y + b1*p1.y + b2*p2.y + b3*p3.y};
}

// 3. Level Setup & Reset
char getTile(int r, int c) { return (r < 0 || r >= ROWS || c < 0 || c >= COLS) ? '#' : levelMap[ROWS - 1 - r][c]; }
void resetBall() { ballX = spawnX; ballY = spawnY; velX = velY = ballAngle = 0; onGround = false; invuln = 1.2f; }

void resetGame() {
    totalRings = 0; enemyCount = 0;
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
        char ch = getTile(r, c); float cx = (c + 0.5f) * TILE, cy = (r + 0.5f) * TILE;
        if (ch == 'S') { spawnX = cx; spawnY = cy; }
        else if (ch == 'O' && totalRings < 20) rings[totalRings++] = {cx, cy, false};
        else if (ch == 'H' && enemyCount < 10) enemies[enemyCount++] = {cx, cy, cx - 2*TILE, cx + 2*TILE, 65, 0, 1};
    }
    gotRings = score = 0; lives = 3; gameTime = camX = 0; resetBall(); invuln = 0;
}

void loseLife() { if (invuln > 0) return; if (--lives <= 0) { lives = 0; state = 3; } else resetBall(); }

// 4. Physics, Collisions & Animation
void updateGame(float dt) {
    if (state != 1) return;
    gameTime += dt; if (invuln > 0) invuln -= dt;
    velX = keyLeft ? -240.0f : (keyRight ? 240.0f : 0.0f);
    if (keyJump && onGround) { velY = 560.0f; onGround = false; }
    velY -= 960.0f * dt;
    ballX += velX * dt; ballY += velY * dt;
    ballAngle -= (velX * dt / ballR) * (180.0f / PI);
    onGround = false;

    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
        char t = getTile(r, c); float tx = c * TILE, ty = r * TILE;
        if (t == '#') {
            float cx = ballX; if (cx < tx) cx = tx; if (cx > tx + TILE) cx = tx + TILE;
            float cy = ballY; if (cy < ty) cy = ty; if (cy > ty + TILE) cy = ty + TILE;
            float dx = ballX - cx, dy = ballY - cy, dist = sqrt(dx*dx + dy*dy);
            if (dist < ballR && dist > 0.001f) {
                float nx = dx / dist, ny = dy / dist;
                ballX += nx * (ballR - dist); ballY += ny * (ballR - dist);
                if (ny > 0.5f && velY < 0) { velY = 0; onGround = true; }
                if (ny < -0.5f && velY > 0) velY = 0;
            }
        } else if ((t == '^' || t == 'v') && fabs(ballX - (tx + 20)) < 19 && fabs(ballY - (ty + 20)) < 19) loseLife();
        else if (t == 'E' && gotRings >= totalRings && fabs(ballX - (tx + 20)) < 28 && fabs(ballY - (ty + 20)) < 36) {
            score += 500 + lives * 100; state = 4;
        }
    }
    for (int i = 0; i < totalRings; i++)
        if (!rings[i].collected && fabs(ballX - rings[i].x) < 26 && fabs(ballY - rings[i].y) < 26) {
            rings[i].collected = true; gotRings++; score += 100;
        }
    for (int i = 0; i < enemyCount; i++) {
        enemies[i].x += enemies[i].dir * enemies[i].speed * dt;
        enemies[i].angle += 130.0f * dt;
        if (enemies[i].x >= enemies[i].maxX) enemies[i].dir = -1;
        if (enemies[i].x <= enemies[i].minX) enemies[i].dir = 1;
        if (fabs(ballX - enemies[i].x) < 22 && fabs(ballY - enemies[i].y) < 22) loseLife();
    }
    float maxCam = COLS * TILE - WIN_W;
    camX = ballX - WIN_W * 0.4f;
    if (camX < 0) camX = 0;
    if (camX > maxCam) camX = maxCam;
}

// 5. Drawing Helpers & Scene
void drawRect(float x1, float y1, float x2, float y2) {
    glBegin(GL_QUADS); glVertex2f(x1, y1); glVertex2f(x2, y1); glVertex2f(x2, y2); glVertex2f(x1, y2); glEnd();
}
void drawCircle(float cx, float cy, float r) {
    glBegin(GL_POLYGON); for (int i = 0; i < 20; i++) { float a = 2*PI*i/20; glVertex2f(cx + r*cos(a), cy + r*sin(a)); } glEnd();
}
void drawText(float x, float y, const char* s, void* font = GLUT_BITMAP_HELVETICA_18) {
    glRasterPos2f(x, y); for (int i = 0; s[i] != '\0'; i++) glutBitmapCharacter(font, s[i]);
}

void drawSkyAndHills() {
    glBegin(GL_QUADS);
    glColor3f(0.80f, 0.93f, 1.00f); glVertex2f(0, 0); glVertex2f(WIN_W, 0);
    glColor3f(0.40f, 0.72f, 0.96f); glVertex2f(WIN_W, TOP_Y); glVertex2f(0, TOP_Y);
    glEnd();
    glPushMatrix(); glTranslatef(-camX * 0.3f, 0, 0);
    glColor3f(0.50f, 0.80f, 0.55f);
    for (float sx = 0; sx < COLS * TILE; sx += 500) {
        Point p0 = {sx, 40}, p1 = {sx + 150, 220}, p2 = {sx + 350, 220}, p3 = {sx + 500, 40};
        glBegin(GL_POLYGON); for (int i = 0; i <= 20; i++) { Point p = bezier4(p0, p1, p2, p3, i / 20.0f); glVertex2f(p.x, p.y); } glEnd();
    }
    glPopMatrix();
}

void drawMap() {
    bool open = (gotRings >= totalRings);
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
        char t = getTile(r, c); float x = c * TILE, y = r * TILE;
        if (t == '#') {
            glColor3f(0.75f, 0.22f, 0.16f); drawRect(x, y, x + TILE, y + TILE);
            glColor3f(0.22f, 0.08f, 0.06f);
            glBegin(GL_LINES);
            glVertex2f(x, y + 20);      glVertex2f(x + TILE, y + 20);
            glVertex2f(x + 20, y + 20); glVertex2f(x + 20, y + TILE);
            glVertex2f(x + 10, y);      glVertex2f(x + 10, y + 20);
            glVertex2f(x + 30, y);      glVertex2f(x + 30, y + 20);
            glEnd();
            glColor3f(0.92f, 0.34f, 0.26f);
            glBegin(GL_LINES); glVertex2f(x, y + TILE - 1); glVertex2f(x + TILE, y + TILE - 1); glEnd();
        } else if (t == '^' || t == 'v') {
            float baseY = (t == '^') ? y : y + TILE;
            float tipY  = (t == '^') ? y + 30 : y + 10;
            for (int i = 0; i < 2; i++) {
                float sx = x + i * 20;
                glColor3f(0.85f, 0.87f, 0.90f);
                glBegin(GL_TRIANGLES); glVertex2f(sx + 2, baseY); glVertex2f(sx + 18, baseY); glVertex2f(sx + 10, tipY); glEnd();
                glColor3f(0.20f, 0.12f, 0.14f);
                glBegin(GL_LINE_LOOP); glVertex2f(sx + 2, baseY); glVertex2f(sx + 18, baseY); glVertex2f(sx + 10, tipY); glEnd();
            }
        } else if (t == 'E') {
            glColor3f(0.20f, 0.20f, 0.28f); drawRect(x + 2, y, x + TILE - 2, y + 54);
            if (open) glColor3f(0.15f, 0.85f, 0.35f); else glColor3f(0.60f, 0.15f, 0.15f);
            drawRect(x + 7, y + 2, x + TILE - 7, y + 48);
            if (!open) {
                glColor3f(0.95f, 0.95f, 0.95f);
                drawBresenhamLine((int)(x + 14), (int)(y + 3), (int)(x + 14), (int)(y + 47));
                drawBresenhamLine((int)(x + 26), (int)(y + 3), (int)(x + 26), (int)(y + 47));
            }
            glColor3f(1, 1, 1); drawText(x + 6, y + 60, "EXIT", GLUT_BITMAP_HELVETICA_12);
        }
    }
}

void drawEntities() {
    for (int i = 0; i < totalRings; i++) {
        if (rings[i].collected) continue;
        glPushMatrix(); glTranslatef(rings[i].x, rings[i].y, 0); glScalef(0.65f, 1.0f, 1.0f);
        glColor3f(1.0f, 0.85f, 0.10f); glLineWidth(3.0f);
        glBegin(GL_LINE_LOOP); for (int j = 0; j < 20; j++) { float a = 2*PI*j/20; glVertex2f(14*cos(a), 14*sin(a)); } glEnd();
        glLineWidth(1.0f); glPopMatrix();
    }
    for (int i = 0; i < enemyCount; i++) {
        Matrix3x3 M = multiplyMat(makeTranslate(enemies[i].x, enemies[i].y), makeRotate(enemies[i].angle));
        glColor3f(0.95f, 0.20f, 0.20f); glBegin(GL_TRIANGLES);
        for (int j = 0; j < 4; j++) {
            float a = j * PI / 2.0f;
            Point p1 = applyMatrix(M, {8*cos(a - 0.35f), 8*sin(a - 0.35f)}), p2 = applyMatrix(M, {17*cos(a), 17*sin(a)}), p3 = applyMatrix(M, {8*cos(a + 0.35f), 8*sin(a + 0.35f)});
            glVertex2f(p1.x, p1.y); glVertex2f(p2.x, p2.y); glVertex2f(p3.x, p3.y);
        }
        glEnd();
        glColor3f(0.35f, 0.10f, 0.25f); drawCircle(enemies[i].x, enemies[i].y, 9);
        glColor3f(1.0f, 0.85f, 0.20f); drawMidpointCircle((int)enemies[i].x, (int)enemies[i].y, 9);
    }
    glPushMatrix(); glTranslatef(ballX, ballY, 0); glRotatef(ballAngle, 0, 0, 1);
    glColor3f(0.92f, 0.12f, 0.12f); drawCircle(0, 0, ballR);
    glColor3f(1.00f, 0.80f, 0.80f); drawCircle(-4, 4, 4);
    glPopMatrix();
    glColor3f(0.25f, 0.02f, 0.02f); drawMidpointCircle((int)ballX, (int)ballY, (int)ballR);
}

// 6. HUD & Messages
void drawHUD() {
    glColor3f(0.10f, 0.12f, 0.18f); drawRect(0, TOP_Y, WIN_W, WIN_H);
    glColor3f(0.95f, 0.75f, 0.15f); drawBresenhamLine(0, (int)TOP_Y, WIN_W, (int)TOP_Y);
    char buf[128]; sprintf(buf, "RINGS: %d/%d   SCORE: %d   TIME: %.0fs   LIVES: %d", gotRings, totalRings, score, gameTime, lives);
    glColor3f(1.0f, 0.90f, 0.30f); drawText(20, TOP_Y + 23, buf);
    glColor3f(0.25f, 0.32f, 0.45f);
    drawRect(760, TOP_Y + 15, 860, TOP_Y + 45); drawRect(880, TOP_Y + 15, 980, TOP_Y + 45);
    glColor3f(1, 1, 1);
    drawText(785, TOP_Y + 25, (state == 1) ? "PAUSE" : "PLAY", GLUT_BITMAP_HELVETICA_12);
    drawText(908, TOP_Y + 25, "RESET", GLUT_BITMAP_HELVETICA_12);
}

void drawBox(const char* title, const char* msg) {
    glEnable(GL_BLEND); glColor4f(0.05f, 0.08f, 0.14f, 0.85f); drawRect(200, 190, 800, 380); glDisable(GL_BLEND);
    glColor3f(1.0f, 0.85f, 0.20f); drawText(370, 320, title, GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(1.0f, 1.00f, 1.00f); drawText(240, 250, msg, GLUT_BITMAP_HELVETICA_12);
}

// 7. GLUT Callbacks & Main
void display() {
    glClear(GL_COLOR_BUFFER_BIT);
    drawSkyAndHills();
    glPushMatrix(); glTranslatef(-camX, 0, 0); drawMap(); drawEntities(); glPopMatrix();
    drawHUD();
    if (state == 0) drawBox("BOUNCE CLASSIC", "Collect all rings & reach EXIT! Move: A/D or Arrows | Jump: W/Up/Space | Click PLAY");
    else if (state == 2) drawBox("PAUSED", "Press P or click PLAY to resume | R: Reset | Esc: Exit");
    else if (state == 3) drawBox("GAME OVER", "Out of lives! Press R or SPACE to play again.");
    else if (state == 4) drawBox("YOU WIN!", "Great job! Press R or SPACE to play again.");
    glutSwapBuffers();
}

void timer(int) { updateGame(0.016f); glutPostRedisplay(); glutTimerFunc(16, timer, 0); }
void reshape(int w, int h) {
    phyW = (w > 0) ? w : 1; phyH = (h > 0) ? h : 1; glViewport(0, 0, phyW, phyH);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0, WIN_W, 0, WIN_H); glMatrixMode(GL_MODELVIEW);
}
void keyboard(unsigned char key, int, int) {
    if (key == 27) exit(0);
    if (key == 'a' || key == 'A') keyLeft = true;
    if (key == 'd' || key == 'D') keyRight = true;
    if (key == 'w' || key == 'W' || key == ' ') keyJump = true;
    if (key == 'p' || key == 'P') state = (state == 1) ? 2 : 1;
    if (key == 'r' || key == 'R') { resetGame(); state = 1; }
    if ((key == ' ' || key == 13) && state != 1) { if (state >= 3) resetGame(); state = 1; }
}
void keyboardUp(unsigned char key, int, int) {
    if (key == 'a' || key == 'A') keyLeft = false;
    if (key == 'd' || key == 'D') keyRight = false;
    if (key == 'w' || key == 'W' || key == ' ') keyJump = false;
}
void specialKeys(int key, int, int) {
    if (key == GLUT_KEY_LEFT) keyLeft = true;
    if (key == GLUT_KEY_RIGHT) keyRight = true;
    if (key == GLUT_KEY_UP) keyJump = true;
}
void specialKeysUp(int key, int, int) {
    if (key == GLUT_KEY_LEFT) keyLeft = false;
    if (key == GLUT_KEY_RIGHT) keyRight = false;
    if (key == GLUT_KEY_UP) keyJump = false;
}
void mouse(int button, int btnState, int x, int y) {
    if (button != GLUT_LEFT_BUTTON || btnState != GLUT_DOWN) return;
    float lx = ((float)x / phyW) * WIN_W, ly = ((float)(phyH - y) / phyH) * WIN_H;
    if (lx >= 760 && lx <= 860 && ly >= TOP_Y + 15 && ly <= TOP_Y + 45) {
        if (state == 1) state = 2; else { if (state >= 3) resetGame(); state = 1; }
    } else if (lx >= 880 && lx <= 980 && ly >= TOP_Y + 15 && ly <= TOP_Y + 45) { resetGame(); state = 1; }
    else if (state == 0) state = 1;
}

int main(int argc, char* argv[]) {
    cout << "Bounce Classic - Move: A/D or Arrows | Jump: W/Up/Space | P: Pause | R: Reset | Esc: Exit\n";
    glutInit(&argc, argv); glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(WIN_W, WIN_H); glutCreateWindow("Bounce Classic");
    glClearColor(0.40f, 0.72f, 0.96f, 1.0f);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluOrtho2D(0, WIN_W, 0, WIN_H);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    resetGame();
    glutDisplayFunc(display); glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard); glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(specialKeys); glutSpecialUpFunc(specialKeysUp);
    glutMouseFunc(mouse); glutTimerFunc(16, timer, 0);
    glutMainLoop();
    return 0;
}