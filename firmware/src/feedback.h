#pragma once
#include <Arduino.h>
#include "app_state.h"

class FeedbackManager {
public:
    void begin();
    void setBacklight(uint8_t pct);
    void update(const AppState& state);

    // Sons nao-bloqueantes
    void beepClick(bool enabled);
    void beepPage(bool enabled);
    void beepAiDone(bool enabled);
    void beepError(bool enabled);
    void beepPomodoro(bool enabled);

private:
    struct ToneStep {
        uint16_t freq;
        uint16_t durationMs;
    };

    static constexpr uint8_t MAX_TONES = 6;
    ToneStep queue_[MAX_TONES];
    uint8_t qHead_ = 0;
    uint8_t qTail_ = 0;
    bool tonePlaying_ = false;
    uint32_t toneEndMs_ = 0;

    void enqueueTone(uint16_t freq, uint16_t durMs);
    void updateBuzzer(uint32_t now);
    void setRgb(uint8_t r, uint8_t g, uint8_t b);
    void writePwm(uint8_t pin, uint8_t channel, uint8_t value);
    void startTone(uint16_t freq);
    void stopTone();
};
