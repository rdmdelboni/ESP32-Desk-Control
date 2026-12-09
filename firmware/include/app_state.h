#pragma once
#include <Arduino.h>

enum UiMode : uint8_t {
    UI_NORMAL = 0,
    UI_MENU_K0,
    UI_PROMPT_PICKER,
    UI_AGENT_MENU,
    UI_LAYOUT_OVERLAY,
    UI_POMO_TIME_SET,
    UI_P3_TEXT_CURSOR,
    UI_P3_TEXT_SELECT
};

enum AiStatus : uint8_t {
    AI_IDLE = 0,
    AI_BUSY,
    AI_DONE,
    AI_ERROR
};

enum ToastLevel : uint8_t {
    TOAST_INFO = 0,
    TOAST_OK,
    TOAST_WARN,
    TOAST_ERR
};

constexpr uint8_t MAX_PROMPTS = 8;
constexpr uint8_t NUM_VIS_BANDS = 16;
constexpr uint8_t NUM_VIS_STYLES = 13;
constexpr uint8_t NUM_PAGES = 5;
constexpr uint8_t NUM_P5_GAMES = 12;

enum VisStyle : uint8_t {
    VIS_LED_BLUE = 0,
    VIS_LED_FIRE = 1,
    VIS_DOT_MATRIX = 2,
    VIS_RAINBOW = 3,
    VIS_MIRROR = 4,
    VIS_VU_ANALOG = 5,
    VIS_WAVE = 6,
    VIS_RADIAL_STAR = 7,
    VIS_DNA = 8,
    VIS_MATRIX = 9,
    VIS_SUN_OUTRUN = 10,
    VIS_WARP_SPEED = 11,
    VIS_ECG_PULSE = 12
};

static const char* const TRANS_DIR_KEYS[6] = {
    "pt-en", "en-pt", "pt-zh", "zh-pt", "en-zh", "zh-en"
};

static const char* const TRANS_DIR_LABELS[6] = {
    "PT->EN", "EN->PT", "PT->ZH", "ZH->PT", "EN->ZH", "ZH->EN"
};

static const char* const AI_MODEL_KEYS[2] = {
    "deepseek", "claude"
};

static const char* const AI_MODEL_LABELS[2] = {
    "DeepSeek", "Claude"
};

static const char* const MEETING_APP_KEYS[4] = {
    "auto", "meet", "teams", "zoom"
};

static const char* const MEETING_APP_LABELS[4] = {
    "Auto", "Meet", "Teams", "Zoom"
};

static const char* const AGENT_TARGET_KEYS[3] = {
    "antigravity", "deepseek", "claude"
};

static const char* const AGENT_TARGET_LABELS[3] = {
    "Antigravity", "DeepSeek", "Claude"
};

enum PomoPhase : uint8_t {
    POMO_WORK = 0,
    POMO_SHORT_BREAK = 1,
    POMO_LONG_BREAK = 2
};

enum P3TextSource : uint8_t {
    P3_SRC_NONE = 0,
    P3_SRC_DICT = 1,
    P3_SRC_AI   = 2
};

constexpr uint8_t NUM_POMO_PRESETS = 4;
static const uint16_t POMO_WORK_SEC[NUM_POMO_PRESETS]       = {25 * 60, 50 * 60, 15 * 60, 45 * 60};
static const uint16_t POMO_BREAK_SEC[NUM_POMO_PRESETS]      = { 5 * 60, 10 * 60,  3 * 60, 15 * 60};
static const uint16_t POMO_LONG_BREAK_SEC[NUM_POMO_PRESETS] = {15 * 60, 20 * 60, 10 * 60, 30 * 60};
static const char* const POMO_PRESET_LABELS[NUM_POMO_PRESETS] = {"25/5m", "50/10m", "15/3m", "45/15m"};
static const char* const POMO_PRESET_NAMES[NUM_POMO_PRESETS]  = {"Classico", "Deep Work", "Sprint", "Estudo"};

constexpr uint8_t NUM_POMO_SOUNDS = 7;
static const char* const POMO_SOUND_LABELS[NUM_POMO_SOUNDS] = {
    "Zen", "Alarme", "Level Up", "Sino", "Cyber", "Fanfarra", "Suave"
};

static const char* const VIS_STYLE_LABELS[NUM_VIS_STYLES] = {
    "Cyber Neon",
    "Plasma Neon",
    "Cyber Dots",
    "Neon Prism",
    "Espelhado",
    "VU Cyber",
    "Synthwave",
    "Anel Star",
    "Helice DNA",
    "Matrix",
    "Sol Outrun",
    "Warp Speed",
    "Eletro ECG"
};
static const char* const VIS_STYLE_SHORT[NUM_VIS_STYLES] = {
    "BLUE", "FIRE", "DOTS", "RBOW", "MIRR",
    "VU",   "WAVE", "STAR", "DNA",  "MTRX",
    "SUN",  "WARP", "ECG"
};
constexpr uint8_t NUM_OLED_MODES = 7;
static const char* const OLED_VIS_LABELS[NUM_OLED_MODES] = {
    "HUD", "Caixa Som", "Emoji DJ", "DJ Mesa", "Pomba", "Robo Beat", "Foguete"
};
static const char* const VIS_GAIN_LABELS[3] = {"1.0x", "1.5x", "2.0x"};

