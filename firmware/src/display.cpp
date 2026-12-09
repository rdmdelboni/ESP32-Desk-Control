#include "display.h"
#include "games.h"
#include "pins.h"
#include "dj_oled_bitmaps.h"
#include "oled_extra_bitmaps.h"
#include <Wire.h>
#include <math.h>

// Paleta de cores RGB565
static constexpr uint16_t COL_BG       = 0x0861; // Cinza azulado bem escuro
static constexpr uint16_t COL_CARD     = 0x18E4; // Cinza escuro card
static constexpr uint16_t COL_BORDER   = 0x39E7;
static constexpr uint16_t COL_HEADER   = 0x10A3;
static constexpr uint16_t COL_CYAN     = 0x07FF;
static constexpr uint16_t COL_BLUE     = 0x24BF;
static constexpr uint16_t COL_PURPLE   = 0x999F;
static constexpr uint16_t COL_GREEN    = 0x1E87;
static constexpr uint16_t COL_AMBER    = 0xFD20;
static constexpr uint16_t COL_RED      = 0xF800; // Vermelho puro (R=31, G=0, B=0)
static constexpr uint16_t COL_MUTED    = 0x8410;
static constexpr uint16_t COL_VIS_GRID = 0x18E3;

// Bitmaps cartoon de notas musicais para o OLED (baseados na referencia)
// 16x16 colcheia dupla inclinada (♫)
static const uint8_t NOTE_BEAM_16x16[32] = {
    0x00, 0x7E,
    0x03, 0xFE,
    0x07, 0xFC,
    0x07, 0x8C,
    0x06, 0x0C,
    0x06, 0x0C,
    0x06, 0x0C,
    0x06, 0x0C,
    0x06, 0x3C,
    0x1E, 0x7C,
    0x3E, 0x7C,
    0x3E, 0x38,
    0x1C, 0x00,
    0x00, 0x00,
    0x00, 0x00,
    0x00, 0x00
};

// 12x14 colcheia simples com bandeira (♪)
static const uint8_t NOTE_SINGLE_12x14[28] = {
    0x03, 0x80,
    0x03, 0xC0,
    0x03, 0x60,
    0x03, 0x30,
    0x03, 0x10,
    0x03, 0x00,
    0x03, 0x00,
    0x03, 0x00,
    0x1F, 0x00,
    0x3F, 0x00,
    0x3F, 0x00,
    0x1E, 0x00,
    0x00, 0x00,
    0x00, 0x00
};

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t scale565(uint16_t col, uint8_t factor255) {
    uint16_t r = ((col >> 11) & 0x1F) * factor255 / 255;
    uint16_t g = ((col >> 5) & 0x3F) * factor255 / 255;
    uint16_t b = (col & 0x1F) * factor255 / 255;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

static uint16_t hsvTo565(uint16_t hueDeg) {
    uint16_t h = hueDeg % 360;
    uint8_t region = h / 60;
    uint8_t rem = static_cast<uint8_t>((h % 60) * 255 / 60);
    uint8_t r = 0, g = 0, b = 0;
    switch (region) {
        case 0: r = 255; g = rem;       b = 0;         break;
        case 1: r = 255 - rem; g = 255; b = 0;         break;
        case 2: r = 0;   g = 255;       b = rem;       break;
        case 3: r = 0;   g = 255 - rem; b = 255;       break;
        case 4: r = rem; g = 0;         b = 255;       break;
        default: r = 255; g = 0;        b = 255 - rem; break;
    }
    return rgb565(r, g, b);
}

static uint8_t sampleBandInterp(const uint8_t* bands, uint8_t pos, uint8_t totalCols) {
    if (totalCols <= 1) return bands[0];
    float fIdx = (static_cast<float>(pos) * (NUM_VIS_BANDS - 1)) / static_cast<float>(totalCols - 1);
    uint8_t idx0 = static_cast<uint8_t>(fIdx);
    uint8_t idx1 = (idx0 + 1 < NUM_VIS_BANDS) ? (idx0 + 1) : idx0;
    float frac = fIdx - static_cast<float>(idx0);
    return static_cast<uint8_t>(bands[idx0] * (1.0f - frac) + bands[idx1] * frac);
}

static uint16_t lerp565(uint16_t c1, uint16_t c2, uint8_t t255) {
    uint16_t r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
    uint16_t r2 = (c2 >> 11) & 0x1F, g2 = (c2 >> 5) & 0x3F, b2 = c2 & 0x1F;
    uint16_t r = r1 + ((static_cast<int32_t>(r2) - static_cast<int32_t>(r1)) * t255) / 255;
    uint16_t g = g1 + ((static_cast<int32_t>(g2) - static_cast<int32_t>(g1)) * t255) / 255;
    uint16_t b = b1 + ((static_cast<int32_t>(b2) - static_cast<int32_t>(b1)) * t255) / 255;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

// 16 glifos digitais 4x6 estilo Matrix (katakana / binario / hex)
static const uint8_t MATRIX_GLYPHS[16][6] = {
    {0xF, 0x2, 0x4, 0xF, 0x4, 0x8},
    {0xA, 0xF, 0x2, 0x6, 0xA, 0x2},
    {0x6, 0x9, 0xB, 0xD, 0x9, 0x6},
    {0x4, 0xC, 0x4, 0x4, 0x4, 0xE},
    {0xE, 0x2, 0xF, 0x4, 0x4, 0x8},
    {0x9, 0xF, 0x1, 0x7, 0x2, 0xC},
    {0xF, 0x9, 0x9, 0xF, 0x2, 0x4},
    {0x7, 0x1, 0xF, 0x4, 0xA, 0x1},
    {0xA, 0xA, 0xF, 0x2, 0xE, 0x2},
    {0xF, 0x4, 0x4, 0xE, 0x4, 0x7},
    {0x2, 0x6, 0xA, 0xF, 0x2, 0x2},
    {0xE, 0x8, 0xE, 0x2, 0xA, 0xE},
    {0x9, 0x6, 0x6, 0x9, 0x9, 0x6},
    {0xF, 0x1, 0x2, 0x4, 0x8, 0xF},
    {0x6, 0x4, 0xF, 0x4, 0x6, 0x9},
    {0xB, 0xD, 0x2, 0xB, 0xD, 0x2}
};

static void drawMatrixGlyph(TFT_eSPI& dst, int16_t gx, int16_t gy, int16_t minY, int16_t maxY, uint8_t gidx, uint16_t col) {
    const uint8_t* g = MATRIX_GLYPHS[gidx & 0x0F];
    for (uint8_t ry = 0; ry < 6; ++ry) {
        int16_t py = gy + ry;
        if (py < minY || py >= maxY) continue;
        uint8_t row = g[ry];
        for (uint8_t rx = 0; rx < 4; ++rx) {
            if ((row >> (3 - rx)) & 1) {
                dst.drawPixel(gx + rx, py, col);
            }
        }
    }
}

static void formatMmSs(uint16_t sec, char* out, size_t len) {
    snprintf(out, len, "%02u:%02u", sec / 60, sec % 60);
}

void DisplayManager::begin() {
    // TFT 2.4" ST7789
    tft_.init();
    tft_.setRotation(TFT_ROTATION);
    tft_.fillScreen(COL_BG);
    visSpr_.setColorDepth(16);
    visSprReady_ = (visSpr_.createSprite(320, 144) != nullptr);
    if (!visSprReady_) {
        visSpr_.setColorDepth(8);
        visSprReady_ = (visSpr_.createSprite(320, 144) != nullptr);
    }
    footerSprReady_ = (footerSpr_.createSprite(320, 28) != nullptr);

    // OLED 0.96" SSD1306 (scan inicial em 100 kHz, depois sobe para 400 kHz)
    Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
    Wire.setClock(100000);
    delay(50);

    // Scanner I2C rapido + autodetecao de 0x3C / 0x3D
    uint8_t detectedAddr = OLED_I2C_ADDR;
    bool foundAny = false;
    Serial.print(F("{\"t\":\"diag\",\"i2c\":["));
    for (uint8_t addr = 0x08; addr < 0x78; ++addr) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            if (foundAny) Serial.print(',');
            Serial.printf("\"0x%02X\"", addr);
            foundAny = true;
            if (addr == 0x3C || addr == 0x3D) {
                detectedAddr = addr;
            }
        }
    }
    oledReady_ = foundAny && oled_.begin(SSD1306_SWITCHCAPVCC, detectedAddr);
    if (oledReady_) {
        Wire.setClock(400000);
    }
    Serial.printf("],\"oled_addr\":\"0x%02X\",\"oled_ok\":%s}\n", detectedAddr, oledReady_ ? "true" : "false");

    if (oledReady_) {
        oled_.setRotation(OLED_ROTATION);
        oled_.clearDisplay();
        oled_.setTextColor(SSD1306_WHITE);
        oled_.setTextSize(1);
        oled_.setCursor(16, 26);
        oled_.println(F("ESP32 Desk Ctrl"));
        oled_.display();
    }
}

void DisplayManager::drawHeader(const AppState& state, const GameHub& hub) {
    tft_.fillRect(0, 0, 320, 30, COL_HEADER);
    tft_.drawFastHLine(0, 30, 320, COL_BORDER);

    char p5Title[24] = "P5: ARCADE";
    const char* pageTitle = "P1: SOM & VISUAL";
    uint16_t pageCol = COL_CYAN;
    if (state.currentPage == 2) {
        pageTitle = "P2: DIA A DIA";
        pageCol = COL_BLUE;
    } else if (state.currentPage == 3) {
        pageTitle = "P3: ASSISTENTE IA";
        pageCol = COL_PURPLE;
    } else if (state.currentPage == 4) {
        pageTitle = "P4: POMODORO";
        pageCol = COL_GREEN;
    } else if (state.currentPage == 5) {
        if (state.p5GameActive) {
            snprintf(p5Title, sizeof(p5Title), "P5: %s", GameHub::meta(state.p5SelectedGame).shortName);
            pageCol = GameHub::meta(state.p5SelectedGame).accent;
        } else {
            pageCol = COL_AMBER;
        }
        pageTitle = p5Title;
    }

    // Indicador de conexao PC
    tft_.fillCircle(12, 15, 5, state.pcConnected ? COL_GREEN : COL_RED);

    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(TFT_WHITE, COL_HEADER);
    tft_.drawString(pageTitle, 24, 15, 2);

    // Pilulas de pagina P1..P5 a direita
    for (uint8_t p = 1; p <= NUM_PAGES; ++p) {
        int16_t x = 201 + (p - 1) * 23;
        bool active = (p == state.currentPage);
        uint16_t bg = active ? pageCol : COL_CARD;
        tft_.fillRoundRect(x, 5, 21, 20, 4, bg);
        char lbl[4];
        snprintf(lbl, sizeof(lbl), "P%u", p);
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(active ? TFT_BLACK : COL_MUTED, bg);
        tft_.drawString(lbl, x + 11, 15, 2);
    }
}

void DisplayManager::drawFooter(const AppState& state, const GameHub& hub) {
    uint32_t now = millis();
    TFT_eSPI& dst = footerSprReady_ ? static_cast<TFT_eSPI&>(footerSpr_) : tft_;
    int16_t y = footerSprReady_ ? 0 : 212;

    dst.fillRect(0, y, 320, 28, COL_HEADER);
    dst.drawFastHLine(0, y, 320, COL_BORDER);

    // Prioridade 1: Ditado Handy ativo
    if (state.pttActive) {
        dst.fillRect(0, y, 320, 28, COL_CYAN);
        dst.setTextDatum(MC_DATUM);
        dst.setTextColor(TFT_BLACK, COL_CYAN);
        dst.drawString("OUVINDO (HANDY PTT)...", 160, y + 14, 2);
    } else if (now < state.volOverlayUntilMs) {
        // Prioridade 2: Barra de Volume recente
        dst.setTextDatum(ML_DATUM);
        dst.setTextColor(TFT_WHITE, COL_HEADER);
        char vbuf[16];
        if (state.audioMuted) {
            snprintf(vbuf, sizeof(vbuf), "VOL: MUTE");
        } else {
            snprintf(vbuf, sizeof(vbuf), "VOL: %u%%", state.volume);
        }
        dst.drawString(vbuf, 10, y + 14, 2);

        int16_t barX = 94, barY = y + 6, barW = 218, barH = 16;
        dst.fillRoundRect(barX, barY, barW, barH, 3, TFT_BLACK);
        dst.drawRoundRect(barX, barY, barW, barH, 3, COL_BORDER);

        const uint8_t totalSegs = 24;
        uint8_t activeSegs = (state.volume == 0) ? 0 : min<uint8_t>(totalSegs, max<uint8_t>(1, (state.volume * totalSegs + 99) / 100));
        for (uint8_t s = 0; s < totalSegs; ++s) {
            int16_t sx = barX + 2 + s * 9;
            uint16_t segCol = 0x18E3;
            if (s < activeSegs) {
                if (state.audioMuted) {
                    segCol = rgb565(180, 20, 20);
                } else if (s < 14) {
                    segCol = rgb565(0, static_cast<uint8_t>(110 + s * 10), 255);
                } else if (s < 19) {
                    segCol = rgb565(40, 245, 90);
                } else if (s < 22) {
                    segCol = rgb565(255, 195, 20);
                } else {
                    segCol = rgb565(255, 45, 45);
                }
            }
            dst.fillRect(sx, barY + 3, 7, barH - 6, segCol);
        }
    } else if (state.aiStatus == AI_BUSY) {
        // Prioridade 3: IA ocupada
        dst.fillRect(0, y, 320, 28, COL_PURPLE);
        dst.setTextDatum(MC_DATUM);
        dst.setTextColor(TFT_WHITE, COL_PURPLE);
        dst.drawString(state.aiMsg[0] ? state.aiMsg : "IA processando...", 160, y + 14, 2);
    } else if (now < state.toastUntilMs && state.toastMsg[0]) {
        // Prioridade 4: Toast temporario
        uint16_t bg = COL_HEADER;
        uint16_t fg = TFT_WHITE;
        if (state.toastLevel == TOAST_OK)   { bg = COL_GREEN; fg = TFT_BLACK; }
        if (state.toastLevel == TOAST_WARN) { bg = COL_AMBER; fg = TFT_BLACK; }
        if (state.toastLevel == TOAST_ERR)  { bg = COL_RED;   fg = TFT_WHITE; }
        dst.fillRect(0, y, 320, 28, bg);
        dst.setTextDatum(MC_DATUM);
        dst.setTextColor(fg, bg);
        dst.drawString(state.toastMsg, 160, y + 14, 2);
    } else {
        // Padrao: dica contextual
        dst.setTextDatum(ML_DATUM);
        dst.setTextColor(COL_MUTED, COL_HEADER);
        if (state.uiMode == UI_NORMAL) {
            char info[48];
            if (state.currentPage == 1) {
                if (state.audioMuted) {
                    snprintf(info, sizeof(info), "VOL:MUTE | %s | LED:%s",
                             state.audioOutput, state.visRgbEnabled ? "ON" : "OFF");
                } else {
                    snprintf(info, sizeof(info), "VOL:%u%% | %s | LED:%s",
                             state.volume, state.audioOutput, state.visRgbEnabled ? "ON" : "OFF");
                }
            } else if (state.currentPage == 5) {
                hub.formatStatusLine(state, info, sizeof(info));
            } else {
                snprintf(info, sizeof(info), "K0: Opcoes (Longo: Pag) | %s", state.kbdLayout);
            }
            dst.drawString(info, 8, y + 14, 2);
        } else {
            dst.drawString("EC11: Navega/OK  |  K0: Voltar", 8, y + 14, 2);
        }
    }

    if (footerSprReady_) {
        footerSpr_.pushSprite(0, 212);
    }
}

void DisplayManager::drawCard(uint8_t idx, const char* title, const char* sub, uint16_t accent, bool highlight) {
    uint8_t col = idx % 3;
    uint8_t row = idx / 3;
    int16_t w = 98;
    int16_t h = 80;
    int16_t x = 8 + col * 103;
    int16_t y = 38 + row * 86;

    uint16_t bg = highlight ? accent : COL_CARD;
    uint16_t fg = highlight ? TFT_BLACK : TFT_WHITE;
    uint16_t subFg = highlight ? TFT_BLACK : COL_MUTED;

    tft_.fillRoundRect(x, y, w, h, 8, bg);
    tft_.drawRoundRect(x, y, w, h, 8, accent);
    // Faixa de cor no topo do card
    if (!highlight) {
        tft_.fillRoundRect(x + 1, y + 1, w - 2, 6, 3, accent);
    }

    // Numero do botao no canto superior esquerdo
    char num[4];
    snprintf(num, sizeof(num), "%u", idx + 1);
    tft_.setTextDatum(TL_DATUM);
    tft_.setTextColor(highlight ? TFT_BLACK : accent, bg);
    tft_.drawString(num, x + 7, y + 10, 2);

    // Titulo
    tft_.setTextDatum(MC_DATUM);
    tft_.setTextColor(fg, bg);
    tft_.drawString(title, x + w / 2, y + 40, 2);

    // Subtitulo
    tft_.setTextColor(subFg, bg);
    tft_.drawString(sub, x + w / 2, y + 62, 2);
}

void DisplayManager::drawCompactControlStrip(const char* const* titles, const char* const* subs,
                                             const uint16_t* accents, const bool* highlights) {
    tft_.fillRect(0, 175, 320, 37, COL_BG);
    tft_.drawFastHLine(0, 175, 320, COL_BORDER);

    for (uint8_t i = 0; i < 6; ++i) {
        int16_t x = 5 + i * 52;
        int16_t y = 178;
        int16_t w = 48;
        int16_t h = 30;
        bool hl = highlights && highlights[i];
        uint16_t bg = hl ? accents[i] : COL_CARD;
        uint16_t fg = hl ? TFT_BLACK : TFT_WHITE;
        uint16_t subFg = hl ? TFT_BLACK : accents[i];

        tft_.fillRoundRect(x, y, w, h, 5, bg);
        tft_.drawRoundRect(x, y, w, h, 5, accents[i]);
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(fg, bg);
        tft_.drawString(titles[i], x + w / 2, y + 9, 1);
        tft_.setTextColor(subFg, bg);
        tft_.drawString(subs[i], x + w / 2, y + 21, 1);
    }
}

void DisplayManager::drawP1Controls(const AppState& state) {
    char outSub[10];
    snprintf(outSub, sizeof(outSub), "%.6s", state.audioOutput);

    const char* titles[6] = {
        "1:MIC",
        "2:SAIDA",
        "3:PLAY",
        "4:AVANC",
        "5:VOLTA",
        "6:MODO"
    };
    const char* subs[6] = {
        state.micMuted ? "MUDO" : "Ativo",
        outSub,
        "Pause",
        "Prox >",
        "< Ant",
        VIS_STYLE_SHORT[state.visStyle]
    };
    const uint16_t accents[6] = {
        state.micMuted ? COL_RED : COL_GREEN,
        state.visRgbEnabled ? COL_CYAN : COL_MUTED,
        COL_BLUE,
        COL_RED,
        COL_RED,
        COL_MUTED
    };
    const bool highlights[6] = {
        state.micMuted,
        false, false, false, false, false
    };

    drawCompactControlStrip(titles, subs, accents, highlights);
}

