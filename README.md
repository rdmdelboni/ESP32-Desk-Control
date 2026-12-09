# ESP32 Desk Control

Controlador físico de mesa baseado em **ESP32 DevKit V1 (30 pinos)** com **TFT 2.4" ST7789 + Encoder EC11 + K0**, **OLED 0.96" I2C (HUD fixo)**, **6 botões táteis**, **3 LEDs (Verde, Amarelo e Vermelho)** e **Buzzer**, integrado via **USB Serial** a um **App Companion em Python para Windows**.

## Visão Geral da Arquitetura

```text
+-----------------------------------+   USB Serial (115200 NDJSON)   +--------------------------------------+
|          ESP32 DevKit V1          | <============================> |   Windows Companion App (Python)     |
|                                   |                                |                                      |
| - TFT 2.4" ST7789 (320x240 Grid)  |   Eventos: btn, enc, opt,      | - Handy PTT (Hold-only hotkey)       |
| - OLED 0.96" SSD1306 (HUD fixo)   |            prompt, pomo        | - Audio / Mic Mute global (pycaw)    |
| - 6 Botões Táteis + K0 + EC11     |                                | - Layout Teclado (Win32 API)         |
| - 3 LEDs PWM (V/A/Vm) + Buzzer    |   Estado:  state, ai, prompts, | - Meet / Teams / Zoom (Hand/Cam)     |
| - Pomodoro local em tempo real    |            toast, ptt          | - Gemini & Claude API + Antigravity  |
+-----------------------------------+                                +--------------------------------------+
```

## Estrutura do Projeto

- [`docs/WIRING.md`](docs/WIRING.md) — Mapa completo de pinos do ESP32 DevKit V1 (30 pinos), resistores de 220 Ω e 3 LEDs (Verde, Amarelo e Vermelho).
- [`firmware/`](firmware/) — Firmware PlatformIO (C++ / Arduino framework) para o ESP32.
- [`companion/`](companion/) — Aplicativo companion em Python (gerenciado com `uv`) para Windows.

## Mapa de Controles

### Navegação Global
- **Botão 1 (`P2` e `P3`):** Ditado por voz (**Push-to-Talk via Handy**) — segure para falar, solte para transcrever/capturar no visor de `P3`. *(Em `P1` controla o **Microfone**, e em `P4` controla **Play/Pause** e **Reset** do Pomodoro).*
- **Encoder EC11:** Girar ajusta o volume do Windows (com barra no TFT); clicar alterna Mute do áudio. *(Em menus `K0` navega/confirma; na `P4`, 1º clique entra na seleção de tempo do Pomodoro e 2º clique inicia o timer e volta ao volume).*
- **Botão `K0`:**
  - **Clique curto:** Abre/fecha o menu de **Opções da página atual**.
  - **Clique longo (≥ 500 ms):** Alterna para a **próxima página** (`P1 → P2 → P3 → P4 → P1`).

### Página 1 — Som & Visualizador Animado
Captura o áudio do Windows via **WASAPI Loopback** (FFT em 16 bandas com auto-ganho adaptativo + detecção de grave no Companion Python, sem fiação adicional):
- **TFT 2.4" ST7789:** Visualizador 16-bit via sprite em tempo real com **13 modos Cyberpunk** (**Cyber Dots** como padrão + **Cyber Neon**, **Plasma Neon**, **Neon Prism**, **Espelhado**, **VU Cyber**, **Synthwave**, **Anel Star**, **Hélice DNA**, **Matrix**, **Sol Outrun**, **Warp Speed** e **Eletro ECG**) + faixa de controles rápidos + escala de volume em 24 LEDs segmentados no rodapé.
- **OLED 0.96" SSD1306:** **7 modos** (**Pomba** como padrão — parada com asas erguidas e sem brilhos no silêncio; batendo asas com raios no topo e brilhos nas laterais, abaixo das asas e nos lados do livro quando há som — além de **Robô Beat**, **Foguete**, **HUD Fixo**, **Caixa Som**, **Emoji DJ** e **DJ Mesa**).
- **3 LEDs (Verde, Amarelo e Vermelho):** Funcionam como **VU meter rítmico** (`Verde → Amarelo → Vermelho`) quando ativo em P1, mantendo prioridade para Handy PTT (Verde + Amarelo pulsante), IA processando (Amarelo pulsante) e Mic Mutado (Vermelho fixo).

| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Microfone** (Mute / Ativo global) | — |
| **2** | **Saída de Áudio** (Alternar Fone ↔ Caixa) | **VU 3 LEDs Rítmico ON/OFF** |
| **3** | **Play / Pause** | — |
| **4** | **Avançar Faixa** (`⏭`) | — |
| **5** | **Faixa Anterior** (`⏮`) | — |
| **6** | **Estilo Visual TFT** (`13 modos: Cyber Neon → … → Eletro ECG`) | **Modo OLED** (`7 modos: DJ Mesa → Pomba → Robô Beat → Foguete → HUD → Caixa Som → Emoji DJ`) |
| **K0** | Opções: **Estilo Visual**, **Ganho (`1.0x`/`1.5x`/`2.0x`)**, **Modo OLED**, **LED Rítmico**, Próxima Página | Próxima Página |

### Página 2 — Dia a Dia & Reuniões
Exibe **animação de Webcall ao vivo** no painel superior (com status de reunião, ondas sonoras de voz, aviso de mic mutado e Handy PTT) + **6 botões compactos na base da tela**:

| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Ditado Handy** (segurar = PTT) | — |
| **2** | **Hand** (Levantar/abaixar mão: Meet / Teams / Zoom) | — |
| **3** | **Mute Global do Microfone** (LED Vermelho) | — |
| **4** | **Saída de Áudio** (Alternar Fone ↔ Caixa) | — |
| **5** | **Recorte de Tela** (`Win+Shift+S`) | **Histórico Clipboard** (`Win+V`) |
| **6** | **Câmera ON/OFF** (Reunião) | **Travar PC** (`Win+L`) |
| **K0** | Opções: **Layout Teclado (`PT-BR ↔ US`)**, App de Reunião, Brilho TFT, Buzzer, Trocar Página | Próxima Página |

### Página 3 — Assistente de IA
- **TFT 2.4":** Exibe no painel superior o **texto ditado pelo Handy ou a resposta mais recente da IA** (com quebra de linha automática) + **6 botões compactos na base da tela**.
- **OLED 0.96":** **Robozinho de IA animado** (piscando em repouso, **pensando com balão animado** enquanto a IA processa e **microfone animado com ondas** ao ditar via Handy PTT).

| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Ditado Handy** (segurar = PTT) | — |
| **2** | **Revisar / Melhorar** texto selecionado | — |
| **3** | **Traduzir** texto selecionado (usa par ativo no `K0`) | — |
| **4** | **Explicar / Resumir** texto ou código selecionado | — |
| **5** | **Prompts Rápidos** (abre lista no TFT, gira EC11 + clica) | — |
| **6** | **Colar texto exibido acima** (`Ctrl+V` na janela ativa) | **Copiar texto + Clipboard** (`Win+V`) |
| **K0** | Opções: **Modelo IA (`DeepSeek`/`Claude`)**, **Tradução (`PT→EN`, `EN→PT`, `PT→ZH`, `ZH→PT`, `EN→ZH`, `ZH→EN`)**, **Pós-IA (`Tela TFT`/`Auto-Colar`)**, **Menu Agente** | Próxima Página |

### Página 4 — Pomodoro
- **TFT 2.4":** Painel dedicado com medidor circular em tempo real, indicador de **4 ciclos no bloco** (dispara **Pausa Longa** automática no 4º foco concluído) e ajuste fino pelo potenciômetro (**Knob EC11**).
- **OLED 0.96":** **Relógio despertador animado** com ponteiros móveis ao lado do **tempo do Pomodoro em destaque (`MM:SS`)** e barra de progresso.

- **Knob EC11 em P4:** 1º clique entra no modo de **seleção de tempo** (girar ajusta em passos de **`1 min`** entre `1..99 min`, e **abaixo de `1 min` diminui de `10 em 10s` até `00:10`**); 2º clique **inicia o Pomodoro** e o knob volta imediatamente a controlar o volume / mute do Windows.

| Botão | Clique curto | Clique longo |
| :--- | :--- | :--- |
| **1** | **Iniciar / Pausar** timer | **Resetar** fase atual |
| **2** | **Trocar Preset** (`25/5m` · `50/10m` · `15/3m` · `45/15m`) | **Auto-Avançar** (`ON` / `OFF`) |
| **3** | **Foco ↔ Pausa Curta** | **Pausa Longa** (`15m` / `20m` / `10m` / `30m`) |
| **4** | **-1 min** no timer | **-5 min** no timer |
| **5** | **+1 min** no timer | **+5 min** no timer |
| **6** | **Seleção de tempo pelo Knob** (`UI_POMO_TIME_SET`) | **Zerar Ciclos** e sessões do bloco |
| **K0** | Opções: **Preset Pomo**, **Toque Pomo** (`7 toques`: `Zen`, `Alarme`, `Level Up`, `Sino`, `Cyber`, `Fanfarra`, `Suave` com prévia sonora), **Auto-Avançar (`ON`/`OFF`)**, Brilho TFT, Som Buzzer, Próxima Página | Próxima Página |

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
