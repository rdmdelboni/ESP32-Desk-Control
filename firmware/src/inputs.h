#pragma once
#include <Arduino.h>

enum ButtonEvent : uint8_t {
    BTN_NONE = 0,
    BTN_DOWN,
    BTN_UP,
    BTN_CLICK,
    BTN_LONG
};

struct InputEvents {
    ButtonEvent btn[6] = {BTN_NONE, BTN_NONE, BTN_NONE, BTN_NONE, BTN_NONE, BTN_NONE};
    ButtonEvent k0 = BTN_NONE;
    ButtonEvent encSw = BTN_NONE;
    int8_t encDelta = 0;
};

class InputManager {
public:
    void begin();
    InputEvents poll();
    void setBtn1RawMode(bool rawEdges);
    bool isBtnDown(uint8_t idx) const;

private:
    struct DebouncedBtn {
        uint8_t pin;
        bool useInternalPullup;
        bool emitRawEdges; // true para Botao 1 (Handy PTT)
        bool rawState;
        bool stableState;
        uint32_t lastChangeMs;
        uint32_t pressedAtMs;
        bool longFired;
    };

    DebouncedBtn btns_[8]; // 0..5 = BTN1..BTN6, 6 = K0, 7 = ENC_SW
    uint32_t encRest00SinceMs_ = 0;
    uint32_t lastSwLatchClickMs_ = 0;

    void initBtn(uint8_t idx, uint8_t pin, bool pullup, bool rawEdges);
    ButtonEvent updateBtn(DebouncedBtn& b, uint32_t now);
    int8_t pollEncoder(uint32_t now);
};