void DisplayManager::renderP2WebcallFrame(const AppState& state) {
    if (state.currentPage != 2 || state.uiMode != UI_NORMAL) return;

    uint32_t now = millis();
    TFT_eSPI& dst = visSprReady_ ? static_cast<TFT_eSPI&>(visSpr_) : tft_;
    int16_t oy = visSprReady_ ? 0 : 31;

    if (visSprReady_) {
        visSpr_.fillSprite(COL_BG);
    } else {
        tft_.fillRect(0, oy, 320, 144, COL_BG);
    }

    uint16_t frameCol = state.pttActive ? COL_CYAN : (state.micMuted ? COL_RED : COL_GREEN);

    // Janela principal de webcall (a esquerda)
    dst.fillRoundRect(8, oy + 6, 206, 132, 7, 0x10A3);
    dst.drawRoundRect(8, oy + 6, 206, 132, 7, frameCol);

    // Barra superior da chamada
    bool dotOn = ((now / 450) % 2) == 0;
    dst.fillCircle(20, oy + 17, 4, dotOn ? frameCol : COL_CARD);
    dst.setTextDatum(ML_DATUM);
    dst.setTextColor(TFT_WHITE, 0x10A3);
    dst.drawString(state.pttActive ? "HANDY PTT" : "WEBCALL", 30, oy + 17, 1);

    dst.setTextDatum(MR_DATUM);
    dst.setTextColor(COL_CYAN, 0x10A3);
    dst.drawString(MEETING_APP_LABELS[state.meetingAppIdx], 204, oy + 17, 1);
    dst.drawFastHLine(14, oy + 26, 194, COL_BORDER);

    // Avatar animado do participante no centro + ondas sonoras
    const int16_t cx = 111;
    const int16_t cy = oy + 72;
    if (!state.micMuted) {
        uint8_t phase = static_cast<uint8_t>((now / 120) % 16);
        int16_t r1 = 23 + (phase % 8);
        int16_t r2 = 23 + ((phase + 4) % 8);
        dst.drawCircle(cx, cy, r1, state.pttActive ? COL_CYAN : 0x0595);
        dst.drawCircle(cx, cy, r2, state.pttActive ? COL_BLUE : 0x03D0);
    } else {
        dst.drawCircle(cx, cy, 24, 0x4000);
    }

    // Silhueta participante + headset
    dst.fillCircle(cx, cy - 8, 12, frameCol);
    dst.fillRoundRect(cx - 21, cy + 7, 42, 18, 9, frameCol);
    dst.drawArc(cx, cy - 8, 15, 13, 105, 255, TFT_WHITE, 0x10A3, false);
    dst.fillRoundRect(cx - 17, cy - 11, 5, 10, 2, TFT_WHITE);
    dst.fillRoundRect(cx + 13, cy - 11, 5, 10, 2, TFT_WHITE);

    if (state.micMuted) {
        // Indicador claro de mic mutado
        dst.fillRoundRect(58, oy + 112, 106, 18, 4, COL_RED);
        dst.setTextDatum(MC_DATUM);
        dst.setTextColor(TFT_WHITE, COL_RED);
        dst.drawString("MIC MUTADO", 111, oy + 121, 1);
    } else {
        // Equalizador de voz animado no canto inferior esquerdo da chamada
        for (uint8_t b = 0; b < 7; ++b) {
            float wave = 0.5f + 0.5f * sinf(now * 0.011f + b * 0.85f);
            int16_t bh = 4 + static_cast<int16_t>(wave * (state.pttActive ? 16.0f : 12.0f));
            int16_t bx = 18 + b * 6;
            dst.fillRect(bx, oy + 128 - bh, 4, bh, state.pttActive ? COL_CYAN : COL_GREEN);
        }

        // Mini-janela PiP de camera no canto inferior direito
        dst.fillRoundRect(166, oy + 96, 40, 34, 4, COL_CARD);
        dst.drawRoundRect(166, oy + 96, 40, 34, 4, COL_BORDER);
        dst.fillCircle(186, oy + 109, 5, COL_BLUE);
        dst.fillRoundRect(177, oy + 116, 18, 10, 4, COL_BLUE);
        dst.fillCircle(200, oy + 102, 2, dotOn ? COL_GREEN : COL_CARD);
    }

    // Coluna direita: 3 mini-cards de status rapido
    char outSub[12];
    snprintf(outSub, sizeof(outSub), "%.8s", state.audioOutput);

    dst.fillRoundRect(220, oy + 6, 92, 40, 6, COL_CARD);
    dst.drawRoundRect(220, oy + 6, 92, 40, 6, COL_BLUE);
    dst.setTextDatum(MC_DATUM);
    dst.setTextColor(COL_MUTED, COL_CARD);
    dst.drawString("REUNIAO", 266, oy + 17, 1);
    dst.setTextColor(TFT_WHITE, COL_CARD);
    dst.drawString(MEETING_APP_LABELS[state.meetingAppIdx], 266, oy + 32, 2);

    uint16_t micCol = state.micMuted ? COL_RED : COL_GREEN;
    dst.fillRoundRect(220, oy + 52, 92, 40, 6, COL_CARD);
    dst.drawRoundRect(220, oy + 52, 92, 40, 6, micCol);
    dst.setTextColor(COL_MUTED, COL_CARD);
    dst.drawString("MICROFONE", 266, oy + 63, 1);
    dst.setTextColor(micCol, COL_CARD);
    dst.drawString(state.micMuted ? "MUTADO" : "ATIVO", 266, oy + 78, 2);

    dst.fillRoundRect(220, oy + 98, 92, 40, 6, COL_CARD);
    dst.drawRoundRect(220, oy + 98, 92, 40, 6, COL_CYAN);
    dst.setTextColor(COL_MUTED, COL_CARD);
    dst.drawString(state.kbdLayout, 266, oy + 109, 1);
    dst.setTextColor(TFT_WHITE, COL_CARD);
    dst.drawString(outSub, 266, oy + 124, 1);

    if (visSprReady_) {
        visSpr_.pushSprite(0, 31);
    }
}

void DisplayManager::drawP2Controls(const AppState& state) {
    char outSub[10];
    snprintf(outSub, sizeof(outSub), "%.6s", state.audioOutput);

    const char* titles[6] = {
        "1:HANDY",
        "2:HAND",
        "3:MIC",
        "4:SAIDA",
        "5:PRINT",
        "6:CAM"
    };
    const char* subs[6] = {
        state.pttActive ? "PTT!" : "Voz",
        MEETING_APP_LABELS[state.meetingAppIdx],
        state.micMuted ? "MUDO" : "Ativo",
        outSub,
        "L:Clip",
        "L:Trava"
    };
    const uint16_t accents[6] = {
        COL_BLUE,
        COL_RED,
        state.micMuted ? COL_RED : COL_GREEN,
        COL_BLUE,
        COL_RED,
        COL_MUTED
    };
    const bool highlights[6] = {
        state.pttActive,
        false,
        state.micMuted,
        false, false, false
    };

    drawCompactControlStrip(titles, subs, accents, highlights);
}

static void drawWrappedText(TFT_eSPI& tft, int16_t x, int16_t y, int16_t maxW,
                            uint8_t maxLines, int16_t lineH, const char* text,
                            uint8_t font, uint16_t fg, uint16_t bg) {
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(fg, bg);

    char lineBuf[80] = "";
    uint8_t lineIdx = 0;
    const char* p = text;

    while (*p && lineIdx < maxLines) {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0') break;
        if (*p == '\n' || *p == '\r') {
            if (lineBuf[0] != '\0') {
                tft.drawString(lineBuf, x, y + lineIdx * lineH, font);
                lineBuf[0] = '\0';
                lineIdx++;
            }
            p++;
            continue;
        }

        // Extrai proxima palavra
        char word[48];
        uint8_t wlen = 0;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && wlen < sizeof(word) - 1) {
            word[wlen++] = *p++;
        }
        word[wlen] = '\0';

        char cand[80];
        if (lineBuf[0] == '\0') {
            strlcpy(cand, word, sizeof(cand));
        } else {
            snprintf(cand, sizeof(cand), "%s %s", lineBuf, word);
        }

        if (tft.textWidth(cand, font) <= maxW) {
            strlcpy(lineBuf, cand, sizeof(lineBuf));
        } else {
            if (lineBuf[0] != '\0') {
                if (lineIdx == maxLines - 1) {
                    size_t l = strlen(lineBuf);
                    if (l + 3 < sizeof(lineBuf)) strlcat(lineBuf, "...", sizeof(lineBuf));
                    tft.drawString(lineBuf, x, y + lineIdx * lineH, font);
                    return;
                }
                tft.drawString(lineBuf, x, y + lineIdx * lineH, font);
                lineIdx++;
                strlcpy(lineBuf, word, sizeof(lineBuf));
            } else {
                // Palavra unica maior que a linha: corta com seguranca
                while (wlen > 3 && tft.textWidth(word, font) > maxW) {
                    word[--wlen] = '\0';
                }
                tft.drawString(word, x, y + lineIdx * lineH, font);
                lineIdx++;
            }
        }
    }

    if (lineBuf[0] != '\0' && lineIdx < maxLines) {
        if (*p != '\0') {
            size_t l = strlen(lineBuf);
            if (l + 3 < sizeof(lineBuf)) strlcat(lineBuf, "...", sizeof(lineBuf));
        }
        tft.drawString(lineBuf, x, y + lineIdx * lineH, font);
    }
}

struct P3LineSpan {
    uint16_t start;
    uint16_t end;
};

static uint8_t computeP3Lines(TFT_eSPI& tft, const char* text, int16_t maxW, P3LineSpan* outLines, uint8_t maxLines) {
    if (!text || text[0] == '\0' || maxLines == 0) return 0;
    size_t len = strlen(text);
    uint8_t numLines = 0;
    size_t pos = 0;

    while (pos < len && numLines < maxLines) {
        size_t lineStart = pos;
        size_t lineEnd = pos;
        bool hasSpace = false;
        size_t lastSpace = pos;
        char lineBuf[96];
        size_t bufLen = 0;

        for (size_t cur = pos; cur < len; ++cur) {
            char ch = text[cur];
            if (ch == '\r' || ch == '\n') {
                lineEnd = cur;
                pos = cur + 1;
                if (ch == '\r' && pos < len && text[pos] == '\n') {
                    pos++;
                }
                break;
            }
            if (ch == ' ' || ch == '\t') {
                hasSpace = true;
                lastSpace = cur;
            }

            if (bufLen + 1 < sizeof(lineBuf)) {
                lineBuf[bufLen++] = (ch == '\t') ? ' ' : ch;
                lineBuf[bufLen] = '\0';
            }

            if (tft.textWidth(lineBuf, 2) > maxW) {
                if (cur == lineStart) {
                    lineEnd = cur + 1;
                    pos = lineEnd;
                } else if (hasSpace && lastSpace >= lineStart) {
                    lineEnd = lastSpace + 1;
                    pos = lineEnd;
                } else {
                    lineEnd = cur;
                    pos = cur;
                }
                break;
            }
            lineEnd = cur + 1;
            pos = cur + 1;
        }

        outLines[numLines++] = {static_cast<uint16_t>(lineStart), static_cast<uint16_t>(lineEnd)};
    }
    return numLines;
}

void DisplayManager::drawP3TextView(const AppState& state, bool cardAlreadyDrawn) {
    bool hasText = (state.p3Text[0] != '\0');
    bool cursorMode = (state.uiMode == UI_P3_TEXT_CURSOR);
    bool selectMode = (state.uiMode == UI_P3_TEXT_SELECT);
    bool interactiveText = hasText && !state.pttActive && state.aiStatus != AI_BUSY;

    uint16_t borderCol = state.pttActive
        ? COL_CYAN
        : (state.aiStatus == AI_BUSY
            ? COL_AMBER
            : (state.aiStatus == AI_ERROR
                ? COL_RED
                : (cursorMode
                    ? COL_AMBER
                    : (selectMode
                        ? COL_CYAN
                        : (state.p3HasSelection
                            ? COL_GREEN
                            : (state.p3TextSource == P3_SRC_DICT ? COL_BLUE : COL_PURPLE))))));

    if (!cardAlreadyDrawn) {
        tft_.fillRect(0, 31, 320, 144, COL_BG);
        tft_.fillRoundRect(8, 36, 304, 134, 7, COL_CARD);
    } else {
        tft_.fillRect(12, 39, 296, 16, COL_CARD);
        tft_.fillRect(12, 58, 296, 108, COL_CARD);
    }
    tft_.drawRoundRect(8, 36, 304, 134, 7, borderCol);

    // Barra superior do visualizador de texto
    const char* badge = "TEXTO / IA";
    uint16_t badgeCol = COL_MUTED;
    if (state.pttActive) {
        badge = "OUVINDO DITADO...";
        badgeCol = COL_CYAN;
    } else if (state.aiStatus == AI_BUSY) {
        badge = "IA PROCESSANDO...";
        badgeCol = COL_AMBER;
    } else if (cursorMode) {
        badge = "CURSOR TEXTO";
        badgeCol = COL_AMBER;
    } else if (selectMode) {
        badge = "SELECIONANDO";
        badgeCol = COL_CYAN;
    } else if (state.p3HasSelection && interactiveText) {
        badge = "TRECHO SELEC.";
        badgeCol = COL_GREEN;
    } else if (state.p3TextSource == P3_SRC_DICT) {
        badge = "DITADO HANDY";
        badgeCol = COL_CYAN;
    } else if (state.p3TextSource == P3_SRC_AI) {
        badge = "RESPOSTA IA";
        badgeCol = COL_PURPLE;
    }

    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(badgeCol, COL_CARD);
    tft_.drawString(badge, 16, 47, 1);

    tft_.setTextDatum(MR_DATUM);
    char rightHint[44] = "";
    uint16_t rightCol = COL_MUTED;
    if (interactiveText && cursorMode) {
        size_t totalLen = strlen(state.p3Text);
        snprintf(rightHint, sizeof(rightHint), "K0:Sel | Knob:Sair (%u/%u)",
                 static_cast<unsigned>(state.p3Cursor + 1),
                 static_cast<unsigned>(totalLen));
        rightCol = COL_AMBER;
    } else if (interactiveText && selectMode) {
        uint16_t selLen = (state.p3SelEnd >= state.p3SelStart) ? (state.p3SelEnd - state.p3SelStart + 1) : 0;
        snprintf(rightHint, sizeof(rightHint), "%u ch | K0:OK | Knob:Sair", static_cast<unsigned>(selLen));
        rightCol = COL_CYAN;
    } else if (interactiveText && state.p3HasSelection) {
        uint16_t selLen = (state.p3SelEnd >= state.p3SelStart) ? (state.p3SelEnd - state.p3SelStart + 1) : 0;
        snprintf(rightHint, sizeof(rightHint), "B6:Colar(%uc) | Knob:Limpa", static_cast<unsigned>(selLen));
        rightCol = COL_GREEN;
    } else if (interactiveText) {
        strlcpy(rightHint, "Knob:Cursor | B6:Colar", sizeof(rightHint));
        rightCol = COL_GREEN;
    } else {
        snprintf(rightHint, sizeof(rightHint), "%s | %s",
                 AI_MODEL_LABELS[state.aiModelIdx],
                 TRANS_DIR_LABELS[state.transDirIdx]);
        rightCol = COL_MUTED;
    }
    tft_.setTextColor(rightCol, COL_CARD);
    tft_.drawString(rightHint, 304, 47, 1);

    tft_.drawFastHLine(14, 56, 292, COL_BORDER);

    if (state.pttActive) {
        drawWrappedText(tft_, 16, 66, 288, 5, 19,
                        "Fale no microfone com B1 pressionado. Ao soltar, o texto ditado aparece aqui para colar com B6.",
                        2, COL_CYAN, COL_CARD);
        return;
    }
    if (state.aiStatus == AI_BUSY) {
        drawWrappedText(tft_, 16, 66, 288, 5, 19,
                        state.aiMsg[0] ? state.aiMsg : "Consultando IA, aguarde...",
                        2, COL_AMBER, COL_CARD);
        return;
    }
    if (!hasText) {
        p3ScrollLine_ = 0;
        drawWrappedText(tft_, 16, 66, 288, 5, 19,
                        "Segure B1 para ditar ou use B2/B3/B4 com texto selecionado. Clique em B6 para colar.",
                        2, COL_MUTED, COL_CARD);
        return;
    }

    // Quebra o texto preservando indices exatos para cursor e selecao
    static constexpr uint8_t MAX_P3_LINES = 20;
    static constexpr uint8_t VIS_P3_LINES = 5;
    P3LineSpan lines[MAX_P3_LINES];
    uint8_t numLines = computeP3Lines(tft_, state.p3Text, 288, lines, MAX_P3_LINES);
    if (numLines == 0) return;

    size_t totalLen = strlen(state.p3Text);
    uint16_t curIdx = (state.p3Cursor < totalLen) ? state.p3Cursor : 0;

    if (cursorMode || selectMode || state.p3HasSelection) {
        uint16_t focusIdx = (cursorMode || selectMode) ? curIdx : state.p3SelStart;
        uint8_t focusLine = 0;
        for (uint8_t l = 0; l < numLines; ++l) {
            if (focusIdx >= lines[l].start && focusIdx < lines[l].end) {
                focusLine = l;
                break;
            }
            if (focusIdx >= lines[l].end) {
                focusLine = l;
            }
        }
        if (focusLine < p3ScrollLine_) {
            p3ScrollLine_ = focusLine;
        } else if (focusLine >= p3ScrollLine_ + VIS_P3_LINES) {
            p3ScrollLine_ = focusLine - VIS_P3_LINES + 1;
        }
    } else {
        p3ScrollLine_ = 0;
    }

    if (numLines <= VIS_P3_LINES) {
        p3ScrollLine_ = 0;
    } else if (p3ScrollLine_ > numLines - VIS_P3_LINES) {
        p3ScrollLine_ = numLines - VIS_P3_LINES;
    }

    bool showCursor = (cursorMode || selectMode);
    bool showSel = (selectMode || state.p3HasSelection);
    uint16_t selBg = selectMode ? COL_CYAN : COL_GREEN;

    tft_.setTextDatum(TL_DATUM);
    for (uint8_t v = 0; v < VIS_P3_LINES; ++v) {
        uint8_t li = p3ScrollLine_ + v;
        if (li >= numLines) break;

        int16_t cx = 16;
        int16_t cy = 62 + static_cast<int16_t>(v) * 19;

        for (uint16_t idx = lines[li].start; idx < lines[li].end; ++idx) {
            char ch = state.p3Text[idx];
            if (ch == '\r' || ch == '\n') continue;
            char chStr[2] = {(ch == '\t') ? ' ' : ch, '\0'};
            int16_t cw = tft_.textWidth(chStr, 2);
            if (cw < 3) cw = 3;

            bool isSel = showSel && (idx >= state.p3SelStart && idx <= state.p3SelEnd);
            bool isCur = showCursor && (idx == curIdx);

            uint16_t bg = COL_CARD;
            uint16_t fg = TFT_WHITE;
            if (isCur && cursorMode) {
                bg = COL_AMBER;
                fg = TFT_BLACK;
            } else if (isSel) {
                bg = selBg;
                fg = TFT_BLACK;
            } else if (isCur && selectMode) {
                bg = COL_AMBER;
                fg = TFT_BLACK;
            }

            if (bg != COL_CARD) {
                tft_.fillRect(cx, cy, cw, 16, bg);
            }
            tft_.setTextColor(fg, bg);
            tft_.drawString(chStr, cx, cy, 2);

            if (isCur) {
                tft_.fillRect(cx, cy + 16, max<int16_t>(cw, 5), 2, COL_AMBER);
            }

            cx += cw;
            if (cx >= 304) break;
        }
    }

    // Indicador discreto de rolagem se o texto passar de 5 linhas
    if (numLines > VIS_P3_LINES) {
        int16_t trackX = 307;
        int16_t trackY = 62;
        int16_t trackH = 98;
        int16_t thumbH = max<int16_t>(14, (trackH * VIS_P3_LINES) / numLines);
        int16_t maxTop = trackH - thumbH;
        int16_t thumbY = trackY + (maxTop * p3ScrollLine_) / (numLines - VIS_P3_LINES);
        tft_.fillRect(trackX, trackY, 2, trackH, COL_BORDER);
        tft_.fillRect(trackX, thumbY, 2, thumbH, borderCol);
    }
}

