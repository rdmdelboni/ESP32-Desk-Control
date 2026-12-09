#include "feedback.h"
#include "pins.h"
#include <math.h>

void FeedbackManager::begin() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcAttach(PIN_TFT_BLK, 5000, 8);
    ledcAttach(PIN_LED_GREEN, 5000, 8);
    ledcAttach(PIN_LED_YELLOW, 5000, 8);
    ledcAttach(PIN_LED_RED, 5000, 8);
#if BUZZER_ACTIVE
    pinMode(PIN_BUZZER, OUTPUT);
    digitalWrite(PIN_BUZZER, LOW);
#else
    ledcAttach(PIN_BUZZER, 2000, 8);
    ledcWriteTone(PIN_BUZZER, 0);
#endif
#else
    ledcSetup(LEDC_CH_BLK, 5000, 8);
    ledcAttachPin(PIN_TFT_BLK, LEDC_CH_BLK);

    ledcSetup(LEDC_CH_LED_GREEN, 5000, 8);
    ledcAttachPin(PIN_LED_GREEN, LEDC_CH_LED_GREEN);
    ledcSetup(LEDC_CH_LED_YELLOW, 5000, 8);
    ledcAttachPin(PIN_LED_YELLOW, LEDC_CH_LED_YELLOW);
    ledcSetup(LEDC_CH_LED_RED, 5000, 8);
    ledcAttachPin(PIN_LED_RED, LEDC_CH_LED_RED);

#if BUZZER_ACTIVE
    pinMode(PIN_BUZZER, OUTPUT);
    digitalWrite(PIN_BUZZER, LOW);
#else
    ledcSetup(LEDC_CH_BUZZER, 2000, 8);
    ledcAttachPin(PIN_BUZZER, LEDC_CH_BUZZER);
    ledcWriteTone(LEDC_CH_BUZZER, 0);
#endif
#endif

    setBacklight(80);
    setLeds(0, 0, 0);
}

void FeedbackManager::writePwm(uint8_t pin, uint8_t channel, uint8_t value) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    (void)channel;
    ledcWrite(pin, value);
#else
    (void)pin;
    ledcWrite(channel, value);
#endif
}

void FeedbackManager::setBacklight(uint8_t pct) {
    if (pct < 10) pct = 10;
    if (pct > 100) pct = 100;
    uint8_t duty = static_cast<uint8_t>((pct * 255U) / 100U);
    writePwm(PIN_TFT_BLK, LEDC_CH_BLK, duty);
}

static uint8_t scaleLedDuty(uint8_t raw) {
    if (raw == 0) return 0;
    // Reduz a intensidade maxima dos 3 LEDs para ~25% (~64/255), mantendo contraste suave
    uint16_t scaled = (static_cast<uint16_t>(raw) * 25U + 50U) / 100U;
    if (scaled < 3U) scaled = 3U;
    return static_cast<uint8_t>(scaled > 255U ? 255U : scaled);
}

void FeedbackManager::setLeds(uint8_t green, uint8_t yellow, uint8_t red) {
    // Catodo no GND: valor maior = mais brilho em cada LED discreto
    writePwm(PIN_LED_GREEN,  LEDC_CH_LED_GREEN,  scaleLedDuty(green));
    writePwm(PIN_LED_YELLOW, LEDC_CH_LED_YELLOW, scaleLedDuty(yellow));
    writePwm(PIN_LED_RED,    LEDC_CH_LED_RED,    scaleLedDuty(red));
}

void FeedbackManager::startTone(uint16_t freq, uint8_t volPct) {
    if (freq == 0 || volPct == 0) {
#if BUZZER_ACTIVE
        digitalWrite(PIN_BUZZER, LOW);
#else
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
        ledcWrite(PIN_BUZZER, 0);
#else
        ledcWriteTone(LEDC_CH_BUZZER, 0);
#endif
#endif
        return;
    }

#if BUZZER_ACTIVE
    digitalWrite(PIN_BUZZER, HIGH);
#else
    if (volPct > 100) volPct = 100;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcWriteTone(PIN_BUZZER, freq);
    if (volPct < 100) {
        uint32_t duty = (static_cast<uint32_t>(volPct) * static_cast<uint32_t>(volPct) * 511UL) / 10000UL;
        if (duty < 4UL) duty = 4UL;
        ledcWrite(PIN_BUZZER, duty);
    }
#else
    ledcWriteTone(LEDC_CH_BUZZER, freq);
    if (volPct < 100) {
        uint32_t duty = (static_cast<uint32_t>(volPct) * static_cast<uint32_t>(volPct) * 128UL) / 10000UL;
        if (duty < 2UL) duty = 2UL;
        ledcWrite(LEDC_CH_BUZZER, duty);
    }
#endif
#endif
}

void FeedbackManager::stopTone() {
    startTone(0, 0);
}

void FeedbackManager::stopAllTones() {
    clearTones();
}

void FeedbackManager::clearTones() {
    stopTone();
    tonePlaying_ = false;
    qHead_ = 0;
    qTail_ = 0;
}

