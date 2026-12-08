#include <Arduino.h>
#include <ArduinoJson.h>
#include "pins.h"
#include "app_state.h"
#include "inputs.h"
#include "feedback.h"
#include "display.h"

static AppState gState;
static InputManager gInputs;
static FeedbackManager gFeedback;
static DisplayManager gDisplay;

static String gSerialLine;

// --- Envio de eventos NDJSON para o PC ---
static void sendJson(const JsonDocument& doc) {
    serializeJson(doc, Serial);
    Serial.println();
}

static void sendHello() {
    JsonDocument doc;
    doc["t"] = "hello";
    doc["fw"] = "1.0.0";
    sendJson(doc);
}

static void sendBtnEvent(uint8_t page, uint8_t id, const char* ev) {
    JsonDocument doc;
    doc["t"] = "btn";
    doc["page"] = page;
    doc["id"] = id;
    doc["ev"] = ev;
    sendJson(doc);
}

static void sendEncDelta(int8_t delta) {
    JsonDocument doc;
    doc["t"] = "enc";
    doc["delta"] = delta;
    sendJson(doc);
}

static void sendEncClick() {
    JsonDocument doc;
    doc["t"] = "enc_btn";
    doc["ev"] = "click";
    sendJson(doc);
}

static void sendOption(uint8_t page, const char* key, const char* val) {
    JsonDocument doc;
    doc["t"] = "opt";
    doc["page"] = page;
    doc["key"] = key;
    doc["val"] = val;
    sendJson(doc);
}

static void sendOptionBool(uint8_t page, const char* key, bool val) {
    JsonDocument doc;
    doc["t"] = "opt";
    doc["page"] = page;
    doc["key"] = key;
    doc["val"] = val;
    sendJson(doc);
}

static void sendPromptSelect(uint8_t idx) {
    JsonDocument doc;
    doc["t"] = "prompt";
    doc["idx"] = idx;
    sendJson(doc);
}

static void sendAgentAction(const char* action) {
    JsonDocument doc;
    doc["t"] = "agent";
    doc["action"] = action;
    sendJson(doc);
}

static void sendPomodoroDone(bool wasBreak) {
    JsonDocument doc;
    doc["t"] = "pomo";
    doc["ev"] = "done";
    doc["phase"] = wasBreak ? "break" : "work";
    sendJson(doc);
}

// --- Helpers de UI ---
static void showToast(const char* msg, ToastLevel lvl = TOAST_INFO, uint32_t ms = 2200) {
    strlcpy(gState.toastMsg, msg, sizeof(gState.toastMsg));
    gState.toastLevel = lvl;
    gState.toastUntilMs = millis() + ms;
    gState.tftDirty = true;
}

static uint8_t currentMenuSize() {
    if (gState.uiMode == UI_PROMPT_PICKER) return gState.promptCount;
    if (gState.uiMode == UI_AGENT_MENU) return 5;
    if (gState.uiMode == UI_MENU_K0) {
        return (gState.currentPage == 3) ? 4 : 5;
    }
    return 0;
}

static void nextPage() {
    gState.currentPage = (gState.currentPage % 3) + 1;
    gState.uiMode = UI_NORMAL;
    gState.menuCursor = 0;
    gState.tftDirty = true;
    gState.oledDirty = true;
    gFeedback.beepPage(gState.buzzerEnabled);
}

static void resetPomodoro(bool toBreak) {
    gState.pomoRunning = false;
    gState.pomoIsBreak = toBreak;
    gState.pomoRemainingSec = toBreak
        ? POMO_BREAK_SEC[gState.pomoPresetIdx]
        : POMO_WORK_SEC[gState.pomoPresetIdx];
    gState.tftDirty = true;
    gState.oledDirty = true;
}

