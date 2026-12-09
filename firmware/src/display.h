#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Adafruit_SSD1306.h>
#include "app_state.h"

class GameHub;

class DisplayManager {
public:
    void begin();
    void renderTft(const AppState& state, GameHub& hub);
    void renderVisualizerFrame(const AppState& state);
    void renderP2WebcallFrame(const AppState& state);
    void renderPomodoroTick(const AppState& state);
    void renderP5Frame(const AppState& state, GameHub& hub);
    void renderOled(const AppState& state, const GameHub& hub);

private:
    TFT_eSPI tft_;
    TFT_eSprite footerSpr_{&tft_};
    TFT_eSprite visSpr_{&tft_};
    Adafruit_SSD1306 oled_{128, 64, &Wire, -1, 400000UL, 400000UL};
    bool oledReady_ = false;
    bool footerSprReady_ = false;
    bool visSprReady_ = false;

    // Cache para evitar redesenho desnecessario (zero flicker)
    bool hasRenderedOnce_ = false;
    uint8_t prevPage_ = 0;
    bool prevPcConnected_ = false;
    UiMode prevUiMode_ = UI_NORMAL;
    int8_t prevMenuCursor_ = -1;
    bool prevPtt_ = false;
    bool prevMicMuted_ = false;
    uint8_t prevMeetingApp_ = 0;
    uint8_t prevAiModel_ = 0;
    uint8_t prevTransDir_ = 0;
    uint8_t prevAgentTarget_ = 0;
    uint8_t prevPomoPreset_ = 0;
    bool prevPomoRunning_ = false;
    uint8_t prevPomoPhase_ = POMO_WORK;
    uint16_t prevPomoRemainingSec_ = 25 * 60;
    uint8_t prevPomoCycles_ = 0;
    uint8_t prevPomoTotalSessions_ = 0;
    uint8_t prevPomoSound_ = 0;
    bool prevPomoAuto_ = false;
    bool prevAiPaste_ = false;
    uint8_t prevBrightness_ = 80;
    bool prevBuzzer_ = true;
    uint8_t prevVisStyle_ = VIS_DOT_MATRIX;
    uint8_t prevVisGain_ = 0;
    uint8_t prevOledVisMode_ = 4;
    uint32_t prevP3TextSeq_ = 0;
    uint16_t prevP3Cursor_ = 0;
    uint16_t prevP3SelStart_ = 0;
    uint16_t prevP3SelEnd_ = 0;
    bool prevP3HasSelection_ = false;
    uint8_t p3ScrollLine_ = 0;
    uint8_t prevAiStatus_ = AI_IDLE;
    bool prevVisRgb_ = true;
    uint8_t prevP5Game_ = 0;
    bool prevP5Active_ = false;
    bool prevP5Paused_ = false;
    bool prevP5Over_ = false;
    uint32_t prevP5Score_ = 0;
    uint8_t prevP5Vol_ = 70;
    char prevAudioOutput_[20] = "";
    char prevKbdLayout_[12] = "";

    static constexpr uint8_t MATRIX_COLS = 32;
    static constexpr uint8_t ECG_POINTS = 96;
    uint8_t matrixHead_[MATRIX_COLS] = {0};
    bool matrixInit_ = false;
    int8_t ecgHist_[ECG_POINTS] = {0};
    uint8_t ecgHead_ = 0;
    uint8_t ecgSpikePhase_ = 0;
    uint32_t prevEcgBeatMs_ = 0;
    float vuLeft_ = 0.0f;
    float vuRight_ = 0.0f;
    uint16_t warpProgress_ = 0;
    uint8_t doveStep_ = 0;
    uint32_t lastDoveStepMs_ = 0;
    uint16_t rocketScroll_ = 0;

    void drawHeader(const AppState& state, const GameHub& hub);
    void drawFooter(const AppState& state, const GameHub& hub);
    void drawGridPage(const AppState& state, GameHub& hub);
    void drawCompactControlStrip(const char* const* titles, const char* const* subs, const uint16_t* accents, const bool* highlights);
    void drawP1Controls(const AppState& state);
    void drawP2Controls(const AppState& state);
    void drawP3TextView(const AppState& state, bool cardAlreadyDrawn = false);
    void drawP3Controls(const AppState& state);
    void drawP4Gauge(const AppState& state, bool tickOnly);
    void drawP4Pomodoro(const AppState& state);
    void drawP4Controls(const AppState& state);
    void drawP5Controls(const AppState& state, const GameHub& hub);
    void drawCard(uint8_t idx, const char* title, const char* sub, uint16_t accent, bool highlight);
    void drawMenuList(const char* title, const char* const* items, const char* const* values, uint8_t count, int8_t cursor);
    void drawK0Menu(const AppState& state);
    void drawPromptPicker(const AppState& state);
    void drawAgentMenu(const AppState& state);
    void drawLayoutOverlay(const AppState& state);
    void renderOledVisualizer(const AppState& state);
    void renderOledSpeaker(const AppState& state);
    void renderOledDjMascot(const AppState& state);
    void renderOledDjDesk(const AppState& state);
    void renderOledDove(const AppState& state);
    void renderOledRobot(const AppState& state);
    void renderOledRocket(const AppState& state);
    void renderOledP3Ai(const AppState& state);
    void renderOledP4Pomodoro(const AppState& state);
    void renderOledP5Arcade(const AppState& state, const GameHub& hub);
};
