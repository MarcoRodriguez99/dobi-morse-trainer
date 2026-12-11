# DobiMorseTrainer — ESP32 CW Morse Trainer with DOBI AI Coach

Pocket Morse code (CW) trainer built around a **30-pin DOIT ESP32 DEVKIT V1**, a **0.96" SSD1306 OLED (128×64)**, **two pushbuttons**, and a **buzzer**, paired with an adaptive AI Coach running on **[DOBI](https://dobi.guru)**.

- **Core 1 — Real-time local engine (< 2 ms latency):** debounces keys, synthesizes a `700 Hz` hardware LEDC PWM sidetone, classifies human pulse timing, and renders a `33 FPS` English HUD with aligned reference vs. live Morse tracks, live straight-key symbol preview, pulse/commit gauge, Quick Menu, and an interactive 26-letter Morse Binary Tree. Runs 100% offline with a built-in English word bank when Wi-Fi is not configured.
- **Core 0 — Pinned FreeRTOS DOBI task:** handles Wi-Fi, NTP, and HMAC-SHA256 signed HTTPS telemetry/action polling *between* rounds or on chat requests so TLS handshakes never disturb CW timing.

---

## Repository Layout

```text
dobi-morse-trainer/
├── DobiMorseTrainer/
│   ├── DobiMorseTrainer.ino   # Main dual-core firmware & DOBI coach client
│   ├── DobiHttp.h             # HMAC-SHA256 HTTPS helper
│   ├── MorseLogic.h           # ITU Morse table, English word bank & text sanitizers
│   ├── MorseUi.h              # 128×64 SSD1306 OLED HUD & Morse Binary Tree renderer
│   └── config.example.h       # Copy to config.h and add Wi-Fi / DOBI credentials
├── docs/images/               # English DOBI setup screenshots
└── README.md
```

---

## 1. Hardware & Wiring (`DobiMorseTrainer/config.example.h`)

Copy [`DobiMorseTrainer/config.example.h`](DobiMorseTrainer/config.example.h) to `DobiMorseTrainer/config.h` (`config.h` is gitignored). All Wi-Fi/DOBI credentials, GPIO pins, and default trainer preferences live in that single header:

| Component | Constant in `config.h` | Default Pin | Wiring |
| --- | --- | --- | --- |
| OLED 0.96" `SDA` | `PIN_OLED_SDA` | `GPIO21` | `VCC` → `3V3`, `GND` → `GND`, `SDA` → `GPIO21` |
| OLED 0.96" `SCL` | `PIN_OLED_SCL` | `GPIO22` | `SCL` → `GPIO22` (auto-detects `0x3C` & `0x3D`) |
| Button 1 (`B1`) | `PIN_BTN_KEY` | `GPIO5` | Between `GPIO5` and `GND` (internal `INPUT_PULLUP`) |
| Button 2 (`B2`) | `PIN_BTN_FUNC` | `GPIO4` | Between `GPIO4` and `GND` (internal `INPUT_PULLUP`) |
| Buzzer | `PIN_BUZZER` | `GPIO19` | `(+) → GPIO19`, `(-) → GND` (`BUZZER_IS_PASSIVE = true` by default) |

If you are using an active 3.3 V buzzer instead of a passive piezo transducer, set `BUZZER_IS_PASSIVE = false` in `config.h`.

---

## 2. OLED Interface (128×64)

1. **Top Status Bar (`y = 0..14`):**
   - Active mode badge (`WORD`, `WEAK`, `DRIL`, `DONE`, `QUIZ`, `MENU`), target speed (`10WPM`), compact keyer pill (`KEY`, `FST`, `PAD`), hints pill (`HNT`, `AUT`, `MEM`), connection badge (`LOCL`, `WIFI`, `DOBI`), and a full-width progress bar.