void DisplayManager::drawP3Controls(const AppState& state) {
    bool hasText = (state.p3Text[0] != '\0');

    const char* titles[6] = {
        "1:HANDY",
        "2:REVIS",
        "3:TRADZ",
        "4:EXPLC",
        "5:PRMPT",
        "6:COLAR"
    };
    const char* subs[6] = {
        state.pttActive ? "PTT!" : "Voz",
        (state.aiModelIdx == 0) ? "DeepSk" : "Claude",
        TRANS_DIR_LABELS[state.transDirIdx],
        "Resum",
        "EC11",
        state.p3HasSelection ? "Trecho" : (hasText ? "L:Win+V" : "Vazio")
    };
    const uint16_t accents[6] = {
        COL_BLUE,
        COL_RED,
        COL_MUTED,
        COL_BLUE,
        COL_RED,
        hasText ? COL_GREEN : COL_MUTED
    };
    const bool highlights[6] = {
        state.pttActive,
        false, false, false, false,
        state.p3HasSelection
    };

    drawCompactControlStrip(titles, subs, accents, highlights);
}

void DisplayManager::renderVisualizerFrame(const AppState& state) {
    if (state.currentPage != 1 || state.uiMode != UI_NORMAL) return;

    // Atualiza agulhas VU, Matrix, Warp e ECG em segundo plano
    float tgtL = 0.0f;
    for (uint8_t b = 0; b < 5; ++b) tgtL += state.visSmooth[b];
    tgtL /= (5.0f * 255.0f);
    float tgtR = 0.0f;
    for (uint8_t b = 6; b < NUM_VIS_BANDS; ++b) tgtR += state.visSmooth[b];
    tgtR /= (10.0f * 255.0f);
    vuLeft_  = (tgtL > vuLeft_)  ? (vuLeft_ * 0.45f + tgtL * 0.55f)  : (vuLeft_ * 0.88f);
    vuRight_ = (tgtR > vuRight_) ? (vuRight_ * 0.45f + tgtR * 0.55f) : (vuRight_ * 0.88f);

    if (!matrixInit_) {
        for (uint8_t c = 0; c < MATRIX_COLS; ++c) {
            matrixHead_[c] = static_cast<uint8_t>((c * 5 + 3) % 15);
        }
        matrixInit_ = true;
    }
    uint32_t tickStep = state.visPhase / 7;
    for (uint8_t c = 0; c < MATRIX_COLS; ++c) {
        uint8_t bv = sampleBandInterp(state.visSmooth, c, MATRIX_COLS);
        uint8_t div = (bv > 175) ? 1 : ((bv > 80) ? 2 : 4);
        if (((tickStep + c) % div) == 0) {
            matrixHead_[c] = (matrixHead_[c] + 1) % 15;
        }
    }

    if (state.lastBeatMs != prevEcgBeatMs_ && !state.audioMuted) {
        prevEcgBeatMs_ = state.lastBeatMs;
        ecgSpikePhase_ = 8;
    }
    int16_t ecgSample = 0;
    if (!state.audioMuted && state.visSmoothRms >= 10) {
        if (ecgSpikePhase_ > 0) {
            static const int8_t ECG_WAVE[8] = {8, -24, 52, -32, 16, 4, -8, 0};
            uint8_t idx = 8 - ecgSpikePhase_;
            int16_t scale = 65 + (state.visSmoothRms * 35) / 255;
            ecgSample = (ECG_WAVE[idx] * scale) / 100;
            ecgSpikePhase_--;
        } else {
            uint16_t midE = (static_cast<uint16_t>(state.visSmooth[4]) + state.visSmooth[6] + state.visSmooth[8]) / 3;
            ecgSample = static_cast<int16_t>(sinf(state.visPhase * 0.14f) * (2.0f + (midE * 14.0f) / 255.0f));
        }
    }
    ecgHist_[ecgHead_] = static_cast<int8_t>(constrain(ecgSample, -52, 52));
    ecgHead_ = (ecgHead_ + 1) % ECG_POINTS;

    bool beatHot = (millis() - state.lastBeatMs) < 180;
    warpProgress_ += 2 + (state.visSmoothRms * 5) / 255 + (beatHot ? 4 : 0);

    TFT_eSPI& dst = visSprReady_ ? static_cast<TFT_eSPI&>(visSpr_) : tft_;
    int16_t oy = visSprReady_ ? 0 : 31;

    // Fundo preto puro sem grade ou borda para destacar as cores Cyberpunk
    if (visSprReady_) {
        visSpr_.fillSprite(TFT_BLACK);
    } else {
        tft_.fillRect(0, oy, 320, 144, TFT_BLACK);
    }

    // Micro-HUD discreto no topo
    dst.setTextDatum(ML_DATUM);
    dst.setTextColor(rgb565(0, 255, 255), TFT_BLACK);
    dst.drawString(VIS_STYLE_LABELS[state.visStyle], 8, oy + 6, 1);
    dst.setTextColor(0x8410, TFT_BLACK);
    dst.drawString(state.audioOutput, 82, oy + 6, 1);

    dst.setTextDatum(MR_DATUM);
    if (state.audioMuted) {
        dst.setTextColor(COL_RED, TFT_BLACK);
        dst.drawString("AUDIO MUTE", 312, oy + 6, 1);
    } else {
        dst.setTextColor(beatHot ? rgb565(255, 235, 40) : 0x630C, TFT_BLACK);
        dst.drawString(VIS_GAIN_LABELS[state.visGainIdx], 298, oy + 6, 1);
        dst.fillCircle(309, oy + 6, 3, beatHot ? rgb565(255, 0, 175) : (state.visSmoothRms >= 10 ? rgb565(0, 255, 130) : 0x2104));
    }

    static const uint8_t REFL_FADE[4] = {96, 60, 36, 18};

    if (state.visStyle == VIS_LED_BLUE) {
        // 1. Cyber Neon: 16 colunas Ciano Eletrico -> Hot Pink + Peak Amarelo Cyber
        static const uint16_t CYBER_LUT[16] = {
            rgb565(0, 150, 255), rgb565(0, 175, 255), rgb565(0, 200, 255), rgb565(0, 225, 255),
            rgb565(0, 245, 255), rgb565(0, 255, 255), rgb565(30, 255, 255), rgb565(75, 240, 255),
            rgb565(135, 180, 255), rgb565(180, 110, 255), rgb565(215, 70, 245), rgb565(240, 45, 225),
            rgb565(255, 25, 200), rgb565(255, 15, 180), rgb565(255, 10, 160), rgb565(255, 30, 195)
        };
        const int16_t floorY = oy + 114;
        const int16_t brickH = 4;
        const int16_t stepY = 6;
        const uint8_t maxBricks = 16;

        for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
            int16_t x = 10 + i * 19;
            int16_t w = 15;
            uint8_t active = static_cast<uint8_t>((static_cast<uint16_t>(state.visSmooth[i]) * maxBricks + 12) / 255);
            if (active == 0 && state.visSmooth[i] >= 3) active = 1;

            for (uint8_t b = 0; b < active; ++b) {
                int16_t by = floorY - (b + 1) * stepY + 2;
                dst.fillRect(x, by, w, brickH, CYBER_LUT[b]);
            }

            uint8_t pkBricks = static_cast<uint8_t>((static_cast<uint16_t>(state.visPeak[i]) * maxBricks + 12) / 255);
            if (pkBricks > 0) {
                int16_t py = floorY - pkBricks * stepY - 1;
                dst.fillRect(x, py, w, 2, rgb565(255, 235, 40));
            }

            uint8_t reflCnt = min<uint8_t>(4, active);
            for (uint8_t r = 0; r < reflCnt; ++r) {
                int16_t ry = floorY + 3 + r * stepY;
                dst.fillRect(x, ry, w, brickH, scale565(CYBER_LUT[r], REFL_FADE[r]));
            }
        }
    } else if (state.visStyle == VIS_LED_FIRE) {
        // 2. Plasma Neon: 24 colunas Hot Crimson -> Laranja -> Amarelo -> Acid Lime + Peak Ciano
        static const uint16_t PLASMA_LUT[14] = {
            rgb565(255, 0, 85),   rgb565(255, 30, 50),  rgb565(255, 65, 20),  rgb565(255, 100, 0),
            rgb565(255, 135, 0),  rgb565(255, 170, 0),  rgb565(255, 200, 10), rgb565(255, 225, 20),
            rgb565(255, 240, 35), rgb565(225, 250, 40), rgb565(175, 255, 45), rgb565(120, 255, 50),
            rgb565(75, 255, 55),  rgb565(57, 255, 65)
        };
        const uint8_t cols = 24;
        const int16_t floorY = oy + 114;
        const int16_t brickH = 5;
        const int16_t stepY = 7;
        const uint8_t maxBricks = 14;

        for (uint8_t i = 0; i < cols; ++i) {
            int16_t x = 17 + i * 12;
            int16_t w = 9;
            uint8_t val = sampleBandInterp(state.visSmooth, i, cols);
            uint8_t pkVal = sampleBandInterp(state.visPeak, i, cols);
            uint8_t active = static_cast<uint8_t>((static_cast<uint16_t>(val) * maxBricks + 10) / 255);
            if (active == 0 && val >= 3) active = 1;

            for (uint8_t b = 0; b < active; ++b) {
                int16_t by = floorY - (b + 1) * stepY + 2;
                dst.fillRect(x, by, w, brickH, PLASMA_LUT[b]);
            }

            uint8_t pkBricks = static_cast<uint8_t>((static_cast<uint16_t>(pkVal) * maxBricks + 10) / 255);
            if (pkBricks > 0) {
                int16_t py = floorY - pkBricks * stepY - 1;
                dst.fillRect(x, py, w, 2, rgb565(0, 255, 255));
            }

            uint8_t reflCnt = min<uint8_t>(4, active);
            for (uint8_t r = 0; r < reflCnt; ++r) {
                int16_t ry = floorY + 3 + r * stepY;
                dst.fillRect(x, ry, w, brickH, scale565(PLASMA_LUT[r], REFL_FADE[r]));
            }
        }
    } else if (state.visStyle == VIS_DOT_MATRIX) {
        // 3. Cyber Dots: 28 colunas Hot Magenta -> Laranja Neon -> Amarelo + Peak Ciano
        static const uint16_t CYBER_DOT_LUT[12] = {
            rgb565(255, 0, 145),  rgb565(255, 25, 115), rgb565(255, 60, 80),  rgb565(255, 95, 50),
            rgb565(255, 130, 30), rgb565(255, 165, 20), rgb565(255, 188, 32), rgb565(255, 208, 45),
            rgb565(255, 224, 60), rgb565(255, 236, 78), rgb565(255, 245, 95), rgb565(255, 252, 135)
        };
        static const uint8_t DOT_REFL_FADE[3] = {92, 52, 26};
        const uint8_t cols = 28;
        const int16_t floorY = oy + 114;
        const int16_t stepY = 8;
        const uint8_t maxDots = 12;

        for (uint8_t i = 0; i < cols; ++i) {
            int16_t cx = 25 + i * 10;
            uint8_t val = sampleBandInterp(state.visSmooth, i, cols);
            uint8_t pkVal = sampleBandInterp(state.visPeak, i, cols);
            uint8_t active = static_cast<uint8_t>((static_cast<uint16_t>(val) * maxDots + 10) / 255);
            if (active == 0 && val >= 3) active = 1;

            for (uint8_t d = 0; d < active; ++d) {
                int16_t cy = floorY - d * stepY - 4;
                dst.fillCircle(cx, cy, 3, CYBER_DOT_LUT[d]);
            }

            uint8_t pkDots = static_cast<uint8_t>((static_cast<uint16_t>(pkVal) * maxDots + 10) / 255);
            if (pkDots > active && pkDots <= maxDots) {
                int16_t py = floorY - (pkDots - 1) * stepY - 4;
                dst.fillCircle(cx, py, 2, rgb565(0, 255, 255));
            }

            uint8_t reflCnt = min<uint8_t>(3, active);
            for (uint8_t r = 0; r < reflCnt; ++r) {
                int16_t ry = floorY + 5 + r * stepY;
                dst.fillCircle(cx, ry, 3, scale565(CYBER_DOT_LUT[r], DOT_REFL_FADE[r]));
            }
        }
    } else if (state.visStyle == VIS_RAINBOW) {
        // 4. Neon Prism: 48 picos vetoriais Arco-Iris saturados com espinha branca
        const uint8_t cols = 48;
        const int16_t horizonY = oy + 104;
        const int16_t maxH = 86;

        for (uint8_t i = 0; i < cols; ++i) {
            int16_t x = 19 + i * 6;
            uint8_t val = sampleBandInterp(state.visSmooth, i, cols);
            int16_t h = max<int16_t>(2, static_cast<int16_t>((static_cast<uint16_t>(val) * maxH) / 255));
            int16_t reflH = max<int16_t>(1, (h * 36) / 100);

            uint16_t hue = static_cast<uint16_t>((static_cast<uint32_t>(i) * 300U) / (cols - 1));
            uint16_t col = hsvTo565(hue);
            uint16_t reflCol = scale565(col, 92);

            dst.fillTriangle(x - 2, horizonY, x + 2, horizonY, x, horizonY - h, col);
            dst.drawFastVLine(x, horizonY - h, h, TFT_WHITE);

            dst.fillTriangle(x - 2, horizonY + 2, x + 2, horizonY + 2, x, horizonY + 2 + reflH, reflCol);
            dst.drawFastVLine(x, horizonY + 2, reflH, scale565(col, 140));
            dst.drawFastHLine(x - 3, horizonY + 1, 6, lerp565(col, TFT_WHITE, 75));
        }
    } else if (state.visStyle == VIS_MIRROR) {
        // 5. Espelhado Cyber: 28 barras Ciano <-> Hot Pink + pontas Amarelo Cyber / Ciano
        const uint8_t cols = 28;
        const int16_t midY = oy + 80;
        const int16_t maxH = 52;

        for (uint8_t i = 0; i < cols; ++i) {
            int16_t x = 20 + i * 10;
            uint8_t val = sampleBandInterp(state.visSmooth, i, cols);
            int16_t h = max<int16_t>(2, static_cast<int16_t>((static_cast<uint16_t>(val) * maxH) / 255));
            uint16_t topCol = lerp565(rgb565(0, 255, 255), rgb565(255, 0, 175), val);
            uint16_t botCol = scale565(topCol, 175);

            dst.fillRect(x, midY - h, 7, h, topCol);
            dst.fillRect(x, midY + 1, 7, h, botCol);
            dst.fillRect(x, midY - h - 2, 7, 2, rgb565(255, 240, 80));
            dst.fillRect(x, midY + h + 1, 7, 2, rgb565(0, 220, 255));
        }
        dst.drawFastHLine(14, midY, 292, TFT_WHITE);
    } else if (state.visStyle == VIS_VU_ANALOG) {
        // 6. VU Cyberpunk: molduras Ciano / Hot Pink + arco Acid Green/Yellow/Hot Pink
        const int16_t centers[2] = {82, 238};
        const char* labels[2] = {"GRAVES", "AGUDOS"};
        const float levels[2] = {min(1.0f, vuLeft_ * 1.15f), min(1.0f, vuRight_ * 1.25f)};
        const uint16_t borders[2] = {rgb565(0, 230, 255), rgb565(255, 20, 170)};
        const uint16_t dialBg = rgb565(12, 10, 22);

        for (uint8_t m = 0; m < 2; ++m) {
            int16_t cx = centers[m];
            dst.fillRect(cx - 70, oy + 24, 140, 108, dialBg);
            dst.drawRect(cx - 70, oy + 24, 140, 108, borders[m]);

            int16_t pivY = oy + 114;
            int16_t rArc = 60;
            for (int16_t deg = -50; deg <= 50; deg += 4) {
                float rad = (deg - 90) * (PI / 180.0f);
                int16_t ax = cx + static_cast<int16_t>(roundf(cosf(rad) * rArc));
                int16_t ay = pivY + static_cast<int16_t>(roundf(sinf(rad) * rArc));
                uint16_t col = (deg < 12) ? rgb565(57, 255, 60) : ((deg < 30) ? rgb565(255, 230, 20) : rgb565(255, 0, 100));
                dst.fillRect(ax - 1, ay - 1, 2, 2, col);
                if (deg % 10 == 0 || deg == -50 || deg == 50) {
                    int16_t tx = cx + static_cast<int16_t>(roundf(cosf(rad) * (rArc - 8)));
                    int16_t ty = pivY + static_cast<int16_t>(roundf(sinf(rad) * (rArc - 8)));
                    dst.drawLine(tx, ty, ax, ay, col);
                }
            }

            dst.setTextDatum(MC_DATUM);
            dst.setTextColor(rgb565(0, 245, 255), dialBg);
            dst.drawString(labels[m], cx, oy + 80, 1);

            bool clip = (levels[m] > 0.78f) || (m == 0 && beatHot);
            dst.setTextDatum(MR_DATUM);
            dst.setTextColor(clip ? rgb565(255, 40, 140) : rgb565(80, 60, 85), dialBg);
            dst.drawString("CLIP", cx + 40, oy + 36, 1);
            dst.fillCircle(cx + 48, oy + 36, 4, clip ? rgb565(255, 0, 110) : rgb565(55, 10, 30));

            float ang = (-50.0f + levels[m] * 100.0f - 90.0f) * (PI / 180.0f);
            int16_t nx = cx + static_cast<int16_t>(roundf(cosf(ang) * (rArc - 4)));
            int16_t ny = pivY + static_cast<int16_t>(roundf(sinf(ang) * (rArc - 4)));
            dst.drawLine(cx, pivY, nx, ny, TFT_WHITE);
            dst.drawLine(cx + 1, pivY, nx + 1, ny, TFT_WHITE);
            dst.fillCircle(cx, pivY, 7, borders[m]);
            dst.fillCircle(cx, pivY, 3, rgb565(15, 15, 25));
        }
    } else if (state.visStyle == VIS_WAVE) {
        // 7. Synthwave Outrun: grade Hot Magenta + ondas Hot Pink / Ciano / Amarelo Cyber
        const int16_t midY = oy + 82;
        uint16_t bass = (static_cast<uint16_t>(state.visSmooth[0]) + state.visSmooth[1] + state.visSmooth[2]) / 3;
        uint16_t mid  = (static_cast<uint16_t>(state.visSmooth[5]) + state.visSmooth[6] + state.visSmooth[7]) / 3;
        uint16_t high = (static_cast<uint16_t>(state.visSmooth[11]) + state.visSmooth[12] + state.visSmooth[13]) / 3;

        uint16_t gridCol = rgb565(145, 0, 95);
        for (int16_t row = 0; row < 5; ++row) {
            int16_t gy = midY + 10 + row * 11;
            if (gy < oy + 142) dst.drawFastHLine(8, gy, 304, gridCol);
        }
        for (int16_t k = -5; k <= 5; ++k) {
            dst.drawLine(160 + k * 14, midY + 10, 160 + k * 34, oy + 138, gridCol);
        }

        float ph = state.visPhase * 0.08f;
        float amps[3] = {
            6.0f + (bass * 32.0f) / 255.0f,
            4.0f + (mid * 22.0f) / 255.0f,
            2.0f + (high * 13.0f) / 255.0f
        };
        float freqs[3] = {0.032f, 0.068f, 0.125f};
        float phMul[3] = {1.0f, -1.4f, 2.2f};
        uint16_t cols[3] = {rgb565(255, 0, 165), rgb565(0, 255, 255), rgb565(255, 245, 90)};

        for (uint8_t w = 0; w < 3; ++w) {
            int16_t px = 8, py = midY;
            for (int16_t x = 8; x <= 312; x += 6) {
                float env = sinf((static_cast<float>(x - 8) / 304.0f) * PI);
                int16_t y = constrain(midY + static_cast<int16_t>(sinf(x * freqs[w] + ph * phMul[w]) * amps[w] * (0.35f + 0.65f * env)), oy + 18, oy + 140);
                if (x > 8) {
                    dst.drawLine(px, py, x, y, cols[w]);
                    if (w < 2) dst.drawLine(px, py + 1, x, y + 1, cols[w]);
                }
                px = x;
                py = y;
            }
        }
    } else if (state.visStyle == VIS_RADIAL_STAR) {
        // 8. Anel Cyber Star: estrela Ciano/Hot Pink + aneis neon + VU lateral
        const int16_t cx = 160;
        const int16_t cy = oy + 78;
        const float baseRot = state.visPhase * 0.025f;
        const int16_t beatBoost = beatHot ? 6 : 0;

        dst.drawCircle(cx, cy, 56, rgb565(165, 0, 115));
        dst.drawCircle(cx, cy, 44, rgb565(110, 20, 190));
        dst.drawCircle(cx, cy, 32, rgb565(0, 165, 195));

        int16_t ox[NUM_VIS_BANDS], oyPts[NUM_VIS_BANDS];
        int16_t ix[NUM_VIS_BANDS], iy[NUM_VIS_BANDS];
        for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
            float a = baseRot + (i * 2.0f * PI) / NUM_VIS_BANDS;
            float rOut = 18.0f + (state.visSmooth[i] * 38.0f) / 255.0f + beatBoost;
            float rIn  = 9.0f + (state.visSmooth[(i * 3) % NUM_VIS_BANDS] * 18.0f) / 255.0f;
            ox[i] = cx + static_cast<int16_t>(cosf(a) * rOut);
            oyPts[i] = cy + static_cast<int16_t>(sinf(a) * rOut);
            float aIn = -baseRot * 1.3f + (i * 2.0f * PI) / NUM_VIS_BANDS;
            ix[i] = cx + static_cast<int16_t>(cosf(aIn) * rIn);
            iy[i] = cy + static_cast<int16_t>(sinf(aIn) * rIn);
        }

        uint16_t outerCol = beatHot ? rgb565(255, 240, 60) : rgb565(0, 255, 255);
        for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
            uint8_t nxt = (i + 1) % NUM_VIS_BANDS;
            dst.drawLine(cx, cy, ox[i], oyPts[i], rgb565(80, 75, 255));
            dst.drawLine(ox[i], oyPts[i], ox[nxt], oyPts[nxt], outerCol);
            dst.drawLine(ix[i], iy[i], ix[nxt], iy[nxt], rgb565(255, 0, 175));
            dst.fillCircle(ox[i], oyPts[i], 2, rgb565(255, 245, 90));
        }

        int16_t coreR = 7 + (state.visSmoothRms * 9) / 255 + (beatHot ? 3 : 0);
        dst.fillCircle(cx, cy, coreR, beatHot ? rgb565(255, 235, 40) : rgb565(255, 0, 130));
        dst.drawCircle(cx, cy, coreR + 1, TFT_WHITE);

        for (uint8_t i = 0; i < 8; ++i) {
            int16_t y = oy + 26 + i * 14;
            int16_t wL = max<int16_t>(2, (state.visSmooth[i * 2] * 50) / 255);
            int16_t wR = max<int16_t>(2, (state.visSmooth[i * 2 + 1] * 50) / 255);
            uint16_t col = (i < 3) ? rgb565(0, 255, 255) : ((i < 6) ? rgb565(180, 40, 255) : rgb565(255, 0, 165));
            dst.fillRect(8, y, wL, 8, col);
            dst.fillRect(312 - wR, y, wR, 8, col);
        }
    } else if (state.visStyle == VIS_DNA) {
        // 9. Helice DNA Cyber: Ciano & Hot Pink + degraus Violeta -> Ouro
        const uint8_t cols = 24;
        const int16_t cy = oy + 80;
        const float phShift = state.visPhase * 0.055f;
        int16_t ya[cols], yb[cols];

        for (uint8_t i = 0; i < cols; ++i) {
            int16_t x = 20 + i * 12;
            uint8_t val = sampleBandInterp(state.visSmooth, i, cols);
            float amp = 14.0f + (val * 38.0f) / 255.0f;
            float ang = i * 0.34f + phShift;
            ya[i] = cy + static_cast<int16_t>(sinf(ang) * amp);
            yb[i] = cy + static_cast<int16_t>(sinf(ang + PI) * amp);
            uint16_t rungCol = lerp565(rgb565(130, 30, 255), rgb565(255, 240, 40), val);
            dst.drawLine(x, ya[i], x, yb[i], rungCol);
        }

        uint16_t strandA = rgb565(0, 255, 255);
        uint16_t strandB = rgb565(255, 0, 175);
        for (uint8_t i = 0; i < cols; ++i) {
            int16_t x = 20 + i * 12;
            if (i + 1 < cols) {
                dst.drawLine(x, ya[i], x + 12, ya[i + 1], strandA);
                dst.drawLine(x, ya[i] + 1, x + 12, ya[i + 1] + 1, strandA);
                dst.drawLine(x, yb[i], x + 12, yb[i + 1], strandB);
                dst.drawLine(x, yb[i] + 1, x + 12, yb[i + 1] + 1, strandB);
            }
            dst.fillCircle(x, ya[i], 3, TFT_WHITE);
            dst.fillCircle(x, yb[i], 3, rgb565(255, 225, 90));
        }
    } else if (state.visStyle == VIS_MATRIX) {
        // 10. Matrix (Filme): 32 colunas de chuva digital verde neon + barras laser na base
        const uint8_t rowsMax = 15;
        for (uint8_t c = 0; c < MATRIX_COLS; ++c) {
            int16_t x = 4 + c * 10;
            uint8_t bandVal = sampleBandInterp(state.visSmooth, c, MATRIX_COLS);
            uint8_t tailLen = 4 + static_cast<uint8_t>((static_cast<uint16_t>(bandVal) * 9) / 255);
            uint8_t head = matrixHead_[c];

            for (uint8_t r = 0; r < rowsMax; ++r) {
                uint8_t dist = static_cast<uint8_t>((head + rowsMax - r) % rowsMax);
                uint16_t col;
                if (dist == 0) {
                    col = rgb565(225, 255, 225);
                } else if (dist <= tailLen) {
                    if ((bandVal > 175 || beatHot) && dist <= 2) {
                        col = rgb565(80, 255, 130);
                    } else {
                        uint8_t fade = static_cast<uint8_t>(255 - (dist * 210) / (tailLen + 1));
                        col = rgb565(0, static_cast<uint8_t>(45 + (fade * 210) / 255), static_cast<uint8_t>(10 + (fade * 65) / 255));
                    }
                } else {
                    continue;
                }
                uint8_t gidx = static_cast<uint8_t>((c * 7 + r * 3 + (tickStep / 2)) & 0x0F);
                drawMatrixGlyph(dst, x, oy + 16 + r * 8, oy + 16, oy + 136, gidx, col);
            }
        }

        for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
            int16_t bx = 10 + i * 19;
            int16_t bh = max<int16_t>(2, static_cast<int16_t>((static_cast<uint16_t>(state.visSmooth[i]) * 7) / 255));
            uint16_t col = (state.visSmooth[i] > 190) ? rgb565(190, 255, 195) : rgb565(0, 255, 95);
            dst.fillRect(bx, oy + 142 - bh, 15, bh, col);
        }
        dst.drawFastHLine(8, oy + 142, 304, rgb565(0, 140, 50));
    } else if (state.visStyle == VIS_SUN_OUTRUN) {
        // 11. Sol Outrun: sol listrado Amarelo -> Hot Pink + espectro Ciano + grade Magenta
        const int16_t cx = 160;
        const int16_t cy = oy + 74;
        const int16_t horY = oy + 92;
        const int16_t rSun = 42 + (beatHot ? 2 : 0);

        for (int16_t dy = -rSun; dy <= rSun; ++dy) {
            int16_t y = cy + dy;
            if (y >= horY || y < oy + 18) continue;
            if (dy > 6 && (dy % 6 < 2)) continue;
            int16_t dxMax = static_cast<int16_t>(sqrtf(max(0.0f, static_cast<float>(rSun * rSun - dy * dy))));
            uint8_t t = static_cast<uint8_t>(((dy + rSun) * 255) / (2 * rSun));
            uint16_t col = lerp565(rgb565(255, 240, 40), rgb565(255, 0, 140), t);
            dst.drawFastHLine(cx - dxMax, y, dxMax * 2 + 1, col);
        }

        const uint8_t cols = 32;
        int16_t px = 6, py = horY;
        for (uint8_t i = 0; i < cols; ++i) {
            int16_t x = 6 + i * 10;
            float distC = fabsf(static_cast<float>(i) - 15.5f) / 15.5f;
            float val = (sampleBandInterp(state.visSmooth, i, cols) / 255.0f) * (0.28f + 0.72f * distC);
            int16_t y = horY - static_cast<int16_t>(val * 56.0f);
            if (i > 0) {
                dst.drawLine(px, py, x, y, rgb565(0, 255, 255));
                dst.drawLine(px, py + 1, x, y + 1, rgb565(0, 255, 255));
            }
            px = x;
            py = y;
        }

        dst.drawFastHLine(6, horY, 308, rgb565(255, 40, 200));
        uint16_t gridCol = rgb565(160, 0, 130);
        int16_t gShift = static_cast<int16_t>((state.visPhase / 3) % 10);
        for (int16_t row = 0; row < 5; ++row) {
            int16_t gy = horY + 4 + row * 10 + (gShift / 2);
            if (gy < oy + 142) dst.drawFastHLine(6, gy, 308, gridCol);
        }
        for (int16_t k = -6; k <= 6; ++k) {
            dst.drawLine(160 + k * 14, horY, 160 + k * 38, oy + 140, gridCol);
        }
    } else if (state.visStyle == VIS_WARP_SPEED) {
        // 12. Warp Speed: raios em dobra espacial saindo do nucleo
        const int16_t cx = 160;
        const int16_t cy = oy + 76;
        const uint8_t numRays = 36;

        for (uint8_t s = 0; s < numRays; ++s) {
            float ang = (s * 2.0f * PI) / static_cast<float>(numRays) + ((s & 1) ? 0.04f : -0.04f);
            uint8_t bv = state.visSmooth[s % NUM_VIS_BANDS];
            uint16_t prog = (warpProgress_ + s * 17U) % 56U;
            float r0 = 11.0f + static_cast<float>(prog);
            float r1 = r0 + 7.0f + (bv * 28.0f) / 255.0f;

            int16_t x0 = cx + static_cast<int16_t>(cosf(ang) * r0);
            int16_t y0 = cy + static_cast<int16_t>(sinf(ang) * r0);
            int16_t x1 = cx + static_cast<int16_t>(cosf(ang) * r1);
            int16_t y1 = cy + static_cast<int16_t>(sinf(ang) * r1);

            if (y0 < oy + 16 || y0 >= oy + 141 || y1 < oy + 16 || y1 >= oy + 141 || x1 < 4 || x1 >= 316) continue;
            uint16_t col = (bv > 190) ? TFT_WHITE : ((s % 2 == 0) ? rgb565(0, 255, 255) : rgb565(255, 40, 195));
            dst.drawLine(x0, y0, x1, y1, col);
            if (bv > 165) dst.drawLine(x0 + 1, y0, x1 + 1, y1, col);
        }

        int16_t ringR = 13 + (beatHot ? 3 : 0);
        dst.drawCircle(cx, cy, ringR, rgb565(255, 0, 175));
        dst.drawCircle(cx, cy, 9, rgb565(0, 255, 255));
        dst.fillCircle(cx, cy, 4 + (beatHot ? 2 : 0), TFT_WHITE);
    } else {
        // 13. Eletro Pulso / ECG: monitor cardiaco cibernetico com picos na batida
        const uint16_t gridCol = rgb565(12, 38, 32);
        for (int16_t gy = oy + 24; gy < oy + 140; gy += 20) {
            dst.drawFastHLine(8, gy, 304, gridCol);
        }
        for (int16_t gx = 10; gx < 312; gx += 25) {
            dst.drawFastVLine(gx, oy + 20, 118, gridCol);
        }

        const int16_t midY = oy + 82;
        int16_t prevX = 12;
        int16_t prevY = midY;
        for (uint8_t i = 0; i < ECG_POINTS; ++i) {
            uint8_t idx = (ecgHead_ + i) % ECG_POINTS;
            int16_t x = 12 + i * 3;
            int16_t y = constrain(midY - ecgHist_[idx], oy + 20, oy + 138);
            if (i > 0) {
                uint8_t t = static_cast<uint8_t>((static_cast<uint16_t>(i) * 255) / (ECG_POINTS - 1));
                uint16_t col = lerp565(rgb565(0, 75, 55), rgb565(0, 255, 195), t);
                dst.drawLine(prevX, prevY, x, y, col);
                if (i > ECG_POINTS / 2) {
                    dst.drawLine(prevX, prevY + 1, x, y + 1, col);
                }
            }
            prevX = x;
            prevY = y;
        }

        dst.fillCircle(prevX, prevY, 4, rgb565(0, 255, 255));
        dst.fillCircle(prevX, prevY, 2, TFT_WHITE);
    }

    if (visSprReady_) {
        visSpr_.pushSprite(0, 31);
    }
}

