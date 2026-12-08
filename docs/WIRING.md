# Mapa de Pinagem — ESP32 DevKit V1 (30 pinos)

Guia prático **fio-a-fio** usando exatamente os rótulos impressos na serigrafia da placa **ESP32 DevKit V1 (30 pinos)** e dos módulos.

> **Referência de orientação:** Olhe o ESP32 de frente com o **conector Micro-USB apontando para baixo** (botões `EN` e `BOOT` embaixo).

---

## Tabela Mestra de Ligações — Lado Esquerdo do ESP32 (de cima para baixo)

| # | Serigrafia no ESP32 | GPIO | Conectar em (Placa / Componente) | Pino na Placa de Destino | Componente / Resistor Extra |
| :-: | :--- | :-: | :--- | :--- | :--- |
| 1 | **`EN`** | — | *(Não conectar)* | — | — |
| 2 | **`VP`** | `36` | Módulo TFT + EC11 | **`CLK`** / `S1` / `A` *(Encoder)* | Direto *(pull-up já integrado no módulo)* |
| 3 | **`VN`** | `39` | Módulo TFT + EC11 | **`DT`** / `S2` / `B` *(Encoder)* | Direto *(pull-up já integrado no módulo)* |
| 4 | **`D34`** | `34` | Módulo TFT + EC11 | **`SW`** / `KEY` *(Clique Encoder)* | Direto *(pull-up já integrado no módulo)* |
| 5 | **`D35`** | `35` | Módulo TFT + EC11 | **`K0`** *(Tecla K0)* | Direto *(pull-up já integrado no módulo)* |
| 6 | **`D32`** | `32` | **Botão 1** *(Ditado Handy PTT)* | Terminal 1 do botão | Outro terminal → **`GND`** *(pull-up interno)* |
| 7 | **`D33`** | `33` | **Botão 2** *(Hand / Revisar / Pomo)* | Terminal 1 do botão | Outro terminal → **`GND`** *(pull-up interno)* |
| 8 | **`D25`** | `25` | **Botão 3** *(Mic Mute / Traduzir / Play)* | Terminal 1 do botão | Outro terminal → **`GND`** *(pull-up interno)* |
| 9 | **`D26`** | `26` | **Botão 4** *(Áudio Out / Explicar / Ant.)* | Terminal 1 do botão | Outro terminal → **`GND`** *(pull-up interno)* |
| 10 | **`D27`** | `27` | **Botão 5** *(Recorte / Prompts / Próx.)* | Terminal 1 do botão | Outro terminal → **`GND`** *(pull-up interno)* |
| 11 | **`D14`** | `14` | **Botão 6** *(Câmera / Agente / Desktop)* | Terminal 1 do botão | Outro terminal → **`GND`** *(pull-up interno)* |
| 12 | **`D12`** | `12` | *(Deixar LIVRE — pino de boot)* | — | — |
| 13 | **`D13`** | `13` | **Buzzer Positivo** | Pino **`+`** *(perna longa)* | Pino **`-`** do buzzer → **`GND`** |
| 14 | **`GND`** | — | **Barramento GND comum** | Todos os `GND` (Botões, LED `-`, Buzzer `-`, TFT, OLED) | — |
| 15 | **`VIN`** | — | *(Não conectar — alimentado via USB)* | — | — |

---

## Tabela Mestra de Ligações — Lado Direito do ESP32 (de cima para baixo)

| # | Serigrafia no ESP32 | GPIO | Conectar em (Placa / Componente) | Pino na Placa de Destino | Componente / Resistor Extra |
| :-: | :--- | :-: | :--- | :--- | :--- |
| 1 | **`3V3`** | — | **Barramento 3.3V comum** | `VCC` do TFT + `VCC` do OLED | — |
| 2 | **`GND`** | — | **Barramento GND comum** | `GND` do TFT + `GND` do OLED | — |
| 3 | **`D15`** | `15` | **LED RGB** *(cátodo comum)* | Pino **`G`** *(Verde)* | Em série com resistor **220 Ω** |
| 4 | **`D2`** | `2` | **LED RGB** *(cátodo comum)* | Pino **`B`** *(Azul)* | Em série com resistor **220 Ω** |
| 5 | **`D4`** | `4` | Módulo TFT 2.4" ST7789 | **`BLK`** / `BL` *(Backlight)* | Direto |
| 6 | **`RX2`** | `16` | Módulo TFT 2.4" ST7789 | **`DC`** / `RS` | Direto |
| 7 | **`TX2`** | `17` | Módulo TFT 2.4" ST7789 | **`RES`** / `RST` | Direto |
| 8 | **`D5`** | `5` | Módulo TFT 2.4" ST7789 | **`CS`** | Direto |
| 9 | **`D18`** | `18` | Módulo TFT 2.4" ST7789 | **`SCL`** / `SCK` *(SPI Clock)* | Direto |
| 10 | **`D19`** | `19` | **LED RGB** *(cátodo comum)* | Pino **`R`** *(Vermelho)* | Em série com resistor **220 Ω** |
| 11 | **`D21`** | `21` | **OLED 0.96" I2C** *(SSD1306)* | **`SDA`** | Direto |
| 12 | **`RX0`** | `3` | *(Reservado USB Serial — não usar)* | — | — |
| 13 | **`TX0`** | `1` | *(Reservado USB Serial — não usar)* | — | — |
| 14 | **`D22`** | `22` | **OLED 0.96" I2C** *(SSD1306)* | **`SCL`** | Direto |
| 15 | **`D23`** | `23` | Módulo TFT 2.4" ST7789 | **`SDA`** / `MOSI` *(SPI Data)* | Direto |

