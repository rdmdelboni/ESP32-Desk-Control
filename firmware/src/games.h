#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "app_state.h"
#include "inputs.h"
#include "feedback.h"

struct P5BtnStrip {
    const char* titles[6];
    const char* subs[6];
    uint16_t accents[6];
    bool highlights[6];
};

struct P5GameMeta {
    const char* name;
    const char* shortName;
    const char* hint;
    uint16_t accent;
};

class GameHub {
public:
    static const P5GameMeta& meta(uint8_t idx);

    void startGame(AppState& state, FeedbackManager& feedback);
    void stopGame(AppState& state, FeedbackManager& feedback);
    void handleInput(AppState& state, const InputEvents& ev, const InputManager& inputs, FeedbackManager& feedback);
    void tick(AppState& state, const InputManager& inputs, FeedbackManager& feedback);
    void renderLauncher(const AppState& state, TFT_eSprite& canvas);
    void renderFrame(const AppState& state, TFT_eSprite& canvas);
    void getControls(const AppState& state, P5BtnStrip& out) const;
    void formatStatusLine(const AppState& state, char* out, size_t len) const;

private:
    static constexpr int16_t GW = 320;
    static constexpr int16_t GH = 144;

    uint32_t lastTickMs_ = 0;
    uint32_t animTick_ = 0;

    // --- 0: Breakout ---
    struct BreakoutState {
        int16_t padX;
        float ballX, ballY, ballVx, ballVy;
        float trailX[4], trailY[4];
        bool launched;
        uint8_t speedLvl;
        uint8_t bricks[5][10];
        uint8_t remaining;
        int16_t sparkX, sparkY;
        uint8_t sparkLife;
    };

    // --- 1: Genius / Simon ---
    struct GeniusState {
        uint8_t seq[48];
        uint8_t seqLen;
        uint8_t userPos;
        uint8_t playPos;
        bool showingSeq;
        bool sixButtons;
        int8_t litPad;
        uint32_t stepUntilMs;
        bool waitingNextRound;
    };

    // --- 2: Galaga ---
    struct GalagaEnemy {
        uint8_t kind;   // 0=boss, 1=butterfly, 2=bee
        uint8_t hp;
        bool alive;
        bool diving;
        float diveT;
        float x, y;
        float baseX, baseY;
    };
    struct GalagaBullet {
        bool active;
        float x, y;
    };
    struct GalagaState {
        float shipX;
        bool autoFire;
        uint8_t bombs;
        uint8_t speedTier;
        uint32_t lastShotMs;
        uint32_t lastEnemyShotMs;
        uint32_t beamUntilMs;
        int16_t formOffsetX;
        int8_t formDir;
        uint8_t diveCooldown;
        GalagaEnemy enemies[18];
        GalagaBullet pBullets[6];
        GalagaBullet eBullets[5];
        int16_t boomX, boomY;
        uint8_t boomLife;
    };

    // --- 3: Snake ---
    struct SnakeState {
        int8_t bodyX[96];
        int8_t bodyY[96];
        uint8_t len;
        int8_t dir;      // 0=E,1=C,2=B,3=D
        int8_t nextDir;
        int8_t foodX, foodY;
        int8_t bonusX, bonusY;
        uint8_t bonusTimer;
        uint32_t lastMoveMs;
    };

    // --- 4: Pong ---
    struct PongState {
        int16_t p1Y, p2Y;
        float bx, by, bvx, bvy;
        float trailX[4], trailY[4];
        uint8_t s1, s2;
        bool twoPlayers;
        uint8_t aiDiff;
        uint8_t hitFlash;
    };

    // --- 5: Tetris ---
    struct TetrisState {
        uint8_t board[16][10]; // 0=vazio, 1..7=cor da peca
        int8_t curType;
        int8_t nextType;
        int8_t holdType;
        bool holdUsed;
        int8_t rot;
        int8_t curX, curY;
        uint16_t lines;
        uint32_t lastFallMs;
        uint32_t lastSoftDropMs;
        uint8_t flashRowMask;
    };