static uint16_t pomoPhaseAccent(uint8_t phase) {
    if (phase == POMO_LONG_BREAK) return COL_CYAN;
    if (phase == POMO_SHORT_BREAK) return COL_GREEN;
    return COL_RED;
}

void DisplayManager::drawP4Gauge(const AppState& state, bool tickOnly) {
    const int16_t cx = 78;
    const int16_t cy = 103;
    const int16_t rOuter = 57;
    const int16_t rInner = 49;
    bool selecting = (state.uiMode == UI_POMO_TIME_SET);
    uint16_t accent = selecting ? COL_AMBER : pomoPhaseAccent(state.pomoPhase);

    uint16_t total = (state.pomoPhaseTotalSec > 0) ? state.pomoPhaseTotalSec : 1;
    uint16_t rem = min<uint16_t>(state.pomoRemainingSec, total);
    uint32_t sweep = (static_cast<uint32_t>(rem) * 360UL) / total;

    if (!tickOnly) {
        tft_.drawArc(cx, cy, rOuter, rInner, 0, 360, COL_CARD, COL_BG, false);
    }
    if (sweep >= 360) {
        tft_.drawArc(cx, cy, rOuter, rInner, 0, 360, accent, COL_CARD, true);
    } else if (sweep == 0) {
        tft_.drawArc(cx, cy, rOuter, rInner, 0, 360, COL_CARD, COL_BG, false);
    } else {
        uint32_t endAngle = (180U + sweep) % 360U;
        tft_.drawArc(cx, cy, rOuter, rInner, endAngle, 180, COL_CARD, COL_BG, false);
        tft_.drawArc(cx, cy, rOuter, rInner, 180, endAngle, accent, COL_CARD, true);
    }

    if (!tickOnly) {
        const char* phaseTxt = selecting
            ? "TEMPO"
            : ((state.pomoPhase == POMO_LONG_BREAK)
                ? "LONGA"
                : ((state.pomoPhase == POMO_SHORT_BREAK) ? "PAUSA" : "FOCO"));
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(accent, COL_BG);
        tft_.drawString(phaseTxt, cx, cy - 26, 2);

        const char* statusTxt = selecting
            ? "GIRE KNOB"
            : (state.pomoRunning ? "RODANDO" : "PAUSADO");
        tft_.setTextColor((selecting || state.pomoRunning) ? accent : COL_MUTED, COL_BG);
        tft_.drawString(statusTxt, cx, cy + 26, 1);
    }

    char pbuf[12];
    formatMmSs(state.pomoRemainingSec, pbuf, sizeof(pbuf));
    tft_.setTextDatum(MC_DATUM);
    tft_.setTextPadding(76);
    tft_.setTextColor(selecting ? COL_AMBER : TFT_WHITE, COL_BG);
    tft_.drawString(pbuf, cx, cy + 1, 4);
    tft_.setTextPadding(0);
}

void DisplayManager::drawP4Controls(const AppState& state) {
    uint8_t idx = (state.pomoPresetIdx < NUM_POMO_PRESETS) ? state.pomoPresetIdx : 0;
    uint16_t phaseCol = pomoPhaseAccent(state.pomoPhase);
    bool selecting = (state.uiMode == UI_POMO_TIME_SET);

    const char* titles[6] = {
        state.pomoRunning ? "1:PAUSA" : "1:PLAY",
        "2:PRSET",
        "3:FASE",
        "4:-MIN",
        "5:+MIN",
        "6:TEMPO"
    };
    const char* subs[6] = {
        state.pomoRunning ? "Rodando" : "L:Reset",
        POMO_PRESET_LABELS[idx],
        (state.pomoPhase == POMO_LONG_BREAK) ? "Longa" : ((state.pomoPhase == POMO_SHORT_BREAK) ? "Curta" : "Foco"),
        "-1 / -5",
        "+1 / +5",
        selecting ? "Click!" : "L:Zera"
    };
    const uint16_t accents[6] = {
        phaseCol,
        COL_AMBER,
        COL_BLUE,
        COL_CYAN,
        COL_GREEN,
        selecting ? COL_AMBER : COL_MUTED
    };
    const bool highlights[6] = {
        state.pomoRunning,
        false, false, false, false,
        selecting
    };

    drawCompactControlStrip(titles, subs, accents, highlights);
}

