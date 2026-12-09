#pragma once
#include <Arduino.h>
#include "app_state.h"

class FeedbackManager {
public:
    void begin();
    void setBacklight(uint8_t pct);
    void update(const AppState& state);

    struct GameTone {
        uint16_t freq;
        uint16_t durationMs;
    };

    // Sons nao-bloqueantes
    void beepClick(bool enabled);
    void beepPage(bool enabled);
    void beepAiDone(bool enabled);
    void beepError(bool enabled);
    void beepPomodoro(bool enabled, uint8_t soundIdx = 0, bool isPreview = false);
    void playGameTone(uint16_t freq, uint16_t durMs, uint8_t volPct, bool interrupt = true);
    void playGameSfx(const GameTone* steps, uint8_t count, uint8_t volPct, bool interrupt = true);
    void stopAllTones();

private:
    struct ToneStep {
        uint16_t freq;
        uint16_t durationMs;
        uint8_t volPct;
    };

    static constexpr uint8_t MAX_TONES = 48;
    ToneStep queue_[MAX_TONES];
    uint8_t qHead_ = 0;
    uint8_t qTail_ = 0;
    bool tonePlaying_ = false;
    uint32_t toneEndMs_ = 0;

    void clearTones();
    void enqueueTone(uint16_t freq, uint16_t durMs, uint8_t volPct = 100);
    void enqueueMelody(const GameTone* steps, uint8_t count, uint8_t volPct = 100);
    void updateBuzzer(uint32_t now);
    void setLeds(uint8_t green, uint8_t yellow, uint8_t red);
    void writePwm(uint8_t pin, uint8_t channel, uint8_t value);
    void startTone(uint16_t freq, uint8_t volPct = 100);
    void stopTone();
};
