#include "inputs.h"
#include "pins.h"

// Tabela de transicao de estados para encoder rotativo em quadratura
static const int8_t ENC_TRANSITION[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};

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
    encPrevAB_ = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
    encAccum_ = 0;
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

int8_t InputManager::pollEncoder() {
    uint8_t curAB = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
    if (curAB != encPrevAB_) {
        uint8_t index = (encPrevAB_ << 2) | curAB;
        encAccum_ += ENC_TRANSITION[index];
        encPrevAB_ = curAB;
    }

    // EC11 padrao gera 4 transicoes por detent (clique mecanico)
    if (encAccum_ >= 4) {
        encAccum_ -= 4;
        return 1;
    }
    if (encAccum_ <= -4) {
        encAccum_ += 4;
        return -1;
    }
    return 0;
}

InputEvents InputManager::poll() {
    InputEvents ev;
    uint32_t now = millis();

    for (uint8_t i = 0; i < 6; ++i) {
        ev.btn[i] = updateBtn(btns_[i], now);
    }
    ev.k0    = updateBtn(btns_[6], now);
    ev.encSw = updateBtn(btns_[7], now);
    ev.encDelta = pollEncoder();

    return ev;
}
