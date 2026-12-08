#pragma once
#include <Arduino.h>

enum UiMode : uint8_t {
    UI_NORMAL = 0,
    UI_MENU_K0,
    UI_PROMPT_PICKER,
    UI_AGENT_MENU,
    UI_LAYOUT_OVERLAY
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

static const uint16_t POMO_WORK_SEC[3]  = {25 * 60, 50 * 60, 15 * 60};
static const uint16_t POMO_BREAK_SEC[3] = { 5 * 60, 10 * 60,  3 * 60};
static const char* const POMO_PRESET_LABELS[3] = {"25/5m", "50/10m", "15/3m"};

struct AppState {
    // Navegacao
    uint8_t currentPage = 1;       // 1..3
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
    bool aiPaste = true;           // true=Colar direto, false=Copiar
    uint8_t agentTargetIdx = 0;    // 0=antigravity,1=gemini,2=claude

    // Hardware local
    uint8_t brightnessPct = 80;    // 20..100
    bool buzzerEnabled = true;

    // Handy PTT & IA
    bool pttActive = false;
    AiStatus aiStatus = AI_IDLE;
    char aiMsg[40] = "";
    uint32_t aiAlertUntilMs = 0;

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
    uint8_t pomoPresetIdx = 0;     // 0=25/5, 1=50/10, 2=15/3
    bool pomoRunning = false;
    bool pomoIsBreak = false;
    uint16_t pomoRemainingSec = 25 * 60;
    uint32_t pomoLastTickMs = 0;

    // Flags de redesenho
    bool tftDirty = true;
    bool pomoClockDirty = false;
    bool oledDirty = true;
};
