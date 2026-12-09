#pragma once
#include <Arduino.h>

// ============================================================
// Mapa de Pinos — ESP32 DevKit V1 (30 pinos)
// Consulte docs/WIRING.md para o diagrama completo.
// GPIO 12 mantido livre propositalmente (strapping pin sensivel).
// ============================================================

// --- TFT 2.4" ST7789 (SPI VSPI — configurado tambem em platformio.ini) ---
constexpr uint8_t PIN_TFT_SCLK = 18;
constexpr uint8_t PIN_TFT_MOSI = 23;
constexpr uint8_t PIN_TFT_CS   = 5;
constexpr uint8_t PIN_TFT_DC   = 16;
constexpr uint8_t PIN_TFT_RST  = 17;
constexpr uint8_t PIN_TFT_BLK  = 4;   // Backlight PWM

// --- OLED 0.96" I2C (SSD1306 128x64) ---
constexpr uint8_t PIN_OLED_SDA = 21;
constexpr uint8_t PIN_OLED_SCL = 22;
constexpr uint8_t OLED_I2C_ADDR = 0x3C;

// --- Encoder EC11 + K0 (pinos input-only: requerem pull-up na placa ou 10k externo p/ 3V3) ---
constexpr uint8_t PIN_ENC_CLK = 36;   // VP
constexpr uint8_t PIN_ENC_DT  = 39;   // VN
constexpr uint8_t PIN_ENC_SW  = 34;   // Botao do encoder
constexpr uint8_t PIN_BTN_K0  = 35;   // Tecla K0 do modulo TFT

// --- 6 Botoes Tateis Externos (INPUT_PULLUP interno -> ligados ao GND) ---
constexpr uint8_t PIN_BTN_1 = 32;     // Fixo: Ditado Handy (PTT)
constexpr uint8_t PIN_BTN_2 = 33;
constexpr uint8_t PIN_BTN_3 = 25;
constexpr uint8_t PIN_BTN_4 = 26;
constexpr uint8_t PIN_BTN_5 = 27;
constexpr uint8_t PIN_BTN_6 = 14;

// --- 3 LEDs de Status / VU (Verde, Amarelo, Vermelho com resistores 220 ohm; catodo no GND) ---
constexpr uint8_t PIN_LED_GREEN  = 15;
constexpr uint8_t PIN_LED_YELLOW = 2;
constexpr uint8_t PIN_LED_RED    = 19;

// --- Buzzer Positivo ---
constexpr uint8_t PIN_BUZZER = 13;
// Mude para 1 se o seu buzzer for ATIVO (apita sozinho ao receber 3.3V).
// Deixe 0 se for buzzer PASSIVO (gera notas via PWM/tom).
#define BUZZER_ACTIVE 0

// --- Canais LEDC (usados no Arduino-ESP32 v2.x) ---
constexpr uint8_t LEDC_CH_BLK        = 0;
constexpr uint8_t LEDC_CH_LED_GREEN  = 1;
constexpr uint8_t LEDC_CH_LED_YELLOW = 2;
constexpr uint8_t LEDC_CH_LED_RED    = 3;
constexpr uint8_t LEDC_CH_BUZZER     = 4;

// --- Rotacao dos displays (TFT: 1 ou 3; OLED: 0 normal, 2 = 180 graus) ---
constexpr uint8_t TFT_ROTATION  = 1;
constexpr uint8_t OLED_ROTATION = 2;

// --- Tempos de Entrada ---
constexpr uint32_t DEBOUNCE_MS   = 35;
constexpr uint32_t LONG_PRESS_MS = 550;
