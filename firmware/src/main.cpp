#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include "pins.h"
#include "app_state.h"
#include "inputs.h"
#include "feedback.h"
#include "display.h"
#include "games.h"

static AppState gState;
static InputManager gInputs;
static FeedbackManager gFeedback;
static DisplayManager gDisplay;
static GameHub gGameHub;

static String gSerialLine;
static bool gVisFrameDirty = false;
static bool gP2AnimDirty = false;
static uint32_t gLastLocalVolMs = 0;
static uint32_t gLastOledRenderMs = 0;

static inline bool isPttPage(uint8_t page) {
    return (page == 2 || page == 3);
}

// --- Envio de eventos NDJSON para o PC ---
static void sendJson(const JsonDocument& doc) {
    serializeJson(doc, Serial);
    Serial.println();
}

static void sendHello() {
    JsonDocument doc;
    doc["t"] = "hello";
    doc["fw"] = "1.0.0";
    doc["page"] = gState.currentPage;
    sendJson(doc);
}

static void sendPage(uint8_t page) {
    JsonDocument doc;
    doc["t"] = "page";
    doc["page"] = page;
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

static void sendPomodoroDone(uint8_t wasPhase) {
    JsonDocument doc;
    doc["t"] = "pomo";
    doc["ev"] = "done";
    if (wasPhase == POMO_LONG_BREAK) {
        doc["phase"] = "long_break";
    } else if (wasPhase == POMO_SHORT_BREAK) {
        doc["phase"] = "break";
    } else {
        doc["phase"] = "work";
    }
    sendJson(doc);
}

static uint16_t getPomoPhaseDuration(uint8_t phase, uint8_t presetIdx) {
    uint8_t idx = (presetIdx < NUM_POMO_PRESETS) ? presetIdx : 0;
    if (phase == POMO_LONG_BREAK) return POMO_LONG_BREAK_SEC[idx];
    if (phase == POMO_SHORT_BREAK) return POMO_BREAK_SEC[idx];
    return POMO_WORK_SEC[idx];
}

static const char* getPomoPhaseLabel(uint8_t phase) {
    if (phase == POMO_LONG_BREAK) return "Pausa Longa";
    if (phase == POMO_SHORT_BREAK) return "Pausa Curta";
    return "Foco";
}

// --- Helpers de UI ---
static void showToast(const char* msg, ToastLevel lvl = TOAST_INFO, uint32_t ms = 2200) {
    strlcpy(gState.toastMsg, msg, sizeof(gState.toastMsg));
    gState.toastLevel = lvl;
    gState.toastUntilMs = millis() + ms;
    gState.tftDirty = true;
}

static inline bool p3HasDisplayText() {
    return (gState.p3Text[0] != '\0' && !gState.pttActive && gState.aiStatus != AI_BUSY);
}

static void sendP3Selection(bool active) {
    JsonDocument doc;
    doc["t"] = "p3_sel";
    doc["active"] = active;
    if (active) {
        size_t len = strlen(gState.p3Text);
        if (len > 0 && gState.p3SelStart <= gState.p3SelEnd && gState.p3SelStart < len) {
            size_t endIdx = min<size_t>(gState.p3SelEnd, len - 1);
            size_t count = endIdx - gState.p3SelStart + 1;
            char slice[224];
            if (count >= sizeof(slice)) count = sizeof(slice) - 1;
            memcpy(slice, gState.p3Text + gState.p3SelStart, count);
            slice[count] = '\0';
            doc["text"] = slice;
        } else {
            doc["active"] = false;
            doc["text"] = "";
        }
    } else {
        doc["text"] = "";
    }
    sendJson(doc);
}

static void clearP3Selection(bool notifyPc) {
    bool hadSel = gState.p3HasSelection;
    gState.p3HasSelection = false;
    gState.p3SelAnchor = 0;
    gState.p3SelStart = 0;
    gState.p3SelEnd = 0;
    if (hadSel && notifyPc) {
        sendP3Selection(false);
    }
}

static uint8_t currentMenuSize() {
    if (gState.uiMode == UI_PROMPT_PICKER) return gState.promptCount;
    if (gState.uiMode == UI_AGENT_MENU) return 5;
    if (gState.uiMode == UI_MENU_K0) return (gState.currentPage == 4) ? 6 : 5;
    return 0;
}

static void nextPage() {
    if (gState.pttActive) {
        gState.pttActive = false;
        sendBtnEvent(gState.currentPage, 1, "up");
    }
    if (gState.uiMode == UI_P3_TEXT_SELECT) {
        clearP3Selection(true);
    }
    if (gState.currentPage == 5 && gState.p5GameActive) {
        gGameHub.stopGame(gState, gFeedback);
    }
    gState.currentPage = (gState.currentPage % NUM_PAGES) + 1;
    gInputs.setBtn1RawMode(isPttPage(gState.currentPage));
    gState.uiMode = UI_NORMAL;
    gState.menuCursor = 0;
    gState.tftDirty = true;
    gState.oledDirty = true;
    gFeedback.beepPage(gState.buzzerEnabled);
    sendPage(gState.currentPage);
}

static void resetPomodoro(uint8_t phase, bool autoStart = false) {
    gState.pomoRunning = autoStart;
    gState.pomoPhase = phase;
    uint16_t dur = getPomoPhaseDuration(phase, gState.pomoPresetIdx);
    gState.pomoRemainingSec = dur;
    gState.pomoPhaseTotalSec = dur;
    gState.pomoLastTickMs = millis();
    gState.tftDirty = true;
    gState.oledDirty = true;
}

static void stepPomodoroKnobTime(int8_t delta) {
    int32_t sec = static_cast<int32_t>(gState.pomoRemainingSec);
    int8_t dir = (delta > 0) ? 1 : -1;
    int8_t steps = (delta > 0) ? delta : -delta;
    for (int8_t s = 0; s < steps; ++s) {
        if (dir < 0) {
            if (sec > 60) {
                sec = ((sec - 1) / 60) * 60;
                if (sec < 60) sec = 60;
            } else {
                sec -= 10;
                if (sec < 10) sec = 10;
            }
        } else {
            if (sec < 60) {
                sec = ((sec / 10) + 1) * 10;
                if (sec > 60) sec = 60;
            } else {
                sec = ((sec / 60) + 1) * 60;
                if (sec > 99 * 60) sec = 99 * 60;
            }
        }
    }
    gState.pomoRemainingSec = static_cast<uint16_t>(sec);
    gState.pomoPhaseTotalSec = gState.pomoRemainingSec;
    gState.tftDirty = true;
    gState.oledDirty = true;
}

static void adjustPomodoroMinutes(int16_t deltaMin) {
    int32_t nextSec = static_cast<int32_t>(gState.pomoRemainingSec) + static_cast<int32_t>(deltaMin) * 60;
    if (nextSec < 60) nextSec = 60;
    if (nextSec > 99 * 60) nextSec = 99 * 60;
    gState.pomoRemainingSec = static_cast<uint16_t>(nextSec);
    if (!gState.pomoRunning || gState.pomoRemainingSec > gState.pomoPhaseTotalSec) {
        gState.pomoPhaseTotalSec = gState.pomoRemainingSec;
    }
    gState.tftDirty = true;
    gState.oledDirty = true;

    char msg[24];
    snprintf(msg, sizeof(msg), "%+d min (%um)", deltaMin, static_cast<unsigned>(gState.pomoRemainingSec / 60));
    showToast(msg, TOAST_INFO, 1400);
}

static void enterPomoTimeSelect() {
    gState.uiMode = UI_POMO_TIME_SET;
    gState.pomoRunning = false;
    gFeedback.beepClick(gState.buzzerEnabled);
    showToast("Gire Knob: min | Click: Play", TOAST_INFO, 2000);
    gState.tftDirty = true;
    gState.oledDirty = true;
}

static void handlePage4Button(uint8_t btnId, ButtonEvent ev) {
    bool isLong = (ev == BTN_LONG);
    if (btnId == 1) {
        if (isLong) {
            resetPomodoro(gState.pomoPhase);
            gFeedback.beepPage(gState.buzzerEnabled);
            showToast("Fase resetada", TOAST_WARN, 1600);
        } else {
            gState.pomoRunning = !gState.pomoRunning;
            gState.pomoLastTickMs = millis();
            gFeedback.beepClick(gState.buzzerEnabled);
            const char* msg = gState.pomoRunning
                ? (gState.pomoPhase == POMO_WORK ? "Foco iniciado" : "Pausa iniciada")
                : "Pomodoro pausado";
            showToast(msg, gState.pomoRunning ? TOAST_OK : TOAST_INFO, 1600);
            gState.tftDirty = true;
            gState.oledDirty = true;
        }
    } else if (btnId == 2) {
        if (isLong) {
            gState.pomoAutoContinue = !gState.pomoAutoContinue;
            gFeedback.beepPage(gState.buzzerEnabled);
            showToast(gState.pomoAutoContinue ? "Auto-Avancar: ON" : "Auto-Avancar: OFF", TOAST_INFO, 1600);
            gState.tftDirty = true;
        } else {
            gState.pomoPresetIdx = (gState.pomoPresetIdx + 1) % NUM_POMO_PRESETS;
            resetPomodoro(POMO_WORK);
            gFeedback.beepClick(gState.buzzerEnabled);
            char msg[32];
            snprintf(msg, sizeof(msg), "Preset: %s (%s)",
                     POMO_PRESET_LABELS[gState.pomoPresetIdx],
                     POMO_PRESET_NAMES[gState.pomoPresetIdx]);
            showToast(msg, TOAST_INFO, 1600);
        }
    } else if (btnId == 3) {
        uint8_t nextPhase = isLong
            ? POMO_LONG_BREAK
            : ((gState.pomoPhase == POMO_WORK) ? POMO_SHORT_BREAK : POMO_WORK);
        resetPomodoro(nextPhase);
        if (isLong) {
            gFeedback.beepPage(gState.buzzerEnabled);
        } else {
            gFeedback.beepClick(gState.buzzerEnabled);
        }
        char msg[28];
        snprintf(msg, sizeof(msg), "Fase: %s", getPomoPhaseLabel(nextPhase));
        showToast(msg, TOAST_INFO, 1600);
    } else if (btnId == 4) {
        gFeedback.beepClick(gState.buzzerEnabled);
        adjustPomodoroMinutes(isLong ? -5 : -1);
    } else if (btnId == 5) {
        gFeedback.beepClick(gState.buzzerEnabled);
        adjustPomodoroMinutes(isLong ? 5 : 1);
    } else if (btnId == 6) {
        if (isLong) {
            gState.pomoCyclesDone = 0;
            gState.pomoTotalSessions = 0;
            resetPomodoro(POMO_WORK);
            gFeedback.beepPage(gState.buzzerEnabled);
            showToast("Ciclos zerados!", TOAST_WARN, 1600);
        } else {
            enterPomoTimeSelect();
        }
    }
}

static void handleK0MenuSelect() {
    uint8_t c = gState.menuCursor;
    if (!(gState.currentPage == 4 && c == 1)) {
        gFeedback.beepClick(gState.buzzerEnabled);
    }

    if (gState.currentPage == 1) {
        if (c == 0) {
            gState.visStyle = (gState.visStyle + 1) % NUM_VIS_STYLES;
        } else if (c == 1) {
            gState.visGainIdx = (gState.visGainIdx + 1) % 3;
        } else if (c == 2) {
            gState.oledVisMode = (gState.oledVisMode + 1) % NUM_OLED_MODES;
        } else if (c == 3) {
            gState.visRgbEnabled = !gState.visRgbEnabled;
        } else if (c == 4) {
            nextPage();
            return;
        }
    } else if (gState.currentPage == 2) {
        if (c == 0) {
            // Layout Teclado PT-BR <-> US
            sendOption(2, "kbd_layout", "toggle");
            gState.uiMode = UI_LAYOUT_OVERLAY;
            gState.layoutOverlayUntilMs = millis() + 2000;
        } else if (c == 1) {
            gState.meetingAppIdx = (gState.meetingAppIdx + 1) % 4;
            sendOption(2, "meeting_app", MEETING_APP_KEYS[gState.meetingAppIdx]);
        } else if (c == 2) {
            gState.brightnessPct = (gState.brightnessPct >= 100) ? 20 : (gState.brightnessPct + 20);
            gFeedback.setBacklight(gState.brightnessPct);
        } else if (c == 3) {
            gState.buzzerEnabled = !gState.buzzerEnabled;
        } else if (c == 4) {
            nextPage();
            return;
        }
    } else if (gState.currentPage == 3) {
        if (c == 0) {
            gState.aiModelIdx = (gState.aiModelIdx + 1) % 2;
            sendOption(3, "ai_model", AI_MODEL_KEYS[gState.aiModelIdx]);
        } else if (c == 1) {
            gState.transDirIdx = (gState.transDirIdx + 1) % 6;
            sendOption(3, "trans_dir", TRANS_DIR_KEYS[gState.transDirIdx]);
        } else if (c == 2) {
            gState.buzzerEnabled = !gState.buzzerEnabled;
        } else if (c == 3) {
            gState.uiMode = UI_AGENT_MENU;
            gState.menuCursor = 0;
            gState.tftDirty = true;
            return;
        } else if (c == 4) {
            nextPage();
            return;
        }
    } else if (gState.currentPage == 4) {
        if (c == 0) {
            gState.pomoPresetIdx = (gState.pomoPresetIdx + 1) % NUM_POMO_PRESETS;
            resetPomodoro(POMO_WORK);
        } else if (c == 1) {
            gState.pomoSoundIdx = (gState.pomoSoundIdx + 1) % NUM_POMO_SOUNDS;
            gFeedback.beepPomodoro(gState.buzzerEnabled, gState.pomoSoundIdx, true);
        } else if (c == 2) {
            gState.pomoAutoContinue = !gState.pomoAutoContinue;
        } else if (c == 3) {
            gState.brightnessPct = (gState.brightnessPct >= 100) ? 20 : (gState.brightnessPct + 20);
            gFeedback.setBacklight(gState.brightnessPct);
        } else if (c == 4) {
            gState.buzzerEnabled = !gState.buzzerEnabled;
        } else if (c == 5) {
            nextPage();
            return;
        }
    } else {
        if (c == 0) {
            gState.p5SoundVolPct = (gState.p5SoundVolPct >= 100) ? 0 : (gState.p5SoundVolPct + 20);
            if (gState.p5SoundVolPct > 0) {
                gState.p5LastSoundVolPct = gState.p5SoundVolPct;
                gFeedback.playGameTone(1046, 55, gState.p5SoundVolPct, true);
            }
        } else if (c == 1) {
            gState.brightnessPct = (gState.brightnessPct >= 100) ? 20 : (gState.brightnessPct + 20);
            gFeedback.setBacklight(gState.brightnessPct);
        } else if (c == 2) {
            gState.buzzerEnabled = !gState.buzzerEnabled;
        } else if (c == 3) {
            for (uint8_t i = 0; i < NUM_P5_GAMES; ++i) gState.p5BestScores[i] = 0;
            showToast("Recordes zerados!", TOAST_WARN, 1500);
        } else if (c == 4) {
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

static int8_t hexNibble(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

// --- Processamento de mensagens vindas do PC ---
static void handlePcLine(const String& line) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, line);
    if (err) return;

    const char* type = doc["t"] | "";
    bool wasConnected = gState.pcConnected;
    gState.pcConnected = true;
    gState.lastPcMsgMs = millis();

    if (strcmp(type, "state") == 0) {
        bool oledChanged = !wasConnected;
        if (doc["vol"].is<int>() && (millis() - gLastLocalVolMs) >= 350) {
            uint8_t newVol = constrain(doc["vol"].as<int>(), 0, 100);
            if (newVol != gState.volume) {
                gState.volume = newVol;
                gState.volOverlayUntilMs = millis() + 2000;
                oledChanged = true;
            }
        }
        if (doc["mute"].is<bool>()) {
            bool m = doc["mute"].as<bool>();
            if (m != gState.audioMuted) {
                gState.audioMuted = m;
                gState.volOverlayUntilMs = millis() + 2000;
                oledChanged = true;
            }
        }
        if (doc["mic_mute"].is<bool>()) {
            bool mm = doc["mic_mute"].as<bool>();
            if (mm != gState.micMuted) {
                gState.micMuted = mm;
                oledChanged = true;
            }
        }
        if (doc["kbd"].is<const char*>()) {
            const char* kbd = doc["kbd"].as<const char*>();
            if (strcmp(gState.kbdLayout, kbd) != 0) {
                strlcpy(gState.kbdLayout, kbd, sizeof(gState.kbdLayout));
                gState.layoutOverlayUntilMs = millis() + 2200;
                gState.uiMode = UI_LAYOUT_OVERLAY;
                oledChanged = true;
            }
        }
        if (doc["audio"].is<const char*>()) {
            strlcpy(gState.audioOutput, doc["audio"].as<const char*>(), sizeof(gState.audioOutput));
        }
        if (doc["time"].is<const char*>()) {
            const char* tm = doc["time"].as<const char*>();
            if (strcmp(gState.clockStr, tm) != 0) {
                strlcpy(gState.clockStr, tm, sizeof(gState.clockStr));
                oledChanged = true;
            }
        }
        if (doc["ai_model"].is<const char*>()) {
            const char* m = doc["ai_model"].as<const char*>();
            for (uint8_t i = 0; i < 2; ++i) {
                if (strcmp(m, AI_MODEL_KEYS[i]) == 0 && gState.aiModelIdx != i) {
                    gState.aiModelIdx = i;
                    oledChanged = true;
                }
            }
        }
        if (doc["trans_dir"].is<const char*>()) {
            const char* d = doc["trans_dir"].as<const char*>();
            for (uint8_t i = 0; i < 6; ++i) {
                if (strcmp(d, TRANS_DIR_KEYS[i]) == 0 && gState.transDirIdx != i) {
                    gState.transDirIdx = i;
                    oledChanged = true;
                }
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
        if (doc["sync"] | false) {
            sendPage(gState.currentPage);
            oledChanged = true;
        }
        gState.tftDirty = true;
        if (oledChanged) {
            gState.oledDirty = true;
        }
    } else if (strcmp(type, "vis") == 0) {
        static const uint8_t GAIN_NUM[3] = {2, 3, 4}; // /2 => 1.0x, 1.5x, 2.0x
        uint8_t gNum = GAIN_NUM[gState.visGainIdx % 3];
        const char* bHex = doc["b"] | "";
        size_t bLen = strlen(bHex);

        for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
            uint8_t rawVal = 0;
            if ((i * 2 + 1) < bLen) {
                int8_t hi = hexNibble(bHex[i * 2]);
                int8_t lo = hexNibble(bHex[i * 2 + 1]);
                if (hi >= 0 && lo >= 0) {
                    rawVal = static_cast<uint8_t>((hi << 4) | lo);
                }
            }
            uint16_t scaled = (static_cast<uint16_t>(rawVal) * gNum) / 2;
            gState.visTarget[i] = static_cast<uint8_t>(min<uint16_t>(255, scaled));
        }

        int rawRms = doc["rms"] | 0;
        uint16_t scaledRms = (static_cast<uint16_t>(constrain(rawRms, 0, 255)) * gNum) / 2;
        gState.visRms = static_cast<uint8_t>(min<uint16_t>(255, scaledRms));

        if ((doc["beat"] | 0) > 0) {
            gState.visBeat = true;
            gState.lastBeatMs = millis();
        }
        gState.lastVisPacketMs = millis();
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
    } else if (strcmp(type, "ai_text") == 0) {
        const char* src = doc["src"] | "ai";
        const char* txt = doc["text"] | "";
        gState.p3TextSource = (strcmp(src, "dict") == 0) ? P3_SRC_DICT : P3_SRC_AI;
        strlcpy(gState.p3Text, txt, sizeof(gState.p3Text));
        gState.p3TextSeq++;
        gState.p3Cursor = 0;
        clearP3Selection(false);
        if (gState.uiMode == UI_P3_TEXT_CURSOR || gState.uiMode == UI_P3_TEXT_SELECT) {
            gState.uiMode = UI_NORMAL;
        }
        gState.tftDirty = true;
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
            uint8_t wasPhase = gState.pomoPhase;
            gFeedback.beepPomodoro(gState.buzzerEnabled, gState.pomoSoundIdx, false);
            sendPomodoroDone(wasPhase);
            uint8_t nextPhase = POMO_WORK;
            if (wasPhase == POMO_WORK) {
                gState.pomoTotalSessions++;
                gState.pomoCyclesDone++;
                if (gState.pomoCyclesDone >= 4) {
                    nextPhase = POMO_LONG_BREAK;
                    showToast("Bloco 4/4! Pausa longa!", TOAST_OK, 4000);
                } else {
                    nextPhase = POMO_SHORT_BREAK;
                    showToast("Pomodoro concluido!", TOAST_OK, 4000);
                }
            } else {
                if (wasPhase == POMO_LONG_BREAK) {
                    gState.pomoCyclesDone = 0;
                }
                nextPhase = POMO_WORK;
                showToast("Pausa encerrada!", TOAST_OK, 4000);
            }
            resetPomodoro(nextPhase, gState.pomoAutoContinue);
        } else {
            if (gState.currentPage == 4 && gState.uiMode == UI_NORMAL) {
                gState.pomoClockDirty = true;
            }
            gState.oledDirty = true;
        }
    }

    // Fisica suave e animacao do Visualizador (Pagina 1)
    static uint32_t lastVisStepMs = 0;
    static uint32_t lastOledVisMs = 0;

    if (gState.currentPage == 1) {
        if ((now - lastVisStepMs) >= 35) {
            lastVisStepMs = now;
            gState.visPhase += 7;

            if ((now - gState.lastVisPacketMs) > 550) {
                gState.visRms = 0;
                gState.visBeat = false;
                for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
                    float w = sinf(gState.visPhase * 0.05f + i * 0.45f);
                    gState.visTarget[i] = static_cast<uint8_t>(6.0f + 3.0f * w);
                }
            }

            for (uint8_t i = 0; i < NUM_VIS_BANDS; ++i) {
                uint8_t cur = gState.visSmooth[i];
                uint8_t tgt = gState.visTarget[i];
                if (tgt > cur) {
                    cur = static_cast<uint8_t>((static_cast<uint16_t>(cur) + static_cast<uint16_t>(tgt) * 2) / 3);
                } else {
                    cur = (cur > 8) ? (cur - 8) : 0;
                    if (cur < tgt) cur = tgt;
                }
                gState.visSmooth[i] = cur;

                if (cur >= gState.visPeak[i]) {
                    gState.visPeak[i] = cur;
                    gState.visPeakHold[i] = 10;
                } else if (gState.visPeakHold[i] > 0) {
                    gState.visPeakHold[i]--;
                } else {
                    gState.visPeak[i] = (gState.visPeak[i] > 4) ? (gState.visPeak[i] - 4) : 0;
                }
            }

            if (gState.visRms > gState.visSmoothRms) {
                gState.visSmoothRms = static_cast<uint8_t>(
                    (static_cast<uint16_t>(gState.visSmoothRms) + static_cast<uint16_t>(gState.visRms) * 2) / 3
                );
            } else {
                gState.visSmoothRms = (gState.visSmoothRms > 6) ? (gState.visSmoothRms - 6) : 0;
            }

            if (gState.uiMode == UI_NORMAL) {
                gVisFrameDirty = true;
            }
        }

        if (gState.oledVisMode != 0 && (now - lastOledVisMs) >= 75) {
            lastOledVisMs = now;
            gState.oledDirty = true;
        }
    } else if (gState.currentPage == 2 && gState.uiMode == UI_NORMAL) {
        static uint32_t lastP2AnimMs = 0;
        if ((now - lastP2AnimMs) >= 85) {
            lastP2AnimMs = now;
            gP2AnimDirty = true;
        }
    } else if (gState.currentPage == 3) {
        if ((now - lastOledVisMs) >= 120) {
            lastOledVisMs = now;
            gState.oledDirty = true;
        }
    } else if (gState.currentPage == 4) {
        if ((now - lastOledVisMs) >= 150) {
            lastOledVisMs = now;
            gState.oledDirty = true;
        }
    } else if (gState.currentPage == 5 && gState.uiMode == UI_NORMAL) {
        if (gState.p5GameActive) {
            gGameHub.tick(gState, gInputs, gFeedback);
            if (!gState.p5GamePaused && !gState.p5GameOver && (now - lastOledVisMs) >= 160) {
                lastOledVisMs = now;
                gState.oledDirty = true;
            }
        }
    }
}

static void adjustP5GameVolume(int8_t deltaPct) {
    int16_t next = static_cast<int16_t>(gState.p5SoundVolPct) + deltaPct;
    if (next < 0) next = 0;
    if (next > 100) next = 100;
    gState.p5SoundVolPct = static_cast<uint8_t>(next);
    if (gState.p5SoundVolPct > 0) {
        gState.p5LastSoundVolPct = gState.p5SoundVolPct;
        if (gState.buzzerEnabled) {
            gFeedback.playGameTone(880 + gState.p5SoundVolPct * 4, 55, gState.p5SoundVolPct, true);
        }
    } else {
        gFeedback.stopAllTones();
    }
    char msg[28];
    if (gState.p5SoundVolPct == 0) {
        strlcpy(msg, "Som Jogos: MUDO", sizeof(msg));
    } else {
        snprintf(msg, sizeof(msg), "Som Jogos: %u%%", static_cast<unsigned>(gState.p5SoundVolPct));
    }
    showToast(msg, TOAST_INFO, 1400);
    gState.tftDirty = true;
    gState.oledDirty = true;
}

void setup() {
    Serial.setRxBufferSize(1024);
    Serial.begin(115200);
    gSerialLine.reserve(512);

    gFeedback.begin();
    gInputs.begin();
    gInputs.setBtn1RawMode(isPttPage(gState.currentPage));
    gDisplay.begin();

    sendHello();
}

void loop() {
    pollSerial();
    InputEvents ev = gInputs.poll();

    // --- Botao 1 em P2..P3: Ditado Handy PTT ---
    if (isPttPage(gState.currentPage)) {
        if (ev.btn[0] == BTN_DOWN) {
            if (gState.uiMode == UI_P3_TEXT_CURSOR || gState.uiMode == UI_P3_TEXT_SELECT) {
                gState.uiMode = UI_NORMAL;
            }
            clearP3Selection(true);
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
    }

    // --- Botao K0: curto = Opcoes/Selecao P3/voltar, longo = Proxima pagina ---
    if (ev.k0 == BTN_CLICK) {
        if (gState.uiMode == UI_P3_TEXT_CURSOR) {
            gState.p3SelAnchor = gState.p3Cursor;
            gState.p3SelStart = gState.p3Cursor;
            gState.p3SelEnd = gState.p3Cursor;
            gState.p3HasSelection = true;
            gState.uiMode = UI_P3_TEXT_SELECT;
            gFeedback.beepClick(gState.buzzerEnabled);
            showToast("Selecao: gire Knob | K0:OK", TOAST_INFO, 1700);
            gState.tftDirty = true;
        } else if (gState.uiMode == UI_P3_TEXT_SELECT) {
            gState.p3HasSelection = true;
            gState.uiMode = UI_NORMAL;
            sendP3Selection(true);
            gFeedback.beepPage(gState.buzzerEnabled);
            uint16_t selLen = (gState.p3SelEnd >= gState.p3SelStart) ? (gState.p3SelEnd - gState.p3SelStart + 1) : 0;
            char msg[32];
            snprintf(msg, sizeof(msg), "Selecionado: %u ch", static_cast<unsigned>(selLen));
            showToast(msg, TOAST_OK, 1800);
            gState.tftDirty = true;
        } else if (gState.currentPage == 5 && gState.p5GameActive && gState.uiMode == UI_NORMAL) {
            gGameHub.stopGame(gState, gFeedback);
            gFeedback.beepClick(gState.buzzerEnabled);
            showToast("Jogo encerrado", TOAST_INFO, 1400);
        } else if (gState.uiMode == UI_NORMAL) {
            gState.uiMode = UI_MENU_K0;
            gState.menuCursor = 0;
            gFeedback.beepClick(gState.buzzerEnabled);
            gState.tftDirty = true;
            gState.oledDirty = true;
        } else {
            gState.uiMode = UI_NORMAL;
            gFeedback.beepClick(gState.buzzerEnabled);
            gState.tftDirty = true;
            gState.oledDirty = true;
        }
    } else if (ev.k0 == BTN_LONG) {
        nextPage();
    }

    // --- Pagina 5 (Jogo Ativo): todos os controles vao direto para o jogo ---
    if (gState.currentPage == 5 && gState.p5GameActive && gState.uiMode == UI_NORMAL) {
        gGameHub.handleInput(gState, ev, gInputs, gFeedback);
    } else {
        // --- Encoder EC11 ---
        if (ev.encDelta != 0) {
            if (gState.uiMode == UI_P3_TEXT_CURSOR || gState.uiMode == UI_P3_TEXT_SELECT) {
                size_t len = strlen(gState.p3Text);
                if (len > 0) {
                    int32_t nextCur = static_cast<int32_t>(gState.p3Cursor) + ev.encDelta;
                    if (nextCur < 0) nextCur = 0;
                    if (nextCur >= static_cast<int32_t>(len)) nextCur = static_cast<int32_t>(len - 1);
                    uint16_t cur = static_cast<uint16_t>(nextCur);
                    if (cur != gState.p3Cursor || gState.uiMode == UI_P3_TEXT_SELECT) {
                        gState.p3Cursor = cur;
                        if (gState.uiMode == UI_P3_TEXT_SELECT) {
                            gState.p3SelStart = min(gState.p3SelAnchor, cur);
                            gState.p3SelEnd = max(gState.p3SelAnchor, cur);
                        }
                        gState.tftDirty = true;
                    }
                }
            } else if (gState.uiMode == UI_POMO_TIME_SET) {
                stepPomodoroKnobTime(ev.encDelta);
            } else if (gState.uiMode == UI_MENU_K0 || gState.uiMode == UI_PROMPT_PICKER || gState.uiMode == UI_AGENT_MENU) {
                uint8_t n = currentMenuSize();
                if (n > 0) {
                    int16_t next = (static_cast<int16_t>(gState.menuCursor) + ev.encDelta) % static_cast<int16_t>(n);
                    if (next < 0) next += n;
                    gState.menuCursor = static_cast<int8_t>(next);
                    gState.tftDirty = true;
                }
            } else if (gState.currentPage == 5 && !gState.p5GameActive) {
                int16_t next = (static_cast<int16_t>(gState.p5SelectedGame) + ev.encDelta) % static_cast<int16_t>(NUM_P5_GAMES);
                if (next < 0) next += NUM_P5_GAMES;
                gState.p5SelectedGame = static_cast<uint8_t>(next);
                if (gState.buzzerEnabled && gState.p5SoundVolPct > 0) {
                    gFeedback.playGameTone(1240, 22, gState.p5SoundVolPct, true);
                }
                gState.tftDirty = true;
                gState.oledDirty = true;
            } else {
                // Modo normal: ajusta volume no Windows
                sendEncDelta(ev.encDelta);
                gLastLocalVolMs = millis();
                int nextVol = static_cast<int>(gState.volume) + ev.encDelta * 2;
                gState.volume = static_cast<uint8_t>(constrain(nextVol, 0, 100));
                gState.volOverlayUntilMs = millis() + 2200;
                gState.tftDirty = true;
                gState.oledDirty = true;
            }
        }

        if (ev.encSw == BTN_CLICK) {
            if (gState.uiMode == UI_P3_TEXT_CURSOR || gState.uiMode == UI_P3_TEXT_SELECT) {
                clearP3Selection(true);
                gState.uiMode = UI_NORMAL;
                gFeedback.beepClick(gState.buzzerEnabled);
                showToast("Exibicao P3", TOAST_INFO, 1200);
                gState.tftDirty = true;
            } else if (gState.uiMode == UI_NORMAL && gState.currentPage == 3 && gState.p3HasSelection) {
                clearP3Selection(true);
                gFeedback.beepClick(gState.buzzerEnabled);
                showToast("Selecao limpa", TOAST_INFO, 1200);
                gState.tftDirty = true;
            } else if (gState.uiMode == UI_NORMAL && gState.currentPage == 3 && p3HasDisplayText()) {
                size_t len = strlen(gState.p3Text);
                if (gState.p3Cursor >= len) gState.p3Cursor = 0;
                gState.p3HasSelection = false;
                gState.uiMode = UI_P3_TEXT_CURSOR;
                gFeedback.beepClick(gState.buzzerEnabled);
                showToast("Knob:Cursor | K0:Selecionar", TOAST_INFO, 1800);
                gState.tftDirty = true;
            } else if (gState.uiMode == UI_POMO_TIME_SET) {
                gState.uiMode = UI_NORMAL;
                gState.pomoRunning = true;
                gState.pomoLastTickMs = millis();
                gFeedback.beepPage(gState.buzzerEnabled);
                showToast(gState.pomoPhase == POMO_WORK ? "Foco iniciado!" : "Pausa iniciada!", TOAST_OK, 1600);
                gState.tftDirty = true;
                gState.oledDirty = true;
            } else if (gState.uiMode == UI_MENU_K0) {
                handleK0MenuSelect();
            } else if (gState.uiMode == UI_PROMPT_PICKER) {
                sendPromptSelect(static_cast<uint8_t>(gState.menuCursor));
                gState.uiMode = UI_NORMAL;
                gFeedback.beepClick(gState.buzzerEnabled);
                gState.tftDirty = true;
            } else if (gState.uiMode == UI_AGENT_MENU) {
                handleAgentMenuSelect();
            } else if (gState.currentPage == 4) {
                enterPomoTimeSelect();
            } else if (gState.currentPage == 5 && !gState.p5GameActive) {
                gGameHub.startGame(gState, gFeedback);
            } else {
                sendEncClick();
                gState.volOverlayUntilMs = millis() + 2000;
                gFeedback.beepClick(gState.buzzerEnabled);
                gState.tftDirty = true;
            }
        }

        // --- Botoes 1..6 (B1 entra aqui em P1, P4 e P5 Home; em P2..P3 B1 e PTT acima) ---
        for (uint8_t i = 0; i < 6; ++i) {
            if (isPttPage(gState.currentPage) && i == 0) continue;
            if (ev.btn[i] == BTN_NONE) continue;
            uint8_t btnId = i + 1; // 1..6

            // Se estiver em algum menu/selecao, apertar um botao sai para o modo normal
            if (gState.uiMode != UI_NORMAL && gState.uiMode != UI_LAYOUT_OVERLAY) {
                if (gState.uiMode == UI_P3_TEXT_SELECT) {
                    clearP3Selection(true);
                }
                gState.uiMode = UI_NORMAL;
                gState.tftDirty = true;
                gState.oledDirty = true;
                continue;
            }

            // Tratamentos especiais locais:
            // Pagina 1, Botao 2 (longo) -> Liga/Desliga VU ritmico dos 3 LEDs local
            if (gState.currentPage == 1 && btnId == 2 && ev.btn[i] == BTN_LONG) {
                gState.visRgbEnabled = !gState.visRgbEnabled;
                gFeedback.beepPage(gState.buzzerEnabled);
                showToast(gState.visRgbEnabled ? "LEDs Ritmicos: ON" : "LEDs Ritmicos: OFF", TOAST_INFO, 1600);
                gState.tftDirty = true;
                continue;
            }

            // Pagina 1, Botao 6 -> Estilo Visual TFT (curto) / Modo OLED (longo)
            if (gState.currentPage == 1 && btnId == 6) {
                if (ev.btn[i] == BTN_CLICK) {
                    gState.visStyle = (gState.visStyle + 1) % NUM_VIS_STYLES;
                    gFeedback.beepClick(gState.buzzerEnabled);
                    char msg[28];
                    snprintf(msg, sizeof(msg), "Visual: %s", VIS_STYLE_LABELS[gState.visStyle]);
                    showToast(msg, TOAST_INFO, 1600);
                    gState.tftDirty = true;
                } else if (ev.btn[i] == BTN_LONG) {
                    gState.oledVisMode = (gState.oledVisMode + 1) % NUM_OLED_MODES;
                    gFeedback.beepPage(gState.buzzerEnabled);
                    char msg[28];
                    snprintf(msg, sizeof(msg), "OLED: %s", OLED_VIS_LABELS[gState.oledVisMode]);
                    showToast(msg, TOAST_INFO, 1600);
                    gState.tftDirty = true;
                    gState.oledDirty = true;
                }
                continue;
            }

            // Pagina 3, Botao 5 -> abre seletor de Prompts Rapidos com Encoder
            if (gState.currentPage == 3 && btnId == 5 && ev.btn[i] == BTN_CLICK) {
                gState.uiMode = UI_PROMPT_PICKER;
                gState.menuCursor = 0;
                gFeedback.beepClick(gState.buzzerEnabled);
                gState.tftDirty = true;
                continue;
            }

            // Pagina 4 -> todos os botoes B1..B6 controlam o Pomodoro local
            if (gState.currentPage == 4) {
                handlePage4Button(btnId, ev.btn[i]);
                continue;
            }

            // Pagina 5 (Tela inicial / Hub de jogos) -> B1..B6 escolhem jogo, ajustam volume do buzzer e iniciam
            if (gState.currentPage == 5) {
                if (ev.btn[i] == BTN_CLICK) {
                    if (btnId == 1) {
                        gState.p5SelectedGame = (gState.p5SelectedGame == 0) ? (NUM_P5_GAMES - 1) : (gState.p5SelectedGame - 1);
                        if (gState.buzzerEnabled && gState.p5SoundVolPct > 0) gFeedback.playGameTone(1046, 25, gState.p5SoundVolPct, true);
                        gState.tftDirty = true;
                        gState.oledDirty = true;
                    } else if (btnId == 2) {
                        gState.p5SelectedGame = (gState.p5SelectedGame + 1) % NUM_P5_GAMES;
                        if (gState.buzzerEnabled && gState.p5SoundVolPct > 0) gFeedback.playGameTone(1240, 25, gState.p5SoundVolPct, true);
                        gState.tftDirty = true;
                        gState.oledDirty = true;
                    } else if (btnId == 3) {
                        adjustP5GameVolume(-10);
                    } else if (btnId == 4) {
                        adjustP5GameVolume(10);
                    } else if (btnId == 5) {
                        if (gState.p5SoundVolPct > 0) {
                            gState.p5LastSoundVolPct = gState.p5SoundVolPct;
                            adjustP5GameVolume(-static_cast<int8_t>(gState.p5SoundVolPct));
                        } else {
                            uint8_t restore = (gState.p5LastSoundVolPct > 0) ? gState.p5LastSoundVolPct : 70;
                            adjustP5GameVolume(static_cast<int8_t>(restore));
                        }
                    } else if (btnId == 6) {
                        gGameHub.startGame(gState, gFeedback);
                    }
                }
                continue;
            }

            // Demais botoes -> envia evento para o app Python no Windows
            gFeedback.beepClick(gState.buzzerEnabled);
            sendBtnEvent(gState.currentPage, btnId, ev.btn[i] == BTN_LONG ? "long" : "click");
        }
    }

    updateTimers();
    gFeedback.update(gState);

    if (gState.tftDirty) {
        gDisplay.renderTft(gState, gGameHub);
        gState.tftDirty = false;
        gState.pomoClockDirty = false;
        gVisFrameDirty = false;
        gP2AnimDirty = false;
        gState.p5FrameDirty = false;
    } else if (gState.pomoClockDirty) {
        gDisplay.renderPomodoroTick(gState);
        gState.pomoClockDirty = false;
    } else if (gState.p5FrameDirty) {
        gDisplay.renderP5Frame(gState, gGameHub);
        gState.p5FrameDirty = false;
    } else if (gState.oledDirty && (millis() - gLastOledRenderMs) >= 65) {
        gDisplay.renderOled(gState, gGameHub);
        gState.oledDirty = false;
        gLastOledRenderMs = millis();
    } else if (gVisFrameDirty) {
        gDisplay.renderVisualizerFrame(gState);
        gVisFrameDirty = false;
    } else if (gP2AnimDirty) {
        gDisplay.renderP2WebcallFrame(gState);
        gP2AnimDirty = false;
    }
}