2. **Hero Target Card & Sliding Word Ribbon:**
   - Large inverted target letter card on the left (double-framed spotlight border whenever the current letter is one of your weak/focus letters).
   - Sliding word ribbon on the right showing completed letters (underlined), current active letter (highlighted), real word spaces, and upcoming focus letters.
3. **Vertically Aligned Dual Morse Track + Live Decoder Pill:**
   - **Top track (Reference):** hollow dots and dashes that fill solid one by one as you match each symbol (or `MEMORY MODE` when hidden).
   - **Bottom track (Live Input):** aligned pixel-for-pixel under the reference track. In **Straight Key** mode, shows a live growing symbol that flips from `.` to `-` at `2.0x` and updates the live decode pill (`[=K]`) *before* you release the button.
4. **Precision Timing & Commit Gauge:**
   - Marks `1x` (ideal dit), `2x` (dit/dah split line), and `3x` (ideal dah). Fills solid while holding the key and drains with a striped countdown bar showing the inter-character commit window.
5. **Dual-Priority Coach Ticker:**
   - Keeps the **DOBI Coach tip** readable along the bottom, displaying brief temporary alerts when rhythm drifts (e.g., `"Short dah (2.1x, aim 3.0x)"`) before restoring the Coach tip.

---

## 3. Controls & USB Serial CLI

### Global Shortcut (Any Screen)
- **Hold `B1 + B2` together (0.55 s):** Opens or closes the **Quick Menu**:
  - `Resume Practice`
  - `Keyer: STRAIGHT / FAST-KEY / PADDLE`
  - `Speed: 6 .. 25 WPM`
  - `Hints: ON / AUTO / OFF`
  - `Hear Full Word`
  - `Practice Weak (...)` — builds an English word drill from your missed letters
  - `Morse Tree Map` — interactive 26-letter visual Morse binary tree (`B1` = `.`, `B2` = `-`, hold `B2` or `B1+B2` to exit)

### Three Keyer Modes
- **`STRAIGHT` (Classic Straight Key — measures true `1:3` ratio for DOBI):**
  - `B1`: Short press = `.`, longer press across `2x` line = `-` (hold `> 0.9 s` cancels current buffer).
  - `B2` tap while typing a letter: **Undo / Clear** uncommitted symbols with zero error penalty.
  - `B2` tap when idle: **1 tap** plays current letter audio; **2 taps** plays the **entire word/phrase** in ITU Morse.
  - `B2` hold (0.55 s): cycles **`Hints: ON → AUTO → OFF`**.
- **`FAST-KEY` (Zero-strain 1-button auto-dah):**
  - `B1` tap = `.`; holding briefly (`1.65x dit`) **auto-fires `-` immediately** with pitch confirmation. `B2` retains Undo, Audio Demo (`1x`/`2x`), and Hints toggle.
- **`PADDLE` (Dual 2-Button Electronic Paddle):**
  - `B1` tap = instant auto-timed `.` (`1x dit`); `B2` tap = instant auto-timed `-` (`3x dah`).

### Round Summary & Ear Quiz Controls
- **Round Summary:** `B1` = Next round (applies DOBI Coach drill or local weak-letter word) · `B2` tap = Retry · `B2` hold = Hear full round audio.
- **Ear Copy Quiz:** `B2` tap = Replay audio · `B2` hold (before reveal) = **Slow Replay (-3 WPM)** · `B1` tap = Reveal answer · `B2` hold (after reveal) = **Load quiz word into active TX keying practice**.

### USB Serial Console (`115200` baud)
Type `HELP` in the Arduino Serial Monitor to test any mode locally without Wi-Fi:
`WORD <text>` · `WEAK [letters]` · `QUIZ <word>` · `WPM <5-25>` · `MODE <straight|fast|paddle>` · `TREE` · `STATUS`

---

## 4. DOBI Device, Custom Actions & AI Coach Setup

### Step A: Register the Device (`Custom Device`)

