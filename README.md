# ESP32 Desk Control

Controlador físico de mesa baseado em **ESP32 DevKit V1 (30 pinos)** com **TFT 2.4" ST7789 + Encoder EC11 + K0**, **OLED 0.96" I2C (HUD fixo)**, **6 botões táteis**, **LED RGB** e **Buzzer**, integrado via **USB Serial** a um **App Companion em Python para Windows**.

## Visão Geral da Arquitetura

```text
+-----------------------------------+   USB Serial (115200 NDJSON)   +--------------------------------------+
|          ESP32 DevKit V1          | <============================> |   Windows Companion App (Python)     |
|                                   |                                |                                      |
| - TFT 2.4" ST7789 (320x240 Grid)  |   Eventos: btn, enc, opt,      | - Handy PTT (Hold-only hotkey)       |
| - OLED 0.96" SSD1306 (HUD fixo)   |            prompt, pomo        | - Audio / Mic Mute global (pycaw)    |
| - 6 Botões Táteis + K0 + EC11     |                                | - Layout Teclado (Win32 API)         |
| - LED RGB PWM + Buzzer            |   Estado:  state, ai, prompts, | - Meet / Teams / Zoom (Hand/Cam)     |
| - Pomodoro local em tempo real    |            toast, ptt          | - Gemini & Claude API + Antigravity  |
+-----------------------------------+                                +--------------------------------------+
```

## Estrutura do Projeto

- [`docs/WIRING.md`](docs/WIRING.md) — Mapa completo de pinos do ESP32 DevKit V1 (30 pinos), resistores de 10 kΩ e LED RGB.
- [`firmware/`](firmware/) — Firmware PlatformIO (C++ / Arduino framework) para o ESP32.
- [`companion/`](companion/) — Aplicativo companion em Python (gerenciado com `uv`) para Windows.

## Mapa de Controles

### Navegação Global
- **Botão 1 (fixo nas 3 páginas):** Ditado por voz (**Push-to-Talk via Handy**) — segure para falar, solte para transcrever e colar.
- **Encoder EC11:** Girar ajusta o volume do Windows (com barra no TFT); clicar alterna Mute do áudio. *(Dentro de menus `K0` ou Prompts Rápidos, o encoder navega e confirma).*
- **Botão `K0`:**
  - **Clique curto:** Abre/fecha o menu de **Opções da página atual**.
  - **Clique longo (≥ 500 ms):** Alterna para a **próxima página** (`P1 → P2 → P3 → P1`).

### Página 1 — Dia a Dia & Reuniões
| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Ditado Handy** (segurar = PTT) | — |
| **2** | **Hand** (Levantar/abaixar mão: Meet / Teams / Zoom) | — |
| **3** | **Mute Global do Microfone** (LED Vermelho) | — |
| **4** | **Saída de Áudio** (Alternar Fone ↔ Caixa) | — |
| **5** | **Recorte de Tela** (`Win+Shift+S`) | **Histórico Clipboard** (`Win+V`) |
| **6** | **Câmera ON/OFF** (Reunião) | **Travar PC** (`Win+L`) |
| **K0** | Opções: **Layout Teclado (`PT-BR ↔ US`)**, App de Reunião, Brilho TFT, Buzzer, Trocar Página | Próxima Página |

### Página 2 — Assistente de IA
| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Ditado Handy** (segurar = PTT) | — |
| **2** | **Revisar / Melhorar** texto selecionado | — |
| **3** | **Traduzir** texto selecionado (usa par ativo no `K0`) | — |
| **4** | **Explicar / Resumir** texto ou código selecionado | — |
| **5** | **Prompts Rápidos** (abre lista no TFT, gira EC11 + clica) | — |
| **6** | **Focar IA/Agente** (Antigravity / DeepSeek / Claude) | **Menu Rápido do Agente** (Focar apps, Continuar, Parar) |
| **K0** | Opções: **Modelo IA (`DeepSeek`/`Claude`)**, **Tradução (`PT→EN`, `EN→PT`, `PT→ZH`, `ZH→PT`, `EN→ZH`, `ZH→EN`)**, **Pós-IA (`Colar`/`Copiar`)**, Alvo Botão 6 | Próxima Página |

### Página 3 — Foco & Mídia
| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Ditado Handy** (segurar = PTT) | — |
| **2** | **Pomodoro** (Iniciar / Pausar) | **Resetar Pomodoro** |
| **3** | **Play / Pause** | — |
| **4** | **Faixa Anterior** | **Área de Trabalho ←** (`Ctrl+Win+←`) |
| **5** | **Próxima Faixa** | **Área de Trabalho →** (`Ctrl+Win+→`) |
| **6** | **Alternar Janelas** (`Alt+Tab`) | **Visão de Tarefas** (`Win+Tab`) |
| **K0** | Opções: **Preset Pomodoro (`25/5`, `50/10`, `15/3`)**, Brilho TFT, Buzzer, Trocar Página | Próxima Página |

## Como Rodar

### 1. Firmware (ESP32 via PlatformIO)
```powershell
cd firmware
pio run -t upload
pio device monitor -b 115200
```

### 2. App Companion (Windows via `uv`)
```powershell
cd companion
copy config.example.json config.json
copy .env.example .env
# Edite .env com suas chaves DEEPSEEK_API_KEY e/ou ANTHROPIC_API_KEY
# Edite config.json com o atalho do Handy e nomes dos seus dispositivos de áudio
uv sync
uv run desk-control
```

> **Dica para o Handy:** No app **Handy**, configure o modo como **Push-to-Talk (Hold)** e altere o atalho padrão `Ctrl+Space` para um atalho sem conflito com IDEs, como `ctrl+alt+f12` (e ajuste `handy_hotkey` em `companion/config.json`).
