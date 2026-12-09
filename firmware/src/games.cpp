#include "games.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static constexpr uint16_t gRgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static constexpr uint16_t G_BG       = gRgb565(8, 12, 22);
static constexpr uint16_t G_CARD     = gRgb565(20, 28, 44);
static constexpr uint16_t G_BORDER   = gRgb565(56, 76, 108);
static constexpr uint16_t G_WHITE    = 0xFFFF;
static constexpr uint16_t G_BLACK    = 0x0000;
static constexpr uint16_t G_CYAN     = gRgb565(0, 232, 255);
static constexpr uint16_t G_BLUE     = gRgb565(40, 130, 255);
static constexpr uint16_t G_GREEN    = gRgb565(45, 230, 125);
static constexpr uint16_t G_YELLOW   = gRgb565(255, 220, 45);
static constexpr uint16_t G_AMBER    = gRgb565(255, 165, 25);
static constexpr uint16_t G_ORANGE   = gRgb565(255, 135, 40);
static constexpr uint16_t G_RED      = gRgb565(255, 55, 90);
static constexpr uint16_t G_PURPLE   = gRgb565(190, 80, 255);
static constexpr uint16_t G_PINK     = gRgb565(255, 70, 175);
static constexpr uint16_t G_MUTED    = gRgb565(135, 150, 175);

static const P5GameMeta P5_GAMES[NUM_P5_GAMES] = {
    {"Neon Breakout", "BREAKOUT", "Knob:Raquete | B1:Lanca",    G_CYAN},
    {"Genius Cyber",  "GENIUS",   "B1..B6:Cores | Knob:Modo",   G_YELLOW},
    {"Galaga Cyber",  "GALAGA",   "Knob:Nave | B1:Tiro B2:Aut", G_CYAN},
    {"Snake Neon",    "SNAKE",    "B1-4:D-Pad | Knob:Curva",    G_GREEN},
    {"Pong 1P / 2P",  "PONG",     "P1:Knob | P2:B5/6 | B1:2P",  G_PURPLE},
    {"Tetris Cyber",  "TETRIS",   "Knob:Col | B1:Gira B3:Cair", G_ORANGE},
    {"River Raid",    "RIVER RD", "Knob:Jato | B1:Tiro B2:V+",  G_BLUE},
    {"OutRun Neon",   "OUTRUN",   "Knob:Volante | B1:Gas B3:N", G_PINK},
    {"Pac-Man Cyber", "PAC-MAN",  "B1-4:D-Pad | Knob:Curva",    G_YELLOW},
    {"Flappy Neon",   "FLAPPY",   "B1/Knob:Voar | B2:Nivel",    G_GREEN},
    {"Frogger Cyber", "FROGGER",  "B1-4:D-Pad | Knob:Esq/Dir",  G_GREEN},
    {"Dino Cyber",    "DINO",     "B1/Knob:Pulo | B3:Abaixar",  G_ORANGE}
};

// Melodias e efeitos curtos para buzzer
static const FeedbackManager::GameTone SFX_START[] = {
    {523, 55}, {659, 55}, {784, 55}, {1046, 110}
};
static const FeedbackManager::GameTone SFX_GAMEOVER[] = {
    {494, 100}, {440, 100}, {392, 110}, {330, 140}, {262, 240}
};
static const FeedbackManager::GameTone SFX_STAGE[] = {
    {659, 65}, {784, 65}, {988, 70}, {1318, 130}
};
static const FeedbackManager::GameTone SFX_EXPLODE[] = {
    {220, 45}, {150, 55}, {110, 75}
};
static const FeedbackManager::GameTone SFX_LINE[] = {
    {784, 50}, {1046, 55}, {1318, 90}
};
static const FeedbackManager::GameTone SFX_FUEL_OK[] = {
    {880, 45}, {1175, 45}, {1568, 75}
};

static void drawSpriteGrid(TFT_eSprite& c, int16_t ox, int16_t oy, int16_t scale,
                           const char* const* rows, uint8_t numRows,
                           const char* keys, const uint16_t* cols, uint8_t numCols) {
    for (uint8_t ry = 0; ry < numRows; ++ry) {
        const char* row = rows[ry];
        for (uint8_t rx = 0; row[rx] != '\0'; ++rx) {
            char ch = row[rx];
            if (ch == '.' || ch == ' ') continue;
            for (uint8_t k = 0; k < numCols; ++k) {
                if (ch == keys[k]) {
                    if (scale == 1) {
                        c.drawPixel(ox + rx, oy + ry, cols[k]);
                    } else {
                        c.fillRect(ox + rx * scale, oy + ry * scale, scale, scale, cols[k]);
                    }
                    break;
                }
            }
        }
    }
}