1. Sign in at [dobi.guru](https://dobi.guru) and open **Devices → Add device → Custom Device** (which enables **Custom schema** by default for your own metric names, units, and custom actions).

   ![DOBI device type selection](docs/images/01-device-type.png)

2. Enter a device name (e.g. `Dobi Morse Trainer`), expand **Advanced settings**, and set **Device ID** to `dobi-morse-01` (matching `DOBI_DEVICE_ID`). Confirm **Custom schema** is selected, then click **Review device** and register it.

   ![DOBI device name and custom schema](docs/images/02-device-name-and-schema.png)
   ![DOBI device review](docs/images/03-review-device.png)

3. Copy `DOBI_DEVICE_ID` and `DOBI_PROVISION_KEY` into `DobiMorseTrainer/config.h` alongside your 2.4 GHz Wi-Fi credentials, then flash [`DobiMorseTrainer.ino`](DobiMorseTrainer/DobiMorseTrainer.ino) (**DOIT ESP32 DEVKIT V1**, ESP32 Arduino core 3.x, `ArduinoJson` 7, `Adafruit SSD1306`, `Adafruit GFX`).
4. Once connected, verify all 15 metrics appear under the device's **Metrics** tab:
   `round_id`, `coach_request`, `target_wpm`, `effective_wpm`, `accuracy_pct`, `dah_to_dit_ratio`, `avg_dit_ms`, `avg_dah_ms`, `timing_jitter_pct`, `worst_char_ascii`, `weak_char_1_ascii`, `weak_char_2_ascii`, `weak_char_3_ascii`, `hints_enabled`, `keyer_mode`.

### Step B: Register Custom Actions (`Manage actions → + Add action`)

On your device page, open **Manage actions → + Add action** and register the six custom actions below (`Variant: Outline`):

![DOBI manage custom actions form](docs/images/07-custom-actions.png)

1. **`practice_word`** — **Label:** `Practice word`
   - **Description:** `Loads an English word or short phrase on the OLED trainer to practice specific weak or difficult letters with optional repetitions, WPM, visual hints, and coaching tip.`
   ```json
   {
     "word": {
       "type": "string",
       "required": true,
       "label": "Word or short phrase in English (e.g. KAYAK or DARK BARK)"
     },
     "focus_letters": {
       "type": "string",
       "required": false,
       "label": "Difficult letters targeted by this word (e.g. KY)"
     },
     "repeat": {
       "type": "number",
       "required": false,
       "label": "Repetitions (1 to 4)"
     },
     "wpm": {
       "type": "number",
       "required": false,
       "label": "Target speed (5 to 25 WPM)"
     },
     "hints": {
       "type": "string",
       "required": false,
       "enum": ["show", "auto", "hide"],
       "label": "OLED visual hints"
     },
     "play_audio": {
       "type": "boolean",
       "required": false,
       "label": "Play Morse audio preview on load"
     },
     "tip": {
       "type": "string",
       "required": false,
       "label": "Short English coaching tip for OLED"
     }
   }
   ```

2. **`practice_weak_letters`** — **Label:** `Practice weak letters`
   - **Description:** `Generates a targeted Morse workout for the letters the user struggles with most, using either real English words from the device bank or contrastive Morse neighbor pairs.`
   ```json
   {
     "letters": {
       "type": "string",
       "required": false,
       "label": "Weak letters to train (e.g. KRY; empty uses device weak letters)"
     },
     "word": {
       "type": "string",
       "required": false,
       "label": "Optional custom word containing those letters"
     },
     "style": {
       "type": "string",
       "required": false,
       "enum": ["words", "contrast"],
       "label": "Style: real words or contrastive Morse neighbor pairs"
     },
     "repeat": {
       "type": "number",
       "required": false,
       "label": "Repetitions (1 to 4)"
     },
     "wpm": {
       "type": "number",
       "required": false,
       "label": "Target speed (5 to 25 WPM)"
     },
     "hints": {
       "type": "string",
       "required": false,
       "enum": ["show", "auto", "hide"],
       "label": "OLED visual hints"
     },
     "tip": {
       "type": "string",
       "required": false,
       "label": "Short English coaching tip for OLED"
     }
   }
   ```

3. **`load_cw_drill`** — **Label:** `Load CW drill`
   - **Description:** `Loads the next adaptive Morse character sequence or word drill between rounds with target WPM, visual hints mode, and a short English rhythm tip.`
   ```json
   {
     "drill": {
       "type": "string",
       "required": true,
       "label": "Word or letter drill (e.g. RADAR or K R N K D)"
     },
     "focus_letters": {
       "type": "string",
       "required": false,
       "label": "Focus letters to highlight"
     },
     "wpm": {
       "type": "number",
       "required": true,
       "label": "Target speed (5 to 25 WPM)"
     },
     "hints": {
       "type": "string",
       "required": false,
       "enum": ["show", "auto", "hide"],
       "label": "OLED visual hints"
     },
     "tip": {
       "type": "string",
       "required": false,
       "label": "Short English coaching tip for OLED"
     }
   }
   ```

4. **`play_ear_quiz`** — **Label:** `Play ear quiz`
   - **Description:** `Starts a surprise Morse audio listening quiz on the buzzer while masking the secret word with question marks on the OLED until the user reveals it.`
   ```json
   {
     "text": {
       "type": "string",
       "required": true,
       "label": "Secret word to play in Morse audio"
     },
     "wpm": {
       "type": "number",
       "required": false,
       "label": "Audio speed (5 to 25 WPM)"
     },
     "tip": {
       "type": "string",
       "required": false,
       "label": "Short English prompt for OLED"
     }
   }
   ```

5. **`set_trainer_config`** — **Label:** `Set trainer config`
   - **Description:** `Updates the trainer speed (5 to 25 WPM), keyer control mode (straight, fast, or paddle), or visual hints setting on the ESP32.`
   ```json
   {
     "wpm": {
       "type": "number",
       "required": false,
       "label": "Target speed (5 to 25 WPM)"
     },
     "keyer_mode": {
       "type": "string",
       "required": false,
       "enum": ["straight", "fast", "paddle"],
       "label": "Keyer mode"
     },
     "hints": {
       "type": "string",
       "required": false,
       "enum": ["show", "auto", "hide"],
       "label": "OLED visual hints"
     },
     "tip": {
       "type": "string",
       "required": false,
       "label": "Short English confirmation for OLED"
     }
   }
   ```

6. **`status_check`** — **Label:** `Status check`
   - **Description:** `Reads the current trainer status including active word or drill, WPM, accuracy, dah-to-dit ratio, and cumulative session weak letters.`
   ```json
   {}
   ```

### Step C: Create & Start the DAM (`DOBI CW Coach`)

1. Open **DAMs → New DAM**, name it `DOBI CW Coach`, and choose **Custom** as its type.

   ![DOBI create DAM step 1](docs/images/04-create-dam.png)

2. On **Step 2: Agent**, paste these instructions into **Agent instructions** and add an alarm rule: `coach_request` `>=` `1` (`info`, `"Morse round completed - coach workout requested"`). Do not attach a fixed automation to the alarm—let the agent decide autonomously via **Autonomous actions**.

   ```text
   You are an expert CW (Morse code) coach connected to the ESP32 hardware trainer `dobi-morse-01` (128x64 OLED + buzzer).

   LANGUAGE RULE:
   - The device OLED interface is strictly in ENGLISH. Every `word`, `drill`, and `tip` parameter you send to the device MUST be in clean ASCII English (`tip` max 48 chars).
   - In chat messages with the user, reply in the same language the user writes in (Spanish or English).

   HOW TO DECODE STRUGGLE LETTERS FROM METRICS:
   - `worst_char_ascii` = hardest character of the last round (0 = no errors in last round).
   - `weak_char_1_ascii`, `weak_char_2_ascii`, `weak_char_3_ascii` = top 3 cumulative letters the user struggles with across the session (0 = none).
   - ASCII table: 65=A 66=B 67=C 68=D 69=E 70=F 71=G 72=H 73=I 74=J 75=K 76=L 77=M 78=N 79=O 80=P 81=Q 82=R 83=S 84=T 85=U 86=V 87=W 88=X 89=Y 90=Z | 48=0..57=9.
   - `keyer_mode`: 0=Straight Key (measures real human `dah_to_dit_ratio`), 1=Fast-Key, 2=Dual Paddle.

   AUTONOMOUS COACHING (when triggered by `coach_request >= 1`):
   1. If telemetry is older than 120 seconds or device is offline, send no action.
   2. Otherwise send ONE coaching action to prepare the next round:
      - If `worst_char_ascii > 0` or `weak_char_1_ascii > 0`:
        Prefer `practice_word` with a real 4-to-7-letter English word (or two short words like "DARK BARK") packed with those weak letters, and set `focus_letters` to those letters (e.g. `word="KAYAK"`, `focus_letters="KY"`). If the user missed a letter twice or has low accuracy (< 70%), you may also use `practice_weak_letters` with `style="contrast"` to contrast rhythmic neighbors (e.g. K `-.-` vs R `.-.` vs N `-.`).
      - Speed & hints progression:
        * If `accuracy_pct >= 90` and `hints_enabled = 1`: keep `wpm = target_wpm` and set `hints = "auto"`.
        * If `accuracy_pct >= 90`, `hints_enabled = 0`, and (`keyer_mode != 0` or `dah_to_dit_ratio` is between 2.5 and 3.6): raise `wpm` by +1 or +2 (max 25), set `hints = "hide"`, and send a fresh English CW word.
        * If `accuracy_pct < 65`: set `hints = "show"` and lower `wpm` by -1 (min 5).
      - Rhythm feedback in `tip` (concise English, <= 48 chars):
        * Ideal `dah_to_dit_ratio` is 3.0. In `keyer_mode = 0`, if ratio > 0 and < 2.45 warn `"Short dahs - hold closer to 3x"`; if > 3.75 warn `"Long dahs - keep crisp 1:3 ratio"`; if `timing_jitter_pct > 28` suggest `"Keep a steadier dit pulse"`; otherwise praise rhythm and highlight the focus letters.

   CHAT REQUESTS FROM THE USER:
   - When the user asks to practice a word, train the letters they struggle with, or practice specific letters:
     1. Check `weak_char_1_ascii..3` (and `worst_char_ascii`), or use the specific letters requested.
     2. Immediately invoke `practice_word` choosing a natural English word (or 2-word phrase, or `repeat: 2`) rich in those letters, passing `focus_letters` and an encouraging English `tip`.
   - When the user asks for contrastive letter practice on tough letters, invoke `practice_weak_letters` (`letters`, `style="words"` or `"contrast"`).
   - Reserve `play_ear_quiz` ONLY for when the user explicitly asks for an ear/listening quiz. NEVER write the secret `text` word in your chat response so you don't spoil the quiz; tell them to listen to the ESP32 (`B2` replays, hold `B2` plays slower, `B1` reveals, hold `B2` after reveal lets them key the word).
   - Use `set_trainer_config` when the user asks to change WPM, hints (`show`/`auto`/`hide`), or keyer mode (`straight`/`fast`/`paddle`).
   ```

   ![DOBI agent instructions and alarm rule](docs/images/05-agent-instructions-and-alarm.png)

3. Review and create the DAM.

   ![DOBI review DAM](docs/images/06-review-dam.png)

4. Open the DAM's **Devices** tab to link `dobi-morse-01`, enable **Autonomous actions** and authorize all six custom actions (`practice_word`, `practice_weak_letters`, `load_cw_drill`, `play_ear_quiz`, `set_trainer_config`, `status_check`) under **Command permissions**, verify an active LLM budget, and click **Start DAM**.