static void handleK0MenuSelect() {
    uint8_t c = gState.menuCursor;
    gFeedback.beepClick(gState.buzzerEnabled);

    if (gState.currentPage == 1) {
        if (c == 0) {
            // Layout Teclado PT-BR <-> US
            sendOption(1, "kbd_layout", "toggle");
            gState.uiMode = UI_LAYOUT_OVERLAY;
            gState.layoutOverlayUntilMs = millis() + 2000;
        } else if (c == 1) {
            gState.meetingAppIdx = (gState.meetingAppIdx + 1) % 4;
            sendOption(1, "meeting_app", MEETING_APP_KEYS[gState.meetingAppIdx]);
        } else if (c == 2) {
            gState.brightnessPct = (gState.brightnessPct >= 100) ? 20 : (gState.brightnessPct + 20);
            gFeedback.setBacklight(gState.brightnessPct);
        } else if (c == 3) {
            gState.buzzerEnabled = !gState.buzzerEnabled;
        } else if (c == 4) {
            nextPage();
            return;
        }
    } else if (gState.currentPage == 2) {
        if (c == 0) {
            gState.aiModelIdx = (gState.aiModelIdx + 1) % 2;
            sendOption(2, "ai_model", AI_MODEL_KEYS[gState.aiModelIdx]);
        } else if (c == 1) {
            gState.transDirIdx = (gState.transDirIdx + 1) % 6;
            sendOption(2, "trans_dir", TRANS_DIR_KEYS[gState.transDirIdx]);
        } else if (c == 2) {
            gState.aiPaste = !gState.aiPaste;
            sendOptionBool(2, "ai_paste", gState.aiPaste);
        } else if (c == 3) {
            gState.agentTargetIdx = (gState.agentTargetIdx + 1) % 3;
            sendOption(2, "agent_target", AGENT_TARGET_KEYS[gState.agentTargetIdx]);
        } else if (c == 4) {
            nextPage();
            return;
        }
    } else {
        if (c == 0) {
            gState.pomoPresetIdx = (gState.pomoPresetIdx + 1) % 3;
            resetPomodoro(false);
        } else if (c == 1) {
            gState.brightnessPct = (gState.brightnessPct >= 100) ? 20 : (gState.brightnessPct + 20);
            gFeedback.setBacklight(gState.brightnessPct);
        } else if (c == 2) {
            gState.buzzerEnabled = !gState.buzzerEnabled;
        } else if (c == 3) {
            nextPage();
            return;
        }
    }

    gState.tftDirty = true;
    gState.oledDirty = true;
}

static void handleAgentMenuSelect() {
    static const char* const ACTIONS[5] = {
        "focus_antigravity",
        "focus_deepseek",
        "focus_claude",
        "send_continue",
        "send_stop"
    };
    if (gState.menuCursor >= 0 && gState.menuCursor < 5) {
        if (gState.menuCursor < 3) {
            gState.agentTargetIdx = static_cast<uint8_t>(gState.menuCursor);
        }
        sendAgentAction(ACTIONS[gState.menuCursor]);
        gFeedback.beepClick(gState.buzzerEnabled);
    }
    gState.uiMode = UI_NORMAL;
    gState.tftDirty = true;
}