void DisplayManager::drawP4Pomodoro(const AppState& state) {
    tft_.fillRect(0, 31, 320, 144, COL_BG);
    drawP4Gauge(state, false);

    uint8_t idx = (state.pomoPresetIdx < NUM_POMO_PRESETS) ? state.pomoPresetIdx : 0;
    const int16_t px = 148;
    const int16_t pw = 164;

    // Card 1: Preset e nome do perfil
    tft_.fillRoundRect(px, 38, pw, 39, 6, COL_CARD);
    tft_.drawRoundRect(px, 38, pw, 39, 6, COL_AMBER);
    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(COL_AMBER, COL_CARD);
    tft_.drawString("PRESET", px + 8, 49, 1);
    tft_.setTextDatum(MR_DATUM);
    tft_.setTextColor(TFT_WHITE, COL_CARD);
    tft_.drawString(POMO_PRESET_LABELS[idx], px + pw - 8, 49, 2);
    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(COL_MUTED, COL_CARD);
    char sub1[32];
    snprintf(sub1, sizeof(sub1), "%s | Pausa %um",
             POMO_PRESET_NAMES[idx],
             static_cast<unsigned>(POMO_BREAK_SEC[idx] / 60));
    tft_.drawString(sub1, px + 8, 66, 1);

    // Card 2: Ciclos no bloco (4 indicadores) + total concluido
    tft_.fillRoundRect(px, 83, pw, 42, 6, COL_CARD);
    tft_.drawRoundRect(px, 83, pw, 42, 6, COL_RED);
    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(COL_RED, COL_CARD);
    tft_.drawString("CICLOS", px + 8, 95, 1);
    tft_.setTextDatum(MR_DATUM);
    tft_.setTextColor(TFT_WHITE, COL_CARD);
    char totBuf[16];
    snprintf(totBuf, sizeof(totBuf), "Total: %u", state.pomoTotalSessions);
    tft_.drawString(totBuf, px + pw - 8, 95, 1);

    for (uint8_t c = 0; c < 4; ++c) {
        int16_t dotX = px + 22 + c * 28;
        int16_t dotY = 112;
        if (c < state.pomoCyclesDone) {
            tft_.fillCircle(dotX, dotY, 6, COL_RED);
        } else if (c == state.pomoCyclesDone && state.pomoPhase == POMO_WORK && state.pomoRunning) {
            tft_.drawCircle(dotX, dotY, 6, COL_AMBER);
            tft_.fillCircle(dotX, dotY, 2, COL_AMBER);
        } else {
            tft_.drawCircle(dotX, dotY, 6, COL_MUTED);
        }
    }

    // Card 3: Intervalos + Toque + Auto-Avancar
    tft_.fillRoundRect(px, 131, pw, 38, 6, COL_CARD);
    tft_.drawRoundRect(px, 131, pw, 38, 6, COL_CYAN);
    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(COL_CYAN, COL_CARD);
    char hdr3[20];
    snprintf(hdr3, sizeof(hdr3), "LONGA %um", static_cast<unsigned>(POMO_LONG_BREAK_SEC[idx] / 60));
    tft_.drawString(hdr3, px + 8, 143, 1);
    tft_.setTextDatum(MR_DATUM);
    tft_.setTextColor(state.pomoAutoContinue ? COL_GREEN : COL_MUTED, COL_CARD);
    tft_.drawString(state.pomoAutoContinue ? "AUTO:ON" : "AUTO:OFF", px + pw - 8, 143, 1);
    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(TFT_WHITE, COL_CARD);
    uint8_t sidx = (state.pomoSoundIdx < NUM_POMO_SOUNDS) ? state.pomoSoundIdx : 0;
    char sub3[32];
    snprintf(sub3, sizeof(sub3), "C:%um | Som: %s",
             static_cast<unsigned>(POMO_BREAK_SEC[idx] / 60),
             POMO_SOUND_LABELS[sidx]);
    tft_.drawString(sub3, px + 8, 159, 1);

    drawP4Controls(state);
}

void DisplayManager::drawP5Controls(const AppState& state, const GameHub& hub) {
    P5BtnStrip strip;
    hub.getControls(state, strip);
    drawCompactControlStrip(strip.titles, strip.subs, strip.accents, strip.highlights);
}

void DisplayManager::drawGridPage(const AppState& state, GameHub& hub) {
    if (state.currentPage == 1) {
        renderVisualizerFrame(state);
        drawP1Controls(state);
        return;
    }
    if (state.currentPage == 2) {
        renderP2WebcallFrame(state);
        drawP2Controls(state);
        return;
    }
    if (state.currentPage == 3) {
        drawP3TextView(state);
        drawP3Controls(state);
        return;
    }
    if (state.currentPage == 5) {
        renderP5Frame(state, hub);
        drawP5Controls(state, hub);
        return;
    }
    drawP4Pomodoro(state);
}

void DisplayManager::drawMenuList(const char* title, const char* const* items, const char* const* values, uint8_t count, int8_t cursor) {
    tft_.fillRect(0, 31, 320, 181, COL_BG);
    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(COL_CYAN, COL_BG);
    tft_.drawString(title, 12, 46, 2);
    tft_.drawFastHLine(10, 58, 300, COL_BORDER);

    // Mostra ate 5 itens com janela deslizante
    uint8_t maxVis = 5;
    uint8_t start = 0;
    if (cursor >= maxVis) {
        start = cursor - maxVis + 1;
    }

    for (uint8_t i = 0; i < maxVis && (start + i) < count; ++i) {
        uint8_t idx = start + i;
        int16_t y = 64 + i * 28;
        bool sel = (idx == cursor);
        uint16_t bg = sel ? COL_BLUE : COL_CARD;
        uint16_t fg = sel ? TFT_BLACK : TFT_WHITE;

        tft_.fillRoundRect(10, y, 300, 24, 5, bg);
        tft_.setTextDatum(ML_DATUM);
        tft_.setTextColor(fg, bg);
        tft_.drawString(items[idx], 18, y + 12, 2);

        if (values && values[idx] && values[idx][0]) {
            tft_.setTextDatum(MR_DATUM);
            tft_.setTextColor(sel ? TFT_BLACK : COL_CYAN, bg);
            tft_.drawString(values[idx], 302, y + 12, 2);
        }
    }
}

void DisplayManager::drawK0Menu(const AppState& state) {
    char brBuf[8];
    snprintf(brBuf, sizeof(brBuf), "%u%%", state.brightnessPct);
    char pgBuf[8];
    snprintf(pgBuf, sizeof(pgBuf), "P%u ->", state.currentPage);

    if (state.currentPage == 1) {
        const char* items[5] = {
            "Estilo Visual",
            "Ganho Visual",
            "Modo OLED",
            "LED Ritmico",
            "Proxima Pagina"
        };
        const char* vals[5] = {
            VIS_STYLE_LABELS[state.visStyle],
            VIS_GAIN_LABELS[state.visGainIdx],
            OLED_VIS_LABELS[state.oledVisMode],
            state.visRgbEnabled ? "ON" : "OFF",
            pgBuf
        };
        drawMenuList("OPCOES — PAGINA 1 (VISUAL/SOM)", items, vals, 5, state.menuCursor);
    } else if (state.currentPage == 2) {
        const char* items[5] = {
            "Layout Teclado",
            "App Reuniao",
            "Brilho TFT",
            "Som Buzzer",
            "Proxima Pagina"
        };
        const char* vals[5] = {
            state.kbdLayout,
            MEETING_APP_LABELS[state.meetingAppIdx],
            brBuf,
            state.buzzerEnabled ? "ON" : "OFF",
            pgBuf
        };
        drawMenuList("OPCOES — PAGINA 2 (DIA A DIA)", items, vals, 5, state.menuCursor);
    } else if (state.currentPage == 3) {
        const char* items[5] = {
            "Modelo IA",
            "Traducao",
            "Som Buzzer",
            "Menu Agente",
            "Proxima Pagina"
        };
        const char* vals[5] = {
            AI_MODEL_LABELS[state.aiModelIdx],
            TRANS_DIR_LABELS[state.transDirIdx],
            state.buzzerEnabled ? "ON" : "OFF",
            "Abrir ->",
            pgBuf
        };
        drawMenuList("OPCOES — PAGINA 3 (IA)", items, vals, 5, state.menuCursor);
    } else if (state.currentPage == 4) {
        uint8_t sidx = (state.pomoSoundIdx < NUM_POMO_SOUNDS) ? state.pomoSoundIdx : 0;
        const char* items[6] = {
            "Preset Pomo",
            "Toque Pomo",
            "Auto-Avancar",
            "Brilho TFT",
            "Som Buzzer",
            "Proxima Pagina"
        };
        const char* vals[6] = {
            POMO_PRESET_LABELS[state.pomoPresetIdx],
            POMO_SOUND_LABELS[sidx],
            state.pomoAutoContinue ? "ON" : "OFF",
            brBuf,
            state.buzzerEnabled ? "ON" : "OFF",
            pgBuf
        };
        drawMenuList("OPCOES — PAGINA 4 (POMODORO)", items, vals, 6, state.menuCursor);
    } else {
        char sVol[10];
        if (state.p5SoundVolPct == 0) strlcpy(sVol, "Mudo", sizeof(sVol));
        else snprintf(sVol, sizeof(sVol), "%u%%", static_cast<unsigned>(state.p5SoundVolPct));
        const char* items[5] = {
            "Som Jogos",
            "Brilho TFT",
            "Som Buzzer",
            "Zerar Recs",
            "Proxima Pagina"
        };
        const char* vals[5] = {
            sVol,
            brBuf,
            state.buzzerEnabled ? "ON" : "OFF",
            "Limpar",
            "P1 ->"
        };
        drawMenuList("OPCOES — PAGINA 5 (ARCADE)", items, vals, 5, state.menuCursor);
    }
}

void DisplayManager::drawPromptPicker(const AppState& state) {
    const char* items[MAX_PROMPTS];
    for (uint8_t i = 0; i < state.promptCount; ++i) {
        items[i] = state.prompts[i];
    }
    drawMenuList("PROMPTS RAPIDOS (EC11 = ENVIAR)", items, nullptr, state.promptCount, state.menuCursor);
}

void DisplayManager::drawAgentMenu(const AppState& state) {
    const char* items[5] = {
        "Focar Antigravity",
        "Focar DeepSeek (Web)",
        "Focar Claude",
        "Enviar 'Continuar'",
        "Parar Geracao (Esc)"
    };
    drawMenuList("CONTROLE RAPIDO IA / AGENTE", items, nullptr, 5, state.menuCursor);
}

void DisplayManager::drawLayoutOverlay(const AppState& state) {
    bool isUs = (strncmp(state.kbdLayout, "US", 2) == 0);
    uint16_t bg = isUs ? COL_BLUE : COL_GREEN;
    tft_.fillRect(0, 31, 320, 181, bg);
    tft_.setTextDatum(MC_DATUM);
    tft_.setTextColor(TFT_BLACK, bg);
    tft_.drawString("LAYOUT DO TECLADO", 160, 82, 2);
    tft_.drawString(state.kbdLayout, 160, 130, 4);
}

void DisplayManager::renderTft(const AppState& state, GameHub& hub) {
    bool headerChanged = !hasRenderedOnce_ ||
                         state.currentPage != prevPage_ ||
                         state.pcConnected != prevPcConnected_ ||
                         (state.currentPage == 5 && (state.p5GameActive != prevP5Active_ ||
                                                     state.p5SelectedGame != prevP5Game_));

    bool bodyChanged = !hasRenderedOnce_ ||
                       state.currentPage != prevPage_ ||
                       state.uiMode != prevUiMode_ ||
                       state.menuCursor != prevMenuCursor_ ||
                       state.pttActive != prevPtt_ ||
                       state.micMuted != prevMicMuted_ ||
                       state.meetingAppIdx != prevMeetingApp_ ||
                       state.aiModelIdx != prevAiModel_ ||
                       state.transDirIdx != prevTransDir_ ||
                       state.agentTargetIdx != prevAgentTarget_ ||
                       state.pomoPresetIdx != prevPomoPreset_ ||
                       state.pomoRunning != prevPomoRunning_ ||
                       state.pomoPhase != prevPomoPhase_ ||
                       state.pomoCyclesDone != prevPomoCycles_ ||
                       state.pomoTotalSessions != prevPomoTotalSessions_ ||
                       state.pomoSoundIdx != prevPomoSound_ ||
                       state.pomoAutoContinue != prevPomoAuto_ ||
                       (state.currentPage == 4 && state.pomoRemainingSec != prevPomoRemainingSec_) ||
                       state.aiPaste != prevAiPaste_ ||
                       state.brightnessPct != prevBrightness_ ||
                       state.buzzerEnabled != prevBuzzer_ ||
                       state.visStyle != prevVisStyle_ ||
                       state.visGainIdx != prevVisGain_ ||
                       state.oledVisMode != prevOledVisMode_ ||
                       state.p3TextSeq != prevP3TextSeq_ ||
                       state.p3Cursor != prevP3Cursor_ ||
                       state.p3HasSelection != prevP3HasSelection_ ||
                       state.p3SelStart != prevP3SelStart_ ||
                       state.p3SelEnd != prevP3SelEnd_ ||
                       state.aiStatus != prevAiStatus_ ||
                       state.visRgbEnabled != prevVisRgb_ ||
                       (state.currentPage == 5 && (state.p5SelectedGame != prevP5Game_ ||
                                                   state.p5GameActive != prevP5Active_ ||
                                                   state.p5GamePaused != prevP5Paused_ ||
                                                   state.p5GameOver != prevP5Over_ ||
                                                   state.p5SoundVolPct != prevP5Vol_)) ||
                       strcmp(state.audioOutput, prevAudioOutput_) != 0 ||
                       strcmp(state.kbdLayout, prevKbdLayout_) != 0;

    if (headerChanged) {
        drawHeader(state, hub);
    }

    auto isP3CardUi = [](UiMode m) {
        return (m == UI_NORMAL || m == UI_P3_TEXT_CURSOR || m == UI_P3_TEXT_SELECT);
    };

    if (bodyChanged) {
        bool p3CardOnlyUpdate = hasRenderedOnce_ &&
                                !headerChanged &&
                                state.currentPage == 3 &&
                                prevPage_ == 3 &&
                                isP3CardUi(state.uiMode) &&
                                isP3CardUi(prevUiMode_) &&
                                state.pttActive == prevPtt_ &&
                                state.aiStatus == prevAiStatus_ &&
                                state.aiModelIdx == prevAiModel_ &&
                                state.transDirIdx == prevTransDir_ &&
                                state.p3TextSeq == prevP3TextSeq_;
        if (p3CardOnlyUpdate) {
            drawP3TextView(state, true);
            if (state.p3HasSelection != prevP3HasSelection_) {
                drawP3Controls(state);
            }
        } else {
            switch (state.uiMode) {
                case UI_MENU_K0:
                    drawK0Menu(state);
                    break;
                case UI_PROMPT_PICKER:
                    drawPromptPicker(state);
                    break;
                case UI_AGENT_MENU:
                    drawAgentMenu(state);
                    break;
                case UI_LAYOUT_OVERLAY:
                    drawLayoutOverlay(state);
                    break;
                case UI_POMO_TIME_SET:
                case UI_P3_TEXT_CURSOR:
                case UI_P3_TEXT_SELECT:
                case UI_NORMAL:
                default:
                    drawGridPage(state, hub);
                    break;
            }
        }
    }

    drawFooter(state, hub);

    hasRenderedOnce_ = true;
    prevPage_ = state.currentPage;
    prevPcConnected_ = state.pcConnected;
    prevUiMode_ = state.uiMode;
    prevMenuCursor_ = state.menuCursor;
    prevPtt_ = state.pttActive;
    prevMicMuted_ = state.micMuted;
    prevMeetingApp_ = state.meetingAppIdx;
    prevAiModel_ = state.aiModelIdx;
    prevTransDir_ = state.transDirIdx;
    prevAgentTarget_ = state.agentTargetIdx;
    prevPomoPreset_ = state.pomoPresetIdx;
    prevPomoRunning_ = state.pomoRunning;
    prevPomoPhase_ = state.pomoPhase;
    prevPomoRemainingSec_ = state.pomoRemainingSec;
    prevPomoCycles_ = state.pomoCyclesDone;
    prevPomoTotalSessions_ = state.pomoTotalSessions;
    prevPomoSound_ = state.pomoSoundIdx;
    prevPomoAuto_ = state.pomoAutoContinue;
    prevAiPaste_ = state.aiPaste;
    prevBrightness_ = state.brightnessPct;
    prevBuzzer_ = state.buzzerEnabled;
    prevVisStyle_ = state.visStyle;
    prevVisGain_ = state.visGainIdx;
    prevOledVisMode_ = state.oledVisMode;
    prevP3TextSeq_ = state.p3TextSeq;
    prevP3Cursor_ = state.p3Cursor;
    prevP3SelStart_ = state.p3SelStart;
    prevP3SelEnd_ = state.p3SelEnd;
    prevP3HasSelection_ = state.p3HasSelection;
    prevAiStatus_ = state.aiStatus;
    prevVisRgb_ = state.visRgbEnabled;
    prevP5Game_ = state.p5SelectedGame;
    prevP5Active_ = state.p5GameActive;
    prevP5Paused_ = state.p5GamePaused;
    prevP5Over_ = state.p5GameOver;
    prevP5Score_ = state.p5Score;
    prevP5Vol_ = state.p5SoundVolPct;
    strlcpy(prevAudioOutput_, state.audioOutput, sizeof(prevAudioOutput_));
    strlcpy(prevKbdLayout_, state.kbdLayout, sizeof(prevKbdLayout_));
}

void DisplayManager::renderP5Frame(const AppState& state, GameHub& hub) {
    if (state.currentPage != 5 || state.uiMode != UI_NORMAL) return;
    if (visSprReady_) {
        hub.renderFrame(state, visSpr_);
        visSpr_.pushSprite(0, 31);
    }
    if (state.p5Score != prevP5Score_) {
        prevP5Score_ = state.p5Score;
        drawFooter(state, hub);
    }
}

void DisplayManager::renderPomodoroTick(const AppState& state) {
    if (state.currentPage != 4 || state.uiMode != UI_NORMAL) return;

    drawP4Gauge(state, true);
    prevPomoRemainingSec_ = state.pomoRemainingSec;
}

static void drawSparkle4(Adafruit_SSD1306& oled, int16_t x, int16_t y, uint8_t size) {
    oled.drawFastHLine(x - size, y, size * 2 + 1, SSD1306_WHITE);
    oled.drawFastVLine(x, y - size, size * 2 + 1, SSD1306_WHITE);
}

static void drawOledStatusBadges(Adafruit_SSD1306& oled, const AppState& state) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);

    if (state.micMuted) {
        oled.fillRect(0, 0, 22, 9, SSD1306_WHITE);
        oled.setTextColor(SSD1306_BLACK);
        oled.setCursor(2, 1);
        oled.print(F("MIC"));
        oled.setTextColor(SSD1306_WHITE);
    }
    oled.setCursor(102, 0);
    if (state.audioMuted) {
        oled.print(F("MUTE"));
    } else {
        char vbuf[8];
        snprintf(vbuf, sizeof(vbuf), "%3u%%", state.volume);
        oled.print(vbuf);
    }
}

static void renderOledPttMicScreen(Adafruit_SSD1306& oled, uint32_t now) {
    int16_t pulse = static_cast<int16_t>((now / 140) % 3);
    oled.drawRoundRect(56, 12, 16, 26, 7, SSD1306_WHITE);
    oled.drawRoundRect(57, 13, 14, 24, 6, SSD1306_WHITE);
    for (int16_t gy = 17; gy <= 31; gy += 4) {
        oled.drawFastHLine(59, gy, 10, SSD1306_WHITE);
    }
    oled.drawFastVLine(64, 38, 13, SSD1306_WHITE);
    oled.drawFastHLine(54, 51, 20, SSD1306_WHITE);
    for (int16_t w = 0; w <= pulse; ++w) {
        int16_t off = 14 + w * 6;
        oled.drawFastVLine(64 - off, 19 - w * 2, 12 + w * 4, SSD1306_WHITE);
        oled.drawFastVLine(64 + off, 19 - w * 2, 12 + w * 4, SSD1306_WHITE);
    }
    oled.setCursor(6, 54);
    oled.print(F("HANDY"));
    oled.setCursor(102, 54);
    oled.print(F("PTT"));
    oled.display();
}