    // --- 6: River Raid ---
    struct RRObj {
        bool active;
        uint8_t kind; // 0=heli, 1=ship, 2=jet, 3=fuel, 4=bridge
        float x, y;
        float vx;
    };
    struct RRState {
        float jetX;
        int8_t bank;
        float fuel;
        float scroll;
        float riverPhase;
        float bulletX, bulletY;
        bool bulletActive;
        uint8_t bombs;
        uint32_t lowFuelBeepMs;
        uint32_t lastShotMs;
        RRObj objs[8];
        int16_t boomX, boomY;
        uint8_t boomLife;
    };

    // --- 7: OutRun ---
    struct ORCar {
        bool active;
        float z;     // 0.05..1.0 (1=horizonte, 0=player)
        float lane;  // -0.75..0.75
        uint16_t color;
        float speed;
    };
    struct OutRunState {
        float playerX; // -1.3..1.3
        float steer;   // -1..1
        float speed;   // 0..300 km/h
        float roadPos;
        float curve;
        float targetCurve;
        float curveDist;
        float distMeters;
        float timeLeftSec;
        float nitro;
        bool nitroActive;
        bool autoGas;
        ORCar cars[5];
    };

    // --- 8: Pac-Man ---
    struct PacGhost {
        float x, y;
        int8_t dir;
        uint16_t color;
    };
    struct PacManState {
        uint8_t grid[12][19]; // 1=parede, 2=ponto, 3=super, 0=vazio
        float px, py;
        int8_t dir, nextDir;
        uint16_t dotsLeft;
        uint32_t frightUntilMs;
        uint32_t lastWakaMs;
        PacGhost ghosts[4];
    };

    // --- 9: Flappy Neon ---
    struct FlappyPipe {
        float x;
        int16_t gapY;
        bool scored;
    };
    struct FlappyState {
        float birdY, birdVy;
        uint8_t diff;
        uint8_t skin;
        bool started;
        FlappyPipe pipes[4];
    };

    // --- 10: Frogger ---
    struct FrogLaneObj {
        float x;
        uint8_t width;
        bool visible;
    };
    struct FroggerState {
        int8_t fx, fy; // col 0..15, row 0..11
        float subX;
        bool padsFilled[5];
        uint32_t lastTickMs;
        float laneSpeed[10]; // rows 1..4 rio, 6..9 estrada
        FrogLaneObj objs[10][3];
    };

    // --- 11: Dino Cyber ---
    struct DinoObs {
        bool active;
        uint8_t kind; // 0=cactoP, 1=cactoG, 2=cactoDuplo, 3=pteroBaixo, 4=pteroAlto
        float x;
        bool passed;
    };
    struct DinoState {
        float dinoY;
        float dinoVy;
        bool jumping;
        bool ducking;
        bool nightMode;
        bool manualNight;
        float speed;
        float groundScroll;
        uint32_t lastStepScoreMs;
        DinoObs obs[4];
    };

    union ActiveGame {
        BreakoutState breakout;
        GeniusState genius;
        GalagaState galaga;
        SnakeState snake;
        PongState pong;
        TetrisState tetris;
        RRState riverRaid;
        OutRunState outRun;
        PacManState pacMan;
        FlappyState flappy;
        FroggerState frogger;
        DinoState dino;
    } g_;

    void sfxTone(const AppState& st, FeedbackManager& fb, uint16_t freq, uint16_t durMs, bool interrupt = true);
    void sfxPattern(const AppState& st, FeedbackManager& fb, const FeedbackManager::GameTone* seq, uint8_t count, bool interrupt = true);
    void flashLeds(AppState& st, uint8_t g, uint8_t y, uint8_t r, uint16_t ms = 140);
    void recordScore(AppState& st);
    void triggerGameOver(AppState& st, FeedbackManager& fb);

    // Sub-motores por jogo
    void initBreakout(AppState& st);
    void initGenius(AppState& st, FeedbackManager& fb);
    void initGalaga(AppState& st);
    void spawnGalagaWave(uint8_t stage);
    void initSnake(AppState& st);
    void initPong(AppState& st);
    void initTetris(AppState& st);
    void initRiverRaid(AppState& st);
    void rrInitRowObj(uint8_t idx, float yPos);
    void initOutRun(AppState& st);
    void initPacMan(AppState& st);
    void initFlappy(AppState& st);
    void initFrogger(AppState& st);
    void frogBuildLanes(uint8_t stage);
    void initDino(AppState& st);
};