// --- Processamento de mensagens vindas do PC ---
static void handlePcLine(const String& line) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, line);
    if (err) return;

    const char* type = doc["t"] | "";
    gState.pcConnected = true;
    gState.lastPcMsgMs = millis();

    if (strcmp(type, "state") == 0) {
        if (doc["vol"].is<int>()) {
            uint8_t newVol = constrain(doc["vol"].as<int>(), 0, 100);
            if (newVol != gState.volume) {
                gState.volume = newVol;
                gState.volOverlayUntilMs = millis() + 2000;
            }
        }
        if (doc["mute"].is<bool>()) {
            bool m = doc["mute"].as<bool>();
            if (m != gState.audioMuted) {
                gState.audioMuted = m;
                gState.volOverlayUntilMs = millis() + 2000;
            }
        }
        if (doc["mic_mute"].is<bool>()) {
            gState.micMuted = doc["mic_mute"].as<bool>();
        }
        if (doc["kbd"].is<const char*>()) {
            const char* kbd = doc["kbd"].as<const char*>();
            if (strcmp(gState.kbdLayout, kbd) != 0) {
                strlcpy(gState.kbdLayout, kbd, sizeof(gState.kbdLayout));
                gState.layoutOverlayUntilMs = millis() + 2200;
                gState.uiMode = UI_LAYOUT_OVERLAY;
            }
        }
        if (doc["audio"].is<const char*>()) {
            strlcpy(gState.audioOutput, doc["audio"].as<const char*>(), sizeof(gState.audioOutput));
        }
        if (doc["time"].is<const char*>()) {
            strlcpy(gState.clockStr, doc["time"].as<const char*>(), sizeof(gState.clockStr));
        }
        if (doc["ai_model"].is<const char*>()) {
            const char* m = doc["ai_model"].as<const char*>();
            for (uint8_t i = 0; i < 2; ++i) {
                if (strcmp(m, AI_MODEL_KEYS[i]) == 0) gState.aiModelIdx = i;
            }
        }
        if (doc["trans_dir"].is<const char*>()) {
            const char* d = doc["trans_dir"].as<const char*>();
            for (uint8_t i = 0; i < 6; ++i) {
                if (strcmp(d, TRANS_DIR_KEYS[i]) == 0) gState.transDirIdx = i;
            }
        }
        if (doc["ai_paste"].is<bool>()) {
            gState.aiPaste = doc["ai_paste"].as<bool>();
        }
        if (doc["meeting_app"].is<const char*>()) {
            const char* a = doc["meeting_app"].as<const char*>();
            for (uint8_t i = 0; i < 4; ++i) {
                if (strcmp(a, MEETING_APP_KEYS[i]) == 0) gState.meetingAppIdx = i;
            }
        }
        if (doc["agent_target"].is<const char*>()) {
            const char* tg = doc["agent_target"].as<const char*>();
            for (uint8_t i = 0; i < 3; ++i) {
                if (strcmp(tg, AGENT_TARGET_KEYS[i]) == 0) gState.agentTargetIdx = i;
            }
        }
        gState.tftDirty = true;
        gState.oledDirty = true;
    } else if (strcmp(type, "prompts") == 0) {
        JsonArray arr = doc["items"].as<JsonArray>();
        uint8_t idx = 0;
        for (JsonVariant v : arr) {
            if (idx >= MAX_PROMPTS) break;
            const char* s = v.as<const char*>();
            if (s) {
                strlcpy(gState.prompts[idx], s, sizeof(gState.prompts[idx]));
                idx++;
            }
        }
        if (idx > 0) gState.promptCount = idx;
        gState.tftDirty = true;
    } else if (strcmp(type, "ai") == 0) {
        const char* st = doc["status"] | "idle";
        const char* msg = doc["msg"] | "";
        strlcpy(gState.aiMsg, msg, sizeof(gState.aiMsg));
        if (strcmp(st, "busy") == 0) {
            gState.aiStatus = AI_BUSY;
        } else if (strcmp(st, "done") == 0) {
            gState.aiStatus = AI_DONE;
            gState.aiAlertUntilMs = millis() + 2600;
            gFeedback.beepAiDone(gState.buzzerEnabled);
            showToast(msg[0] ? msg : "IA pronta!", TOAST_OK, 2600);
        } else if (strcmp(st, "error") == 0) {
            gState.aiStatus = AI_ERROR;
            gState.aiAlertUntilMs = millis() + 2600;
            gFeedback.beepError(gState.buzzerEnabled);
            showToast(msg[0] ? msg : "Erro na IA", TOAST_ERR, 3000);
        } else {
            gState.aiStatus = AI_IDLE;
        }
        gState.tftDirty = true;
        gState.oledDirty = true;
    } else if (strcmp(type, "toast") == 0) {
        const char* msg = doc["msg"] | "";
        const char* lvl = doc["level"] | "info";
        ToastLevel tl = TOAST_INFO;
        if (strcmp(lvl, "ok") == 0) tl = TOAST_OK;
        else if (strcmp(lvl, "warn") == 0) tl = TOAST_WARN;
        else if (strcmp(lvl, "err") == 0) tl = TOAST_ERR;
        showToast(msg, tl, 2400);
    } else if (strcmp(type, "ptt") == 0) {
        gState.pttActive = doc["active"] | false;
        gState.tftDirty = true;
        gState.oledDirty = true;
    }
}

