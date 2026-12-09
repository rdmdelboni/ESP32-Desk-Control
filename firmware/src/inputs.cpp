#include "inputs.h"
#include "pins.h"
#include "soc/gpio_reg.h"

// Tabela de transicao de estados para encoder rotativo em quadratura (IRAM-safe)
static const int8_t DRAM_ATTR ENC_TRANSITION[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};

static portMUX_TYPE sEncMux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint8_t sEncPrevAB = 0x03;
static volatile int8_t sEncAccum = 0;
static volatile int16_t sEncSteps = 0;
static volatile bool sEncSwLatched = false;

static inline uint8_t IRAM_ATTR readEncoderAB() {
    uint32_t in1 = REG_READ(GPIO_IN1_REG);
    uint8_t clk = (in1 >> (PIN_ENC_CLK - 32)) & 0x01U;
    uint8_t dt  = (in1 >> (PIN_ENC_DT  - 32)) & 0x01U;
    return static_cast<uint8_t>((clk << 1) | dt);
}

static void ARDUINO_ISR_ATTR onEncoderEdgeIsr() {
    uint8_t curAB = readEncoderAB();
    portENTER_CRITICAL_ISR(&sEncMux);
    if (curAB != sEncPrevAB) {
        int8_t step = ENC_TRANSITION[(sEncPrevAB << 2) | curAB];
        sEncPrevAB = curAB;
        if (step != 0) {
            sEncAccum += step;
            if (curAB == 0x03) {
                if (sEncAccum >= 2) {
                    sEncSteps += 1;
                } else if (sEncAccum <= -2) {
                    sEncSteps -= 1;
                }
                sEncAccum = 0;
            }
        }
    }
    portEXIT_CRITICAL_ISR(&sEncMux);
}

static void ARDUINO_ISR_ATTR onEncSwFallIsr() {
    sEncSwLatched = true;
}

void InputManager::initBtn(uint8_t idx, uint8_t pin, bool pullup, bool rawEdges) {
    pinMode(pin, pullup ? INPUT_PULLUP : INPUT);
    bool initial = digitalRead(pin);
    btns_[idx] = {pin, pullup, rawEdges, initial, initial, millis(), 0, false};
}

void InputManager::begin() {
    // 6 botoes externos: INPUT_PULLUP interno
    initBtn(0, PIN_BTN_1, true,  true);   // Botao 1 = Handy PTT (DOWN/UP imediato)
    initBtn(1, PIN_BTN_2, true,  false);
    initBtn(2, PIN_BTN_3, true,  false);
    initBtn(3, PIN_BTN_4, true,  false);
    initBtn(4, PIN_BTN_5, true,  false);
    initBtn(5, PIN_BTN_6, true,  false);

    // K0 e ENC_SW estao em GPIOs 35 e 34 (input-only, sem pull-up interno)
    initBtn(6, PIN_BTN_K0, false, false);
    initBtn(7, PIN_ENC_SW, false, false);

    // Encoder CLK e DT em GPIOs 36 e 39 (input-only)
    pinMode(PIN_ENC_CLK, INPUT);
    pinMode(PIN_ENC_DT, INPUT);

    portENTER_CRITICAL(&sEncMux);
    sEncPrevAB = readEncoderAB();
    sEncAccum = 0;
    sEncSteps = 0;
    sEncSwLatched = false;
    portEXIT_CRITICAL(&sEncMux);

    encRest00SinceMs_ = 0;
    lastSwLatchClickMs_ = 0;

    attachInterrupt(digitalPinToInterrupt(PIN_ENC_CLK), onEncoderEdgeIsr, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_DT),  onEncoderEdgeIsr, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_SW),  onEncSwFallIsr,   FALLING);
}

void InputManager::setBtn1RawMode(bool rawEdges) {
    if (btns_[0].emitRawEdges == rawEdges) return;
    btns_[0].emitRawEdges = rawEdges;
    btns_[0].longFired = (btns_[0].stableState == LOW);
}

bool InputManager::isBtnDown(uint8_t idx) const {
    if (idx >= 8) return false;
    return btns_[idx].stableState == LOW;
}

ButtonEvent InputManager::updateBtn(DebouncedBtn& b, uint32_t now) {
    bool reading = digitalRead(b.pin);
    if (reading != b.rawState) {
        b.rawState = reading;
        b.lastChangeMs = now;
    }

    if ((now - b.lastChangeMs) >= DEBOUNCE_MS && reading != b.stableState) {
        b.stableState = reading;
        bool pressed = (b.stableState == LOW); // ativo em LOW (ligado ao GND)
        if (pressed) {
            b.pressedAtMs = now;
            b.longFired = false;
            if (b.emitRawEdges) {
                return BTN_DOWN;
            }
        } else {
            if (b.emitRawEdges) {
                return BTN_UP;
            }
            if (!b.longFired) {
                return BTN_CLICK;
            }
        }
    }

    // Dispara LONG assim que atingir LONG_PRESS_MS ainda pressionado
    if (!b.emitRawEdges && b.stableState == LOW && !b.longFired) {
        if ((now - b.pressedAtMs) >= LONG_PRESS_MS) {
            b.longFired = true;
            return BTN_LONG;
        }
    }

    return BTN_NONE;
}

int8_t InputManager::pollEncoder(uint32_t now) {
    int16_t steps = 0;
    uint8_t curAB = 0x03;
    int8_t accum = 0;

    portENTER_CRITICAL(&sEncMux);
    steps = sEncSteps;
    sEncSteps = 0;
    curAB = sEncPrevAB;
    accum = sEncAccum;
    portEXIT_CRITICAL(&sEncMux);

    // Suporte a encoders EC11 de meio-ciclo que repousam em AB == 00
    if (steps == 0 && curAB == 0x00 && (accum >= 2 || accum <= -2)) {
        if (encRest00SinceMs_ == 0) {
            encRest00SinceMs_ = now;
        } else if ((now - encRest00SinceMs_) >= 30) {
            portENTER_CRITICAL(&sEncMux);
            if (sEncPrevAB == 0x00 && (sEncAccum >= 2 || sEncAccum <= -2)) {
                steps = (sEncAccum >= 2) ? 1 : -1;
                sEncAccum = 0;
            }
            portEXIT_CRITICAL(&sEncMux);
            encRest00SinceMs_ = 0;
        }
    } else {
        encRest00SinceMs_ = 0;
    }

    if (steps > 25) steps = 25;
    if (steps < -25) steps = -25;
    return static_cast<int8_t>(steps);
}

InputEvents InputManager::poll() {
    InputEvents ev;
    uint32_t now = millis();

    for (uint8_t i = 0; i < 6; ++i) {
        ev.btn[i] = updateBtn(btns_[i], now);
    }
    ev.k0    = updateBtn(btns_[6], now);
    ev.encSw = updateBtn(btns_[7], now);

    if (btns_[7].stableState == LOW || ev.encSw != BTN_NONE) {
        sEncSwLatched = false;
        if (ev.encSw == BTN_CLICK) {
            lastSwLatchClickMs_ = now;
        }
    } else if (sEncSwLatched && digitalRead(PIN_ENC_SW) == HIGH) {
        sEncSwLatched = false;
        if ((now - lastSwLatchClickMs_) >= 120) {
            ev.encSw = BTN_CLICK;
            lastSwLatchClickMs_ = now;
        }
    }

    ev.encDelta = pollEncoder(now);

    return ev;
}