static uint16_t darken565(uint16_t c, uint8_t pct) {
    uint16_t r = ((c >> 11) & 0x1F) * pct / 100;
    uint16_t g = ((c >> 5) & 0x3F) * pct / 100;
    uint16_t b = (c & 0x1F) * pct / 100;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

static uint16_t lighten565(uint16_t c, uint8_t add) {
    uint16_t r = min<uint16_t>(31, ((c >> 11) & 0x1F) + (add >> 3));
    uint16_t g = min<uint16_t>(63, ((c >> 5) & 0x3F) + (add >> 2));
    uint16_t b = min<uint16_t>(31, (c & 0x1F) + (add >> 3));
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

static void drawBevelBrick(TFT_eSprite& c, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t col) {
    c.fillRect(x, y, w, h, col);
    uint16_t hi = lighten565(col, 64);
    uint16_t lo = darken565(col, 55);
    c.drawFastHLine(x, y, w, hi);
    c.drawFastVLine(x, y, h, hi);
    c.drawFastHLine(x, y + h - 1, w, lo);
    c.drawFastVLine(x + w - 1, y, h, lo);
}

const P5GameMeta& GameHub::meta(uint8_t idx) {
    return P5_GAMES[(idx < NUM_P5_GAMES) ? idx : 0];
}

void GameHub::sfxTone(const AppState& st, FeedbackManager& fb, uint16_t freq, uint16_t durMs, bool interrupt) {
    if (!st.buzzerEnabled || st.p5SoundVolPct == 0) return;
    fb.playGameTone(freq, durMs, st.p5SoundVolPct, interrupt);
}

void GameHub::sfxPattern(const AppState& st, FeedbackManager& fb, const FeedbackManager::GameTone* seq, uint8_t count, bool interrupt) {
    if (!st.buzzerEnabled || st.p5SoundVolPct == 0) return;
    fb.playGameSfx(seq, count, st.p5SoundVolPct, interrupt);
}

void GameHub::flashLeds(AppState& st, uint8_t g, uint8_t y, uint8_t r, uint16_t ms) {
    st.p5LedG = g;
    st.p5LedY = y;
    st.p5LedR = r;
    st.p5LedUntilMs = millis() + ms;
}

void GameHub::recordScore(AppState& st) {
    uint8_t idx = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;
    if (st.p5Score > st.p5BestScores[idx]) {
        st.p5BestScores[idx] = st.p5Score;
    }
}

void GameHub::triggerGameOver(AppState& st, FeedbackManager& fb) {
    st.p5GameOver = true;
    recordScore(st);
    flashLeds(st, 0, 0, 240, 500);
    sfxPattern(st, fb, SFX_GAMEOVER, 5, true);
    st.oledDirty = true;
    st.tftDirty = true;
}

void GameHub::stopGame(AppState& state, FeedbackManager& feedback) {
    recordScore(state);
    state.p5GameActive = false;
    state.p5GamePaused = false;
    state.p5GameOver = false;
    state.p5LedUntilMs = 0;
    feedback.stopAllTones();
    state.tftDirty = true;
    state.oledDirty = true;
}

void GameHub::startGame(AppState& state, FeedbackManager& feedback) {
    uint8_t idx = (state.p5SelectedGame < NUM_P5_GAMES) ? state.p5SelectedGame : 0;
    randomSeed(micros() ^ millis());
    memset(&g_, 0, sizeof(g_));

    state.p5GameActive = true;
    state.p5GamePaused = false;
    state.p5GameOver = false;
    state.p5Score = 0;
    state.p5Lives = 3;
    state.p5Stage = 1;
    state.p5LedUntilMs = 0;
    lastTickMs_ = millis();

    switch (idx) {
        case 0: initBreakout(state); break;
        case 1: initGenius(state, feedback); break;
        case 2: initGalaga(state); break;
        case 3: initSnake(state); break;
        case 4: initPong(state); break;
        case 5: initTetris(state); break;
        case 6: initRiverRaid(state); break;
        case 7: initOutRun(state); break;
        case 8: initPacMan(state); break;
        case 9: initFlappy(state); break;
        case 10: initFrogger(state); break;
        case 11: initDino(state); break;
    }
    if (idx != 1) {
        sfxPattern(state, feedback, SFX_START, 4, true);
    }
    state.p5FrameDirty = true;
    state.tftDirty = true;
    state.oledDirty = true;
}

// ============================================================
// INICIALIZADORES DOS 12 JOGOS
// ============================================================
void GameHub::initBreakout(AppState& st) {
    BreakoutState& b = g_.breakout;
    b.padX = 132;
    b.launched = false;
    b.speedLvl = 1;
    b.ballX = b.padX + 26;
    b.ballY = GH - 20;
    b.ballVx = 2.6f;
    b.ballVy = -2.8f;
    for (int i = 0; i < 4; ++i) {
        b.trailX[i] = b.ballX;
        b.trailY[i] = b.ballY;
    }
    b.remaining = 50;
    for (int r = 0; r < 5; ++r) {
        for (int c = 0; c < 10; ++c) {
            b.bricks[r][c] = 1;
        }
    }
    b.sparkLife = 0;
    st.p5Lives = 3;
}

void GameHub::initGenius(AppState& st, FeedbackManager& fb) {
    GeniusState& s = g_.genius;
    s.sixButtons = true;
    s.seqLen = 1;
    s.seq[0] = static_cast<uint8_t>(random(0, s.sixButtons ? 6 : 4));
    s.userPos = 0;
    s.playPos = 0;
    s.showingSeq = true;
    s.litPad = -1;
    s.waitingNextRound = false;
    s.stepUntilMs = millis() + 350;
    st.p5Lives = 1;
    st.p5Stage = 1;
    (void)fb;
}

void GameHub::spawnGalagaWave(uint8_t stage) {
    GalagaState& ga = g_.galaga;
    int idx = 0;
    // 4 Boss Galagas no topo
    for (int c = 0; c < 4; ++c) {
        ga.enemies[idx++] = {0, 2, true, false, 0.0f, static_cast<float>(76 + c * 52), 14.0f, static_cast<float>(76 + c * 52), 14.0f};
    }
    // 6 Butterflies
    for (int c = 0; c < 6; ++c) {
        ga.enemies[idx++] = {1, 1, true, false, 0.0f, static_cast<float>(48 + c * 42), 36.0f, static_cast<float>(48 + c * 42), 36.0f};
    }
    // 8 Bees
    for (int c = 0; c < 8; ++c) {
        ga.enemies[idx++] = {2, 1, true, false, 0.0f, static_cast<float>(34 + c * 36), 56.0f, static_cast<float>(34 + c * 36), 56.0f};
    }
    ga.formOffsetX = 0;
    ga.formDir = 1;
    ga.diveCooldown = max<uint8_t>(18, 45 - stage * 4);
}

void GameHub::initGalaga(AppState& st) {
    GalagaState& ga = g_.galaga;
    ga.shipX = 160.0f;
    ga.autoFire = false;
    ga.bombs = 2;
    ga.speedTier = 1;
    ga.lastShotMs = 0;
    ga.lastEnemyShotMs = millis() + 800;
    ga.beamUntilMs = 0;
    ga.boomLife = 0;
    for (int i = 0; i < 6; ++i) ga.pBullets[i].active = false;
    for (int i = 0; i < 5; ++i) ga.eBullets[i].active = false;
    spawnGalagaWave(st.p5Stage);
    st.p5Lives = 3;
}

void GameHub::initSnake(AppState& st) {
    SnakeState& sn = g_.snake;
    sn.len = 4;
    for (int i = 0; i < 4; ++i) {
        sn.bodyX[i] = static_cast<int8_t>(14 - i);
        sn.bodyY[i] = 7;
    }
    sn.dir = 3; // Direita
    sn.nextDir = 3;
    sn.foodX = 22;
    sn.foodY = 5;
    sn.bonusX = -1;
    sn.bonusY = -1;
    sn.bonusTimer = 0;
    sn.lastMoveMs = millis();
    st.p5Lives = 1;
}

void GameHub::initPong(AppState& st) {
    PongState& po = g_.pong;
    po.p1Y = 52;
    po.p2Y = 52;
    po.bx = 160.0f;
    po.by = 72.0f;
    po.bvx = 3.2f;
    po.bvy = 1.9f;
    for (int i = 0; i < 4; ++i) {
        po.trailX[i] = po.bx;
        po.trailY[i] = po.by;
    }
    po.s1 = 0;
    po.s2 = 0;
    po.twoPlayers = false;
    po.aiDiff = 1;
    po.hitFlash = 0;
    st.p5Lives = 3;
}

// 7 pecas Tetris (4 rotacoes, 4x4 bitmask 16 bits)
static const uint16_t TETRO_MASKS[7][4] = {
    {0x0F00, 0x2222, 0x00F0, 0x4444}, // I
    {0x6600, 0x6600, 0x6600, 0x6600}, // O
    {0x4E00, 0x4640, 0x0E40, 0x4C40}, // T
    {0x6C00, 0x4620, 0x06C0, 0x8C40}, // S
    {0xC600, 0x2640, 0x0C60, 0x4C80}, // Z
    {0x8E00, 0x6440, 0x0E20, 0x44C0}, // J
    {0x2E00, 0x4460, 0x0E80, 0xC440}  // L
};
static const uint16_t TETRO_COLS[8] = {
    0, G_CYAN, G_YELLOW, G_PURPLE, G_GREEN, G_RED, G_BLUE, G_ORANGE
};

static bool tetrisCell(int8_t type, int8_t rot, int8_t r, int8_t c) {
    uint16_t mask = TETRO_MASKS[type % 7][rot & 3];
    int bit = 15 - (r * 4 + c);
    return ((mask >> bit) & 1) != 0;
}

static bool tetrisFits(const uint8_t board[16][10], int8_t type, int8_t rot, int8_t px, int8_t py) {
    for (int8_t r = 0; r < 4; ++r) {
        for (int8_t c = 0; c < 4; ++c) {
            if (!tetrisCell(type, rot, r, c)) continue;
            int8_t bx = px + c;
            int8_t by = py + r;
            if (bx < 0 || bx >= 10 || by >= 16) return false;
            if (by >= 0 && board[by][bx] != 0) return false;
        }
    }
    return true;
}

void GameHub::initTetris(AppState& st) {
    TetrisState& te = g_.tetris;
    memset(te.board, 0, sizeof(te.board));
    te.curType = static_cast<int8_t>(random(0, 7));
    te.nextType = static_cast<int8_t>(random(0, 7));
    te.holdType = -1;
    te.holdUsed = false;
    te.rot = 0;
    te.curX = 3;
    te.curY = -1;
    te.lines = 0;
    te.lastFallMs = millis();
    te.lastSoftDropMs = 0;
    st.p5Lives = 1;
}

static float rrRiverCenter(float worldY) {
    return 160.0f + sinf(worldY * 0.0085f) * 38.0f + sinf(worldY * 0.0037f) * 20.0f;
}

static float rrRiverHalfW(float worldY) {
    // Estreita periodicamente perto de pontes (~a cada 560 px)
    float mod = fmodf(fabsf(worldY), 560.0f);
    if (mod < 90.0f) {
        return 52.0f + mod * 0.35f;
    }
    return 86.0f + 18.0f * sinf(worldY * 0.011f);
}

void GameHub::rrInitRowObj(uint8_t idx, float yPos) {
    RRState& rr = g_.riverRaid;
    RRObj& o = rr.objs[idx % 8];
    float worldScroll = rr.scroll;
    o.active = true;
    float wy = worldScroll + (144.0f - yPos);
    float rc = rrRiverCenter(wy);
    float hw = rrRiverHalfW(wy);
    if (idx % 4 == 3) {
        o.kind = 3; // FUEL
        o.vx = 0.0f;
    } else if (idx == 7 && fmodf(fabsf(wy), 560.0f) < 55.0f) {
        o.kind = 4; // Ponte
        o.x = rc;
        o.vx = 0.0f;
        o.y = yPos;
        return;
    } else {
        o.kind = static_cast<uint8_t>(random(0, 3)); // heli / ship / jet
        o.vx = (o.kind == 2) ? ((random(0, 2) ? 1.8f : -1.8f)) : ((random(0, 2) ? 0.9f : -0.9f));
    }
    int16_t minX = static_cast<int16_t>(rc - hw + 18);
    int16_t maxX = static_cast<int16_t>(rc + hw - 18);
    if (maxX <= minX) maxX = minX + 10;
    o.x = static_cast<float>(random(minX, maxX));
    o.y = yPos;
}

void GameHub::initRiverRaid(AppState& st) {
    RRState& rr = g_.riverRaid;
    rr.jetX = 160.0f;
    rr.bank = 0;
    rr.fuel = 100.0f;
    rr.scroll = 120.0f;
    rr.riverPhase = 0.0f;
    rr.bulletActive = false;
    rr.bombs = 2;
    rr.lowFuelBeepMs = 0;
    rr.lastShotMs = 0;
    rr.boomLife = 0;
    for (uint8_t i = 0; i < 8; ++i) {
        rrInitRowObj(i, -static_cast<float>(i * 22 + 12));
    }
    st.p5Lives = 3;
}

void GameHub::initOutRun(AppState& st) {
    OutRunState& oru = g_.outRun;
    oru.playerX = 0.0f;
    oru.steer = 0.0f;
    oru.speed = 65.0f;
    oru.roadPos = 0.0f;
    oru.curve = 0.0f;
    oru.targetCurve = 0.35f;
    oru.curveDist = 120.0f;
    oru.distMeters = 0.0f;
    oru.timeLeftSec = 55.0f;
    oru.nitro = 100.0f;
    oru.autoGas = true; // Acelera automaticamente ao iniciar, podendo frear/nitro nos botoes!
    static const uint16_t CAR_COLS[5] = {G_CYAN, G_YELLOW, G_GREEN, G_ORANGE, G_PURPLE};
    for (int i = 0; i < 5; ++i) {
        oru.cars[i].active = true;
        oru.cars[i].z = 0.28f + i * 0.16f;
        oru.cars[i].lane = (i % 2 == 0) ? -0.45f : 0.45f;
        oru.cars[i].color = CAR_COLS[i];
        oru.cars[i].speed = 70.0f + (i % 3) * 20.0f;
    }
    st.p5Lives = 1;
}

// Mapa 12x19 classico compactado (1=parede, 2=ponto, 3=super, 0=vazio)
static const char* const PAC_MAP[12] = {
    "###################",
    "#3.......#.......3#",
    "#.##.###.#.###.##.#",
    "#.................#",
    "#.##.#.#####.#.##.#",
    "#....#...#...#....#",
    "####.### # ###.####",
    "#....#       #....#",
    "#.##.#.## ##.#.##.#",
    "#........ ........#",
    "#3##.###.#.###.##3#",
    "###################"
};

static void loadPacMaze(uint8_t grid[12][19], uint16_t& dotsOut) {
    dotsOut = 0;
    for (int r = 0; r < 12; ++r) {
        for (int c = 0; c < 19; ++c) {
            char ch = PAC_MAP[r][c];
            if (ch == '#') {
                grid[r][c] = 1;
            } else if (ch == '.') {
                grid[r][c] = 2;
                dotsOut++;
            } else if (ch == '3') {
                grid[r][c] = 3;
                dotsOut++;
            } else {
                grid[r][c] = 0;
            }
        }
    }
}

void GameHub::initPacMan(AppState& st) {
    PacManState& pm = g_.pacMan;
    loadPacMaze(pm.grid, pm.dotsLeft);
    pm.px = 9.0f;
    pm.py = 9.0f;
    pm.dir = 3;
    pm.nextDir = 3;
    pm.frightUntilMs = 0;
    pm.lastWakaMs = 0;
    pm.ghosts[0] = {9.0f, 5.0f, 0, G_RED};
    pm.ghosts[1] = {8.0f, 7.0f, 3, G_CYAN};
    pm.ghosts[2] = {10.0f, 7.0f, 0, G_PINK};
    pm.ghosts[3] = {9.0f, 7.0f, 1, G_ORANGE};
    st.p5Lives = 3;
}

void GameHub::initFlappy(AppState& st) {
    FlappyState& fl = g_.flappy;
    fl.birdY = 70.0f;
    fl.birdVy = 0.0f;
    fl.diff = 0;
    fl.skin = 0;
    fl.started = false;
    for (int i = 0; i < 4; ++i) {
        fl.pipes[i].x = 200.0f + i * 95.0f;
        fl.pipes[i].gapY = static_cast<int16_t>(random(44, GH - 46));
        fl.pipes[i].scored = false;
    }
    st.p5Lives = 1;
}

void GameHub::frogBuildLanes(uint8_t stage) {
    FroggerState& fr = g_.frogger;
    static const float SPEEDS[10] = {0.0f, 1.0f, -1.35f, 1.15f, -0.95f, 0.0f, -1.3f, 1.6f, -1.1f, 1.45f};
    float mult = 1.0f + (stage - 1) * 0.14f;
    for (int r = 1; r < 10; ++r) {
        fr.laneSpeed[r] = SPEEDS[r] * mult;
        for (int i = 0; i < 3; ++i) {
            if (r >= 1 && r <= 4) {
                uint8_t w = (r % 2 == 0) ? 46 : 36;
                fr.objs[r][i] = {static_cast<float>(i * 110 + (r * 23)), w, true};
            } else if (r >= 6 && r <= 9) {
                uint8_t w = (r == 6 || r == 8) ? 24 : 36;
                fr.objs[r][i] = {static_cast<float>(i * 105 + (r * 19)), w, true};
            } else {
                fr.objs[r][i] = {0, 0, false};
            }
        }
    }
}

void GameHub::initFrogger(AppState& st) {
    FroggerState& fr = g_.frogger;
    fr.fx = 8;
    fr.fy = 11;
    fr.subX = static_cast<float>(fr.fx * 20 + 4);
    for (int i = 0; i < 5; ++i) fr.padsFilled[i] = false;
    frogBuildLanes(st.p5Stage);
    st.p5Lives = 3;
}

void GameHub::initDino(AppState& st) {
    DinoState& di = g_.dino;
    di.dinoY = 0.0f;
    di.dinoVy = 0.0f;
    di.jumping = false;
    di.ducking = false;
    di.nightMode = false;
    di.manualNight = false;
    di.speed = 3.8f;
    di.groundScroll = 0.0f;
    di.lastStepScoreMs = millis();
    for (int i = 0; i < 4; ++i) {
        di.obs[i].active = (i == 0);
        di.obs[i].kind = 0;
        di.obs[i].x = 340.0f + i * 140.0f;
        di.obs[i].passed = false;
    }
    st.p5Lives = 1;
}

// ============================================================
// INPUTS DOS JOGOS
// ============================================================
void GameHub::handleInput(AppState& st, const InputEvents& ev, const InputManager& inputs, FeedbackManager& fb) {
    if (!st.p5GameActive) return;

    uint8_t idx = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;

    // Botao 6 reseta quase todos os jogos (exceto Genius onde B6 e pad #6, e Pong onde B4 reseta)
    if (idx != 1 && idx != 4 && ev.btn[5] == BTN_CLICK) {
        startGame(st, fb);
        return;
    }

    // Se estiver em Game Over, qualquer clique no knob ou B1/B6 reinicia
    if (st.p5GameOver) {
        if (ev.encSw == BTN_CLICK || ev.btn[0] == BTN_CLICK || ev.btn[5] == BTN_CLICK) {
            startGame(st, fb);
        }
        return;
    }

    switch (idx) {
        case 0: { // Breakout
            BreakoutState& b = g_.breakout;
            if (ev.encDelta != 0) {
                b.padX = static_cast<int16_t>(constrain(b.padX + ev.encDelta * 10, 4, GW - 56));
                if (!b.launched) b.ballX = b.padX + 26;
            }
            if (ev.btn[0] == BTN_CLICK || ev.encSw == BTN_CLICK) {
                if (!b.launched) {
                    b.launched = true;
                    sfxTone(st, fb, 988, 45);
                } else {
                    st.p5GamePaused = !st.p5GamePaused;
                }
            } else if (ev.btn[3] == BTN_CLICK || ev.btn[4] == BTN_CLICK) {
                if (ev.btn[3] == BTN_CLICK) st.p5GamePaused = !st.p5GamePaused;
                else b.speedLvl = (b.speedLvl % 3) + 1;
            }
            break;
        }
        case 1: { // Genius
            GeniusState& ge = g_.genius;
            static const uint16_t PAD_TONES[6] = {262, 330, 392, 523, 659, 784};
            static const uint8_t PAD_LED[6][3] = {
                {220, 0, 0}, {0, 220, 0}, {0, 0, 220},
                {160, 160, 0}, {140, 0, 140}, {0, 160, 160}
            };
            if (ev.encSw == BTN_CLICK) {
                startGame(st, fb);
                return;
            }
            if (ev.encDelta != 0 && ge.seqLen == 1 && ge.showingSeq) {
                ge.sixButtons = !ge.sixButtons;
                ge.seq[0] = static_cast<uint8_t>(random(0, ge.sixButtons ? 6 : 4));
                sfxTone(st, fb, ge.sixButtons ? 880 : 660, 40);
            }
            if (!ge.showingSeq && !ge.waitingNextRound) {
                uint8_t maxPads = ge.sixButtons ? 6 : 4;
                for (uint8_t b = 0; b < maxPads; ++b) {
                    if (ev.btn[b] == BTN_CLICK) {
                        ge.litPad = static_cast<int8_t>(b);
                        ge.stepUntilMs = millis() + 210;
                        sfxTone(st, fb, PAD_TONES[b], 160);
                        flashLeds(st, PAD_LED[b][0], PAD_LED[b][1], PAD_LED[b][2], 200);
                        if (b == ge.seq[ge.userPos]) {
                            ge.userPos++;
                            st.p5Score += 10;
                            if (ge.userPos >= ge.seqLen) {
                                st.p5Score += ge.seqLen * 5;
                                st.p5Stage = ge.seqLen + 1;
                                if (ge.seqLen < 47) {
                                    ge.seq[ge.seqLen++] = static_cast<uint8_t>(random(0, maxPads));
                                }
                                ge.waitingNextRound = true;
                                ge.stepUntilMs = millis() + 550;
                                st.oledDirty = true;
                            }
                        } else {
                            triggerGameOver(st, fb);
                        }
                        break;
                    }
                }
            }
            break;
        }
        case 2: { // Galaga
            GalagaState& ga = g_.galaga;
            if (ev.encDelta != 0) {
                ga.shipX = constrain(ga.shipX + ev.encDelta * 9.0f, 16.0f, GW - 16.0f);
            }
            if (ev.btn[1] == BTN_CLICK) {
                ga.autoFire = !ga.autoFire;
                sfxTone(st, fb, ga.autoFire ? 1175 : 587, 45);
            } else if (ev.btn[2] == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
            } else if (ev.btn[3] == BTN_CLICK && ga.bombs > 0) {
                ga.bombs--;
                for (int i = 0; i < 5; ++i) ga.eBullets[i].active = false;
                sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                flashLeds(st, 0, 220, 220, 220);
            } else if (ev.btn[4] == BTN_CLICK) {
                ga.speedTier = (ga.speedTier % 3) + 1;
            } else if (ev.encSw == BTN_CLICK) {
                // Disparo imediato pelo knob click
                for (int i = 0; i < 6; ++i) {
                    if (!ga.pBullets[i].active) {
                        ga.pBullets[i] = {true, ga.shipX - 5.0f, GH - 24.0f};
                        break;
                    }
                }
                for (int i = 0; i < 6; ++i) {
                    if (!ga.pBullets[i].active) {
                        ga.pBullets[i] = {true, ga.shipX + 5.0f, GH - 24.0f};
                        break;
                    }
                }
                sfxTone(st, fb, 1380, 35);
            }
            break;
        }
        case 3: { // Snake
            SnakeState& sn = g_.snake;
            // D-pad: B1=Esq(0), B2=Cima(1), B3=Baixo(2), B4=Dir(3)
            if (ev.btn[0] == BTN_CLICK && sn.dir != 3) sn.nextDir = 0;
            else if (ev.btn[1] == BTN_CLICK && sn.dir != 2) sn.nextDir = 1;
            else if (ev.btn[2] == BTN_CLICK && sn.dir != 1) sn.nextDir = 2;
            else if (ev.btn[3] == BTN_CLICK && sn.dir != 0) sn.nextDir = 3;
            else if (ev.btn[4] == BTN_CLICK || ev.encSw == BTN_CLICK) st.p5GamePaused = !st.p5GamePaused;
            if (ev.encDelta != 0) {
                // Mapa circular horario: Cima(1) -> Dir(3) -> Baixo(2) -> Esq(0)
                static const int8_t CW[4] = {1, 3, 0, 2};
                static const int8_t CCW[4] = {2, 0, 3, 1};
                sn.nextDir = (ev.encDelta > 0) ? CW[sn.dir] : CCW[sn.dir];
            }
            break;
        }
        case 4: { // Pong
            PongState& po = g_.pong;
            if (ev.encDelta != 0) {
                po.p1Y = static_cast<int16_t>(constrain(po.p1Y + ev.encDelta * 7, 4, GH - 38));
            }
            if (ev.btn[0] == BTN_CLICK) {
                po.twoPlayers = !po.twoPlayers;
                sfxTone(st, fb, po.twoPlayers ? 1046 : 784, 55);
            } else if (ev.btn[1] == BTN_CLICK) {
                po.aiDiff = (po.aiDiff + 1) % 3;
            } else if (ev.btn[2] == BTN_CLICK || ev.encSw == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
            } else if (ev.btn[3] == BTN_CLICK) {
                startGame(st, fb);
                return;
            }
            break;
        }
        case 5: { // Tetris
            TetrisState& te = g_.tetris;
            if (ev.btn[4] == BTN_CLICK || ev.encSw == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
                return;
            }
            if (st.p5GamePaused) return;
            if (ev.encDelta != 0) {
                int8_t dir = (ev.encDelta > 0) ? 1 : -1;
                int8_t steps = abs(ev.encDelta);
                for (int8_t s = 0; s < steps; ++s) {
                    if (tetrisFits(te.board, te.curType, te.rot, te.curX + dir, te.curY)) {
                        te.curX += dir;
                    }
                }
            }
            if (ev.btn[0] == BTN_CLICK) { // Girar com wall-kick simples
                int8_t nr = (te.rot + 1) & 3;
                static const int8_t KICKS[5] = {0, -1, 1, -2, 2};
                for (int8_t k = 0; k < 5; ++k) {
                    if (tetrisFits(te.board, te.curType, nr, te.curX + KICKS[k], te.curY)) {
                        te.rot = nr;
                        te.curX += KICKS[k];
                        sfxTone(st, fb, 660, 22);
                        break;
                    }
                }
            } else if (ev.btn[2] == BTN_CLICK) { // Hard Drop
                while (tetrisFits(te.board, te.curType, te.rot, te.curX, te.curY + 1)) {
                    te.curY++;
                    st.p5Score += 2;
                }
                te.lastFallMs = 0; // Trava imediatamente no proximo tick
                sfxTone(st, fb, 380, 45);
            } else if (ev.btn[3] == BTN_CLICK && !te.holdUsed) { // Hold
                int8_t prevHold = te.holdType;
                te.holdType = te.curType;
                if (prevHold >= 0) {
                    te.curType = prevHold;
                } else {
                    te.curType = te.nextType;
                    te.nextType = static_cast<int8_t>(random(0, 7));
                }
                te.rot = 0;
                te.curX = 3;
                te.curY = -1;
                te.holdUsed = true;
                sfxTone(st, fb, 880, 35);
            }
            break;
        }
        case 6: { // River Raid
            RRState& rr = g_.riverRaid;
            if (ev.encDelta != 0) {
                rr.jetX = constrain(rr.jetX + ev.encDelta * 6.5f, 16.0f, GW - 16.0f);
                rr.bank = (ev.encDelta > 0) ? 1 : -1;
            }
            if (ev.encSw == BTN_CLICK && !rr.bulletActive) {
                rr.bulletActive = true;
                rr.bulletX = rr.jetX;
                rr.bulletY = GH - 30.0f;
                sfxTone(st, fb, 1480, 35);
            }
            if (ev.btn[3] == BTN_CLICK && rr.bombs > 0) {
                rr.bombs--;
                for (int i = 0; i < 8; ++i) {
                    if (rr.objs[i].active && rr.objs[i].kind != 3) {
                        rr.objs[i].active = false;
                        st.p5Score += 60;
                    }
                }
                sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                flashLeds(st, 220, 220, 220, 220);
            } else if (ev.btn[4] == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
            }
            break;
        }
        case 7: { // OutRun
            OutRunState& oru = g_.outRun;
            if (ev.encDelta != 0) {
                oru.steer = constrain(oru.steer + ev.encDelta * 0.22f, -1.0f, 1.0f);
            }
            if (ev.btn[3] == BTN_CLICK) {
                oru.autoGas = !oru.autoGas;
                sfxTone(st, fb, oru.autoGas ? 988 : 587, 45);
            } else if (ev.btn[4] == BTN_CLICK || ev.encSw == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
            }
            break;
        }
        case 8: { // Pac-Man
            PacManState& pm = g_.pacMan;
            if (ev.btn[0] == BTN_CLICK) pm.nextDir = 0;
            else if (ev.btn[1] == BTN_CLICK) pm.nextDir = 1;
            else if (ev.btn[2] == BTN_CLICK) pm.nextDir = 2;
            else if (ev.btn[3] == BTN_CLICK) pm.nextDir = 3;
            else if (ev.btn[4] == BTN_CLICK || ev.encSw == BTN_CLICK) st.p5GamePaused = !st.p5GamePaused;
            if (ev.encDelta != 0) {
                static const int8_t CW[4] = {1, 3, 0, 2};
                static const int8_t CCW[4] = {2, 0, 3, 1};
                pm.nextDir = (ev.encDelta > 0) ? CW[pm.dir] : CCW[pm.dir];
            }
            break;
        }
        case 9: { // Flappy Neon
            FlappyState& fl = g_.flappy;
            if (ev.btn[0] == BTN_CLICK || ev.encSw == BTN_CLICK || ev.encDelta != 0) {
                fl.started = true;
                fl.birdVy = -3.8f;
                sfxTone(st, fb, 784, 30);
            } else if (ev.btn[1] == BTN_CLICK) {
                fl.diff = (fl.diff + 1) % 3;
            } else if (ev.btn[2] == BTN_CLICK) {
                fl.skin = (fl.skin + 1) % 3;
            } else if (ev.btn[3] == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
            }
            break;
        }
        case 10: { // Frogger
            FroggerState& fr = g_.frogger;
            if (ev.btn[4] == BTN_CLICK || ev.encSw == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
                return;
            }
            if (st.p5GamePaused) return;
            int8_t dx = 0, dy = 0;
            if (ev.btn[0] == BTN_CLICK || ev.encDelta < 0) dx = -1;
            else if (ev.btn[3] == BTN_CLICK || ev.encDelta > 0) dx = 1;
            else if (ev.btn[1] == BTN_CLICK) dy = -1;
            else if (ev.btn[2] == BTN_CLICK) dy = 1;
            if (dx != 0 || dy != 0) {
                int8_t nx = constrain(fr.fx + dx, 0, 15);
                int8_t ny = constrain(fr.fy + dy, 0, 11);
                fr.fx = nx;
                fr.fy = ny;
                if (dx != 0) fr.subX = static_cast<float>(nx * 20 + 4);
                if (dy < 0) st.p5Score += 10;
                sfxTone(st, fb, 523 + (11 - ny) * 45, 28);
            }
            break;
        }
        case 11: { // Dino Cyber
            DinoState& di = g_.dino;
            if ((ev.btn[0] == BTN_CLICK || ev.btn[1] == BTN_CLICK || ev.encSw == BTN_CLICK || ev.encDelta > 0) && !di.jumping) {
                di.jumping = true;
                di.dinoVy = (ev.btn[1] == BTN_CLICK) ? -6.9f : -5.8f;
                sfxTone(st, fb, 740, 40);
            } else if (ev.btn[3] == BTN_CLICK) {
                st.p5GamePaused = !st.p5GamePaused;
            } else if (ev.btn[4] == BTN_CLICK) {
                di.manualNight = !di.manualNight;
                di.nightMode = !di.nightMode;
            }
            break;
        }
    }
    (void)inputs;
    st.p5FrameDirty = true;
}

// ============================================================
// TICK DE ATUALIZACAO DOS 12 JOGOS (~30 FPS)
// ============================================================
void GameHub::tick(AppState& st, const InputManager& inputs, FeedbackManager& fb) {
    uint32_t now = millis();
    if ((now - lastTickMs_) < 33) return;
    lastTickMs_ = now;
    animTick_++;

    if (!st.p5GameActive || st.p5GamePaused || st.p5GameOver) {
        return;
    }

    uint8_t idx = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;

    switch (idx) {
        case 0: { // Breakout
            BreakoutState& b = g_.breakout;
            if (inputs.isBtnDown(1)) b.padX = max<int16_t>(4, b.padX - 6);
            if (inputs.isBtnDown(2)) b.padX = min<int16_t>(GW - 56, b.padX + 6);
            if (!b.launched) {
                b.ballX = b.padX + 26;
                b.ballY = GH - 20;
                break;
            }
            if (b.sparkLife > 0) b.sparkLife--;
            for (int i = 3; i > 0; --i) {
                b.trailX[i] = b.trailX[i - 1];
                b.trailY[i] = b.trailY[i - 1];
            }
            b.trailX[0] = b.ballX;
            b.trailY[0] = b.ballY;

            float mult = 0.85f + b.speedLvl * 0.25f;
            b.ballX += b.ballVx * mult;
            b.ballY += b.ballVy * mult;
            if (b.ballX <= 5.0f) { b.ballX = 5.0f; b.ballVx = fabsf(b.ballVx); sfxTone(st, fb, 440, 20, false); }
            if (b.ballX >= GW - 5.0f) { b.ballX = GW - 5.0f; b.ballVx = -fabsf(b.ballVx); sfxTone(st, fb, 440, 20, false); }
            if (b.ballY <= 5.0f) { b.ballY = 5.0f; b.ballVy = fabsf(b.ballVy); sfxTone(st, fb, 520, 20, false); }

            // Colisao raquete
            if (b.ballVy > 0 && b.ballY >= GH - 18 && b.ballY <= GH - 10 &&
                b.ballX >= b.padX - 3 && b.ballX <= b.padX + 55) {
                float hit = (b.ballX - (b.padX + 26.0f)) / 26.0f;
                b.ballVx = hit * 3.8f;
                if (fabsf(b.ballVx) < 0.8f) b.ballVx = (hit >= 0) ? 0.9f : -0.9f;
                b.ballVy = -fabsf(b.ballVy);
                b.ballY = GH - 19;
                sfxTone(st, fb, 659, 28, false);
            }

            // Colisao tijolos
            for (int r = 0; r < 5; ++r) {
                int16_t ry = 8 + r * 12;
                if (b.ballY < ry - 3 || b.ballY > ry + 12) continue;
                for (int c = 0; c < 10; ++c) {
                    if (!b.bricks[r][c]) continue;
                    int16_t rx = 10 + c * 30;
                    if (b.ballX >= rx - 2 && b.ballX <= rx + 30) {
                        b.bricks[r][c] = 0;
                        b.ballVy = -b.ballVy;
                        b.remaining--;
                        st.p5Score += (5 - r) * 10;
                        b.sparkX = rx + 14;
                        b.sparkY = ry + 4;
                        b.sparkLife = 5;
                        sfxTone(st, fb, 600 + (5 - r) * 110, 32);
                        flashLeds(st, 180, 120, 0, 90);
                        st.oledDirty = true;
                        break;
                    }
                }
            }
            if (b.remaining == 0) {
                st.p5Stage++;
                b.speedLvl = min<uint8_t>(3, b.speedLvl + 1);
                initBreakout(st);
                sfxPattern(st, fb, SFX_STAGE, 4, true);
            } else if (b.ballY > GH + 4) {
                st.p5Lives--;
                if (st.p5Lives == 0) {
                    triggerGameOver(st, fb);
                } else {
                    b.launched = false;
                    b.ballVx = 2.5f;
                    b.ballVy = -2.8f;
                    flashLeds(st, 0, 0, 220, 200);
                    sfxTone(st, fb, 240, 140);
                    st.oledDirty = true;
                }
            }
            break;
        }
        case 1: { // Genius
            GeniusState& ge = g_.genius;
            static const uint16_t PAD_TONES[6] = {262, 330, 392, 523, 659, 784};
            static const uint8_t PAD_LED[6][3] = {
                {220, 0, 0}, {0, 220, 0}, {0, 0, 220},
                {160, 160, 0}, {140, 0, 140}, {0, 160, 160}
            };
            if (ge.waitingNextRound && now >= ge.stepUntilMs) {
                ge.waitingNextRound = false;
                ge.showingSeq = true;
                ge.playPos = 0;
                ge.userPos = 0;
                ge.litPad = -1;
                ge.stepUntilMs = now + 200;
            } else if (ge.showingSeq && now >= ge.stepUntilMs) {
                if (ge.litPad >= 0) {
                    ge.litPad = -1;
                    ge.stepUntilMs = now + 140;
                    if (ge.playPos >= ge.seqLen) {
                        ge.showingSeq = false;
                        ge.userPos = 0;
                    }
                } else if (ge.playPos < ge.seqLen) {
                    uint8_t p = ge.seq[ge.playPos++];
                    ge.litPad = static_cast<int8_t>(p);
                    uint16_t dur = max<uint16_t>(160, 380 - ge.seqLen * 16);
                    sfxTone(st, fb, PAD_TONES[p], dur);
                    flashLeds(st, PAD_LED[p][0], PAD_LED[p][1], PAD_LED[p][2], dur);
                    ge.stepUntilMs = now + dur;
                }
            } else if (!ge.showingSeq && ge.litPad >= 0 && now >= ge.stepUntilMs) {
                ge.litPad = -1;
            }
            break;
        }
        case 2: { // Galaga
            GalagaState& ga = g_.galaga;
            if (ga.boomLife > 0) ga.boomLife--;
            if (inputs.isBtnDown(0) || ga.autoFire) {
                if ((now - ga.lastShotMs) >= 240) {
                    ga.lastShotMs = now;
                    int fired = 0;
                    for (int i = 0; i < 6 && fired < 2; ++i) {
                        if (!ga.pBullets[i].active) {
                            ga.pBullets[i] = {true, ga.shipX + (fired == 0 ? -5.0f : 5.0f), GH - 24.0f};
                            fired++;
                        }
                    }
                    if (fired > 0) sfxTone(st, fb, 1320, 26, false);
                }
            }

            ga.formOffsetX += ga.formDir * ga.speedTier;
            if (ga.formOffsetX > 18 || ga.formOffsetX < -18) ga.formDir = -ga.formDir;

            if (ga.diveCooldown > 0) {
                ga.diveCooldown--;
            } else {
                for (int i = 0; i < 18; ++i) {
                    if (ga.enemies[i].alive && !ga.enemies[i].diving && random(0, 10) == 0) {
                        ga.enemies[i].diving = true;
                        ga.enemies[i].diveT = 0.0f;
                        if (ga.enemies[i].kind == 0) ga.beamUntilMs = now + 900;
                        ga.diveCooldown = max<uint8_t>(22, 65 - st.p5Stage * 6);
                        break;
                    }
                }
            }

            uint8_t aliveCount = 0;
            for (int i = 0; i < 18; ++i) {
                GalagaEnemy& e = ga.enemies[i];
                if (!e.alive) continue;
                aliveCount++;
                if (e.diving) {
                    e.diveT += 0.045f * ga.speedTier;
                    e.y = e.baseY + e.diveT * 58.0f;
                    e.x = e.baseX + ga.formOffsetX + sinf(e.diveT * 2.5f) * 32.0f;
                    if (e.y > GH + 12) {
                        e.diving = false;
                        e.x = e.baseX + ga.formOffsetX;
                        e.y = e.baseY;
                    }
                    if (fabsf(e.x - ga.shipX) < 12 && fabsf(e.y - (GH - 16)) < 12) {
                        e.alive = false;
                        st.p5Lives--;
                        sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                        flashLeds(st, 0, 0, 240, 250);
                        st.oledDirty = true;
                        if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                    }
                } else {
                    e.x = e.baseX + ga.formOffsetX;
                    e.y = e.baseY;
                }
            }

            // Tiros inimigos
            if ((now - ga.lastEnemyShotMs) >= static_cast<uint32_t>(max<int>(420, 1100 - st.p5Stage * 90))) {
                ga.lastEnemyShotMs = now;
                for (int b = 0; b < 5; ++b) {
                    if (!ga.eBullets[b].active) {
                        int pick = static_cast<int>(random(0, 18));
                        if (ga.enemies[pick].alive) {
                            ga.eBullets[b] = {true, ga.enemies[pick].x, ga.enemies[pick].y + 8};
                        }
                        break;
                    }
                }
            }

            // Move balas jogador + colisao
            for (int i = 0; i < 6; ++i) {
                if (!ga.pBullets[i].active) continue;
                ga.pBullets[i].y -= 6.5f;
                if (ga.pBullets[i].y < 0) { ga.pBullets[i].active = false; continue; }
                for (int e = 0; e < 18; ++e) {
                    GalagaEnemy& en = ga.enemies[e];
                    if (!en.alive) continue;
                    if (fabsf(ga.pBullets[i].x - en.x) < 10 && fabsf(ga.pBullets[i].y - en.y) < 9) {
                        ga.pBullets[i].active = false;
                        en.hp--;
                        if (en.hp == 0) {
                            en.alive = false;
                            st.p5Score += (en.kind == 0 ? 150 : (en.kind == 1 ? 80 : 50));
                            ga.boomX = static_cast<int16_t>(en.x);
                            ga.boomY = static_cast<int16_t>(en.y);
                            ga.boomLife = 5;
                            sfxTone(st, fb, 520, 40, false);
                            flashLeds(st, 160, 160, 0, 80);
                            st.oledDirty = true;
                        } else {
                            sfxTone(st, fb, 920, 25, false);
                        }
                        break;
                    }
                }
            }

            // Move balas inimigas
            for (int i = 0; i < 5; ++i) {
                if (!ga.eBullets[i].active) continue;
                ga.eBullets[i].y += 3.1f + st.p5Stage * 0.25f;
                if (ga.eBullets[i].y > GH) { ga.eBullets[i].active = false; continue; }
                if (fabsf(ga.eBullets[i].x - ga.shipX) < 10 && fabsf(ga.eBullets[i].y - (GH - 16)) < 9) {
                    ga.eBullets[i].active = false;
                    st.p5Lives--;
                    sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                    flashLeds(st, 0, 0, 240, 250);
                    st.oledDirty = true;
                    if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                }
            }

            if (aliveCount == 0) {
                st.p5Stage++;
                spawnGalagaWave(st.p5Stage);
                sfxPattern(st, fb, SFX_STAGE, 4, true);
                flashLeds(st, 220, 0, 0, 250);
                st.oledDirty = true;
            }
            break;
        }
        case 3: { // Snake
            SnakeState& sn = g_.snake;
            uint32_t interval = max<uint32_t>(75, 165 - sn.len * 3);
            if ((now - sn.lastMoveMs) < interval) break;
            sn.lastMoveMs = now;
            sn.dir = sn.nextDir;
            int8_t hx = sn.bodyX[0];
            int8_t hy = sn.bodyY[0];
            if (sn.dir == 0) hx--;
            else if (sn.dir == 1) hy--;
            else if (sn.dir == 2) hy++;
            else hx++;

            if (hx < 0 || hx >= 30 || hy < 0 || hy >= 13) {
                triggerGameOver(st, fb);
                return;
            }
            for (int i = 0; i < sn.len - 1; ++i) {
                if (sn.bodyX[i] == hx && sn.bodyY[i] == hy) {
                    triggerGameOver(st, fb);
                    return;
                }
            }
            bool ate = (hx == sn.foodX && hy == sn.foodY);
            bool ateBonus = (sn.bonusTimer > 0 && hx == sn.bonusX && hy == sn.bonusY);
            if (ate && sn.len < 95) sn.len++;
            for (int i = sn.len - 1; i > 0; --i) {
                sn.bodyX[i] = sn.bodyX[i - 1];
                sn.bodyY[i] = sn.bodyY[i - 1];
            }
            sn.bodyX[0] = hx;
            sn.bodyY[0] = hy;
            if (ate) {
                st.p5Score += 20;
                sfxTone(st, fb, 1175, 45);
                flashLeds(st, 200, 0, 0, 100);
                sn.foodX = static_cast<int8_t>(random(0, 30));
                sn.foodY = static_cast<int8_t>(random(0, 13));
                if (sn.len % 5 == 0) {
                    sn.bonusX = static_cast<int8_t>(random(0, 30));
                    sn.bonusY = static_cast<int8_t>(random(0, 13));
                    sn.bonusTimer = 38;
                }
                st.oledDirty = true;
            }
            if (ateBonus) {
                st.p5Score += 60;
                sn.bonusTimer = 0;
                sfxPattern(st, fb, SFX_FUEL_OK, 3);
                flashLeds(st, 0, 220, 0, 150);
                st.oledDirty = true;
            } else if (sn.bonusTimer > 0) {
                sn.bonusTimer--;
            }
            break;
        }
        case 4: { // Pong
            PongState& po = g_.pong;
            if (po.hitFlash > 0) po.hitFlash--;
            if (po.twoPlayers) {
                if (inputs.isBtnDown(4)) po.p2Y = max<int16_t>(4, po.p2Y - 5);
                if (inputs.isBtnDown(5)) po.p2Y = min<int16_t>(GH - 38, po.p2Y + 5);
            } else {
                float aiSpd = 1.9f + po.aiDiff * 1.1f;
                int16_t target = static_cast<int16_t>(po.by) - 16;
                if (po.p2Y + 2 < target) po.p2Y = min<int16_t>(GH - 38, po.p2Y + static_cast<int16_t>(aiSpd));
                else if (po.p2Y - 2 > target) po.p2Y = max<int16_t>(4, po.p2Y - static_cast<int16_t>(aiSpd));
            }
            for (int i = 3; i > 0; --i) {
                po.trailX[i] = po.trailX[i - 1];
                po.trailY[i] = po.trailY[i - 1];
            }
            po.trailX[0] = po.bx;
            po.trailY[0] = po.by;
            po.bx += po.bvx;
            po.by += po.bvy;

            if (po.by <= 5.0f) { po.by = 5.0f; po.bvy = fabsf(po.bvy); sfxTone(st, fb, 440, 20, false); }
            if (po.by >= GH - 5.0f) { po.by = GH - 5.0f; po.bvy = -fabsf(po.bvy); sfxTone(st, fb, 440, 20, false); }

            if (po.bvx < 0 && po.bx <= 24 && po.bx >= 14 && po.by >= po.p1Y - 3 && po.by <= po.p1Y + 37) {
                po.bx = 25;
                po.bvx = min(6.2f, fabsf(po.bvx) * 1.05f);
                po.bvy = ((po.by - (po.p1Y + 17)) / 17.0f) * 3.4f;
                po.hitFlash = 4;
                sfxTone(st, fb, 880, 28);
            }
            if (po.bvx > 0 && po.bx >= GW - 24 && po.bx <= GW - 14 && po.by >= po.p2Y - 3 && po.by <= po.p2Y + 37) {
                po.bx = GW - 25;
                po.bvx = -min(6.2f, fabsf(po.bvx) * 1.05f);
                po.bvy = ((po.by - (po.p2Y + 17)) / 17.0f) * 3.4f;
                po.hitFlash = 4;
                sfxTone(st, fb, 660, 28);
            }
            if (po.bx < 0) {
                po.s2++;
                po.bx = 160; po.by = 72; po.bvx = 3.2f; po.bvy = (random(0, 2) ? 1.8f : -1.8f);
                flashLeds(st, 0, 0, 220, 200);
                sfxTone(st, fb, 310, 120);
                st.oledDirty = true;
                if (po.s2 >= 7) triggerGameOver(st, fb);
            } else if (po.bx > GW) {
                po.s1++;
                st.p5Score = po.s1 * 100;
                po.bx = 160; po.by = 72; po.bvx = -3.2f; po.bvy = (random(0, 2) ? 1.8f : -1.8f);
                flashLeds(st, 220, 0, 0, 200);
                sfxTone(st, fb, 1175, 110);
                st.oledDirty = true;
                if (po.s1 >= 7) {
                    st.p5Score += 300;
                    st.p5Stage++;
                    po.s1 = 0; po.s2 = 0;
                    sfxPattern(st, fb, SFX_STAGE, 4, true);
                }
            }
            break;
        }
        case 5: { // Tetris
            TetrisState& te = g_.tetris;
            uint32_t fallInterval = max<uint32_t>(110, 560 - st.p5Stage * 45);
            bool softDrop = inputs.isBtnDown(1) && (now - te.lastSoftDropMs >= 55);
            if (softDrop) {
                te.lastSoftDropMs = now;
                if (tetrisFits(te.board, te.curType, te.rot, te.curX, te.curY + 1)) {
                    te.curY++;
                    st.p5Score += 1;
                    te.lastFallMs = now;
                    break;
                }
            }
            if ((now - te.lastFallMs) < fallInterval) break;
            te.lastFallMs = now;

            if (tetrisFits(te.board, te.curType, te.rot, te.curX, te.curY + 1)) {
                te.curY++;
            } else {
                // Fixa peca
                for (int8_t r = 0; r < 4; ++r) {
                    for (int8_t c = 0; c < 4; ++c) {
                        if (!tetrisCell(te.curType, te.rot, r, c)) continue;
                        int8_t by = te.curY + r;
                        int8_t bx = te.curX + c;
                        if (by < 0) { triggerGameOver(st, fb); return; }
                        te.board[by][bx] = static_cast<uint8_t>(te.curType + 1);
                    }
                }
                // Verifica linhas completas
                uint8_t cleared = 0;
                for (int r = 15; r >= 0; --r) {
                    bool full = true;
                    for (int c = 0; c < 10; ++c) {
                        if (te.board[r][c] == 0) { full = false; break; }
                    }
                    if (full) {
                        cleared++;
                        for (int rr = r; rr > 0; --rr) {
                            memcpy(te.board[rr], te.board[rr - 1], 10);
                        }
                        memset(te.board[0], 0, 10);
                        r++;
                    }
                }
                if (cleared > 0) {
                    static const uint16_t PTS[5] = {0, 100, 300, 500, 800};
                    st.p5Score += PTS[min<uint8_t>(4, cleared)] * st.p5Stage;
                    te.lines += cleared;
                    st.p5Stage = 1 + (te.lines / 8);
                    sfxPattern(st, fb, SFX_LINE, 3, true);
                    flashLeds(st, 220, cleared >= 2 ? 220 : 0, 0, 180);
                    st.oledDirty = true;
                } else {
                    sfxTone(st, fb, 320, 22, false);
                }
                te.curType = te.nextType;
                te.nextType = static_cast<int8_t>(random(0, 7));
                te.rot = 0;
                te.curX = 3;
                te.curY = -1;
                te.holdUsed = false;
                if (!tetrisFits(te.board, te.curType, te.rot, te.curX, te.curY)) {
                    triggerGameOver(st, fb);
                }
            }
            break;
        }
        case 6: { // River Raid
            RRState& rr = g_.riverRaid;
            if (rr.boomLife > 0) rr.boomLife--;
            if (animTick_ % 3 == 0) rr.bank = 0;

            float spd = 2.0f;
            if (inputs.isBtnDown(1)) spd = 3.8f;      // B2 Turbo
            else if (inputs.isBtnDown(2)) spd = 1.0f; // B3 Freio
            rr.scroll += spd;
            rr.fuel -= 0.045f * (spd * 0.5f);

            if (inputs.isBtnDown(0) && !rr.bulletActive && (now - rr.lastShotMs) >= 180) {
                rr.lastShotMs = now;
                rr.bulletActive = true;
                rr.bulletX = rr.jetX;
                rr.bulletY = GH - 30.0f;
                sfxTone(st, fb, 1480, 30, false);
            }

            if (rr.bulletActive) {
                rr.bulletY -= 7.2f;
                if (rr.bulletY < -4) rr.bulletActive = false;
            }

            // Verifica colisao com margens no Y do aviao
            float planeWy = rr.scroll + 26.0f;
            float rc = rrRiverCenter(planeWy);
            float hw = rrRiverHalfW(planeWy);
            if (rr.jetX - 8 < rc - hw || rr.jetX + 8 > rc + hw) {
                st.p5Lives--;
                sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                flashLeds(st, 0, 0, 240, 260);
                st.oledDirty = true;
                if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                rr.jetX = rc;
                rr.fuel = max(rr.fuel, 60.0f);
            }

            for (uint8_t i = 0; i < 8; ++i) {
                RRObj& o = rr.objs[i];
                if (!o.active) {
                    if (random(0, 30) == 0) rrInitRowObj(i, -14.0f);
                    continue;
                }
                o.y += spd;
                if (o.kind != 3 && o.kind != 4) {
                    o.x += o.vx;
                    float owy = rr.scroll + (144.0f - o.y);
                    float orc = rrRiverCenter(owy);
                    float ohw = rrRiverHalfW(owy);
                    if (o.x < orc - ohw + 16 || o.x > orc + ohw - 16) o.vx = -o.vx;
                }
                if (o.y > GH + 18) {
                    rrInitRowObj(i, -14.0f);
                    continue;
                }
                // Tiro acerta objeto
                if (rr.bulletActive && fabsf(rr.bulletX - o.x) < (o.kind == 4 ? 44.0f : 14.0f) && fabsf(rr.bulletY - o.y) < 11.0f) {
                    rr.bulletActive = false;
                    st.p5Score += (o.kind == 4 ? 250 : (o.kind == 3 ? 80 : 50));
                    rr.boomX = static_cast<int16_t>(o.x);
                    rr.boomY = static_cast<int16_t>(o.y);
                    rr.boomLife = 5;
                    o.active = false;
                    sfxTone(st, fb, o.kind == 4 ? 340 : 520, 55);
                    flashLeds(st, 0, 210, 120, 120);
                    st.oledDirty = true;
                    continue;
                }
                // Contato com o jato
                if (fabsf(o.x - rr.jetX) < (o.kind == 4 ? 42.0f : 13.0f) && fabsf(o.y - (GH - 22.0f)) < 11.0f) {
                    if (o.kind == 3) {
                        rr.fuel = min(100.0f, rr.fuel + 1.8f);
                        if ((animTick_ % 4) == 0) sfxTone(st, fb, 1100 + static_cast<uint16_t>(rr.fuel * 4), 25, false);
                    } else {
                        o.active = false;
                        st.p5Lives--;
                        sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                        flashLeds(st, 0, 0, 240, 260);
                        st.oledDirty = true;
                        if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                        rr.jetX = rc;
                        rr.fuel = max(rr.fuel, 60.0f);
                    }
                }
            }
            if (rr.fuel <= 0.0f) {
                st.p5Lives--;
                if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                rr.fuel = 100.0f;
                sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                st.oledDirty = true;
            } else if (rr.fuel < 25.0f && (now - rr.lowFuelBeepMs) >= 650) {
                rr.lowFuelBeepMs = now;
                sfxTone(st, fb, 1850, 45, false);
                flashLeds(st, 0, 0, 220, 150);
            }
            break;
        }
        case 7: { // OutRun
            OutRunState& oru = g_.outRun;
            bool gas = inputs.isBtnDown(0) || oru.autoGas;
            bool brake = inputs.isBtnDown(1);
            bool nitro = inputs.isBtnDown(2) && (oru.nitro > 3.0f);
            oru.nitroActive = nitro;

            float maxSpd = nitro ? 295.0f : 230.0f;
            if (brake) oru.speed = max(0.0f, oru.speed - 5.5f);
            else if (nitro) { oru.speed = min(maxSpd, oru.speed + 4.8f); oru.nitro = max(0.0f, oru.nitro - 1.2f); }
            else if (gas) oru.speed = min(maxSpd, oru.speed + 2.5f);
            else oru.speed = max(0.0f, oru.speed - 1.6f);
            if (!nitro) oru.nitro = min(100.0f, oru.nitro + 0.18f);

            // Fora da pista desacelera
            if (fabsf(oru.playerX) > 1.05f && oru.speed > 110.0f) {
                oru.speed -= 3.2f;
                if ((animTick_ % 4) == 0) sfxTone(st, fb, 140, 20, false);
            }

            float spdNorm = oru.speed / 240.0f;
            oru.roadPos += spdNorm * 0.45f;
            oru.distMeters += spdNorm * 3.8f;
            st.p5Score = static_cast<uint32_t>(oru.distMeters);
            oru.timeLeftSec -= 0.033f;

            // Evolucao das curvas S
            oru.curveDist -= spdNorm * 2.5f;
            if (oru.curveDist <= 0.0f) {
                oru.targetCurve = (static_cast<float>(random(-10, 11))) * 0.09f;
                oru.curveDist = static_cast<float>(random(60, 140));
            }
            oru.curve += (oru.targetCurve - oru.curve) * 0.03f;

            // Movimento lateral + forca centrifuga da curva
            oru.playerX += oru.steer * spdNorm * 0.12f - oru.curve * spdNorm * 0.028f;
            oru.playerX = constrain(oru.playerX, -1.35f, 1.35f);
            oru.steer *= 0.80f;

            if (nitro) flashLeds(st, 120, 220, 0, 80);

            // Carros rivais
            for (int i = 0; i < 5; ++i) {
                ORCar& c = oru.cars[i];
                float rel = (oru.speed - c.speed) / 240.0f;
                c.z -= rel * 0.028f;
                if (c.z <= 0.03f) {
                    if (fabsf(oru.playerX - c.lane) < 0.34f && oru.speed > 55.0f) {
                        oru.speed *= 0.45f;
                        sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                        flashLeds(st, 0, 0, 240, 220);
                    }
                    c.z = 0.96f;
                    c.lane = (random(-2, 3)) * 0.36f;
                } else if (c.z > 1.0f) {
                    c.z = 0.06f;
                }
            }
            if ((animTick_ % 10) == 0) st.oledDirty = true;
            if (oru.timeLeftSec <= 0.0f) {
                triggerGameOver(st, fb);
            }
            break;
        }
        case 8: { // Pac-Man
            PacManState& pm = g_.pacMan;
            auto canWalk = [&](int c, int r) {
                if (r < 0 || r >= 12) return false;
                int wc = (c + 19) % 19;
                return pm.grid[r][wc] != 1;
            };
            static const int8_t DX[4] = {-1, 0, 0, 1};
            static const int8_t DY[4] = {0, -1, 1, 0};

            // Alinha em celula inteira para virar suavemente
            int cx = static_cast<int>(roundf(pm.px));
            int cy = static_cast<int>(roundf(pm.py));
            if (fabsf(pm.px - cx) < 0.16f && fabsf(pm.py - cy) < 0.16f) {
                if (canWalk(cx + DX[pm.nextDir], cy + DY[pm.nextDir])) {
                    pm.dir = pm.nextDir;
                    pm.px = static_cast<float>(cx);
                    pm.py = static_cast<float>(cy);
                }
                if (!canWalk(cx + DX[pm.dir], cy + DY[pm.dir])) {
                    pm.px = static_cast<float>(cx);
                    pm.py = static_cast<float>(cy);
                } else {
                    pm.px += DX[pm.dir] * 0.17f;
                    pm.py += DY[pm.dir] * 0.17f;
                }
            } else {
                pm.px += DX[pm.dir] * 0.17f;
                pm.py += DY[pm.dir] * 0.17f;
            }
            if (pm.px < 0.0f) pm.px += 19.0f;
            if (pm.px >= 19.0f) pm.px -= 19.0f;

            int tx = static_cast<int>(roundf(pm.px)) % 19;
            int ty = constrain(static_cast<int>(roundf(pm.py)), 0, 11);
            if (pm.grid[ty][tx] == 2 || pm.grid[ty][tx] == 3) {
                bool super = (pm.grid[ty][tx] == 3);
                pm.grid[ty][tx] = 0;
                pm.dotsLeft--;
                st.p5Score += super ? 50 : 10;
                if (super) {
                    pm.frightUntilMs = now + 5500;
                    sfxPattern(st, fb, SFX_FUEL_OK, 3, true);
                    flashLeds(st, 0, 220, 0, 220);
                } else if ((now - pm.lastWakaMs) > 130) {
                    pm.lastWakaMs = now;
                    sfxTone(st, fb, (animTick_ & 1) ? 520 : 410, 25, false);
                }
                st.oledDirty = true;
            }
            if (pm.dotsLeft == 0) {
                st.p5Stage++;
                loadPacMaze(pm.grid, pm.dotsLeft);
                pm.px = 9.0f; pm.py = 9.0f;
                sfxPattern(st, fb, SFX_STAGE, 4, true);
            }
            bool fright = (now < pm.frightUntilMs);
            for (int g = 0; g < 4; ++g) {
                PacGhost& gh = pm.ghosts[g];
                int gcx = static_cast<int>(roundf(gh.x));
                int gcy = static_cast<int>(roundf(gh.y));
                float gspd = fright ? 0.085f : (0.115f + st.p5Stage * 0.008f);
                if (fabsf(gh.x - gcx) < 0.14f && fabsf(gh.y - gcy) < 0.14f) {
                    if (!canWalk(gcx + DX[gh.dir], gcy + DY[gh.dir]) || random(0, 4) == 0) {
                        for (int t = 0; t < 4; ++t) {
                            int nd = (gh.dir + random(0, 4)) & 3;
                            if (canWalk(gcx + DX[nd], gcy + DY[nd])) { gh.dir = nd; break; }
                        }
                    }
                }
                if (canWalk(gcx + DX[gh.dir], gcy + DY[gh.dir])) {
                    gh.x += DX[gh.dir] * gspd;
                    gh.y += DY[gh.dir] * gspd;
                }
                if (gh.x < 0.0f) gh.x += 19.0f;
                if (gh.x >= 19.0f) gh.x -= 19.0f;
                if (fabsf(gh.x - pm.px) < 0.65f && fabsf(gh.y - pm.py) < 0.65f) {
                    if (fright) {
                        st.p5Score += 200;
                        gh.x = 9.0f; gh.y = 7.0f;
                        sfxTone(st, fb, 1320, 70);
                        flashLeds(st, 220, 0, 0, 150);
                    } else {
                        st.p5Lives--;
                        sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                        flashLeds(st, 0, 0, 240, 260);
                        st.oledDirty = true;
                        if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                        pm.px = 9.0f; pm.py = 9.0f;
                    }
                }
            }
            break;
        }
        case 9: { // Flappy
            FlappyState& fl = g_.flappy;
            if (!fl.started) break;
            fl.birdVy += 0.30f + fl.diff * 0.05f;
            fl.birdY += fl.birdVy;
            if (fl.birdY < 4 || fl.birdY > GH - 14) {
                triggerGameOver(st, fb);
                return;
            }
            float spd = 2.4f + fl.diff * 0.6f;
            int16_t gapHalf = 25 - fl.diff * 3;
            for (int i = 0; i < 4; ++i) {
                FlappyPipe& p = fl.pipes[i];
                p.x -= spd;
                if (p.x < -24) {
                    p.x += 380.0f;
                    p.gapY = static_cast<int16_t>(random(34, GH - 36));
                    p.scored = false;
                }
                if (!p.scored && p.x + 18 < 66) {
                    p.scored = true;
                    st.p5Score += 10;
                    sfxTone(st, fb, 1318, 45);
                    flashLeds(st, 200, 0, 0, 90);
                    st.oledDirty = true;
                }
                if (66 + 6 > p.x && 66 - 6 < p.x + 20) {
                    if (fl.birdY - 5 < p.gapY - gapHalf || fl.birdY + 5 > p.gapY + gapHalf) {
                        triggerGameOver(st, fb);
                        return;
                    }
                }
            }
            break;
        }
        case 10: { // Frogger
            FroggerState& fr = g_.frogger;
            bool onLog = false;
            for (int r = 1; r <= 9; ++r) {
                if (r == 5) continue;
                for (int i = 0; i < 3; ++i) {
                    FrogLaneObj& o = fr.objs[r][i];
                    if (!o.visible) continue;
                    o.x += fr.laneSpeed[r];
                    if (o.x > GW + 20) o.x = -o.width - 20;
                    if (o.x < -o.width - 20) o.x = GW + 20;
                    if (fr.fy == r) {
                        float fxPx = fr.subX + 6;
                        if (fxPx >= o.x && fxPx <= o.x + o.width) {
                            if (r <= 4) {
                                onLog = true;
                                fr.subX += fr.laneSpeed[r];
                                fr.fx = constrain(static_cast<int8_t>(fr.subX / 20.0f), 0, 15);
                            } else {
                                st.p5Lives--;
                                sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                                flashLeds(st, 0, 0, 240, 240);
                                st.oledDirty = true;
                                if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                                fr.fx = 8; fr.fy = 11; fr.subX = 164;
                            }
                        }
                    }
                }
            }
            if (fr.fy >= 1 && fr.fy <= 4 && !onLog) {
                st.p5Lives--;
                sfxPattern(st, fb, SFX_EXPLODE, 3, true);
                flashLeds(st, 0, 0, 240, 240);
                st.oledDirty = true;
                if (st.p5Lives == 0) { triggerGameOver(st, fb); return; }
                fr.fx = 8; fr.fy = 11; fr.subX = 164;
            } else if (fr.fy == 0) {
                int pad = constrain(fr.fx / 3, 0, 4);
                fr.padsFilled[pad] = true;
                st.p5Score += 100;
                sfxPattern(st, fb, SFX_FUEL_OK, 3, true);
                flashLeds(st, 220, 220, 0, 200);
                fr.fx = 8; fr.fy = 11; fr.subX = 164;
                bool all = true;
                for (int i = 0; i < 5; ++i) if (!fr.padsFilled[i]) all = false;
                if (all) {
                    st.p5Stage++;
                    for (int i = 0; i < 5; ++i) fr.padsFilled[i] = false;
                    frogBuildLanes(st.p5Stage);
                    sfxPattern(st, fb, SFX_STAGE, 4, true);
                }
                st.oledDirty = true;
            }
            break;
        }
        case 11: { // Dino Cyber
            DinoState& di = g_.dino;
            di.ducking = inputs.isBtnDown(2) && !di.jumping;
            if (di.jumping) {
                di.dinoY += di.dinoVy;
                di.dinoVy += 0.50f;
                if (di.dinoY >= 0.0f) {
                    di.dinoY = 0.0f;
                    di.dinoVy = 0.0f;
                    di.jumping = false;
                }
            }
            di.speed = min(8.5f, 3.8f + st.p5Score * 0.0025f);
            di.groundScroll += di.speed;
            if ((now - di.lastStepScoreMs) >= 120) {
                di.lastStepScoreMs = now;
                st.p5Score += 1;
                if (!di.manualNight && (st.p5Score % 300) == 0) {
                    di.nightMode = !di.nightMode;
                }
                if ((st.p5Score % 100) == 0) {
                    sfxPattern(st, fb, SFX_FUEL_OK, 2, false);
                    st.oledDirty = true;
                }
            }
            float maxX = 0;
            for (int i = 0; i < 4; ++i) if (di.obs[i].active && di.obs[i].x > maxX) maxX = di.obs[i].x;
            for (int i = 0; i < 4; ++i) {
                DinoObs& o = di.obs[i];
                if (!o.active) {
                    if (maxX < GW - 115 && random(0, 22) == 0) {
                        o.active = true;
                        o.kind = static_cast<uint8_t>(random(0, st.p5Score > 120 ? 5 : 3));
                        o.x = GW + 20.0f;
                        maxX = o.x;
                    }
                    continue;
                }
                o.x -= di.speed;
                if (o.x < -28) { o.active = false; continue; }

                // Hitbox AABB dino (x=36..54, ground=GH-18)
                float dTop = (GH - 18.0f + di.dinoY) - (di.ducking ? 12.0f : 22.0f);
                float dBot = (GH - 18.0f + di.dinoY);
                float oTop = (o.kind == 3) ? (GH - 40.0f) : ((o.kind == 4) ? (GH - 58.0f) : ((o.kind == 1) ? GH - 38.0f : GH - 32.0f));
                float oBot = (o.kind >= 3) ? (oTop + 12.0f) : (GH - 18.0f);
                float oW = (o.kind == 2) ? 20.0f : ((o.kind >= 3) ? 18.0f : 11.0f);
                if (52 > o.x + 2 && 36 < o.x + oW - 2 && dBot > oTop + 2 && dTop < oBot - 2) {
                    triggerGameOver(st, fb);
                    return;
                }
            }
            break;
        }
    }
    st.p5FrameDirty = true;
}

// ============================================================
// RENDERIZACAO: LAUNCHER DE 12 JOGOS + RENDER DOS 12 JOGOS
// ============================================================
static void drawGameThumbnail(TFT_eSprite& c, uint8_t sel, int16_t rx, int16_t ry, int16_t rw, int16_t rh) {
    c.setTextDatum(TL_DATUM);
    c.fillRoundRect(rx, ry, rw, rh, 4, G_BG);
    const int16_t ix = rx + 2;
    const int16_t iy = ry + 2;
    const int16_t iw = rw - 4;
    const int16_t ih = rh - 4;

    switch (sel) {
        case 0: { // Neon Breakout
            static const uint16_t BC[4] = {G_RED, G_ORANGE, G_YELLOW, G_CYAN};
            for (int r = 0; r < 4; ++r) {
                for (int col = 0; col < 8; ++col) {
                    if (r == 3 && (col == 3 || col == 4)) continue;
                    drawBevelBrick(c, ix + 5 + col * 20, iy + 3 + r * 6, 18, 5, BC[r]);
                }
            }
            c.fillCircle(ix + 92, iy + 33, 2, G_CYAN);
            c.fillCircle(ix + 98, iy + 38, 3, G_WHITE);
            c.fillRoundRect(ix + 68, iy + ih - 7, 36, 4, 2, G_CYAN);
            break;
        }
        case 1: { // Genius Cyber (6 pads)
            static const uint16_t GC[6] = {G_GREEN, G_YELLOW, G_RED, G_CYAN, G_PURPLE, G_ORANGE};
            for (int i = 0; i < 6; ++i) {
                int16_t px = ix + 10 + (i % 3) * 52;
                int16_t py = iy + 4 + (i / 3) * 26;
                uint16_t col = (i == 1) ? GC[i] : darken565(GC[i], 38);
                c.fillRoundRect(px, py, 44, 22, 4, col);
                c.drawRoundRect(px, py, 44, 22, 4, (i == 1) ? G_WHITE : GC[i]);
            }
            break;
        }
        case 2: { // Galaga Cyber
            c.drawPixel(ix + 16, iy + 10, G_CYAN);
            c.drawPixel(ix + 144, iy + 14, G_WHITE);
            c.drawPixel(ix + 38, iy + 36, G_PURPLE);
            for (int i = 0; i < 4; ++i) c.fillRect(ix + 38 + i * 26, iy + 4, 12, 6, G_GREEN);
            for (int i = 0; i < 5; ++i) c.fillRect(ix + 25 + i * 26, iy + 14, 10, 5, G_RED);
            for (int i = 0; i < 6; ++i) c.fillRect(ix + 16 + i * 24, iy + 23, 9, 4, G_YELLOW);
            c.fillRect(ix + 82, iy + 31, 2, 6, G_YELLOW);
            c.fillRect(ix + 89, iy + 31, 2, 6, G_YELLOW);
            c.fillTriangle(ix + 86, iy + ih - 12, ix + 77, iy + ih - 3, ix + 95, iy + ih - 3, G_WHITE);
            c.fillRect(ix + 83, iy + ih - 7, 6, 3, G_RED);
            break;
        }
        case 3: { // Snake Neon
            c.drawRect(ix + 6, iy + 3, iw - 12, ih - 6, gRgb565(35, 135, 85));
            static const int8_t SX[7] = {4, 5, 6, 7, 7, 8, 9};
            static const int8_t SY[7] = {3, 3, 3, 3, 2, 2, 2};
            for (int i = 0; i < 7; ++i) {
                c.fillRoundRect(ix + 12 + SX[i] * 8, iy + 6 + SY[i] * 8, 7, 7, 2, (i == 6) ? G_WHITE : G_GREEN);
            }
            c.fillCircle(ix + 122, iy + 22, 3, G_RED);
            c.fillCircle(ix + 140, iy + 40, 3, G_YELLOW);
            break;
        }
        case 4: { // Pong 1P/2P
            c.drawRect(ix + 4, iy + 3, iw - 8, ih - 6, G_BORDER);
            for (int y = iy + 6; y < iy + ih - 6; y += 6) c.fillRect(ix + iw / 2, y, 1, 3, G_BORDER);
            c.setTextColor(G_CYAN, G_BG);
            c.drawString("3", ix + iw / 2 - 18, iy + 7, 2);
            c.setTextColor(G_PINK, G_BG);
            c.drawString("2", ix + iw / 2 + 10, iy + 7, 2);
            c.fillRoundRect(ix + 10, iy + 18, 5, 18, 2, G_CYAN);
            c.fillRoundRect(ix + iw - 15, iy + 24, 5, 18, 2, G_PINK);
            c.fillCircle(ix + 104, iy + 30, 3, G_WHITE);
            break;
        }
        case 5: { // Tetris Cyber
            const int16_t bx = ix + 56, by = iy + 3, cs = 4;
            c.drawRect(bx - 1, by - 1, 10 * cs + 2, 12 * cs + 2, G_ORANGE);
            c.drawRect(ix + 14, by + 2, 28, 20, G_BORDER);
            c.fillRect(ix + 20, by + 10, 16, 4, G_CYAN);
            c.drawRect(ix + 114, by + 2, 30, 20, G_BORDER);
            c.fillRect(ix + 123, by + 8, 12, 8, G_RED);
            c.fillRect(bx + 4 * cs, by + 3 * cs, cs, cs, G_PURPLE);
            c.fillRect(bx + 3 * cs, by + 4 * cs, cs * 3, cs, G_PURPLE);
            static const uint16_t TC[4] = {G_CYAN, G_YELLOW, G_GREEN, G_RED};
            for (int r = 9; r < 12; ++r) {
                for (int col = 0; col < 10; ++col) {
                    if (r == 9 && (col == 3 || col == 4 || col == 8)) continue;
                    c.fillRect(bx + col * cs, by + r * cs, cs - 1, cs - 1, TC[(col + r) % 4]);
                }
            }
            break;
        }
        case 6: { // River Raid
            c.fillRect(ix, iy, iw, ih, gRgb565(22, 118, 50));
            c.fillRect(ix + 34, iy, iw - 68, ih, gRgb565(184, 174, 86));
            c.fillRect(ix + 38, iy, iw - 76, ih, gRgb565(14, 54, 165));
            c.fillRect(ix, iy + 8, iw, 6, gRgb565(92, 98, 112));
            c.fillRect(ix + 46, iy + 7, iw - 92, 8, G_ORANGE);
            c.fillRoundRect(ix + 54, iy + 22, 10, 15, 2, G_RED);
            c.fillRect(ix + 104, iy + 24, 14, 5, G_YELLOW);
            c.fillTriangle(ix + 86, iy + ih - 15, ix + 78, iy + ih - 4, ix + 94, iy + ih - 4, G_WHITE);
            c.fillRect(ix + 85, iy + 22, 2, 7, G_YELLOW);
            break;
        }
        case 7: { // OutRun Neon
            c.fillRect(ix, iy, iw, 20, gRgb565(42, 14, 72));
            c.fillCircle(ix + 88, iy + 18, 11, G_ORANGE);
            c.fillRect(ix + 75, iy + 14, 26, 2, gRgb565(42, 14, 72));
            c.fillRect(ix, iy + 20, iw, ih - 20, gRgb565(14, 46, 50));
            c.fillTriangle(ix + 86, iy + 20, ix + 24, iy + ih, ix + 148, iy + ih, G_RED);
            c.fillTriangle(ix + 86, iy + 20, ix + 30, iy + ih, ix + 142, iy + ih, gRgb565(44, 46, 64));
            c.fillRect(ix + 96, iy + 28, 14, 7, G_CYAN);
            c.fillRoundRect(ix + 72, iy + ih - 14, 28, 10, 2, G_RED);
            c.fillRect(ix + 74, iy + ih - 10, 5, 3, G_YELLOW);
            c.fillRect(ix + 93, iy + ih - 10, 5, 3, G_YELLOW);
            break;
        }
        case 8: { // Pac-Man Cyber
            c.drawRect(ix + 6, iy + 3, iw - 12, ih - 6, G_BLUE);
            c.drawRoundRect(ix + 20, iy + 10, 32, 10, 2, G_BLUE);
            c.drawRoundRect(ix + 66, iy + 10, 38, 10, 2, G_BLUE);
            c.drawRoundRect(ix + 118, iy + 10, 32, 10, 2, G_BLUE);
            c.drawRoundRect(ix + 58, iy + 28, 54, 14, 3, G_BLUE);
            for (int x = ix + 16; x < ix + iw - 14; x += 10) c.fillCircle(x, iy + 24, 1, G_YELLOW);
            c.fillCircle(ix + 38, iy + 45, 6, G_YELLOW);
            c.fillTriangle(ix + 38, iy + 45, ix + 45, iy + 41, ix + 45, iy + 49, G_BG);
            c.fillRoundRect(ix + 70, iy + 31, 8, 8, 2, G_RED);
            c.fillRoundRect(ix + 82, iy + 31, 8, 8, 2, G_CYAN);
            c.fillRoundRect(ix + 94, iy + 31, 8, 8, 2, G_PINK);
            break;
        }
        case 9: { // Flappy Neon
            c.fillRect(ix, iy + ih - 5, iw, 5, gRgb565(25, 105, 55));
            c.fillRect(ix + 48, iy, 12, 18, G_GREEN);
            c.fillRect(ix + 48, iy + 34, 12, ih - 39, G_GREEN);
            c.fillRect(ix + 108, iy, 12, 26, G_GREEN);
            c.fillRect(ix + 108, iy + 42, 12, ih - 47, G_GREEN);
            c.fillRoundRect(ix + 24, iy + 22, 11, 8, 3, G_YELLOW);
            c.fillRect(ix + 34, iy + 25, 4, 2, G_ORANGE);
            break;
        }
        case 10: { // Frogger Cyber
            c.fillRect(ix, iy, iw, 8, gRgb565(18, 95, 48));
            c.fillRect(ix, iy + 8, iw, 20, gRgb565(14, 52, 155));
            c.fillRect(ix, iy + 28, iw, 6, gRgb565(65, 50, 110));
            c.fillRect(ix, iy + 34, iw, 20, gRgb565(38, 40, 56));
            c.fillRoundRect(ix + 24, iy + 11, 32, 6, 2, gRgb565(165, 95, 42));
            c.fillRoundRect(ix + 92, iy + 20, 30, 6, 2, G_CYAN);
            c.fillRoundRect(ix + 34, iy + 38, 18, 6, 2, G_RED);
            c.fillRoundRect(ix + 110, iy + 46, 22, 6, 2, G_YELLOW);
            c.fillRoundRect(ix + 78, iy + 27, 9, 7, 2, G_GREEN);
            break;
        }
        default: { // Dino Cyber
            c.drawFastHLine(ix + 4, iy + ih - 10, iw - 8, G_CYAN);
            c.fillRect(ix + 24, iy + ih - 24, 10, 7, G_WHITE);
            c.fillRect(ix + 22, iy + ih - 18, 8, 8, G_WHITE);
            c.fillRect(ix + 78, iy + ih - 21, 5, 11, G_GREEN);
            c.fillRect(ix + 118, iy + ih - 25, 5, 15, G_GREEN);
            c.fillRect(ix + 138, iy + 14, 11, 4, G_PINK);
            break;
        }
    }
    c.drawRoundRect(rx, ry, rw, rh, 4, G_BORDER);
}

void GameHub::renderLauncher(const AppState& st, TFT_eSprite& c) {
    c.fillSprite(G_BG);
    uint8_t sel = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;
    const P5GameMeta& gm = meta(sel);

    // Card Hero a esquerda (x=6..196, y=4..140)
    c.fillRoundRect(6, 4, 190, 136, 7, G_CARD);
    c.drawRoundRect(6, 4, 190, 136, 7, gm.accent);

    c.setTextDatum(TL_DATUM);
    c.setTextColor(G_WHITE, G_CARD);
    c.drawString(gm.name, 14, 9, 2);

    c.setTextDatum(TR_DATUM);
    c.setTextColor(gm.accent, G_CARD);
    char numHdr[12];
    snprintf(numHdr, sizeof(numHdr), "%02u/%02u", static_cast<unsigned>(sel + 1), NUM_P5_GAMES);
    c.drawString(numHdr, 188, 12, 1);

    // Miniatura da tela real do jogo selecionado
    drawGameThumbnail(c, sel, 14, 28, 174, 62);

    c.setTextDatum(TL_DATUM);
    c.setTextColor(G_MUTED, G_CARD);
    c.drawString(gm.hint, 14, 94, 1);

    char recBuf[24];
    snprintf(recBuf, sizeof(recBuf), "REC: %lu", static_cast<unsigned long>(st.p5BestScores[sel]));
    c.setTextColor(G_YELLOW, G_CARD);
    c.drawString(recBuf, 14, 106, 1);

    // Barra de Volume do Buzzer na pagina inicial de P5
    char volBuf[18];
    snprintf(volBuf, sizeof(volBuf), "SOM:%u%%", static_cast<unsigned>(st.p5SoundVolPct));
    c.setTextDatum(TR_DATUM);
    c.setTextColor(st.p5SoundVolPct > 0 ? G_GREEN : G_RED, G_CARD);
    c.drawString(volBuf, 188, 106, 1);
    c.drawRect(14, 117, 174, 8, G_BORDER);
    int16_t vw = static_cast<int16_t>((static_cast<uint16_t>(st.p5SoundVolPct) * 170U) / 100U);
    if (vw > 0) {
        c.fillRect(16, 119, vw, 4, st.p5SoundVolPct > 0 ? G_GREEN : G_RED);
    }
    c.setTextColor(G_CYAN, G_CARD);
    c.drawCentreString("B6 ou Knob: JOGAR!", 101, 129, 1);

    // Lista deslizante dos 12 jogos a direita (x=202..314)
    c.setTextDatum(TL_DATUM);
    c.fillRoundRect(202, 4, 112, 136, 7, G_CARD);
    c.drawRoundRect(202, 4, 112, 136, 7, G_BORDER);
    uint8_t start = 0;
    if (sel >= 5) start = sel - 4;
    if (start > NUM_P5_GAMES - 5) start = NUM_P5_GAMES - 5;

    for (uint8_t row = 0; row < 5; ++row) {
        uint8_t gi = start + row;
        int16_t ry = 8 + static_cast<int16_t>(row) * 25;
        bool active = (gi == sel);
        uint16_t bg = active ? P5_GAMES[gi].accent : G_BG;
        uint16_t fg = active ? G_BLACK : G_WHITE;
        c.fillRoundRect(206, ry, 104, 22, 4, bg);
        if (!active) c.drawRoundRect(206, ry, 104, 22, 4, G_BORDER);
        char item[20];
        snprintf(item, sizeof(item), "%02u %s", static_cast<unsigned>(gi + 1), P5_GAMES[gi].shortName);
        c.setTextColor(fg, bg);
        c.drawString(item, 212, ry + 4, 2);
    }
}

void GameHub::renderFrame(const AppState& st, TFT_eSprite& c) {
    if (!st.p5GameActive) {
        renderLauncher(st, c);
        return;
    }

    uint8_t idx = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;
    c.setTextDatum(TL_DATUM);
    c.fillSprite(G_BG);

    switch (idx) {
        case 0: { // Breakout
            const BreakoutState& b = g_.breakout;
            static const uint16_t BCOLS[5] = {G_RED, G_ORANGE, G_YELLOW, G_GREEN, G_CYAN};
            for (int r = 0; r < 5; ++r) {
                for (int col = 0; col < 10; ++col) {
                    if (b.bricks[r][col]) drawBevelBrick(c, 10 + col * 30, 8 + r * 12, 28, 10, BCOLS[r]);
                }
            }
            if (b.sparkLife > 0) {
                c.fillRect(b.sparkX - 5, b.sparkY - 2, 3, 3, G_YELLOW);
                c.fillRect(b.sparkX + 4, b.sparkY + 2, 3, 3, G_WHITE);
            }
            for (int i = 3; i >= 0; --i) {
                c.fillCircle(static_cast<int16_t>(b.trailX[i]), static_cast<int16_t>(b.trailY[i]), 3 - (i / 2), darken565(G_CYAN, 25 + (3 - i) * 20));
            }
            c.fillCircle(static_cast<int16_t>(b.ballX), static_cast<int16_t>(b.ballY), 4, G_WHITE);
            c.fillRoundRect(b.padX, GH - 14, 52, 8, 4, G_CYAN);
            c.fillRect(b.padX + 2, GH - 13, 8, 6, G_PINK);
            c.fillRect(b.padX + 42, GH - 13, 8, 6, G_PINK);
            break;
        }
        case 1: { // Genius
            const GeniusState& ge = g_.genius;
            static const uint16_t GCOLS[6] = {G_GREEN, G_YELLOW, G_RED, G_CYAN, G_PURPLE, G_ORANGE};
            uint8_t count = ge.sixButtons ? 6 : 4;
            for (uint8_t i = 0; i < count; ++i) {
                int16_t col = i % 3;
                int16_t row = i / 3;
                int16_t rx = 16 + col * 98;
                int16_t ry = 10 + row * 60;
                bool lit = (ge.litPad == static_cast<int8_t>(i));
                uint16_t fill = lit ? GCOLS[i] : darken565(GCOLS[i], 32);
                c.fillRoundRect(rx, ry, 90, 52, 8, fill);
                c.drawRoundRect(rx, ry, 90, 52, 8, lit ? G_WHITE : GCOLS[i]);
                if (lit) c.drawRoundRect(rx - 2, ry - 2, 94, 56, 9, G_WHITE);
                char lbl[4];
                snprintf(lbl, sizeof(lbl), "B%u", static_cast<unsigned>(i + 1));
                c.setTextColor(lit ? G_BLACK : G_WHITE, fill);
                c.drawCentreString(lbl, rx + 45, ry + 18, 2);
            }
            c.setTextColor(G_YELLOW, G_BG);
            c.drawCentreString(ge.showingSeq ? "OBSERVE A SEQUENCIA..." : "SUA VEZ! APERTE B1..B6", 160, 132, 1);
            break;
        }
        case 2: { // Galaga
            const GalagaState& ga = g_.galaga;
            for (int s = 0; s < 18; ++s) {
                int16_t sx = (s * 47 + 13) % GW;
                int16_t sy = (s * 31 + animTick_ * (1 + (s % 2))) % GH;
                c.drawPixel(sx, sy, (s % 3 == 0) ? G_CYAN : ((s % 3 == 1) ? G_WHITE : G_PURPLE));
            }
            static const char* const BOSS_SPR[6] = {
                "..G..G..", ".GYYYYG.", "GYYRRYYG", "GGGGGGGG", "G.G..G.G", ".G....G."
            };
            static const char* const FLY_SPR[5] = {
                ".R....R.", "RR.CC.RR", "RRRRRRRR", ".RCCCCR.", "R......R"
            };
            static const char* const BEE_SPR[5] = {
                "..Y..Y..", ".BYYYYB.", "BBYYYYBB", ".YYYYYY.", "..P..P.."
            };
            static const char KEYS_B[3] = {'G', 'Y', 'R'};
            static const uint16_t COLS_B[3] = {G_GREEN, G_YELLOW, G_RED};
            static const char KEYS_F[2] = {'R', 'C'};
            static const uint16_t COLS_F[2] = {G_RED, G_CYAN};
            static const char KEYS_E[3] = {'Y', 'B', 'P'};
            static const uint16_t COLS_E[3] = {G_YELLOW, G_BLUE, G_PURPLE};

            for (int i = 0; i < 18; ++i) {
                const GalagaEnemy& e = ga.enemies[i];
                if (!e.alive) continue;
                int16_t ex = static_cast<int16_t>(e.x) - 8;
                int16_t ey = static_cast<int16_t>(e.y) - 6;
                if (e.kind == 0) {
                    drawSpriteGrid(c, ex, ey, 2, BOSS_SPR, 6, KEYS_B, COLS_B, 3);
                    if (millis() < ga.beamUntilMs && e.diving) {
                        for (int k = 1; k <= 4; ++k) {
                            c.drawFastHLine(ex + 8 - k * 4, ey + 14 + k * 6, k * 8, (k % 2 == 0) ? G_CYAN : G_PURPLE);
                        }
                    }
                } else if (e.kind == 1) {
                    drawSpriteGrid(c, ex, ey, 2, FLY_SPR, 5, KEYS_F, COLS_F, 2);
                } else {
                    drawSpriteGrid(c, ex, ey, 2, BEE_SPR, 5, KEYS_E, COLS_E, 3);
                }
            }
            for (int i = 0; i < 6; ++i) if (ga.pBullets[i].active) c.fillRect(static_cast<int16_t>(ga.pBullets[i].x) - 1, static_cast<int16_t>(ga.pBullets[i].y), 2, 7, G_YELLOW);
            for (int i = 0; i < 5; ++i) if (ga.eBullets[i].active) c.fillRect(static_cast<int16_t>(ga.eBullets[i].x) - 1, static_cast<int16_t>(ga.eBullets[i].y), 3, 5, G_RED);
            if (ga.boomLife > 0) c.drawCircle(ga.boomX, ga.boomY, (6 - ga.boomLife) * 3, G_ORANGE);

            static const char* const SHIP_SPR[7] = {
                "....W....", "...WWW...", "..RWWWR..", ".CWWWWWC.", "WWRWWWRWW", "WWWWWWWWW", "W..R.R..W"
            };
            static const char KEYS_S[3] = {'W', 'R', 'C'};
            static const uint16_t COLS_S[3] = {G_WHITE, G_RED, G_CYAN};
            drawSpriteGrid(c, static_cast<int16_t>(ga.shipX) - 9, GH - 20, 2, SHIP_SPR, 7, KEYS_S, COLS_S, 3);
            break;
        }
        case 3: { // Snake
            const SnakeState& sn = g_.snake;
            c.drawRect(8, 6, 304, 132, gRgb565(35, 135, 85));
            for (int x = 20; x < 310; x += 10) c.drawFastVLine(x, 7, 130, gRgb565(14, 28, 24));
            for (int y = 17; y < 136; y += 10) c.drawFastHLine(9, y, 302, gRgb565(14, 28, 24));
            for (int i = sn.len - 1; i >= 0; --i) {
                int16_t sx = 10 + sn.bodyX[i] * 10;
                int16_t sy = 7 + sn.bodyY[i] * 10;
                bool head = (i == 0);
                c.fillRoundRect(sx, sy, 9, 9, 2, head ? lighten565(G_GREEN, 50) : G_GREEN);
                if (!head) c.fillRect(sx + 2, sy + 2, 5, 5, gRgb565(90, 250, 150));
                else c.fillRect(sx + 3, sy + 2, 3, 2, G_BLACK);
            }
            c.fillCircle(14 + sn.foodX * 10, 11 + sn.foodY * 10, 4, G_RED);
            if (sn.bonusTimer > 0) c.fillCircle(14 + sn.bonusX * 10, 11 + sn.bonusY * 10, 4, G_YELLOW);
            break;
        }
        case 4: { // Pong
            const PongState& po = g_.pong;
            c.drawRect(4, 4, GW - 8, GH - 8, G_BORDER);
            c.drawCircle(160, 72, 20, G_BORDER);
            for (int y = 8; y < GH - 8; y += 12) c.fillRect(159, y, 2, 6, G_BORDER);
            char sb1[6], sb2[6];
            snprintf(sb1, sizeof(sb1), "%u", static_cast<unsigned>(po.s1));
            snprintf(sb2, sizeof(sb2), "%u", static_cast<unsigned>(po.s2));
            c.setTextColor(G_CYAN, G_BG);
            c.drawCentreString(sb1, 128, 12, 4);
            c.setTextColor(G_PINK, G_BG);
            c.drawCentreString(sb2, 192, 12, 4);
            c.fillRoundRect(12, po.p1Y, 8, 34, 3, G_CYAN);
            c.fillRoundRect(GW - 20, po.p2Y, 8, 34, 3, G_PINK);
            for (int i = 3; i >= 0; --i) {
                c.fillCircle(static_cast<int16_t>(po.trailX[i]), static_cast<int16_t>(po.trailY[i]), 3 - (i / 2), darken565(G_PURPLE, 30 + (3 - i) * 20));
            }
            c.fillCircle(static_cast<int16_t>(po.bx), static_cast<int16_t>(po.by), 4, po.hitFlash > 0 ? G_YELLOW : G_WHITE);
            break;
        }
        case 5: { // Tetris
            const TetrisState& te = g_.tetris;
            const int16_t bx0 = 115, by0 = 6, cs = 8;
            c.fillRect(bx0, by0, 80, 128, gRgb565(10, 14, 24));
            c.drawRect(bx0 - 1, by0 - 1, 82, 130, G_ORANGE);
            // Hold
            c.setTextColor(G_MUTED, G_BG);
            c.drawString("HOLD", 24, 12, 1);
            c.drawRoundRect(18, 24, 72, 44, 5, G_BORDER);
            if (te.holdType >= 0) {
                for (int8_t r = 0; r < 4; ++r)
                    for (int8_t cl = 0; cl < 4; ++cl)
                        if (tetrisCell(te.holdType, 0, r, cl))
                            drawBevelBrick(c, 36 + cl * 8, 32 + r * 8, 7, 7, TETRO_COLS[te.holdType + 1]);
            }
            // Next + Stats
            c.drawString("NEXT", 224, 12, 1);
            c.drawRoundRect(218, 24, 80, 44, 5, G_BORDER);
            for (int8_t r = 0; r < 4; ++r)
                for (int8_t cl = 0; cl < 4; ++cl)
                    if (tetrisCell(te.nextType, 0, r, cl))
                        drawBevelBrick(c, 238 + cl * 8, 32 + r * 8, 7, 7, TETRO_COLS[te.nextType + 1]);

            char inf[24];
            snprintf(inf, sizeof(inf), "LIN:%u", static_cast<unsigned>(te.lines));
            c.setTextColor(G_CYAN, G_BG);
            c.drawString(inf, 222, 82, 2);
            snprintf(inf, sizeof(inf), "LVL:%u", static_cast<unsigned>(st.p5Stage));
            c.setTextColor(G_YELLOW, G_BG);
            c.drawString(inf, 222, 104, 2);

            // Board fixo
            for (int8_t r = 0; r < 16; ++r) {
                for (int8_t cl = 0; cl < 10; ++cl) {
                    if (te.board[r][cl]) {
                        drawBevelBrick(c, bx0 + cl * cs, by0 + r * cs, cs - 1, cs - 1, TETRO_COLS[te.board[r][cl]]);
                    }
                }
            }
            // Ghost piece
            int8_t ghostY = te.curY;
            while (tetrisFits(te.board, te.curType, te.rot, te.curX, ghostY + 1)) ghostY++;
            for (int8_t r = 0; r < 4; ++r) {
                for (int8_t cl = 0; cl < 4; ++cl) {
                    if (!tetrisCell(te.curType, te.rot, r, cl)) continue;
                    int8_t gy = ghostY + r;
                    if (gy >= 0) c.drawRect(bx0 + (te.curX + cl) * cs, by0 + gy * cs, cs - 1, cs - 1, G_MUTED);
                    int8_t cy = te.curY + r;
                    if (cy >= 0) drawBevelBrick(c, bx0 + (te.curX + cl) * cs, by0 + cy * cs, cs - 1, cs - 1, TETRO_COLS[te.curType + 1]);
                }
            }
            break;
        }
        case 6: { // River Raid (VISUAL APRIMORADO!)
            const RRState& rr = g_.riverRaid;
            uint16_t landCol = gRgb565(22, 118, 50);
            uint16_t sandCol = gRgb565(184, 174, 86);
            uint16_t waterCol = gRgb565(14, 54, 165);
            c.fillSprite(landCol);

            // Renderiza rio por faixas de 4px para curva suave + borda de areia + ondas
            for (int16_t y = 0; y < GH; y += 3) {
                float wy = rr.scroll + (GH - y);
                float rc = rrRiverCenter(wy);
                float hw = rrRiverHalfW(wy);
                int16_t lx = max<int16_t>(0, static_cast<int16_t>(rc - hw));
                int16_t rx = min<int16_t>(GW, static_cast<int16_t>(rc + hw));
                c.fillRect(max<int16_t>(0, lx - 4), y, (rx - lx) + 8, 3, sandCol);
                c.fillRect(lx, y, max<int16_t>(1, rx - lx), 3, waterCol);
                if (((static_cast<int>(wy) / 14) % 3) == 0 && (y % 6) == 0) {
                    c.drawFastHLine(lx + 18, y + 1, 14, gRgb565(55, 130, 235));
                    c.drawFastHLine(rx - 34, y + 1, 12, gRgb565(55, 130, 235));
                }
            }
            // Arvores e casas nas margens acompanhando a rolagem
            for (int k = 0; k < 4; ++k) {
                int16_t sy = static_cast<int16_t>(fmodf(rr.scroll * 0.95f + k * 42.0f, 160.0f)) - 12;
                int16_t tx = (k % 2 == 0) ? 16 : (GW - 28);
                c.fillCircle(tx, sy, 6, gRgb565(12, 72, 28));
                c.fillCircle(tx + 1, sy - 1, 4, gRgb565(42, 165, 72));
                if (k == 1) {
                    c.fillRect(10, (sy + 55) % 130, 14, 9, G_WHITE);
                    c.fillTriangle(8, (sy + 55) % 130, 17, (sy + 48) % 130, 26, (sy + 55) % 130, G_RED);
                }
            }
            // Objetos no rio
            static const char* const HELI_A[5] = {"MMMMMMMMM", "....W....", ".YYYYYY..", "YYYYYYYYC", "...W.W..."};
            static const char* const HELI_B[5] = {"...MMM...", "....W....", ".YYYYYY..", "YYYYYYYYC", "...W.W..."};
            static const char* const SHIP_SPR[3] = {"...RR...", "SSSSSSSS", ".GGGGGG."};
            static const char KEYS_H[4] = {'M', 'W', 'Y', 'C'};
            static const uint16_t COLS_H[4] = {G_CYAN, G_WHITE, G_YELLOW, G_BLUE};
            static const char KEYS_N[3] = {'R', 'S', 'G'};
            static const uint16_t COLS_N[3] = {G_RED, G_WHITE, G_MUTED};

            for (int i = 0; i < 8; ++i) {
                const RRObj& o = rr.objs[i];
                if (!o.active) continue;
                int16_t ox = static_cast<int16_t>(o.x);
                int16_t oy = static_cast<int16_t>(o.y);
                if (o.kind == 3) { // FUEL
                    c.fillRoundRect(ox - 8, oy - 13, 16, 26, 3, G_RED);
                    c.drawRoundRect(ox - 8, oy - 13, 16, 26, 3, G_WHITE);
                    c.setTextColor(G_WHITE, G_RED);
                    c.drawCentreString("F", ox, oy - 7, 2);
                } else if (o.kind == 4) { // Ponte
                    c.fillRect(0, oy - 6, GW, 12, gRgb565(92, 98, 112));
                    c.fillRect(ox - 46, oy - 7, 92, 14, G_ORANGE);
                    c.drawRect(ox - 46, oy - 7, 92, 14, G_YELLOW);
                    for (int d = ox - 40; d < ox + 40; d += 14) c.fillRect(d, oy - 1, 8, 2, G_WHITE);
                } else if (o.kind == 0) {
                    drawSpriteGrid(c, ox - 9, oy - 5, 2, (animTick_ & 1) ? HELI_A : HELI_B, 5, KEYS_H, COLS_H, 4);
                } else if (o.kind == 1) {
                    drawSpriteGrid(c, ox - 8, oy - 3, 2, SHIP_SPR, 3, KEYS_N, COLS_N, 3);
                } else {
                    c.fillTriangle(ox, oy + 6, ox - 8, oy - 5, ox + 8, oy - 5, G_PURPLE);
                }
            }
            if (rr.bulletActive) {
                c.fillRect(static_cast<int16_t>(rr.bulletX) - 1, static_cast<int16_t>(rr.bulletY), 3, 9, G_YELLOW);
            }
            if (rr.boomLife > 0) c.drawCircle(rr.boomX, rr.boomY, (6 - rr.boomLife) * 3, G_ORANGE);

            // Aviao jogador (inclinacao visual ao estercar)
            static const char* const JET_SPR[7] = {
                "...W...", "...W...", "..CWC..", ".WWWWW.", "WWWWWWW", "W..W..W", "..C.C.."
            };
            static const char KEYS_J[2] = {'W', 'C'};
            static const uint16_t COLS_J[2] = {G_WHITE, G_CYAN};
            drawSpriteGrid(c, static_cast<int16_t>(rr.jetX) - 7, GH - 26, 2, JET_SPR, 7, KEYS_J, COLS_J, 2);
            c.fillTriangle(static_cast<int16_t>(rr.jetX), GH - 7, static_cast<int16_t>(rr.jetX) - 3, GH - 12, static_cast<int16_t>(rr.jetX) + 3, GH - 12, (animTick_ & 1) ? G_ORANGE : G_YELLOW);

            // Medidor FUEL no canto inferior esquerdo
            c.fillRoundRect(6, GH - 17, 102, 13, 3, G_BG);
            c.drawRoundRect(6, GH - 17, 102, 13, 3, G_BORDER);
            c.setTextColor(rr.fuel < 25 ? G_RED : G_WHITE, G_BG);
            c.drawString("E", 10, GH - 14, 1);
            c.drawString("F", 98, GH - 14, 1);
            int16_t fw = static_cast<int16_t>(constrain(rr.fuel, 0.0f, 100.0f) * 0.74f);
            if (fw > 0) c.fillRect(19, GH - 14, fw, 7, rr.fuel < 25 ? G_RED : G_GREEN);
            break;
        }
        case 7: { // OutRun (VISUAL APRIMORADO!)
            const OutRunState& oru = g_.outRun;
            const int16_t horizon = 46;
            // Ceu synthwave em degrade
            c.fillRect(0, 0, GW, 14, gRgb565(14, 8, 38));
            c.fillRect(0, 14, GW, 14, gRgb565(32, 12, 66));
            c.fillRect(0, 28, GW, 18, gRgb565(64, 18, 90));

            // Sol fatiado + montanhas parallax
            int16_t sunX = 160 - static_cast<int16_t>(oru.curve * 48.0f);
            c.fillCircle(sunX, horizon - 8, 22, G_ORANGE);
            c.fillCircle(sunX, horizon - 10, 18, G_YELLOW);
            for (int cut = 0; cut < 20; cut += 5) {
                c.fillRect(sunX - 24, horizon - 8 + cut, 48, 2, gRgb565(64, 18, 90));
            }
            int16_t mShift = -static_cast<int16_t>(oru.curve * 32.0f);
            c.fillTriangle(mShift + 10, horizon, mShift + 55, horizon - 18, mShift + 105, horizon, gRgb565(18, 12, 46));
            c.fillTriangle(mShift + 215, horizon, mShift + 265, horizon - 20, mShift + 315, horizon, gRgb565(18, 12, 46));

            // Pista pseudo-3D scanline por scanline
            for (int16_t y = horizon; y < GH; ++y) {
                float p = static_cast<float>(y - horizon) / static_cast<float>(GH - horizon); // 0..1
                float z = 1.0f / (0.12f + p * 1.4f);
                bool stripe = (static_cast<int>(z * 2.2f + oru.roadPos * 2.4f) & 1) == 0;
                uint16_t grassCol = stripe ? gRgb565(16, 52, 56) : gRgb565(10, 36, 42);
                uint16_t kerbCol = stripe ? G_RED : G_WHITE;
                uint16_t roadCol = stripe ? gRgb565(42, 44, 62) : gRgb565(54, 56, 76);

                float curveOff = oru.curve * (1.0f - p) * (1.0f - p) * 115.0f;
                int16_t cx = static_cast<int16_t>(160.0f - oru.playerX * p * 105.0f + curveOff);
                int16_t halfW = static_cast<int16_t>(14.0f + p * 124.0f);
                int16_t kerbW = max<int16_t>(3, static_cast<int16_t>(3 + p * 8));

                c.drawFastHLine(0, y, GW, grassCol);
                c.drawFastHLine(cx - halfW - kerbW, y, (halfW + kerbW) * 2, kerbCol);
                c.drawFastHLine(cx - halfW, y, halfW * 2, roadCol);
                if (stripe && halfW > 22) {
                    c.drawPixel(cx - halfW / 3, y, G_CYAN);
                    c.drawPixel(cx + halfW / 3, y, G_CYAN);
                }
            }

            // Palmeiras nas laterais em perspectiva
            for (int k = 0; k < 4; ++k) {
                float pz = fmodf(0.18f + k * 0.24f - fmodf(oru.roadPos * 0.35f, 0.24f), 0.96f);
                if (pz < 0.08f) continue;
                float p = (1.0f - pz);
                int16_t y = horizon + static_cast<int16_t>(p * (GH - horizon));
                float curveOff = oru.curve * (1.0f - p) * (1.0f - p) * 115.0f;
                int16_t cx = static_cast<int16_t>(160.0f - oru.playerX * p * 105.0f + curveOff);
                int16_t halfW = static_cast<int16_t>(14.0f + p * 124.0f);
                int16_t sideX = (k % 2 == 0) ? (cx - halfW - 14 - static_cast<int16_t>(p * 16)) : (cx + halfW + 14 + static_cast<int16_t>(p * 16));
                int16_t th = static_cast<int16_t>(10 + p * 26);
                c.fillRect(sideX - 1, y - th, 3, th, gRgb565(125, 75, 45));
                c.fillTriangle(sideX, y - th - 5, sideX - th / 2, y - th + 3, sideX + th / 2, y - th + 3, G_GREEN);
            }

            // Carros rivais
            for (int i = 0; i < 5; ++i) {
                const ORCar& rc = oru.cars[i];
                if (!rc.active) continue;
                float p = 1.0f - rc.z;
                if (p < 0.05f || p > 0.95f) continue;
                int16_t ry = horizon + static_cast<int16_t>(p * (GH - horizon));
                float curveOff = oru.curve * (1.0f - p) * (1.0f - p) * 115.0f;
                int16_t rcx = static_cast<int16_t>(160.0f - oru.playerX * p * 105.0f + curveOff + rc.lane * (14.0f + p * 124.0f));
                int16_t cw = max<int16_t>(10, static_cast<int16_t>(8 + p * 34));
                int16_t ch = max<int16_t>(5, cw / 2);
                c.fillRoundRect(rcx - cw / 2, ry - ch, cw, ch, 2, rc.color);
                c.fillRect(rcx - cw / 3, ry - ch - ch / 3, (cw * 2) / 3, ch / 3 + 1, G_CYAN);
                if (cw >= 16) {
                    c.fillRect(rcx - cw / 2 + 2, ry - ch / 2, 4, 3, G_RED);
                    c.fillRect(rcx + cw / 2 - 6, ry - ch / 2, 4, 3, G_RED);
                }
            }

            // Ferrari Testarossa do jogador (base fixa, inclinacao visual ao estercar)
            int16_t carX = 136 + static_cast<int16_t>(oru.steer * 10.0f);
            int16_t carY = GH - 26;
            c.fillRect(carX + 3, carY + 13, 8, 7, G_BLACK);
            c.fillRect(carX + 37, carY + 13, 8, 7, G_BLACK);
            if (oru.nitroActive) {
                c.fillTriangle(carX + 9, carY + 16, carX + 12, carY + 25, carX + 15, carY + 16, G_CYAN);
                c.fillTriangle(carX + 33, carY + 16, carX + 36, carY + 25, carX + 39, carY + 16, G_CYAN);
            }
            c.fillRoundRect(carX, carY, 48, 16, 4, G_RED);
            c.fillRect(carX - 2, carY - 2, 52, 3, G_PINK); // Aerofolio
            c.fillRect(carX + 8, carY - 7, 32, 6, gRgb565(130, 225, 255));
            c.fillRect(carX + 3, carY + 5, 9, 5, G_YELLOW);
            c.fillRect(carX + 36, carY + 5, 9, 5, G_YELLOW);

            // HUD Velocidade + Tempo
            char hud[24];
            snprintf(hud, sizeof(hud), "%u KM/H", static_cast<unsigned>(oru.speed));
            c.setTextColor(G_CYAN, gRgb565(14, 8, 38));
            c.drawString(hud, 8, 6, 2);
            snprintf(hud, sizeof(hud), "%us", static_cast<unsigned>(max(0.0f, oru.timeLeftSec)));
            c.setTextColor(oru.timeLeftSec < 12 ? G_RED : G_YELLOW, gRgb565(14, 8, 38));
            c.drawString(hud, GW - 42, 6, 2);
            break;
        }
        case 8: { // Pac-Man
            const PacManState& pm = g_.pacMan;
            const int16_t mx = 65, my = 12, ts = 10;
            for (int r = 0; r < 12; ++r) {
                for (int cl = 0; cl < 19; ++cl) {
                    int16_t px = mx + cl * ts;
                    int16_t py = my + r * ts;
                    if (pm.grid[r][cl] == 1) {
                        c.fillRect(px + 1, py + 1, ts - 2, ts - 2, gRgb565(14, 30, 95));
                        c.drawRect(px, py, ts, ts, G_BLUE);
                    } else if (pm.grid[r][cl] == 2) {
                        c.fillCircle(px + 5, py + 5, 1, gRgb565(255, 205, 160));
                    } else if (pm.grid[r][cl] == 3 && ((animTick_ / 3) & 1)) {
                        c.fillCircle(px + 5, py + 5, 3, G_YELLOW);
                    }
                }
            }
            bool fright = (millis() < pm.frightUntilMs);
            for (int g = 0; g < 4; ++g) {
                int16_t gx = mx + static_cast<int16_t>(pm.ghosts[g].x * ts);
                int16_t gy = my + static_cast<int16_t>(pm.ghosts[g].y * ts);
                uint16_t gc = fright ? G_CYAN : pm.ghosts[g].color;
                c.fillRoundRect(gx + 1, gy + 1, 8, 8, 3, gc);
                c.fillRect(gx + 2, gy + 3, 2, 2, G_WHITE);
                c.fillRect(gx + 6, gy + 3, 2, 2, G_WHITE);
            }
            int16_t pacX = mx + static_cast<int16_t>(pm.px * ts) + 5;
            int16_t pacY = my + static_cast<int16_t>(pm.py * ts) + 5;
            c.fillCircle(pacX, pacY, 4, G_YELLOW);
            if ((animTick_ / 2) & 1) {
                int8_t mdx = (pm.dir == 0) ? -4 : ((pm.dir == 3) ? 4 : 0);
                int8_t mdy = (pm.dir == 1) ? -4 : ((pm.dir == 2) ? 4 : 0);
                c.fillTriangle(pacX, pacY, pacX + mdx + (mdy == 0 ? 0 : -3), pacY + mdy + (mdx == 0 ? 0 : -3),
                               pacX + mdx + (mdy == 0 ? 0 : 3), pacY + mdy + (mdx == 0 ? 0 : 3), G_BG);
            }
            break;
        }
        case 9: { // Flappy Neon
            const FlappyState& fl = g_.flappy;
            // Skyline parallax
            for (int i = 0; i < 8; ++i) {
                int16_t bx = (i * 46 - static_cast<int16_t>(animTick_ % 46));
                int16_t bh = 18 + (i % 3) * 14;
                c.fillRect(bx, GH - 10 - bh, 34, bh, gRgb565(18, 28, 48));
            }
            int16_t gapHalf = 25 - fl.diff * 3;
            for (int i = 0; i < 4; ++i) {
                int16_t px = static_cast<int16_t>(fl.pipes[i].x);
                int16_t topH = fl.pipes[i].gapY - gapHalf;
                int16_t botY = fl.pipes[i].gapY + gapHalf;
                if (topH > 0) {
                    drawBevelBrick(c, px, 0, 20, topH, G_GREEN);
                    drawBevelBrick(c, px - 2, max<int16_t>(0, topH - 7), 24, 7, G_CYAN);
                }
                if (botY < GH - 8) {
                    drawBevelBrick(c, px, botY, 20, (GH - 8) - botY, G_GREEN);
                    drawBevelBrick(c, px - 2, botY, 24, 7, G_CYAN);
                }
            }
            c.fillRect(0, GH - 8, GW, 8, gRgb565(30, 110, 60));
            static const uint16_t SKINS[3] = {G_YELLOW, G_CYAN, G_PINK};
            int16_t by = static_cast<int16_t>(fl.birdY);
            c.fillRoundRect(58, by - 6, 14, 11, 4, SKINS[fl.skin % 3]);
            c.fillRect(69, by - 2, 5, 4, G_ORANGE); // bico
            c.fillRect(67, by - 4, 3, 3, G_WHITE);
            c.fillRect(60, (animTick_ & 2) ? by - 4 : by, 6, 4, G_WHITE); // asa
            if (!fl.started) {
                c.setTextColor(G_CYAN, G_BG);
                c.drawCentreString("APERTE B1 OU KNOB P/ VOAR", 160, 22, 2);
            }
            break;
        }
        case 10: { // Frogger
            const FroggerState& fr = g_.frogger;
            // Topo (5 casinhas)
            c.fillRect(0, 0, GW, 12, gRgb565(18, 95, 48));
            for (int p = 0; p < 5; ++p) {
                int16_t px = 14 + p * 62;
                c.fillRoundRect(px, 2, 28, 10, 3, fr.padsFilled[p] ? G_GREEN : G_BG);
                c.drawRoundRect(px, 2, 28, 10, 3, G_CYAN);
            }
            // Rio (rows 1..4 -> y=12..60)
            c.fillRect(0, 12, GW, 48, gRgb565(14, 52, 155));
            // Calcada central (row 5 -> y=60..72)
            c.fillRect(0, 60, GW, 12, gRgb565(65, 50, 110));
            // Estrada (rows 6..9 -> y=72..120)
            c.fillRect(0, 72, GW, 48, gRgb565(36, 38, 52));
            for (int y = 84; y < 120; y += 12) {
                for (int x = 6; x < GW; x += 24) c.drawFastHLine(x, y, 10, G_YELLOW);
            }
            // Base segura (rows 10..11 -> y=120..144)
            c.fillRect(0, 120, GW, 24, gRgb565(20, 105, 52));

            for (int r = 1; r <= 9; ++r) {
                if (r == 5) continue;
                int16_t ry = r * 12 + 2;
                for (int i = 0; i < 3; ++i) {
                    const FrogLaneObj& o = fr.objs[r][i];
                    if (!o.visible) continue;
                    int16_t ox = static_cast<int16_t>(o.x);
                    if (r <= 4) {
                        c.fillRoundRect(ox, ry, o.width, 9, 3, (r % 2 == 1) ? gRgb565(165, 95, 42) : G_CYAN);
                    } else {
                        uint16_t cc = (r == 6) ? G_RED : ((r == 7) ? G_YELLOW : ((r == 8) ? G_PURPLE : G_ORANGE));
                        c.fillRoundRect(ox, ry, o.width, 9, 2, cc);
                        c.fillRect(ox + 4, ry + 2, 5, 5, G_WHITE);
                    }
                }
            }
            int16_t frogX = static_cast<int16_t>(fr.subX);
            int16_t frogY = fr.fy * 12 + 1;
            c.fillRoundRect(frogX, frogY, 12, 10, 3, G_GREEN);
            c.fillRect(frogX + 2, frogY + 1, 3, 3, G_YELLOW);
            c.fillRect(frogX + 7, frogY + 1, 3, 3, G_YELLOW);
            break;
        }
        case 11: { // Dino Cyber
            const DinoState& di = g_.dino;
            uint16_t sky = di.nightMode ? gRgb565(10, 14, 30) : gRgb565(228, 234, 242);
            uint16_t fg = di.nightMode ? G_CYAN : gRgb565(32, 38, 52);
            c.fillSprite(sky);
            c.drawFastHLine(0, GH - 18, GW, fg);
            for (int p = 0; p < 8; ++p) {
                int16_t px = (p * 44 - static_cast<int16_t>(di.groundScroll) % 44 + 44) % GW;
                c.drawFastHLine(px, GH - 13 + (p % 2) * 3, 5, fg);
            }
            for (int i = 0; i < 4; ++i) {
                const DinoObs& o = di.obs[i];
                if (!o.active) continue;
                int16_t ox = static_cast<int16_t>(o.x);
                if (o.kind >= 3) {
                    int16_t py = (o.kind == 3) ? (GH - 40) : (GH - 58);
                    c.fillRect(ox + 4, py + 4, 12, 5, di.nightMode ? G_PINK : G_RED);
                    c.fillTriangle(ox + 8, py + 4, ox + 12, (animTick_ & 2) ? py - 3 : py + 11, ox + 15, py + 4, fg);
                } else {
                    int16_t ch = (o.kind == 1) ? 20 : 14;
                    c.fillRect(ox + 3, GH - 18 - ch, 5, ch, G_GREEN);
                    c.fillRect(ox, GH - 18 - ch + 4, 11, 3, G_GREEN);
                    if (o.kind == 2) c.fillRect(ox + 12, GH - 30, 5, 12, G_GREEN);
                }
            }
            // T-Rex
            int16_t dy = GH - 18 + static_cast<int16_t>(di.dinoY);
            if (di.ducking) {
                c.fillRoundRect(34, dy - 12, 22, 10, 3, fg);
                c.fillRect(50, dy - 10, 3, 2, sky);
            } else {
                c.fillRect(38, dy - 22, 14, 9, fg);   // cabeca
                c.fillRect(47, dy - 20, 2, 2, sky);   // olho
                c.fillRect(36, dy - 14, 11, 10, fg);  // corpo
                c.fillRect(33, dy - 12, 4, 5, fg);    // cauda
                if (animTick_ & 2) c.fillRect(38, dy - 5, 3, 5, fg);
                else c.fillRect(44, dy - 5, 3, 5, fg);
            }
            break;
        }
    }

    if (st.p5GameOver) {
        c.fillRoundRect(46, 38, 228, 66, 8, G_BG);
        c.drawRoundRect(46, 38, 228, 66, 8, G_RED);
        c.setTextColor(G_RED, G_BG);
        c.drawCentreString("GAME OVER", 160, 46, 4);
        char sbuf[36];
        snprintf(sbuf, sizeof(sbuf), "PTS: %lu  |  REC: %lu",
                 static_cast<unsigned long>(st.p5Score),
                 static_cast<unsigned long>(st.p5BestScores[idx]));
        c.setTextColor(G_YELLOW, G_BG);
        c.drawCentreString(sbuf, 160, 74, 1);
        c.setTextColor(G_WHITE, G_BG);
        c.drawCentreString("KNOB / B6: Rejogar   |   K0: Menu", 160, 88, 1);
    } else if (st.p5GamePaused) {
        c.fillRoundRect(74, 48, 172, 46, 8, G_BG);
        c.drawRoundRect(74, 48, 172, 46, 8, G_AMBER);
        c.setTextColor(G_YELLOW, G_BG);
        c.drawCentreString("PAUSADO", 160, 56, 4);
        c.setTextColor(G_MUTED, G_BG);
        c.drawCentreString("K0: Voltar p/ Menu", 160, 80, 1);
    }
}

void GameHub::getControls(const AppState& st, P5BtnStrip& out) const {
    if (!st.p5GameActive) {
        out.titles[0] = "1:< ANT"; out.subs[0] = "Jogo";    out.accents[0] = G_CYAN;   out.highlights[0] = false;
        out.titles[1] = "2:PRX >"; out.subs[1] = "Jogo";    out.accents[1] = G_CYAN;   out.highlights[1] = false;
        out.titles[2] = "3:SOM -"; out.subs[2] = "Buzzer";  out.accents[2] = G_AMBER;  out.highlights[2] = false;
        out.titles[3] = "4:SOM +"; out.subs[3] = "Buzzer";  out.accents[3] = G_AMBER;  out.highlights[3] = false;
        out.titles[4] = st.p5SoundVolPct > 0 ? "5:MUDO" : "5:SOM";
        out.subs[4]   = st.p5SoundVolPct > 0 ? "Silenc" : "Ativar";
        out.accents[4] = st.p5SoundVolPct > 0 ? G_MUTED : G_RED;
        out.highlights[4] = (st.p5SoundVolPct == 0);
        out.titles[5] = "6:JOGAR"; out.subs[5] = "Iniciar"; out.accents[5] = G_GREEN;  out.highlights[5] = false;
        return;
    }

    uint8_t idx = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;
    for (int i = 0; i < 6; ++i) {
        out.highlights[i] = false;
        out.accents[i] = G_BLUE;
    }
    switch (idx) {
        case 0:
            out.titles[0] = "1:LANCA"; out.subs[0] = "Bola"; out.accents[0] = G_GREEN;
            out.titles[1] = "2:< ESQ"; out.subs[1] = "Raq";
            out.titles[2] = "3:DIR >"; out.subs[2] = "Raq";
            out.titles[3] = "4:PAUSA"; out.subs[3] = "Stop"; out.highlights[3] = st.p5GamePaused;
            out.titles[4] = "5:VELOC"; out.subs[4] = "Nivel";
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo"; out.accents[5] = G_RED;
            break;
        case 1:
            out.titles[0] = "1:VERD"; out.subs[0] = "Do";   out.accents[0] = G_GREEN;
            out.titles[1] = "2:AMAR"; out.subs[1] = "Mi";   out.accents[1] = G_YELLOW;
            out.titles[2] = "3:VERM"; out.subs[2] = "Sol";  out.accents[2] = G_RED;
            out.titles[3] = "4:CIAN"; out.subs[3] = "Do5";  out.accents[3] = G_CYAN;
            out.titles[4] = "5:ROXO"; out.subs[4] = "Mi5";  out.accents[4] = G_PURPLE;
            out.titles[5] = "6:LARA"; out.subs[5] = "Sol5"; out.accents[5] = G_ORANGE;
            break;
        case 2:
            out.titles[0] = "1:TIRO";  out.subs[0] = "Laser"; out.accents[0] = G_YELLOW;
            out.titles[1] = "2:AUTO";  out.subs[1] = g_.galaga.autoFire ? "ON" : "OFF"; out.highlights[1] = g_.galaga.autoFire;
            out.titles[2] = "3:PAUSA"; out.subs[2] = "Stop"; out.highlights[2] = st.p5GamePaused;
            out.titles[3] = "4:PULSO"; out.subs[3] = "Limpa"; out.accents[3] = G_CYAN;
            out.titles[4] = "5:VELOC"; out.subs[4] = "Nivel";
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo"; out.accents[5] = G_RED;
            break;
        case 3:
        case 8:
        case 10:
            out.titles[0] = "1:ESQ";   out.subs[0] = "<";
            out.titles[1] = "2:CIMA";  out.subs[1] = "^";
            out.titles[2] = "3:BAIX";  out.subs[2] = "v";
            out.titles[3] = "4:DIR";   out.subs[3] = ">";
            out.titles[4] = "5:PAUSA"; out.subs[4] = "Stop"; out.highlights[4] = st.p5GamePaused;
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo"; out.accents[5] = G_RED;
            break;
        case 4:
            out.titles[0] = g_.pong.twoPlayers ? "1:2P" : "1:1P"; out.subs[0] = "Modo"; out.accents[0] = G_CYAN;
            out.titles[1] = "2:DIF";   out.subs[1] = "IA";
            out.titles[2] = "3:PAUSA"; out.subs[2] = "Stop"; out.highlights[2] = st.p5GamePaused;
            out.titles[3] = "4:RESET"; out.subs[3] = "Novo"; out.accents[3] = G_RED;
            out.titles[4] = "5:P2 ^";  out.subs[4] = "Sobe"; out.accents[4] = G_PINK;
            out.titles[5] = "6:P2 v";  out.subs[5] = "Desce"; out.accents[5] = G_PINK;
            break;
        case 5:
            out.titles[0] = "1:GIRA";  out.subs[0] = "Peca"; out.accents[0] = G_PURPLE;
            out.titles[1] = "2:DESCE"; out.subs[1] = "Soft";
            out.titles[2] = "3:CAIR";  out.subs[2] = "Hard"; out.accents[2] = G_ORANGE;
            out.titles[3] = "4:HOLD";  out.subs[3] = "Guarda"; out.accents[3] = G_CYAN;
            out.titles[4] = "5:PAUSA"; out.subs[4] = "Stop"; out.highlights[4] = st.p5GamePaused;
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo"; out.accents[5] = G_RED;
            break;
        case 6:
            out.titles[0] = "1:TIRO";  out.subs[0] = "Missil"; out.accents[0] = G_YELLOW;
            out.titles[1] = "2:TURBO"; out.subs[1] = "Acel";   out.accents[1] = G_GREEN;
            out.titles[2] = "3:FREIO"; out.subs[2] = "Lento";  out.accents[2] = G_CYAN;
            out.titles[3] = "4:BOMBA"; out.subs[3] = "Limpa";  out.accents[3] = G_ORANGE;
            out.titles[4] = "5:PAUSA"; out.subs[4] = "Stop";   out.highlights[4] = st.p5GamePaused;
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo";   out.accents[5] = G_RED;
            break;
        case 7:
            out.titles[0] = "1:GAS";   out.subs[0] = "Acel"; out.accents[0] = G_GREEN;
            out.titles[1] = "2:FREIO"; out.subs[1] = "Slow"; out.accents[1] = G_RED;
            out.titles[2] = "3:NITRO"; out.subs[2] = "Turbo"; out.accents[2] = G_CYAN;
            out.titles[3] = "4:AUTOG"; out.subs[3] = g_.outRun.autoGas ? "ON" : "OFF"; out.highlights[3] = g_.outRun.autoGas;
            out.titles[4] = "5:PAUSA"; out.subs[4] = "Stop"; out.highlights[4] = st.p5GamePaused;
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo"; out.accents[5] = G_RED;
            break;
        case 9:
            out.titles[0] = "1:VOAR";  out.subs[0] = "Asas"; out.accents[0] = G_GREEN;
            out.titles[1] = "2:NIVEL"; out.subs[1] = "Dific";
            out.titles[2] = "3:COR";   out.subs[2] = "Skin";
            out.titles[3] = "4:PAUSA"; out.subs[3] = "Stop"; out.highlights[3] = st.p5GamePaused;
            out.titles[4] = "5:---";   out.subs[4] = "";     out.accents[4] = G_MUTED;
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo"; out.accents[5] = G_RED;
            break;
        case 11:
            out.titles[0] = "1:PULO";  out.subs[0] = "Salto"; out.accents[0] = G_GREEN;
            out.titles[1] = "2:ALTO";  out.subs[1] = "Pulo+"; out.accents[1] = G_CYAN;
            out.titles[2] = "3:ABAIX"; out.subs[2] = "Duck";  out.accents[2] = G_YELLOW;
            out.titles[3] = "4:PAUSA"; out.subs[3] = "Stop";  out.highlights[3] = st.p5GamePaused;
            out.titles[4] = "5:TEMA";  out.subs[4] = g_.dino.nightMode ? "Noite" : "Dia";
            out.titles[5] = "6:RESET"; out.subs[5] = "Novo";  out.accents[5] = G_RED;
            break;
    }
}

void GameHub::formatStatusLine(const AppState& st, char* out, size_t len) const {
    uint8_t idx = (st.p5SelectedGame < NUM_P5_GAMES) ? st.p5SelectedGame : 0;
    if (!st.p5GameActive) {
        snprintf(out, len, "REC:%lu | SOM:%u%% | K0:Opcoes",
                 static_cast<unsigned long>(st.p5BestScores[idx]),
                 static_cast<unsigned>(st.p5SoundVolPct));
    } else {
        snprintf(out, len, "%s | PTS:%lu | K0:Sair",
                 P5_GAMES[idx].shortName,
                 static_cast<unsigned long>(st.p5Score));
    }
}