void FeedbackManager::enqueueTone(uint16_t freq, uint16_t durMs, uint8_t volPct) {
    uint8_t nextTail = (qTail_ + 1) % MAX_TONES;
    if (nextTail == qHead_) return; // fila cheia
    queue_[qTail_] = {freq, durMs, volPct};
    qTail_ = nextTail;
}

void FeedbackManager::enqueueMelody(const GameTone* steps, uint8_t count, uint8_t volPct) {
    for (uint8_t i = 0; i < count; ++i) {
        enqueueTone(steps[i].freq, steps[i].durationMs, volPct);
    }
}

void FeedbackManager::playGameTone(uint16_t freq, uint16_t durMs, uint8_t volPct, bool interrupt) {
    if (volPct == 0) return;
    if (interrupt) {
        clearTones();
    }
    enqueueTone(freq, durMs, volPct);
}

void FeedbackManager::playGameSfx(const GameTone* steps, uint8_t count, uint8_t volPct, bool interrupt) {
    if (volPct == 0 || !steps || count == 0) return;
    if (interrupt) {
        clearTones();
    }
    enqueueMelody(steps, count, volPct);
}

void FeedbackManager::beepClick(bool enabled) {
    if (!enabled) return;
    enqueueTone(1900, 28);
}

void FeedbackManager::beepPage(bool enabled) {
    if (!enabled) return;
    enqueueTone(1400, 35);
    enqueueTone(0, 20);
    enqueueTone(2100, 45);
}

void FeedbackManager::beepAiDone(bool enabled) {
    if (!enabled) return;
    enqueueTone(1760, 70);
    enqueueTone(0, 45);
    enqueueTone(2349, 100);
}

void FeedbackManager::beepError(bool enabled) {
    if (!enabled) return;
    enqueueTone(420, 140);
    enqueueTone(0, 40);
    enqueueTone(320, 180);
}

void FeedbackManager::beepPomodoro(bool enabled, uint8_t soundIdx, bool isPreview) {
    if (!enabled) return;

    // Frequencias centradas na faixa de maior ganho acustico de buzzers (~1.8 a 3.2 kHz)
    // 0: Zen (Acorde maior ascendente brilhante)
    static const GameTone MEL_ZEN[] = {
        {1568, 120}, {0, 35}, {1976, 120}, {0, 35}, {2349, 140}, {0, 35}, {2794, 300}
    };
    // 1: Alarme (Despertador forte no pico de ressonancia ~2.7 kHz)
    static const GameTone MEL_ALARM[] = {
        {2730, 120}, {0, 60}, {2730, 120}, {0, 60}, {2730, 140}, {0, 150},
        {2730, 120}, {0, 60}, {2730, 120}, {0, 60}, {2730, 160}
    };
    // 2: Level Up (Melodia 8-bit viva)
    static const GameTone MEL_LVLUP[] = {
        {1976, 95}, {2349, 95}, {2637, 95}, {2794, 95}, {2960, 110}, {3136, 300}
    };
    // 3: Sino (Badalada dupla ressonante alta)
    static const GameTone MEL_BELL[] = {
        {2349, 180}, {0, 60}, {2960, 340}, {0, 120}, {2349, 180}, {0, 60}, {3136, 360}
    };
    // 4: Cyber (Pulso synthwave energetico)
    static const GameTone MEL_CYBER[] = {
        {1976, 85}, {2349, 85}, {2794, 95}, {3136, 150}, {0, 55}, {2637, 100}, {3136, 260}
    };
    // 5: Fanfarra (Acorde triunfante forte)
    static const GameTone MEL_FANFARE[] = {
        {2093, 120}, {0, 35}, {2093, 120}, {0, 35}, {2093, 120}, {0, 35}, {2637, 140}, {0, 35}, {3136, 340}
    };
    // 6: Suave (Harmonia audivel sem estridencia)
    static const GameTone MEL_SOFT[] = {
        {1760, 180}, {0, 65}, {2217, 180}, {0, 65}, {2637, 320}
    };

    struct MelodyEntry {
        const GameTone* steps;
        uint8_t count;
    };
    static const MelodyEntry MELODIES[NUM_POMO_SOUNDS] = {
        {MEL_ZEN,     sizeof(MEL_ZEN)     / sizeof(GameTone)},
        {MEL_ALARM,   sizeof(MEL_ALARM)   / sizeof(GameTone)},
        {MEL_LVLUP,   sizeof(MEL_LVLUP)   / sizeof(GameTone)},
        {MEL_BELL,    sizeof(MEL_BELL)    / sizeof(GameTone)},
        {MEL_CYBER,   sizeof(MEL_CYBER)   / sizeof(GameTone)},
        {MEL_FANFARE, sizeof(MEL_FANFARE) / sizeof(GameTone)},
        {MEL_SOFT,    sizeof(MEL_SOFT)    / sizeof(GameTone)},
    };

    uint8_t idx = (soundIdx < NUM_POMO_SOUNDS) ? soundIdx : 0;
    uint8_t repeats = isPreview ? 1 : 3;
    clearTones();
    for (uint8_t r = 0; r < repeats; ++r) {
        if (r > 0) {
            enqueueTone(0, 220);
        }
        enqueueMelody(MELODIES[idx].steps, MELODIES[idx].count, 100);
    }
}