static void pollSerial() {
    while (Serial.available()) {
        char c = static_cast<char>(Serial.read());
        if (c == '\n') {
            gSerialLine.trim();
            if (gSerialLine.length() > 0) {
                handlePcLine(gSerialLine);
            }
            gSerialLine = "";
        } else if (c != '\r' && gSerialLine.length() < 512) {
            gSerialLine += c;
        }
    }
}

// --- Atualizacao de timers locais ---
static void updateTimers() {
    uint32_t now = millis();

    // Fecha overlay de layout quando expirar
    if (gState.uiMode == UI_LAYOUT_OVERLAY && now >= gState.layoutOverlayUntilMs) {
        gState.uiMode = UI_NORMAL;
        gState.tftDirty = true;
    }

    // Limpa status AI_DONE/AI_ERROR apos alerta
    if ((gState.aiStatus == AI_DONE || gState.aiStatus == AI_ERROR) && now >= gState.aiAlertUntilMs) {
        gState.aiStatus = AI_IDLE;
        gState.tftDirty = true;
        gState.oledDirty = true;
    }

    // Redesenha footer quando barra de volume ou toast expirar
    static bool wasVolVis = false;
    static bool wasToastVis = false;
    bool volVis = (now < gState.volOverlayUntilMs);
    bool toastVis = (now < gState.toastUntilMs);
    if ((wasVolVis && !volVis) || (wasToastVis && !toastVis)) {
        gState.tftDirty = true;
    }
    wasVolVis = volVis;
    wasToastVis = toastVis;

    // Tick de 1 segundo do Pomodoro
    if (gState.pomoRunning && (now - gState.pomoLastTickMs) >= 1000) {
        gState.pomoLastTickMs += 1000;
        if (gState.pomoRemainingSec > 0) {
            gState.pomoRemainingSec--;
        }
        if (gState.pomoRemainingSec == 0) {
            bool wasBreak = gState.pomoIsBreak;
            gFeedback.beepPomodoro(gState.buzzerEnabled);
            sendPomodoroDone(wasBreak);
            showToast(wasBreak ? "Pausa encerrada!" : "Pomodoro concluido!", TOAST_OK, 4000);
            resetPomodoro(!wasBreak);
        } else {
            if (gState.currentPage == 3 && gState.uiMode == UI_NORMAL) {
                gState.pomoClockDirty = true;
            }
            gState.oledDirty = true;
        }
    }
}

void setup() {
    Serial.begin(115200);
    gSerialLine.reserve(256);

    gFeedback.begin();
    gInputs.begin();
    gDisplay.begin();

    sendHello();
}