void DisplayManager::renderOledSpeaker(const AppState& state) {
    uint32_t now = millis();
    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);

    // Micro-badges discretos nos cantos superiores
    if (state.micMuted) {
        oled_.fillRect(0, 0, 22, 9, SSD1306_WHITE);
        oled_.setTextColor(SSD1306_BLACK);
        oled_.setCursor(2, 1);
        oled_.print(F("MIC"));
        oled_.setTextColor(SSD1306_WHITE);
    }

    oled_.setCursor(102, 0);
    if (state.audioMuted) {
        oled_.print(F("MUTE"));
    } else {
        char vbuf[8];
        snprintf(vbuf, sizeof(vbuf), "%3u%%", state.volume);
        oled_.print(vbuf);
    }

    if (state.pttActive) {
        // Microfone condensador animado para Handy PTT
        int16_t pulse = static_cast<int16_t>((now / 140) % 3);
        oled_.drawRoundRect(56, 12, 16, 26, 7, SSD1306_WHITE);
        oled_.drawRoundRect(57, 13, 14, 24, 6, SSD1306_WHITE);
        for (int16_t gy = 17; gy <= 31; gy += 4) {
            oled_.drawFastHLine(59, gy, 10, SSD1306_WHITE);
        }
        oled_.drawFastVLine(64, 38, 13, SSD1306_WHITE);
        oled_.drawFastHLine(54, 51, 20, SSD1306_WHITE);

        for (int16_t w = 0; w <= pulse; ++w) {
            int16_t off = 14 + w * 6;
            oled_.drawFastVLine(64 - off, 19 - w * 2, 12 + w * 4, SSD1306_WHITE);
            oled_.drawFastVLine(64 + off, 19 - w * 2, 12 + w * 4, SSD1306_WHITE);
        }
        oled_.setCursor(6, 54);
        oled_.print(F("HANDY"));
        oled_.setCursor(102, 54);
        oled_.print(F("PTT"));
        oled_.display();
        return;
    }

    uint16_t bass = (static_cast<uint16_t>(state.visSmooth[0]) + state.visSmooth[1] + state.visSmooth[2]) / 3;
    uint16_t treble = (static_cast<uint16_t>(state.visSmooth[10]) + state.visSmooth[12] + state.visSmooth[14]) / 3;
    bool beatHot = (now - state.lastBeatMs) < 180;
    bool musicPlaying = (!state.audioMuted && state.visSmoothRms >= 10);

    // Aura circular traseira e ondas acusticas laterais (Ref 2)
    int16_t auraR = 26 + (beatHot ? 2 : 0) + static_cast<int16_t>((bass * 2) / 255);
    oled_.drawCircle(64, 34, auraR, SSD1306_WHITE);
    if (musicPlaying) {
        int16_t waveSpread = static_cast<int16_t>((bass * 6) / 255) + (beatHot ? 2 : 0);
        // Petalas/ondas dinamicas esquerda e direita
        oled_.fillRoundRect(30 - waveSpread, 34, 14 + waveSpread, 7, 3, SSD1306_WHITE);
        oled_.fillRoundRect(24 - waveSpread, 45, 20 + waveSpread, 8, 4, SSD1306_WHITE);
        oled_.fillRoundRect(84, 34, 14 + waveSpread, 7, 3, SSD1306_WHITE);
        oled_.fillRoundRect(84, 45, 20 + waveSpread, 8, 4, SSD1306_WHITE);
    } else {
        oled_.fillRoundRect(33, 46, 11, 7, 3, SSD1306_WHITE);
        oled_.fillRoundRect(84, 46, 11, 7, 3, SSD1306_WHITE);
    }

    // Plataforma inferior
    oled_.drawFastHLine(16, 62, 96, SSD1306_WHITE);
    oled_.fillRoundRect(26, 59, 76, 3, 1, SSD1306_WHITE);

    // Gabinete da caixa de som (pula no beat)
    int16_t cabX = 45;
    int16_t cabY = 8 - (beatHot ? 2 : 0);
    int16_t cabW = 38;
    int16_t cabH = 51;
    oled_.fillRoundRect(cabX - 1, cabY - 1, cabW + 2, cabH + 2, 5, SSD1306_BLACK);
    oled_.drawRoundRect(cabX, cabY, cabW, cabH, 4, SSD1306_WHITE);
    oled_.drawRoundRect(cabX + 1, cabY + 1, cabW - 2, cabH - 2, 3, SSD1306_WHITE);

    // 4 parafusos nos cantos
    oled_.fillCircle(cabX + 5, cabY + 5, 1, SSD1306_WHITE);
    oled_.fillCircle(cabX + cabW - 6, cabY + 5, 1, SSD1306_WHITE);
    oled_.fillCircle(cabX + 5, cabY + cabH - 6, 1, SSD1306_WHITE);
    oled_.fillCircle(cabX + cabW - 6, cabY + cabH - 6, 1, SSD1306_WHITE);

    // Tweeter superior (reage a agudos/batida)
    int16_t twY = cabY + 15;
    int16_t twR = 8 + ((treble > 120 || beatHot) ? 1 : 0);
    oled_.fillCircle(64, twY, twR, SSD1306_WHITE);
    oled_.fillCircle(64, twY, twR - 2, SSD1306_BLACK);
    oled_.fillCircle(64, twY, twR - 4, SSD1306_WHITE);
    oled_.fillCircle(64, twY, 2, SSD1306_BLACK);

    // Subwoofer inferior (bombeia com o grave)
    int16_t wfY = cabY + 36;
    if (state.audioMuted) {
        oled_.drawCircle(64, wfY, 11, SSD1306_WHITE);
        oled_.drawLine(58, wfY - 6, 70, wfY + 6, SSD1306_WHITE);
        oled_.drawLine(70, wfY - 6, 58, wfY + 6, SSD1306_WHITE);
        oled_.fillRect(4, 44, 28, 10, SSD1306_WHITE);
        oled_.setTextColor(SSD1306_BLACK);
        oled_.setCursor(6, 45);
        oled_.print(F("MUTE"));
    } else {
        int16_t wfR = 11 + static_cast<int16_t>((bass * 2) / 255) + (beatHot ? 1 : 0);
        if (wfR > 13) wfR = 13;
        oled_.fillCircle(64, wfY, wfR, SSD1306_WHITE);
        oled_.fillCircle(64, wfY, wfR - 2, SSD1306_BLACK);
        oled_.fillCircle(64, wfY, wfR - 4, SSD1306_WHITE);
        oled_.fillCircle(64, wfY, 3, SSD1306_BLACK);
    }

    // Notas musicais grandes cartoon + brilhos ao tocar
    if (musicPlaying) {
        int16_t bob1 = static_cast<int16_t>(roundf(sinf(now * 0.008f) * 3.0f));
        int16_t bob2 = static_cast<int16_t>(roundf(cosf(now * 0.010f) * 3.0f));
        int16_t sway = static_cast<int16_t>(roundf(sinf(now * 0.006f) * 2.0f));

        oled_.drawBitmap(8 + sway, 15 + bob1, NOTE_BEAM_16x16, 16, 16, SSD1306_WHITE);
        oled_.drawBitmap(28, 2 + bob2, NOTE_SINGLE_12x14, 12, 14, SSD1306_WHITE);
        oled_.drawBitmap(98 - sway, 18 - bob1, NOTE_SINGLE_12x14, 12, 14, SSD1306_WHITE);

        // Estrelinhas e particulas piscando
        if (((now / 220) % 2) == 0) {
            drawSparkle4(oled_, 89, 10, 2);
            drawSparkle4(oled_, 12, 46, 2);
        } else {
            drawSparkle4(oled_, 115, 36, 2);
            oled_.fillCircle(14, 38, 1, SSD1306_WHITE);
        }
        oled_.fillCircle(94, 15, 1, SSD1306_WHITE);
        oled_.fillCircle(114, 48, 1, SSD1306_WHITE);
    } else if (!state.audioMuted) {
        // Silencio: z Z flutuando suave
        uint8_t zStep = (now / 450) % 3;
        oled_.setCursor(96, 30 - zStep * 4);
        oled_.print(F("z"));
        if (zStep >= 1) {
            oled_.setCursor(105, 22 - zStep * 3);
            oled_.print(F("Z"));
        }
        if (zStep >= 2) {
            oled_.setCursor(115, 14);
            oled_.print(F("Z"));
        }
    }

    oled_.display();
}

void DisplayManager::renderOledDjMascot(const AppState& state) {
    uint32_t now = millis();
    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);

    // Micro-badges nos cantos
    if (state.micMuted) {
        oled_.fillRect(0, 0, 22, 9, SSD1306_WHITE);
        oled_.setTextColor(SSD1306_BLACK);
        oled_.setCursor(2, 1);
        oled_.print(F("MIC"));
        oled_.setTextColor(SSD1306_WHITE);
    }
    oled_.setCursor(102, 0);
    if (state.audioMuted) {
        oled_.print(F("MUTE"));
    } else {
        char vbuf[8];
        snprintf(vbuf, sizeof(vbuf), "%3u%%", state.volume);
        oled_.print(vbuf);
    }

    bool beatHot = (now - state.lastBeatMs) < 220;
    bool musicPlaying = (!state.audioMuted && state.visSmoothRms >= 10);
    bool dropMood = musicPlaying && (beatHot || state.visSmoothRms > 150);

    int16_t bobX = 0;
    int16_t bobY = 0;
    if (state.pttActive) {
        bobY = ((now / 180) % 2 == 0) ? -1 : 0;
    } else if (dropMood) {
        bobX = static_cast<int16_t>(roundf(sinf(now * 0.014f) * 5.0f));
        bobY = beatHot ? -2 : static_cast<int16_t>(roundf(fabsf(cosf(now * 0.014f)) * 2.0f));
    } else if (musicPlaying) {
        bobX = static_cast<int16_t>(roundf(sinf(now * 0.007f) * 4.0f));
        bobY = static_cast<int16_t>(roundf(sinf(now * 0.014f) * 1.5f));
    } else {
        bobY = ((now / 700) % 2 == 0) ? 0 : 1;
    }

    const int16_t cx = 64 + bobX;
    const int16_t cy = 35 + bobY;

    // Cabeca com contorno duplo bold (2 px) + fones grandes
    if (!state.pttActive) {
        oled_.drawCircle(cx, cy - 1, 22, SSD1306_WHITE);
        oled_.drawCircle(cx, cy - 1, 23, SSD1306_WHITE);
        oled_.fillRect(cx - 24, cy, 49, 25, SSD1306_BLACK);
        int16_t cupPad = beatHot ? 1 : 0;
        oled_.fillRoundRect(cx - 27 - cupPad, cy - 7, 7, 16, 3, SSD1306_WHITE);
        oled_.fillRoundRect(cx + 21 + cupPad, cy - 7, 7, 16, 3, SSD1306_WHITE);
    }
    oled_.drawCircle(cx, cy, 20, SSD1306_WHITE);
    oled_.drawCircle(cx, cy, 19, SSD1306_WHITE);

    if (state.pttActive) {
        oled_.drawCircle(cx - 7, cy - 4, 3, SSD1306_WHITE);
        oled_.drawCircle(cx + 7, cy - 4, 3, SSD1306_WHITE);
        oled_.fillCircle(cx - 7, cy - 4, 1, SSD1306_WHITE);
        oled_.fillCircle(cx + 7, cy - 4, 1, SSD1306_WHITE);
        oled_.fillCircle(cx, cy + 7, 4, SSD1306_WHITE);
        oled_.setCursor(4, 54);
        oled_.print(F("HANDY"));
        oled_.setCursor(102, 54);
        oled_.print(F("PTT"));
    } else if (state.audioMuted) {
        oled_.fillCircle(cx - 7, cy - 4, 2, SSD1306_WHITE);
        oled_.fillCircle(cx + 7, cy - 4, 2, SSD1306_WHITE);
        oled_.drawLine(cx - 5, cy + 5, cx + 5, cy + 12, SSD1306_WHITE);
        oled_.drawLine(cx + 5, cy + 5, cx - 5, cy + 12, SSD1306_WHITE);
        oled_.setCursor(4, 54);
        oled_.print(F("MUTE"));
    } else if (dropMood) {
        // Oculos escuros largos + boca aberta + notas grandes
        oled_.fillRoundRect(cx - 14, cy - 9, 12, 7, 2, SSD1306_WHITE);
        oled_.fillRoundRect(cx + 2, cy - 9, 12, 7, 2, SSD1306_WHITE);
        oled_.fillRect(cx - 2, cy - 7, 4, 2, SSD1306_WHITE);
        oled_.fillRoundRect(cx - 7, cy + 4, 14, 8, 3, SSD1306_WHITE);
        oled_.fillRect(cx - 7, cy + 3, 14, 2, SSD1306_BLACK);

        int16_t nY1 = 14 + ((now / 120) % 4) * 3;
        int16_t nY2 = 28 - ((now / 140) % 4) * 3;
        oled_.drawBitmap(10, nY1, NOTE_BEAM_16x16, 16, 16, SSD1306_WHITE);
        oled_.drawBitmap(104, nY2, NOTE_SINGLE_12x14, 12, 14, SSD1306_WHITE);
    } else if (musicPlaying) {
        bool blinking = ((now % 3200) < 120);
        if (blinking) {
            oled_.drawFastHLine(cx - 11, cy - 4, 7, SSD1306_WHITE);
            oled_.drawFastHLine(cx + 4, cy - 4, 7, SSD1306_WHITE);
        } else {
            oled_.drawLine(cx - 11, cy - 2, cx - 8, cy - 7, SSD1306_WHITE);
            oled_.drawLine(cx - 8, cy - 7, cx - 4, cy - 2, SSD1306_WHITE);
            oled_.drawLine(cx + 4, cy - 2, cx + 8, cy - 7, SSD1306_WHITE);
            oled_.drawLine(cx + 8, cy - 7, cx + 11, cy - 2, SSD1306_WHITE);
        }
        int16_t mouthH = 3 + (state.visSmoothRms * 5) / 255;
        oled_.drawRoundRect(cx - 6, cy + 4, 12, mouthH + 2, 2, SSD1306_WHITE);

        int16_t floatL = 36 - static_cast<int16_t>((now / 95) % 18);
        int16_t floatR = 36 - static_cast<int16_t>(((now + 900) / 95) % 18);
        oled_.drawBitmap(10, floatL, NOTE_BEAM_16x16, 16, 16, SSD1306_WHITE);
        oled_.drawBitmap(104, floatR, NOTE_SINGLE_12x14, 12, 14, SSD1306_WHITE);
    } else {
        oled_.drawFastHLine(cx - 11, cy - 4, 7, SSD1306_WHITE);
        oled_.drawFastHLine(cx + 4, cy - 4, 7, SSD1306_WHITE);
        oled_.drawLine(cx - 5, cy + 6, cx, cy + 8, SSD1306_WHITE);
        oled_.drawLine(cx, cy + 8, cx + 5, cy + 6, SSD1306_WHITE);

        uint8_t zStep = (now / 450) % 3;
        oled_.setCursor(96, 30 - zStep * 4);
        oled_.print(F("z"));
        if (zStep >= 1) {
            oled_.setCursor(105, 22 - zStep * 3);
            oled_.print(F("Z"));
        }
        if (zStep >= 2) {
            oled_.setCursor(115, 14);
            oled_.print(F("Z"));
        }
    }

    oled_.display();
}

