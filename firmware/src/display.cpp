#include "display.h"
#include "pins.h"
#include <Wire.h>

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

static void formatMmSs(uint16_t sec, char* out, size_t len) {
    snprintf(out, len, "%02u:%02u", sec / 60, sec % 60);
}

void DisplayManager::begin() {
    // TFT 2.4" ST7789
    tft_.init();
    tft_.setRotation(TFT_ROTATION);
    tft_.fillScreen(COL_BG);
    footerSprReady_ = (footerSpr_.createSprite(320, 28) != nullptr);

    // OLED 0.96" SSD1306 (I2C 100 kHz — mais estavel em protoboard)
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

void DisplayManager::drawHeader(const AppState& state) {
    tft_.fillRect(0, 0, 320, 30, COL_HEADER);
    tft_.drawFastHLine(0, 30, 320, COL_BORDER);

    const char* pageTitle = "P1: DIA A DIA";
    uint16_t pageCol = COL_BLUE;
    if (state.currentPage == 2) {
        pageTitle = "P2: ASSISTENTE IA";
        pageCol = COL_PURPLE;
    } else if (state.currentPage == 3) {
        pageTitle = "P3: FOCO & MIDIA";
        pageCol = COL_GREEN;
    }

    // Indicador de conexao PC
    tft_.fillCircle(12, 15, 5, state.pcConnected ? COL_GREEN : COL_RED);

    tft_.setTextDatum(ML_DATUM);
    tft_.setTextColor(TFT_WHITE, COL_HEADER);
    tft_.drawString(pageTitle, 24, 15, 2);

    // Pilulas de pagina P1 P2 P3 a direita
    for (uint8_t p = 1; p <= 3; ++p) {
        int16_t x = 230 + (p - 1) * 29;
        bool active = (p == state.currentPage);
        uint16_t bg = active ? pageCol : COL_CARD;
        tft_.fillRoundRect(x, 5, 25, 20, 4, bg);
        char lbl[4];
        snprintf(lbl, sizeof(lbl), "P%u", p);
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(active ? TFT_BLACK : COL_MUTED, bg);
        tft_.drawString(lbl, x + 12, 15, 2);
    }
}

void DisplayManager::drawFooter(const AppState& state) {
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

        int16_t barX = 95, barY = y + 8, barW = 215, barH = 12;
        dst.drawRoundRect(barX, barY, barW, barH, 3, COL_BORDER);
        uint16_t fillCol = state.audioMuted ? COL_RED : COL_CYAN;
        int16_t fillW = static_cast<int16_t>((barW - 4) * state.volume / 100);
        if (fillW > 0) {
            dst.fillRoundRect(barX + 2, barY + 2, fillW, barH - 4, 2, fillCol);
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
            snprintf(info, sizeof(info), "K0: Opcoes (Longo: Pag) | %s", state.kbdLayout);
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

void DisplayManager::drawGridPage(const AppState& state) {
    tft_.fillRect(0, 31, 320, 181, COL_BG);

    // Cores fixas dos 6 cards: B1=Azul, B2=Vermelho, B3=Cinza, B4=Azul, B5=Vermelho, B6=Cinza
    // Botao 1 fixo nas 3 paginas: Ditado Handy PTT
    drawCard(0, "DITADO", state.pttActive ? "OUVINDO!" : "Handy PTT", COL_BLUE, state.pttActive);

    if (state.currentPage == 1) {
        drawCard(1, "HAND", MEETING_APP_LABELS[state.meetingAppIdx], COL_RED, false);
        drawCard(2, state.micMuted ? "MIC MUTE" : "MIC ON", "Global Win", COL_MUTED, state.micMuted);
        drawCard(3, "AUDIO", state.audioOutput, COL_BLUE, false);
        drawCard(4, "RECORTE", "L: Clipb.", COL_RED, false);
        drawCard(5, "CAMERA", "L: Travar", COL_MUTED, false);
    } else if (state.currentPage == 2) {
        drawCard(1, "REVISAR", AI_MODEL_LABELS[state.aiModelIdx], COL_RED, false);
        drawCard(2, "TRADUZIR", TRANS_DIR_LABELS[state.transDirIdx], COL_MUTED, false);
        drawCard(3, "EXPLICAR", "Resumir", COL_BLUE, false);
        drawCard(4, "PROMPTS", "Lista EC11", COL_RED, false);
        drawCard(5, "AGENTE", AGENT_TARGET_LABELS[state.agentTargetIdx], COL_MUTED, false);
    } else {
        char pbuf[12];
        formatMmSs(state.pomoRemainingSec, pbuf, sizeof(pbuf));
        const char* pTitle = state.pomoIsBreak ? "PAUSA" : "POMODORO";
        drawCard(1, pTitle, pbuf, COL_RED, state.pomoRunning);
        drawCard(2, "PLAY", "/ PAUSE", COL_MUTED, false);
        drawCard(3, "ANTERIOR", "L: Desk <", COL_BLUE, false);
        drawCard(4, "PROXIMA", "L: Desk >", COL_RED, false);
        drawCard(5, "JANELAS", "Alt+Tab", COL_MUTED, false);
    }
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
        drawMenuList("OPCOES — PAGINA 1 (DIA A DIA)", items, vals, 5, state.menuCursor);
    } else if (state.currentPage == 2) {
        const char* items[5] = {
            "Modelo IA",
            "Traducao",
            "Acao Pos-IA",
            "Alvo Botao 6",
            "Proxima Pagina"
        };
        const char* vals[5] = {
            AI_MODEL_LABELS[state.aiModelIdx],
            TRANS_DIR_LABELS[state.transDirIdx],
            state.aiPaste ? "Colar" : "Copiar",
            AGENT_TARGET_LABELS[state.agentTargetIdx],
            pgBuf
        };
        drawMenuList("OPCOES — PAGINA 2 (IA)", items, vals, 5, state.menuCursor);
    } else {
        const char* items[4] = {
            "Preset Pomodoro",
            "Brilho TFT",
            "Som Buzzer",
            "Proxima Pagina"
        };
        const char* vals[4] = {
            POMO_PRESET_LABELS[state.pomoPresetIdx],
            brBuf,
            state.buzzerEnabled ? "ON" : "OFF",
            pgBuf
        };
        drawMenuList("OPCOES — PAGINA 3 (FOCO/MIDIA)", items, vals, 4, state.menuCursor);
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

void DisplayManager::renderTft(const AppState& state) {
    bool headerChanged = !hasRenderedOnce_ ||
                         state.currentPage != prevPage_ ||
                         state.pcConnected != prevPcConnected_;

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
                       state.pomoIsBreak != prevPomoBreak_ ||
                       state.aiPaste != prevAiPaste_ ||
                       state.brightnessPct != prevBrightness_ ||
                       state.buzzerEnabled != prevBuzzer_ ||
                       strcmp(state.audioOutput, prevAudioOutput_) != 0 ||
                       strcmp(state.kbdLayout, prevKbdLayout_) != 0;

    if (headerChanged) {
        drawHeader(state);
    }

    if (bodyChanged) {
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
            case UI_NORMAL:
            default:
                drawGridPage(state);
                break;
        }
    }

    drawFooter(state);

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
    prevPomoBreak_ = state.pomoIsBreak;
    prevAiPaste_ = state.aiPaste;
    prevBrightness_ = state.brightnessPct;
    prevBuzzer_ = state.buzzerEnabled;
    strlcpy(prevAudioOutput_, state.audioOutput, sizeof(prevAudioOutput_));
    strlcpy(prevKbdLayout_, state.kbdLayout, sizeof(prevKbdLayout_));
}

void DisplayManager::renderPomodoroTick(const AppState& state) {
    if (state.currentPage != 3 || state.uiMode != UI_NORMAL) return;

    char pbuf[12];
    formatMmSs(state.pomoRemainingSec, pbuf, sizeof(pbuf));

    // Atualiza apenas o texto MM:SS dentro do Card 2 (idx=1: x=111, y=38, w=98)
    uint16_t bg = state.pomoRunning ? COL_RED : COL_CARD;
    uint16_t fg = state.pomoRunning ? TFT_BLACK : COL_MUTED;
    tft_.setTextDatum(MC_DATUM);
    tft_.setTextPadding(84);
    tft_.setTextColor(fg, bg);
    tft_.drawString(pbuf, 111 + 98 / 2, 38 + 62, 2);
    tft_.setTextPadding(0);
}

void DisplayManager::renderOled(const AppState& state) {
    if (!oledReady_) return;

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
    } else if (state.pomoRunning) {
        char tbuf[10];
        formatMmSs(state.pomoRemainingSec, tbuf, sizeof(tbuf));
        oled_.print(state.pomoIsBreak ? F("PAUSA ") : F("POMO  "));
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
