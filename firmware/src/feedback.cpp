#include "feedback.h"
#include "pins.h"
#include <math.h>

void FeedbackManager::begin() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcAttach(PIN_TFT_BLK, 5000, 8);
    ledcAttach(PIN_LED_R, 5000, 8);
    ledcAttach(PIN_LED_G, 5000, 8);
    ledcAttach(PIN_LED_B, 5000, 8);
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

    ledcSetup(LEDC_CH_LED_R, 5000, 8);
    ledcAttachPin(PIN_LED_R, LEDC_CH_LED_R);
    ledcSetup(LEDC_CH_LED_G, 5000, 8);
    ledcAttachPin(PIN_LED_G, LEDC_CH_LED_G);
    ledcSetup(LEDC_CH_LED_B, 5000, 8);
    ledcAttachPin(PIN_LED_B, LEDC_CH_LED_B);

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
    setRgb(0, 0, 0);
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

void FeedbackManager::setRgb(uint8_t r, uint8_t g, uint8_t b) {
    // Catodo comum: valor maior = mais brilho
    writePwm(PIN_LED_R, LEDC_CH_LED_R, r);
    writePwm(PIN_LED_G, LEDC_CH_LED_G, g);
    writePwm(PIN_LED_B, LEDC_CH_LED_B, b);
}

void FeedbackManager::startTone(uint16_t freq) {
#if BUZZER_ACTIVE
    digitalWrite(PIN_BUZZER, freq > 0 ? HIGH : LOW);
#else
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcWriteTone(PIN_BUZZER, freq);
#else
    ledcWriteTone(LEDC_CH_BUZZER, freq);
#endif
#endif
}

void FeedbackManager::stopTone() {
    startTone(0);
}

void FeedbackManager::enqueueTone(uint16_t freq, uint16_t durMs) {
    uint8_t nextTail = (qTail_ + 1) % MAX_TONES;
    if (nextTail == qHead_) return; // fila cheia
    queue_[qTail_] = {freq, durMs};
    qTail_ = nextTail;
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

void FeedbackManager::beepPomodoro(bool enabled) {
    if (!enabled) return;
    enqueueTone(1568, 90);
    enqueueTone(0, 50);
    enqueueTone(1976, 90);
    enqueueTone(0, 50);
    enqueueTone(2637, 160);
}

void FeedbackManager::updateBuzzer(uint32_t now) {
    if (tonePlaying_ && now >= toneEndMs_) {
        stopTone();
        tonePlaying_ = false;
    }
    if (!tonePlaying_ && qHead_ != qTail_) {
        ToneStep s = queue_[qHead_];
        qHead_ = (qHead_ + 1) % MAX_TONES;
        startTone(s.freq);
        tonePlaying_ = true;
        toneEndMs_ = now + s.durationMs;
    }
}

void FeedbackManager::update(const AppState& state) {
    uint32_t now = millis();
    updateBuzzer(now);

    // Prioridade 1: Ditado por voz Handy ativo -> Ciano brilhante
    if (state.pttActive) {
        setRgb(0, 220, 255);
        return;
    }

    // Prioridade 2: IA processando -> Roxo pulsante (breathing)
    if (state.aiStatus == AI_BUSY) {
        float phase = (now % 1400) / 1400.0f * 2.0f * PI;
        float wave = 0.5f * (1.0f + sinf(phase - PI / 2.0f));
        uint8_t r = static_cast<uint8_t>(25 + wave * 170);
        uint8_t b = static_cast<uint8_t>(35 + wave * 220);
        setRgb(r, 0, b);
        return;
    }

    // Prioridade 3: Alerta recente de IA pronta/erro
    if (now < state.aiAlertUntilMs) {
        bool blinkOn = ((now / 180) % 2) == 0;
        if (state.aiStatus == AI_DONE) {
            setRgb(0, blinkOn ? 220 : 20, 0);
        } else if (state.aiStatus == AI_ERROR) {
            setRgb(blinkOn ? 230 : 20, 0, 0);
        }
        return;
    }

    // Prioridade 4: Troca de layout recente (destaque brilhante)
    if (now < state.layoutOverlayUntilMs) {
        if (strncmp(state.kbdLayout, "US", 2) == 0) {
            setRgb(0, 80, 255);     // Azul = US
        } else {
            setRgb(180, 220, 0);    // Verde/Amarelo = PT-BR
        }
        return;
    }

    // Prioridade 5: Microfone global mutado -> Vermelho fixo
    if (state.micMuted) {
        setRgb(220, 0, 0);
        return;
    }

    // Prioridade 6: Estado padrao -> cor suave do layout de teclado ativo
    if (strncmp(state.kbdLayout, "US", 2) == 0) {
        setRgb(0, 16, 65);          // Azul suave = US
    } else {
        setRgb(25, 45, 0);          // Verde/Amarelo suave = PT-BR
    }
}