struct AppState {
    // Navegacao
    uint8_t currentPage = 1;       // 1..5
    UiMode uiMode = UI_NORMAL;
    int8_t menuCursor = 0;

    // Estado sincronizado do PC
    bool pcConnected = false;
    uint32_t lastPcMsgMs = 0;
    uint8_t volume = 50;
    bool audioMuted = false;
    bool micMuted = false;
    char kbdLayout[12] = "PT-BR";
    char audioOutput[20] = "Padrao";
    char clockStr[8] = "--:--";

    // Opcoes P1 / P2 / P3
    uint8_t meetingAppIdx = 0;     // 0=auto,1=meet,2=teams,3=zoom
    uint8_t aiModelIdx = 0;        // 0=gemini,1=claude
    uint8_t transDirIdx = 0;       // 0..5
    bool aiPaste = false;          // false=Tela TFT, true=Auto-Colar + Tela TFT
    uint8_t agentTargetIdx = 0;    // 0=antigravity,1=gemini,2=claude

    // Hardware local
    uint8_t brightnessPct = 80;    // 20..100
    bool buzzerEnabled = true;

    // Handy PTT & IA & Texto exibido em P3
    bool pttActive = false;
    AiStatus aiStatus = AI_IDLE;
    char aiMsg[40] = "";
    uint32_t aiAlertUntilMs = 0;
    uint8_t p3TextSource = P3_SRC_NONE;
    char p3Text[224] = "";
    uint32_t p3TextSeq = 0;
    uint16_t p3Cursor = 0;
    uint16_t p3SelAnchor = 0;
    uint16_t p3SelStart = 0;
    uint16_t p3SelEnd = 0;
    bool p3HasSelection = false;

    // Overlays & Toasts
    char toastMsg[40] = "Conecte o app PC";
    ToastLevel toastLevel = TOAST_INFO;
    uint32_t toastUntilMs = 0;
    uint32_t volOverlayUntilMs = 0;
    uint32_t layoutOverlayUntilMs = 0;

    // Prompts rapidos (sincronizaveis pelo PC)
    uint8_t promptCount = 6;
    char prompts[MAX_PROMPTS][24] = {
        "Refatorar codigo",
        "Gerar testes",
        "Responder email",
        "Revisar PR",
        "Corrigir bug",
        "Documentar",
        "",
        ""
    };

    // Pomodoro local
    uint8_t pomoPresetIdx = 0;       // 0..3 (Classico, Deep Work, Sprint, Estudo)
    bool pomoRunning = false;
    uint8_t pomoPhase = POMO_WORK;   // 0=Foco, 1=Pausa Curta, 2=Pausa Longa
    uint16_t pomoRemainingSec = 25 * 60;
    uint16_t pomoPhaseTotalSec = 25 * 60;
    uint8_t pomoCyclesDone = 0;      // 0..4 ciclos no bloco atual
    uint8_t pomoTotalSessions = 0;   // sessoes de foco concluidas
    uint8_t pomoSoundIdx = 0;        // 0..6 toque ao finalizar Pomodoro
    bool pomoAutoContinue = false;   // avancar fase automaticamente
    uint32_t pomoLastTickMs = 0;

    // Opcoes e estado do Visualizador (Pagina 1)
    uint8_t visStyle = VIS_DOT_MATRIX;
    uint8_t visGainIdx = 0;        // 0=1.0x, 1=1.5x, 2=2.0x
    uint8_t oledVisMode = 4;       // 0=HUD, 1=Caixa Som, 2=Emoji DJ, 3=DJ Mesa, 4=Pomba, 5=Robo Beat, 6=Foguete
    bool visRgbEnabled = true;
    uint8_t visTarget[NUM_VIS_BANDS] = {0};
    uint8_t visSmooth[NUM_VIS_BANDS] = {0};
    uint8_t visPeak[NUM_VIS_BANDS] = {0};
    uint8_t visPeakHold[NUM_VIS_BANDS] = {0};
    uint8_t visRms = 0;
    uint8_t visSmoothRms = 0;
    bool visBeat = false;
    uint32_t lastVisPacketMs = 0;
    uint32_t lastBeatMs = 0;
    uint16_t visPhase = 0;

    // P5 Hub de Jogos (12 jogos locais)
    uint8_t p5SelectedGame = 0;    // 0..11
    bool p5GameActive = false;
    bool p5GamePaused = false;
    bool p5GameOver = false;
    uint32_t p5Score = 0;
    uint32_t p5BestScores[NUM_P5_GAMES] = {0};
    uint8_t p5Lives = 3;
    uint8_t p5Stage = 1;
    uint8_t p5SoundVolPct = 70;    // 0..100 volume do buzzer para jogos
    uint8_t p5LastSoundVolPct = 70;
    uint8_t p5LedG = 0;
    uint8_t p5LedY = 0;
    uint8_t p5LedR = 0;
    uint32_t p5LedUntilMs = 0;

    // Flags de redesenho
    bool tftDirty = true;
    bool pomoClockDirty = false;
    bool p5FrameDirty = false;
    bool oledDirty = true;
};
