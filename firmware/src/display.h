#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Adafruit_SSD1306.h>
#include "app_state.h"

class DisplayManager {
public:
    void begin();
    void renderTft(const AppState& state);
    void renderPomodoroTick(const AppState& state);
    void renderOled(const AppState& state);

private:
    TFT_eSPI tft_;
    TFT_eSprite footerSpr_{&tft_};
    Adafruit_SSD1306 oled_{128, 64, &Wire, -1, 100000UL, 100000UL};
    bool oledReady_ = false;
    bool footerSprReady_ = false;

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
    bool prevPomoBreak_ = false;
    bool prevAiPaste_ = true;
    uint8_t prevBrightness_ = 80;
    bool prevBuzzer_ = true;
    char prevAudioOutput_[20] = "";
    char prevKbdLayout_[12] = "";

    void drawHeader(const AppState& state);
    void drawFooter(const AppState& state);
    void drawGridPage(const AppState& state);
    void drawCard(uint8_t idx, const char* title, const char* sub, uint16_t accent, bool highlight);
    void drawMenuList(const char* title, const char* const* items, const char* const* values, uint8_t count, int8_t cursor);
    void drawK0Menu(const AppState& state);
    void drawPromptPicker(const AppState& state);
    void drawAgentMenu(const AppState& state);
    void drawLayoutOverlay(const AppState& state);
};