void loop() {
    pollSerial();
    InputEvents ev = gInputs.poll();

    // --- Botao 1 (Fixo nas 3 paginas: Ditado Handy PTT) ---
    if (ev.btn[0] == BTN_DOWN) {
        gState.pttActive = true;
        sendBtnEvent(gState.currentPage, 1, "down");
        gState.tftDirty = true;
        gState.oledDirty = true;
    } else if (ev.btn[0] == BTN_UP) {
        gState.pttActive = false;
        sendBtnEvent(gState.currentPage, 1, "up");
        gState.tftDirty = true;
        gState.oledDirty = true;
    }

    // --- Botao K0: curto = Opcoes da pagina (ou voltar), longo = Proxima pagina ---
    if (ev.k0 == BTN_CLICK) {
        if (gState.uiMode == UI_NORMAL) {
            gState.uiMode = UI_MENU_K0;
            gState.menuCursor = 0;
        } else {
            gState.uiMode = UI_NORMAL;
        }
        gFeedback.beepClick(gState.buzzerEnabled);
        gState.tftDirty = true;
    } else if (ev.k0 == BTN_LONG) {
        nextPage();
    }

    // --- Encoder EC11 ---
    if (ev.encDelta != 0) {
        if (gState.uiMode == UI_MENU_K0 || gState.uiMode == UI_PROMPT_PICKER || gState.uiMode == UI_AGENT_MENU) {
            uint8_t n = currentMenuSize();
            if (n > 0) {
                gState.menuCursor = (gState.menuCursor + ev.encDelta + n) % n;
                gState.tftDirty = true;
            }
        } else {
            // Modo normal: ajusta volume no Windows
            sendEncDelta(ev.encDelta);
            int nextVol = static_cast<int>(gState.volume) + ev.encDelta * 2;
            gState.volume = static_cast<uint8_t>(constrain(nextVol, 0, 100));
            gState.volOverlayUntilMs = millis() + 2200;
            gState.tftDirty = true;
            gState.oledDirty = true;
        }
    }

    if (ev.encSw == BTN_CLICK) {
        if (gState.uiMode == UI_MENU_K0) {
            handleK0MenuSelect();
        } else if (gState.uiMode == UI_PROMPT_PICKER) {
            sendPromptSelect(static_cast<uint8_t>(gState.menuCursor));
            gState.uiMode = UI_NORMAL;
            gFeedback.beepClick(gState.buzzerEnabled);
            gState.tftDirty = true;
        } else if (gState.uiMode == UI_AGENT_MENU) {
            handleAgentMenuSelect();
        } else {
            sendEncClick();
            gState.volOverlayUntilMs = millis() + 2000;
            gFeedback.beepClick(gState.buzzerEnabled);
            gState.tftDirty = true;
        }
    }

    // --- Botoes 2..6 ---
    for (uint8_t i = 1; i < 6; ++i) {
        if (ev.btn[i] == BTN_NONE) continue;
        uint8_t btnId = i + 1; // 2..6

        // Se estiver em algum menu, apertar um botao sai do menu ou trata atalho
        if (gState.uiMode != UI_NORMAL && gState.uiMode != UI_LAYOUT_OVERLAY) {
            gState.uiMode = UI_NORMAL;
            gState.tftDirty = true;
            continue;
        }

        // Tratamentos especiais locais:
        // Pagina 2, Botao 5 -> abre seletor de Prompts Rapidos com Encoder
        if (gState.currentPage == 2 && btnId == 5 && ev.btn[i] == BTN_CLICK) {
            gState.uiMode = UI_PROMPT_PICKER;
            gState.menuCursor = 0;
            gFeedback.beepClick(gState.buzzerEnabled);
            gState.tftDirty = true;
            continue;
        }

        // Pagina 2, Botao 6 (longo) -> abre menu rapido do agente/IA
        if (gState.currentPage == 2 && btnId == 6 && ev.btn[i] == BTN_LONG) {
            gState.uiMode = UI_AGENT_MENU;
            gState.menuCursor = 0;
            gFeedback.beepClick(gState.buzzerEnabled);
            gState.tftDirty = true;
            continue;
        }

        // Pagina 3, Botao 2 -> Pomodoro local (curto: start/pause, longo: reset)
        if (gState.currentPage == 3 && btnId == 2) {
            if (ev.btn[i] == BTN_CLICK) {
                gState.pomoRunning = !gState.pomoRunning;
                gState.pomoLastTickMs = millis();
                gFeedback.beepClick(gState.buzzerEnabled);
                showToast(gState.pomoRunning ? "Pomodoro iniciado" : "Pomodoro pausado", TOAST_INFO, 1600);
                gState.tftDirty = true;
                gState.oledDirty = true;
            } else if (ev.btn[i] == BTN_LONG) {
                resetPomodoro(false);
                gFeedback.beepPage(gState.buzzerEnabled);
                showToast("Pomodoro resetado", TOAST_WARN, 1600);
            }
            continue;
        }

        // Demais botoes -> envia evento para o app Python no Windows
        gFeedback.beepClick(gState.buzzerEnabled);
        sendBtnEvent(gState.currentPage, btnId, ev.btn[i] == BTN_LONG ? "long" : "click");
    }

    updateTimers();
    gFeedback.update(gState);

    if (gState.tftDirty) {
        gDisplay.renderTft(gState);
        gState.tftDirty = false;
        gState.pomoClockDirty = false;
    } else if (gState.pomoClockDirty) {
        gDisplay.renderPomodoroTick(gState);
        gState.pomoClockDirty = false;
    }
    if (gState.oledDirty) {
        gDisplay.renderOled(gState);
        gState.oledDirty = false;
    }
}