---

## Resumo por Módulo (Conferência Rápida na Bancada)

### 1. Módulo Combinado TFT 2.4" ST7789 + EC11 + K0
| Pino impresso no Módulo | Vai para o ESP32 |
| :--- | :--- |
| `VCC` / `3V3` | **`3V3`** |
| `GND` | **`GND`** |
| `SCL` / `SCK` | **`D18`** |
| `SDA` / `MOSI` | **`D23`** |
| `RES` / `RST` | **`TX2`** *(GPIO 17)* |
| `DC` / `RS` | **`RX2`** *(GPIO 16)* |
| `CS` | **`D5`** |
| `BLK` / `BL` | **`D4`** |
| `CLK` / `S1` / `A` *(EC11)* | **`VP`** *(GPIO 36)* — direto |
| `DT` / `S2` / `B` *(EC11)* | **`VN`** *(GPIO 39)* — direto |
| `SW` / `KEY` *(EC11)* | **`D34`** — direto |
| `K0` | **`D35`** — direto |

*Nota: Como o módulo combinado TFT+EC11+K0 já possui resistores pull-up integrados na placa, esses 4 sinais ligam diretamente em `VP`, `VN`, `D34` e `D35` sem necessidade de resistores externos de 10 kΩ.*

### 2. Display OLED 0.96" I2C (`0.96 IIC V3.0`)
| Pino impresso na frente do OLED | Vai para o ESP32 |
| :--- | :--- |
| `VCC` | **`3V3`** |
| `GND` | **`GND`** |
| `SCL` | **`D22`** |
| `SDA` | **`D21`** |

*(Atenção: confira a ordem física impressa na frente do seu OLED antes de plugar — existem versões `GND-VCC-SCL-SDA` e `VCC-GND-SCL-SDA`.)*

### 3. LED RGB Cátodo Comum (4 terminais)
| Pino do LED RGB | Vai para o ESP32 |
| :--- | :--- |
| **`R`** *(Vermelho — perna isolada ao lado da maior)* | **`D19`** *(via resistor 220 Ω)* |
| **`-`** *(Cátodo comum — perna mais longa)* | **`GND`** |
| **`G`** *(Verde — ao lado da maior)* | **`D15`** *(via resistor 220 Ω)* |
| **`B`** *(Azul — ponta oposta ao R)* | **`D2`** *(via resistor 220 Ω)* |

### 4. Buzzer Positivo & 6 Botões Táteis Externos
| Componente | Pino / Terminal | Vai para o ESP32 |
| :--- | :--- | :--- |
| **Buzzer** | `+` (perna longa) / `-` (perna curta) | **`D13`** / **`GND`** |
| **Botão 1** *(Ditado Handy)* | Terminal A / Terminal B | **`D32`** / **`GND`** |
| **Botão 2** *(Hand / Revisar / Pomo)* | Terminal A / Terminal B | **`D33`** / **`GND`** |
| **Botão 3** *(Mic Mute / Traduzir / Play)* | Terminal A / Terminal B | **`D25`** / **`GND`** |
| **Botão 4** *(Áudio Out / Explicar / Ant.)* | Terminal A / Terminal B | **`D26`** / **`GND`** |
| **Botão 5** *(Recorte / Prompts / Próx.)* | Terminal A / Terminal B | **`D27`** / **`GND`** |
| **Botão 6** *(Câmera / Agente / Desktop)* | Terminal A / Terminal B | **`D14`** / **`GND`** |

> **Dica do Buzzer:** Se o seu buzzer for **ativo** (apita ao ligar direto em 3.3V), altere `#define BUZZER_ACTIVE 1` em [`firmware/include/pins.h`](../firmware/include/pins.h).