void DisplayManager::renderOledDjDesk(const AppState& state) {
    uint32_t now = millis();
    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);

    // Micro-badges nos cantos
    if (state.micMuted) {
        oled_.fillRect(0, 0, 22, 9, SSD1306_WHITE);
        oled_.setTextColor(SSD1306_BLACK);
        oled_.setCursor(2, 1);
        oled_.print(F("MIC"));
        oled_.setTextColor(SSD1306_WHITE);
    }
    oled_.setCursor(102, 0);
    if (state.audioMuted) {
        oled_.print(F("MUTE"));
    } else {
        char vbuf[8];
        snprintf(vbuf, sizeof(vbuf), "%3u%%", state.volume);
        oled_.print(vbuf);
    }

    if (state.pttActive) {
        int16_t pulse = static_cast<int16_t>((now / 140) % 3);
        oled_.drawRoundRect(56, 12, 16, 26, 7, SSD1306_WHITE);
        oled_.drawRoundRect(57, 13, 14, 24, 6, SSD1306_WHITE);
        for (int16_t gy = 17; gy <= 31; gy += 4) {
            oled_.drawFastHLine(59, gy, 10, SSD1306_WHITE);
        }
        oled_.drawFastVLine(64, 38, 13, SSD1306_WHITE);
        oled_.drawFastHLine(54, 51, 20, SSD1306_WHITE);
        for (int16_t w = 0; w <= pulse; ++w) {
            int16_t off = 14 + w * 6;
            oled_.drawFastVLine(64 - off, 19 - w * 2, 12 + w * 4, SSD1306_WHITE);
            oled_.drawFastVLine(64 + off, 19 - w * 2, 12 + w * 4, SSD1306_WHITE);
        }
        oled_.setCursor(6, 54);
        oled_.print(F("HANDY"));
        oled_.setCursor(102, 54);
        oled_.print(F("PTT"));
        oled_.display();
        return;
    }

    bool isMuted = state.audioMuted;
    bool isSilence = isMuted || (state.visSmoothRms < 10);
    bool isPeak = !isSilence && (((now - state.lastBeatMs) < 220) || state.visSmoothRms > 155);

    const uint8_t* bmp = isSilence ? DJ_OLED_SILENCE_BMP : (isPeak ? DJ_OLED_PEAK_BMP : DJ_OLED_NORMAL_BMP);
    oled_.drawBitmap(0, 0, bmp, 128, 64, SSD1306_WHITE);

    // Barra inferior da mesa de som (6 LEDs em x=55..74, y=57..60)
    static const int16_t LED_XS[6] = {55, 59, 63, 67, 71, 74};
    if (isSilence) {
        // Estado 1 (Silencio): barra parada com os 6 pontos fixos
        for (uint8_t i = 0; i < 6; ++i) {
            oled_.fillRect(LED_XS[i], 58, 1, 2, SSD1306_WHITE);
        }
        if (isMuted) {
            oled_.fillRect(2, 46, 26, 9, SSD1306_WHITE);
            oled_.setTextColor(SSD1306_BLACK);
            oled_.setCursor(4, 47);
            oled_.print(F("MUTE"));
            oled_.setTextColor(SSD1306_WHITE);
        }
    } else if (!isPeak) {
        // Estado 2 (Audio normal): boca mexendo no ritmo do som + barra movendo-se + icones medios
        uint16_t voiceEnergy = (static_cast<uint16_t>(state.visSmooth[4]) +
                                state.visSmooth[5] + state.visSmooth[6] +
                                state.visSmooth[7] + state.visSmoothRms) / 5;
        float syll = 0.40f + 0.60f * (0.5f + 0.5f * sinf(now * 0.024f));
        uint16_t mouthLvl = static_cast<uint16_t>(voiceEnergy * syll);
        uint8_t openFrame = (mouthLvl < 25) ? 0 : ((mouthLvl < 60) ? 1 : ((mouthLvl < 105) ? 2 : 3));

        oled_.fillRect(57, 29, 12, 5, SSD1306_WHITE);
        if (openFrame == 0) {
            oled_.drawFastHLine(60, 31, 6, SSD1306_BLACK);
            oled_.drawPixel(59, 30, SSD1306_BLACK);
            oled_.drawPixel(66, 30, SSD1306_BLACK);
        } else if (openFrame == 1) {
            oled_.fillRect(60, 30, 6, 2, SSD1306_BLACK);
        } else if (openFrame == 2) {
            oled_.fillRect(60, 30, 6, 2, SSD1306_BLACK);
            oled_.drawFastHLine(61, 32, 4, SSD1306_BLACK);
        } else {
            oled_.fillRect(59, 30, 8, 2, SSD1306_BLACK);
            oled_.drawFastHLine(60, 32, 6, SSD1306_BLACK);
            oled_.drawFastHLine(61, 33, 4, SSD1306_BLACK);
        }

        uint8_t step = static_cast<uint8_t>((now / 95) % 10);
        uint8_t pos = (step <= 5) ? step : (10 - step);
        for (uint8_t i = 0; i < 6; ++i) {
            int8_t dist = static_cast<int8_t>(i) - static_cast<int8_t>(pos);
            if (dist < 0) dist = -dist;
            if (dist == 0) {
                oled_.fillRect(LED_XS[i], 58, 2, 2, SSD1306_WHITE);
            } else if (dist == 1) {
                oled_.fillRect(LED_XS[i], 58, 1, 2, SSD1306_WHITE);
            }
        }

        int16_t bob1 = static_cast<int16_t>(roundf(sinf(now * 0.008f) * 2.5f));
        int16_t bob2 = static_cast<int16_t>(roundf(cosf(now * 0.009f) * 2.5f));
        oled_.drawBitmap(7, 15 + bob1, NOTE_SINGLE_12x14, 12, 14, SSD1306_WHITE);
        oled_.drawBitmap(108, 12 + bob2, NOTE_SINGLE_12x14, 12, 14, SSD1306_WHITE);

        for (uint8_t b = 0; b < 3; ++b) {
            int16_t hL = 3 + static_cast<int16_t>((state.visSmooth[b * 2] * 5) / 255);
            int16_t hR = 3 + static_cast<int16_t>((state.visSmooth[8 + b * 2] * 5) / 255);
            oled_.fillRect(5 + b * 4, 60 - hL, 3, hL, SSD1306_WHITE);
            oled_.fillRect(113 + b * 4, 60 - hR, 3, hR, SSD1306_WHITE);
        }
    } else {
        // Estado 3 (Audio no pico): sorriso largo mexendo a boca + barra movendo-se + icones maiores
        uint16_t voiceEnergy = (static_cast<uint16_t>(state.visSmooth[4]) +
                                state.visSmooth[5] + state.visSmooth[6] +
                                state.visSmooth[7] + state.visSmoothRms) / 5;
        float syll = 0.45f + 0.55f * (0.5f + 0.5f * sinf(now * 0.032f));
        uint16_t mouthLvl = static_cast<uint16_t>(voiceEnergy * syll);
        uint8_t openFrame = (mouthLvl < 35) ? 0 : ((mouthLvl < 80) ? 1 : ((mouthLvl < 125) ? 2 : 3));

        oled_.fillRect(57, 29, 12, 5, SSD1306_WHITE);
        if (openFrame == 0) {
            oled_.drawFastHLine(58, 30, 10, SSD1306_BLACK);
            oled_.drawPixel(57, 29, SSD1306_BLACK);
            oled_.drawPixel(68, 29, SSD1306_BLACK);
        } else if (openFrame == 1) {
            oled_.drawFastHLine(57, 29, 12, SSD1306_BLACK);
            oled_.drawPixel(57, 30, SSD1306_BLACK);
            oled_.drawPixel(68, 30, SSD1306_BLACK);
            oled_.drawFastHLine(58, 31, 10, SSD1306_BLACK);
        } else if (openFrame == 2) {
            oled_.drawFastHLine(57, 29, 12, SSD1306_BLACK);
            oled_.drawPixel(57, 30, SSD1306_BLACK);
            oled_.drawPixel(68, 30, SSD1306_BLACK);
            oled_.fillRect(58, 31, 10, 2, SSD1306_BLACK);
        } else {
            oled_.drawFastHLine(57, 29, 12, SSD1306_BLACK);
            oled_.drawPixel(57, 30, SSD1306_BLACK);
            oled_.drawPixel(68, 30, SSD1306_BLACK);
            oled_.fillRect(58, 31, 10, 2, SSD1306_BLACK);
            oled_.drawFastHLine(60, 33, 6, SSD1306_BLACK);
        }

        uint8_t step = static_cast<uint8_t>((now / 75) % 4);
        for (uint8_t i = 0; i < 6; ++i) {
            if (((i + step) % 2) == 0) {
                oled_.fillRect(LED_XS[i], 57, 2, 4, SSD1306_WHITE);
            } else {
                oled_.fillRect(LED_XS[i], 58, 1, 2, SSD1306_WHITE);
            }
        }

        int16_t bob1 = static_cast<int16_t>(roundf(sinf(now * 0.014f) * 3.0f));
        oled_.drawBitmap(4, 10 + bob1, NOTE_BEAM_16x16, 16, 16, SSD1306_WHITE);
        oled_.drawBitmap(107, 8 - bob1, NOTE_BEAM_16x16, 16, 16, SSD1306_WHITE);

        if (((now / 150) % 2) == 0) {
            drawSparkle4(oled_, 25, 16, 2);
            drawSparkle4(oled_, 100, 14, 2);
        } else {
            drawSparkle4(oled_, 24, 30, 2);
            drawSparkle4(oled_, 102, 28, 2);
        }
        oled_.drawPixel(33, 24, SSD1306_WHITE);
        oled_.drawPixel(32, 23, SSD1306_WHITE);
        oled_.drawPixel(91, 24, SSD1306_WHITE);
        oled_.drawPixel(92, 23, SSD1306_WHITE);

        for (uint8_t b = 0; b < 3; ++b) {
            int16_t hL = 6 + static_cast<int16_t>((state.visSmooth[b * 2] * 7) / 255);
            int16_t hR = 6 + static_cast<int16_t>((state.visSmooth[8 + b * 2] * 7) / 255);
            oled_.fillRect(4 + b * 4, 60 - hL, 3, hL, SSD1306_WHITE);
            oled_.fillRect(112 + b * 4, 60 - hR, 3, hR, SSD1306_WHITE);
        }
    }

    oled_.display();
}

void DisplayManager::renderOledDove(const AppState& state) {
    uint32_t now = millis();
    drawOledStatusBadges(oled_, state);
    if (state.pttActive) {
        renderOledPttMicScreen(oled_, now);
        return;
    }

    bool musicPlaying = (!state.audioMuted && state.visSmoothRms >= 10);
    bool beatHot = musicPlaying && (((now - state.lastBeatMs) < 200) || state.visSmoothRms > 155);

    uint8_t frameIdx = 0; // Silencio: parada com as asas erguidas e sem brilhos
    if (musicPlaying) {
        uint16_t stepMs = beatHot ? 95 : 135;
        if ((now - lastDoveStepMs_) >= stepMs) {
            lastDoveStepMs_ = now;
            doveStep_ = (doveStep_ + 1) % 6;
        }
        static const uint8_t FLAP_SEQ[6] = {0, 1, 2, 3, 2, 1};
        frameIdx = FLAP_SEQ[doveStep_];
    } else {
        doveStep_ = 0;
        lastDoveStepMs_ = now;
    }

    oled_.drawBitmap(0, 0, DOVE_OLED_FRAMES[frameIdx], 128, 64, SSD1306_WHITE);

    if (musicPlaying) {
        static const int8_t Y_OFFS[4] = {1, 0, -1, -2};
        int16_t yo = Y_OFFS[frameIdx];

        // Raios de luz pulsantes acima da cabeca da pomba
        static const float RAY_ANGLES[5] = {-2.5307f, -2.0944f, -1.5708f, -1.0472f, -0.6109f};
        const int16_t hx = 64;
        const int16_t hy = 14 + yo;
        uint8_t rayPhase = static_cast<uint8_t>((now / 180) & 1);
        for (uint8_t i = 0; i < 5; ++i) {
            int16_t r0 = 6;
            int16_t r1 = (beatHot || ((i + rayPhase) % 2 == 0)) ? 12 : 9;
            int16_t x0 = hx + static_cast<int16_t>(roundf(cosf(RAY_ANGLES[i]) * r0));
            int16_t y0 = hy + static_cast<int16_t>(roundf(sinf(RAY_ANGLES[i]) * r0));
            int16_t x1 = hx + static_cast<int16_t>(roundf(cosf(RAY_ANGLES[i]) * r1));
            int16_t y1 = hy + static_cast<int16_t>(roundf(sinf(RAY_ANGLES[i]) * r1));
            if (y0 >= 1 && y1 >= 1) {
                oled_.drawLine(x0, y0, x1, y1, SSD1306_WHITE);
            }
        }

        // Brilhos cintilantes nas laterais, abaixo das asas e nos lados do livro
        struct SparkPos { int8_t x; int8_t y; uint8_t phase; };
        static const SparkPos SPARKS[10] = {
            // Laterais externas
            {7, 21, 0}, {120, 21, 1},
            {10, 34, 1}, {117, 34, 0},
            // Abaixo das asas
            {21, 43, 0}, {106, 43, 1},
            {34, 46, 1}, {93, 46, 0},
            // Nos lados do livro
            {22, 55, 0}, {105, 55, 1}
        };
        uint8_t sp = static_cast<uint8_t>((now / 160) & 1);
        for (uint8_t i = 0; i < 10; ++i) {
            bool bright = beatHot || (((sp + SPARKS[i].phase) & 1) == 0);
            if (bright) {
                drawSparkle4(oled_, SPARKS[i].x, SPARKS[i].y, beatHot ? 2 : 1);
            } else {
                oled_.drawPixel(SPARKS[i].x, SPARKS[i].y, SSD1306_WHITE);
            }
        }
        if (beatHot || sp == 0) {
            oled_.drawPixel(31, 59, SSD1306_WHITE);
            oled_.drawPixel(96, 59, SSD1306_WHITE);
        }
    }

    oled_.display();
}

void DisplayManager::renderOledRobot(const AppState& state) {
    uint32_t now = millis();
    drawOledStatusBadges(oled_, state);
    if (state.pttActive) {
        renderOledPttMicScreen(oled_, now);
        return;
    }

    bool musicPlaying = (!state.audioMuted && state.visSmoothRms >= 10);
    bool beatHot = musicPlaying && (((now - state.lastBeatMs) < 190) || state.visSmoothRms > 155);
    int16_t bobY = beatHot ? -1 : 0;

    // Antena no topo
    oled_.drawFastVLine(64, 9 + bobY, 6, SSD1306_WHITE);
    if (beatHot) {
        oled_.fillCircle(64, 7 + bobY, 2, SSD1306_WHITE);
        oled_.drawLine(58, 6 + bobY, 60, 7 + bobY, SSD1306_WHITE);
        oled_.drawLine(68, 7 + bobY, 70, 6 + bobY, SSD1306_WHITE);
    } else {
        oled_.drawCircle(64, 7 + bobY, 2, SSD1306_WHITE);
    }

    // Cabeca + fones laterais + visor do equalizador
    oled_.drawRoundRect(32, 15 + bobY, 65, 41, 7, SSD1306_WHITE);
    oled_.drawRoundRect(33, 16 + bobY, 63, 39, 6, SSD1306_WHITE);
    oled_.fillRoundRect(26, 25 + bobY, 7, 19, 2, SSD1306_WHITE);
    oled_.fillRoundRect(96, 25 + bobY, 7, 19, 2, SSD1306_WHITE);
    oled_.drawRoundRect(38, 21 + bobY, 53, 17, 3, SSD1306_WHITE);

    if (!musicPlaying) {
        bool blink = (now % 3200) < 140;
        if (blink) {
            oled_.drawFastHLine(44, 29 + bobY, 13, SSD1306_WHITE);
            oled_.drawFastHLine(72, 29 + bobY, 13, SSD1306_WHITE);
        } else {
            oled_.fillRoundRect(44, 27 + bobY, 13, 4, 1, SSD1306_WHITE);
            oled_.fillRoundRect(72, 27 + bobY, 13, 4, 1, SSD1306_WHITE);
        }
        oled_.drawRect(45, 43 + bobY, 39, 5, SSD1306_WHITE);
        oled_.drawFastHLine(48, 45 + bobY, 33, SSD1306_WHITE);
    } else {
        // Olhos com equalizador em 4+4 bandas reais
        for (uint8_t i = 0; i < 4; ++i) {
            int16_t hL = 2 + static_cast<int16_t>((state.visSmooth[i * 2] * 10) / 255);
            int16_t hR = 2 + static_cast<int16_t>((state.visSmooth[8 + i * 2] * 10) / 255);
            oled_.fillRect(42 + i * 5, 36 + bobY - hL, 4, hL, SSD1306_WHITE);
            oled_.fillRect(68 + i * 5, 36 + bobY - hR, 4, hR, SSD1306_WHITE);
        }

        // Grade da boca modulada com voz/som
        oled_.drawRect(43, 41 + bobY, 43, 10, SSD1306_WHITE);
        float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(now * 0.025f));
        for (uint8_t i = 0; i < 7; ++i) {
            uint8_t band = state.visSmooth[2 + i];
            int16_t bh = 2 + static_cast<int16_t>((band * 6.0f * pulse) / 255.0f);
            if (bh > 8) bh = 8;
            int16_t my0 = 46 + bobY - bh / 2;
            oled_.fillRect(46 + i * 5, my0, 4, bh, SSD1306_WHITE);
        }
    }

    oled_.drawLine(42, 56 + bobY, 34, 63, SSD1306_WHITE);
    oled_.drawLine(86, 56 + bobY, 94, 63, SSD1306_WHITE);
    oled_.display();
}

void DisplayManager::renderOledRocket(const AppState& state) {
    uint32_t now = millis();
    drawOledStatusBadges(oled_, state);
    if (state.pttActive) {
        renderOledPttMicScreen(oled_, now);
        return;
    }

    uint16_t bass = (static_cast<uint16_t>(state.visSmooth[0]) + state.visSmooth[1] + state.visSmooth[2]) / 3;
    bool musicPlaying = (!state.audioMuted && state.visSmoothRms >= 10);
    bool beatHot = musicPlaying && (((now - state.lastBeatMs) < 190) || state.visSmoothRms > 155);

    uint8_t speed = beatHot ? 6 : (musicPlaying ? 3 : 1);
    rocketScroll_ += speed;

    // Campo de estrelas em parallax (da direita para a esquerda)
    static const uint8_t STAR_SEED_X[9] = {10, 26, 44, 61, 79, 94, 108, 118, 125};
    static const uint8_t STAR_Y[9]      = {14, 51, 21, 10, 56, 15,  30,  52,  39};
    uint8_t streakLen = beatHot ? 7 : (musicPlaying ? 3 : 1);
    for (uint8_t i = 0; i < 9; ++i) {
        int16_t sx = 127 - static_cast<int16_t>((STAR_SEED_X[i] + rocketScroll_ * ((i % 2) + 1)) % 126);
        int16_t sy = STAR_Y[i];
        if (sy < 11 && (sx < 26 || sx > 96)) continue; // Preserva area dos micro-badges
        if (streakLen > 1) {
            oled_.drawFastHLine(max<int16_t>(0, sx - streakLen + 1), sy, streakLen, SSD1306_WHITE);
        } else {
            oled_.drawPixel(sx, sy, SSD1306_WHITE);
        }
    }

    // Planeta anelado no quadrante superior esquerdo (abaixo de MIC)
    const int16_t px = 24;
    const int16_t py = 17;
    oled_.fillCircle(px, py, 4, SSD1306_WHITE);
    oled_.drawLine(px - 8, py + 2, px + 8, py - 2, SSD1306_BLACK);
    oled_.drawLine(px - 8, py + 3, px + 8, py - 1, SSD1306_WHITE);

    // Foguete Cyber apontando para a direita
    int16_t bobY = beatHot ? -2 : (musicPlaying ? static_cast<int16_t>(roundf(sinf(now * 0.01f) * 1.5f))
                                                : static_cast<int16_t>(roundf(sinf(now * 0.004f))));
    int16_t rx = 74 + (beatHot ? 3 : (musicPlaying ? 1 : 0));
    int16_t ry = 35 + bobY;

    // Fuselagem + bico conico
    oled_.fillRect(rx - 22, ry - 8, 28, 17, SSD1306_WHITE);
    oled_.fillRect(rx - 25, ry - 5, 4, 11, SSD1306_WHITE);
    oled_.fillTriangle(rx + 5, ry - 8, rx + 21, ry, rx + 5, ry + 8, SSD1306_WHITE);

    // Aletas superior, inferior e detalhe central
    oled_.fillTriangle(rx - 12, ry - 8, rx - 26, ry - 16, rx - 21, ry - 6, SSD1306_WHITE);
    oled_.fillTriangle(rx - 12, ry + 8, rx - 26, ry + 16, rx - 21, ry + 6, SSD1306_WHITE);
    oled_.drawFastHLine(rx - 25, ry, 13, SSD1306_BLACK);

    // Escotilha
    oled_.fillCircle(rx + 2, ry, 5, SSD1306_BLACK);
    oled_.fillCircle(rx + 2, ry, 3, SSD1306_WHITE);

    // Bocal do propulsor
    oled_.fillRect(rx - 29, ry - 4, 4, 9, SSD1306_WHITE);

    // Chama e aneis de plasma reativos aos graves e beat
    int16_t flicker = static_cast<int16_t>(((now / 70) % 2) * 3);
    int16_t plen = 8 + static_cast<int16_t>((bass * 20) / 255) + (beatHot ? 6 : 0) + (musicPlaying ? flicker : 0);
    if (plen > 36) plen = 36;

    oled_.fillTriangle(rx - 30, ry - 4, rx - 30 - plen, ry, rx - 30, ry + 4, SSD1306_WHITE);
    if (musicPlaying) {
        oled_.fillTriangle(rx - 30, ry - 2, rx - 30 - plen / 2, ry, rx - 30, ry + 2, SSD1306_BLACK);
        int16_t ringX = rx - 35 - plen;
        if (ringX >= 4) {
            oled_.drawCircle(ringX, ry, beatHot ? 4 : 3, SSD1306_WHITE);
        }
        if (beatHot && (ringX - 8) >= 3) {
            oled_.drawCircle(ringX - 8, ry, 2, SSD1306_WHITE);
        }
    }

    oled_.display();
}

void DisplayManager::renderOledVisualizer(const AppState& state) {
    if (state.oledVisMode == 6) {
        renderOledRocket(state);
    } else if (state.oledVisMode == 5) {
        renderOledRobot(state);
    } else if (state.oledVisMode == 4) {
        renderOledDove(state);
    } else if (state.oledVisMode == 3) {
        renderOledDjDesk(state);
    } else if (state.oledVisMode == 1) {
        renderOledSpeaker(state);
    } else {
        renderOledDjMascot(state);
    }
}