void FeedbackManager::updateBuzzer(uint32_t now) {
    if (tonePlaying_ && now >= toneEndMs_) {
        tonePlaying_ = false;
        if (qHead_ == qTail_ || queue_[qHead_].freq == 0) {
            stopTone();
        }
    }
    if (!tonePlaying_ && qHead_ != qTail_) {
        ToneStep s = queue_[qHead_];
        qHead_ = (qHead_ + 1) % MAX_TONES;
        startTone(s.freq, s.volPct);
        tonePlaying_ = true;
        toneEndMs_ = now + s.durationMs;
    }
}

void FeedbackManager::update(const AppState& state) {
    uint32_t now = millis();
    updateBuzzer(now);

    // Prioridade 1: Ditado por voz Handy ativo -> Verde fixo + Amarelo pulsante
    if (state.pttActive) {
        float wave = 0.5f * (1.0f + sinf((now % 700) / 700.0f * 2.0f * PI));
        uint8_t y = static_cast<uint8_t>(60 + wave * 185);
        setLeds(235, y, 0);
        return;
    }

    // Prioridade 2: IA processando -> Amarelo pulsante (breathing)
    if (state.aiStatus == AI_BUSY) {
        float phase = (now % 1400) / 1400.0f * 2.0f * PI;
        float wave = 0.5f * (1.0f + sinf(phase - PI / 2.0f));
        uint8_t y = static_cast<uint8_t>(25 + wave * 225);
        setLeds(0, y, 0);
        return;
    }

    // Prioridade 3: Alerta recente de IA pronta/erro
    if (now < state.aiAlertUntilMs) {
        bool blinkOn = ((now / 180) % 2) == 0;
        if (state.aiStatus == AI_DONE) {
            setLeds(blinkOn ? 235 : 20, 0, 0);
        } else if (state.aiStatus == AI_ERROR) {
            setLeds(0, 0, blinkOn ? 235 : 20);
        }
        return;
    }

    // Prioridade 3.5: Efeito visual dos 3 LEDs nos jogos de P5
    if (state.currentPage == 5 && state.p5GameActive && now < state.p5LedUntilMs) {
        setLeds(state.p5LedG, state.p5LedY, state.p5LedR);
        return;
    }

    // Prioridade 4: Troca de layout recente (destaque brilhante)
    if (now < state.layoutOverlayUntilMs) {
        if (strncmp(state.kbdLayout, "US", 2) == 0) {
            setLeds(0, 235, 0);     // Amarelo forte = US
        } else {
            setLeds(235, 0, 0);     // Verde forte = PT-BR
        }
        return;
    }

    // Prioridade 5: Microfone global mutado -> Vermelho fixo
    if (state.micMuted) {
        setLeds(0, 0, 235);
        return;
    }

    // Prioridade 5.5: VU ritmico em 3 LEDs (Verde -> Amarelo -> Vermelho) na Pagina 1
    if (state.currentPage == 1 && state.visRgbEnabled && !state.audioMuted && state.visSmoothRms >= 10) {
        uint16_t bandPeak = 0;
        uint32_t lowMidSum = 0;
        for (uint8_t i = 0; i < 8; ++i) {
            lowMidSum += state.visSmooth[i];
            if (state.visSmooth[i] > bandPeak) bandPeak = state.visSmooth[i];
        }
        uint16_t lowMidAvg = static_cast<uint16_t>(lowMidSum / 8);
        uint16_t energy = (static_cast<uint16_t>(state.visSmoothRms) * 2U + lowMidAvg + bandPeak) / 4U;
        uint8_t level = static_cast<uint8_t>(min<uint16_t>(255, max<uint16_t>(state.visSmoothRms, energy)));

        bool beatFlash = (now - state.lastBeatMs) < 130;
        uint8_t g = static_cast<uint8_t>(min<uint16_t>(255, 65 + level * 3));
        uint8_t y = (level >= 40)
            ? static_cast<uint8_t>(min<uint16_t>(255, 70 + (level - 40) * 3))
            : 0;
        uint8_t r = 0;
        if (level >= 150) {
            r = static_cast<uint8_t>(min<uint16_t>(255, 75 + (level - 150) * 3));
        }
        if (beatFlash && level >= 90) {
            r = 255;
            if (y < 200) y = 200;
        }
        setLeds(g, y, r);
        return;
    }

    // Prioridade 6: Estado padrao -> brilho suave indicando layout do teclado ativo
    if (strncmp(state.kbdLayout, "US", 2) == 0) {
        setLeds(0, 35, 0);          // Amarelo suave = US
    } else {
        setLeds(35, 0, 0);          // Verde suave = PT-BR
    }
}