void DisplayManager::renderOledP3Ai(const AppState& state) {
    uint32_t now = millis();
    drawOledStatusBadges(oled_, state);

    // Estado 1: Ditando -> Microfone animado com ondas crescentes
    if (state.pttActive) {
        renderOledPttMicScreen(oled_, now);
        return;
    }

    bool thinking = (state.aiStatus == AI_BUSY);
    bool aiDone = (state.aiStatus == AI_DONE);
    bool aiErr = (state.aiStatus == AI_ERROR);

    int16_t cx = thinking ? 48 : 64;
    int16_t bobY = thinking ? static_cast<int16_t>((now / 260) % 2) : 0;
    int16_t topY = 12 + bobY;

    // Antena no topo da cabeca (pisca rapido pensando, suave em repouso)
    oled_.drawFastVLine(cx, topY - 5, 5, SSD1306_WHITE);
    bool tipFill = thinking ? (((now / 150) % 2) == 0) : (((now / 600) % 2) == 0);
    if (tipFill) {
        oled_.fillCircle(cx, topY - 7, 2, SSD1306_WHITE);
    } else {
        oled_.drawCircle(cx, topY - 7, 2, SSD1306_WHITE);
    }
    if (thinking && (((now / 150) % 2) == 0)) {
        oled_.drawLine(cx - 6, topY - 9, cx - 4, topY - 8, SSD1306_WHITE);
        oled_.drawLine(cx + 4, topY - 8, cx + 6, topY - 9, SSD1306_WHITE);
    }

    // Cabeca + orelhas do robozinho de IA
    oled_.drawRoundRect(cx - 22, topY, 45, 33, 6, SSD1306_WHITE);
    oled_.drawRoundRect(cx - 21, topY + 1, 43, 31, 5, SSD1306_WHITE);
    oled_.fillRoundRect(cx - 26, topY + 10, 4, 13, 1, SSD1306_WHITE);
    oled_.fillRoundRect(cx + 23, topY + 10, 4, 13, 1, SSD1306_WHITE);

    // Visor interno dos olhos
    oled_.drawRoundRect(cx - 17, topY + 5, 35, 14, 3, SSD1306_WHITE);

    if (thinking) {
        // Olhos olhando para o balao de pensamento + pupilas alternando
        uint8_t look = static_cast<uint8_t>((now / 220) % 3);
        oled_.drawCircle(cx - 8, topY + 12, 4, SSD1306_WHITE);
        oled_.drawCircle(cx + 8, topY + 12, 4, SSD1306_WHITE);
        oled_.fillCircle(cx - 7 + static_cast<int16_t>(look) / 2, topY + 11, 2, SSD1306_WHITE);
        oled_.fillCircle(cx + 9 + static_cast<int16_t>(look) / 2, topY + 11, 2, SSD1306_WHITE);

        // Boca concentrada em ondinha
        for (int16_t bx = -7; bx <= 7; bx += 4) {
            int16_t by = topY + 25 + (((bx + static_cast<int16_t>(now / 140)) & 1) ? 1 : 0);
            oled_.fillRect(cx + bx - 1, by, 3, 2, SSD1306_WHITE);
        }

        // Balao de pensamento animado a direita do robo
        oled_.fillCircle(cx + 29, topY + 11, 1, SSD1306_WHITE);
        oled_.fillCircle(cx + 34, topY + 6, 2, SSD1306_WHITE);
        oled_.fillRoundRect(cx + 38, 12, 39, 17, 6, SSD1306_WHITE);
        oled_.fillCircle(cx + 46, 12, 5, SSD1306_WHITE);
        oled_.fillCircle(cx + 58, 10, 6, SSD1306_WHITE);
        oled_.fillCircle(cx + 69, 13, 5, SSD1306_WHITE);

        // 3 pontinhos escuros animando dentro do balao branco
        uint8_t dotIdx = static_cast<uint8_t>((now / 240) % 3);
        for (uint8_t d = 0; d < 3; ++d) {
            int16_t dx = cx + 47 + d * 10;
            int16_t dy = (d == dotIdx) ? 18 : 20;
            oled_.fillCircle(dx, dy, (d == dotIdx) ? 2 : 1, SSD1306_BLACK);
        }

        oled_.setCursor(82, 54);
        oled_.print(F("PENSANDO"));
    } else {
        if (aiErr) {
            // Olhos X X + boca triste
            oled_.drawLine(cx - 11, topY + 9, cx - 5, topY + 15, SSD1306_WHITE);
            oled_.drawLine(cx - 5, topY + 9, cx - 11, topY + 15, SSD1306_WHITE);
            oled_.drawLine(cx + 5, topY + 9, cx + 11, topY + 15, SSD1306_WHITE);
            oled_.drawLine(cx + 11, topY + 9, cx + 5, topY + 15, SSD1306_WHITE);
            oled_.drawFastHLine(cx - 6, topY + 25, 13, SSD1306_WHITE);
        } else if (aiDone) {
            // Olhos felizes (^ ^) + sorriso largo
            oled_.drawLine(cx - 11, topY + 13, cx - 8, topY + 9, SSD1306_WHITE);
            oled_.drawLine(cx - 8, topY + 9, cx - 5, topY + 13, SSD1306_WHITE);
            oled_.drawLine(cx + 5, topY + 13, cx + 8, topY + 9, SSD1306_WHITE);
            oled_.drawLine(cx + 8, topY + 9, cx + 11, topY + 13, SSD1306_WHITE);
            oled_.drawFastHLine(cx - 7, topY + 25, 15, SSD1306_WHITE);
            oled_.drawPixel(cx - 8, topY + 24, SSD1306_WHITE);
            oled_.drawPixel(cx + 8, topY + 24, SSD1306_WHITE);
            drawSparkle4(oled_, 22, 22, 2);
            drawSparkle4(oled_, 106, 22, 2);
        } else {
            // Olhos simpaticos piscando + leve sorriso
            bool blink = (now % 3400) < 150;
            if (blink) {
                oled_.drawFastHLine(cx - 12, topY + 12, 8, SSD1306_WHITE);
                oled_.drawFastHLine(cx + 4, topY + 12, 8, SSD1306_WHITE);
            } else {
                oled_.fillRoundRect(cx - 12, topY + 8, 8, 8, 2, SSD1306_WHITE);
                oled_.fillRoundRect(cx + 4, topY + 8, 8, 8, 2, SSD1306_WHITE);
                oled_.drawPixel(cx - 10, topY + 10, SSD1306_BLACK);
                oled_.drawPixel(cx + 6, topY + 10, SSD1306_BLACK);
            }
            oled_.drawFastHLine(cx - 6, topY + 25, 13, SSD1306_WHITE);
            oled_.drawPixel(cx - 7, topY + 24, SSD1306_WHITE);
            oled_.drawPixel(cx + 7, topY + 24, SSD1306_WHITE);
        }

        // Base/ombros discretos + info da IA no rodape
        oled_.drawLine(cx - 14, topY + 33, cx - 22, 52, SSD1306_WHITE);
        oled_.drawLine(cx + 14, topY + 33, cx + 22, 52, SSD1306_WHITE);
        oled_.setCursor(4, 55);
        oled_.print(state.aiModelIdx == 0 ? F("IA:DSK") : F("IA:CLD"));
        oled_.setCursor(92, 55);
        oled_.print(TRANS_DIR_LABELS[state.transDirIdx]);
    }

    oled_.display();
}

void DisplayManager::renderOledP4Pomodoro(const AppState& state) {
    uint32_t now = millis();
    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);

    // Barra superior: Fase + Blocos a esquerda, Knob/Status/Vol a direita
    const char* phaseLbl = (state.uiMode == UI_POMO_TIME_SET)
        ? "AJUSTE"
        : ((state.pomoPhase == POMO_LONG_BREAK)
            ? "LONGA"
            : ((state.pomoPhase == POMO_SHORT_BREAK) ? "PAUSA" : "FOCO"));
    oled_.setCursor(0, 1);
    oled_.print(phaseLbl);
    oled_.print(' ');
    oled_.print(state.pomoCyclesDone);
    oled_.print(F("/4"));

    oled_.setCursor(86, 1);
    if (state.uiMode == UI_POMO_TIME_SET) {
        oled_.print(F("KNOB<>"));
    } else if (state.pomoRunning) {
        oled_.print(F("RODANDO"));
    } else {
        oled_.print(F("PAUSADO"));
    }
    oled_.drawFastHLine(0, 11, 128, SSD1306_WHITE);

    // Pequeno relogio analogico animado a esquerda (cx=26, cy=38, r=20)
    const int16_t cx = 26;
    const int16_t cy = 39;
    const int16_t r = 19;

    // Sininhos no topo do despertador (tremem levemente quando rodando)
    int16_t bellShift = (state.pomoRunning && (((now / 180) % 2) == 0)) ? 1 : 0;
    oled_.drawCircle(cx - 13, cy - 15 - bellShift, 4, SSD1306_WHITE);
    oled_.drawCircle(cx + 13, cy - 15 + bellShift, 4, SSD1306_WHITE);
    oled_.drawFastVLine(cx, cy - r - 3, 3, SSD1306_WHITE);
    oled_.drawFastHLine(cx - 3, cy - r - 3, 7, SSD1306_WHITE);

    oled_.drawCircle(cx, cy, r, SSD1306_WHITE);
    oled_.drawCircle(cx, cy, r - 1, SSD1306_WHITE);
    // Marcadores 12, 3, 6, 9h
    oled_.drawFastVLine(cx, cy - r + 2, 3, SSD1306_WHITE);
    oled_.drawFastVLine(cx, cy + r - 4, 3, SSD1306_WHITE);
    oled_.drawFastHLine(cx - r + 2, cy, 3, SSD1306_WHITE);
    oled_.drawFastHLine(cx + r - 4, cy, 3, SSD1306_WHITE);

    // Ponteiro de progresso (lento, conforme o tempo restante)
    uint16_t total = (state.pomoPhaseTotalSec > 0) ? state.pomoPhaseTotalSec : 1;
    uint16_t rem = min<uint16_t>(state.pomoRemainingSec, total);
    float progAng = -1.5708f + (1.0f - static_cast<float>(rem) / static_cast<float>(total)) * 6.2832f;
    int16_t px = cx + static_cast<int16_t>(roundf(cosf(progAng) * 9.0f));
    int16_t py = cy + static_cast<int16_t>(roundf(sinf(progAng) * 9.0f));
    oled_.drawLine(cx, cy, px, py, SSD1306_WHITE);

    // Ponteiro rapido animado (gira suavemente quando rodando; parado nas 12h/tick lento quando pausado)
    float secAng = -1.5708f;
    if (state.uiMode == UI_POMO_TIME_SET) {
        secAng = -1.5708f + (static_cast<float>(rem % 3600) / 3600.0f) * 6.2832f;
    } else if (state.pomoRunning) {
        secAng = -1.5708f + (static_cast<float>(now % 4000) / 4000.0f) * 6.2832f;
    } else {
        secAng = -1.5708f + (((now / 800) % 2) ? 0.14f : -0.14f);
    }
    int16_t sx = cx + static_cast<int16_t>(roundf(cosf(secAng) * 14.0f));
    int16_t sy = cy + static_cast<int16_t>(roundf(sinf(secAng) * 14.0f));
    oled_.drawLine(cx, cy, sx, sy, SSD1306_WHITE);
    oled_.fillCircle(cx, cy, 2, SSD1306_WHITE);

    // Tempo MM:SS em destaque a direita
    char tbuf[10];
    formatMmSs(state.pomoRemainingSec, tbuf, sizeof(tbuf));
    oled_.setTextSize(2);
    oled_.setCursor(58, 19);
    oled_.print(tbuf);
    oled_.setTextSize(1);

    // Barra de progresso horizontal abaixo do tempo
    oled_.drawRect(56, 40, 68, 7, SSD1306_WHITE);
    int16_t fillW = static_cast<int16_t>((static_cast<uint32_t>(rem) * 64UL) / total);
    if (fillW > 0) {
        oled_.fillRect(58, 42, fillW, 3, SSD1306_WHITE);
    }

    // Linha inferior direita: Preset e Volume/Auto
    uint8_t idx = (state.pomoPresetIdx < NUM_POMO_PRESETS) ? state.pomoPresetIdx : 0;
    oled_.setCursor(56, 53);
    oled_.print(POMO_PRESET_LABELS[idx]);
    oled_.setCursor(98, 53);
    if (state.audioMuted) {
        oled_.print(F("MUTE"));
    } else {
        char vbuf[8];
        snprintf(vbuf, sizeof(vbuf), "%3u%%", state.volume);
        oled_.print(vbuf);
    }

    oled_.display();
}

void DisplayManager::renderOledP5Arcade(const AppState& state, const GameHub& hub) {
    uint32_t now = millis();
    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);

    // Barra superior: P5 ARCADE + Som ou Status
    oled_.setCursor(0, 1);
    oled_.print(F("P5 ARCADE"));
    oled_.setCursor(76, 1);
    if (state.p5GameOver) {
        oled_.print(F("GAME OVER"));
    } else if (state.p5GamePaused) {
        oled_.print(F("PAUSADO"));
    } else {
        char vbuf[12];
        snprintf(vbuf, sizeof(vbuf), "SOM:%3u%%", static_cast<unsigned>(state.p5SoundVolPct));
        oled_.print(vbuf);
    }
    oled_.drawFastHLine(0, 11, 128, SSD1306_WHITE);

    // Emoji Joystick Arcade na esquerda (parado na tela inicial, animado jogando)
    bool playingAnim = state.p5GameActive && !state.p5GamePaused && !state.p5GameOver;
    static const int8_t TILT_SEQ[4] = {-5, 0, 5, 0};
    uint8_t step = static_cast<uint8_t>((now / 170) % 4);
    int8_t tilt = playingAnim ? TILT_SEQ[step] : 0;
    bool btnPressed = playingAnim && ((now / 130) % 2 == 0);

    const int16_t baseX = 5;
    const int16_t baseY = 47;
    const int16_t stickCx = 20;
    const int16_t stickCy = 46;

    // Base do joystick
    oled_.fillRoundRect(baseX, baseY, 32, 13, 2, SSD1306_WHITE);
    oled_.drawFastHLine(baseX + 2, baseY + 2, 28, SSD1306_BLACK);
    // Colar / anel na base
    oled_.fillRect(stickCx - 5, baseY - 2, 11, 3, SSD1306_WHITE);
    // Botao de acao na base do arcade
    int16_t btnY = btnPressed ? (baseY - 1) : (baseY - 3);
    oled_.fillRect(baseX + 24, btnY, 6, btnPressed ? 2 : 4, SSD1306_WHITE);

    // Haste e bola do joystick
    int16_t ballX = stickCx + tilt;
    int16_t ballY = 26 + (tilt != 0 ? 1 : 0);
    oled_.drawLine(stickCx, stickCy - 2, ballX, ballY + 5, SSD1306_WHITE);
    oled_.drawLine(stickCx + 1, stickCy - 2, ballX + 1, ballY + 5, SSD1306_WHITE);
    oled_.fillCircle(ballX, ballY, 7, SSD1306_WHITE);
    oled_.fillCircle(ballX - 2, ballY - 2, 2, SSD1306_BLACK); // brilho da esfera

    if (playingAnim) {
        if ((step % 2) == 0) drawSparkle4(oled_, ballX - 10, ballY - 5, 2);
        else drawSparkle4(oled_, ballX + 10, ballY - 4, 2);
    }

    // Lado direito: Nome do jogo + Pontuacao atual em destaque
    uint8_t sel = (state.p5SelectedGame < NUM_P5_GAMES) ? state.p5SelectedGame : 0;
    oled_.setCursor(46, 15);
    oled_.print(GameHub::meta(sel).shortName);

    uint32_t shownPts = state.p5GameActive ? state.p5Score : state.p5BestScores[sel];
    oled_.setCursor(46, 26);
    oled_.setTextSize(2);
    char pbuf[10];
    snprintf(pbuf, sizeof(pbuf), "%lu", static_cast<unsigned long>(shownPts > 99999 ? 99999 : shownPts));
    oled_.print(pbuf);
    oled_.setTextSize(1);

    oled_.setCursor(46, 46);
    if (state.p5GameActive) {
        char stBuf[18];
        snprintf(stBuf, sizeof(stBuf), "V:%u  FASE:%u",
                 static_cast<unsigned>(state.p5Lives),
                 static_cast<unsigned>(state.p5Stage));
        oled_.print(stBuf);
    } else {
        oled_.print(F("MELHOR SCORE"));
    }

    oled_.setCursor(46, 56);
    char recBuf[18];
    snprintf(recBuf, sizeof(recBuf), "REC:%lu", static_cast<unsigned long>(state.p5BestScores[sel]));
    oled_.print(recBuf);

    (void)hub;
    oled_.display();
}

void DisplayManager::renderOled(const AppState& state, const GameHub& hub) {
    if (!oledReady_) return;

    if (state.currentPage == 1 && state.oledVisMode != 0) {
        renderOledVisualizer(state);
        return;
    }
    if (state.currentPage == 3) {
        renderOledP3Ai(state);
        return;
    }
    if (state.currentPage == 4) {
        renderOledP4Pomodoro(state);
        return;
    }
    if (state.currentPage == 5) {
        renderOledP5Arcade(state, hub);
        return;
    }

    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);

    // Linha 1 (y=0..11): Hora a esquerda + Badge invertido do layout a direita
    oled_.setCursor(0, 2);
    oled_.print(state.clockStr);
    oled_.print(state.pcConnected ? F(" USB") : F(" ---"));

    int16_t badgeW = 40;
    oled_.fillRect(128 - badgeW, 0, badgeW, 12, SSD1306_WHITE);
    oled_.setTextColor(SSD1306_BLACK);
    oled_.setCursor(128 - badgeW + 5, 2);
    oled_.print(state.kbdLayout);
    oled_.setTextColor(SSD1306_WHITE);

    oled_.drawFastHLine(0, 14, 128, SSD1306_WHITE);

    // Linha 2 (y=18..36): Microfone + Volume
    oled_.setCursor(0, 18);
    if (state.micMuted) {
        oled_.fillRect(0, 17, 62, 11, SSD1306_WHITE);
        oled_.setTextColor(SSD1306_BLACK);
        oled_.setCursor(3, 19);
        oled_.print(F("MIC MUTED"));
        oled_.setTextColor(SSD1306_WHITE);
    } else {
        oled_.print(F("MIC: ON"));
    }

    oled_.setCursor(70, 19);
    if (state.audioMuted) {
        oled_.print(F("VOL:MUTE"));
    } else {
        oled_.print(F("VOL:"));
        oled_.print(state.volume);
        oled_.print('%');
    }

    // Barra de volume no OLED
    oled_.drawRect(0, 32, 128, 7, SSD1306_WHITE);
    int16_t vw = static_cast<int16_t>((124 * state.volume) / 100);
    if (!state.audioMuted && vw > 0) {
        oled_.fillRect(2, 34, vw, 3, SSD1306_WHITE);
    }

    oled_.drawFastHLine(0, 44, 128, SSD1306_WHITE);

    // Linha 3 (y=49..63): Status prioritario (PTT > IA > Pomodoro > IA+Traducao)
    oled_.setCursor(0, 50);
    if (state.pttActive) {
        oled_.print(F(">> HANDY OUVINDO <<"));
    } else if (state.aiStatus == AI_BUSY) {
        oled_.print(F("IA: PROCESSANDO..."));
    } else if (state.uiMode == UI_POMO_TIME_SET) {
        char tbuf[10];
        formatMmSs(state.pomoRemainingSec, tbuf, sizeof(tbuf));
        oled_.print(F("KNOB:"));
        oled_.print(tbuf);
        oled_.print(F(" | OK=PLAY"));
    } else if (state.pomoRunning) {
        char tbuf[10];
        formatMmSs(state.pomoRemainingSec, tbuf, sizeof(tbuf));
        if (state.pomoPhase == POMO_LONG_BREAK) {
            oled_.print(F("LONGA "));
        } else if (state.pomoPhase == POMO_SHORT_BREAK) {
            oled_.print(F("PAUSA "));
        } else {
            oled_.print(F("POMO  "));
        }
        oled_.print(tbuf);
        oled_.print(F("  P"));
        oled_.print(state.currentPage);
    } else {
        oled_.print(state.aiModelIdx == 0 ? F("DSK") : F("CLD"));
        oled_.print(F(" | "));
        oled_.print(TRANS_DIR_LABELS[state.transDirIdx]);
        oled_.print(F(" | P"));
        oled_.print(state.currentPage);
    }

    oled_.display();
}
