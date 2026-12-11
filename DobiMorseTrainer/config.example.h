#pragma once

// ============================================================================
// 1. WI-FI (2.4 GHz) AND DOBI CREDENTIALS
//    Leave WIFI_SSID or DOBI_PROVISION_KEY empty to run 100% offline in
//    local training mode without blocking.
// ============================================================================
constexpr char WIFI_SSID[]          = "";
constexpr char WIFI_PASSWORD[]      = "";

constexpr char DOBI_API_URL[]       = "https://dobi.guru";
constexpr char DOBI_DEVICE_ID[]     = "dobi-morse-01";
constexpr char DOBI_PROVISION_KEY[] = "";

// ============================================================================
// 2. PIN ASSIGNMENT (ESP-WROOM-32)
//    Change any pin here without editing the rest of the firmware.
// ============================================================================

// 0.96" I2C OLED Display (SSD1306 128x64)
constexpr int PIN_OLED_SDA = 21;
constexpr int PIN_OLED_SCL = 22;
constexpr int PIN_OLED_RST = -1; // -1 when OLED module has no dedicated RST pin
constexpr int OLED_WIDTH   = 128;
constexpr int OLED_HEIGHT  = 64;
constexpr unsigned char OLED_ADDR_PRIMARY  = 0x3C;
constexpr unsigned char OLED_ADDR_FALLBACK = 0x3D;

// Pushbuttons (wired between GPIO and GND using internal pull-up)
constexpr int  PIN_BTN_KEY    = 5;    // Button 1: Morse Key / Dit Paddle / Next
constexpr int  PIN_BTN_FUNC   = 4;    // Button 2: Audio & Undo / Dah Paddle / Select
constexpr bool BTN_ACTIVE_LOW = true; // true = button closes to GND (INPUT_PULLUP)

// Buzzer (wired between PIN_BUZZER and GND)
constexpr int  PIN_BUZZER         = 19;
constexpr bool BUZZER_IS_PASSIVE  = true; // true = Passive buzzer (PWM Hz), false = Active (ON/OFF)
constexpr bool BUZZER_ACTIVE_HIGH = true; // Polarity when using an active buzzer

// Optional visual sidetone LED (-1 = disabled, e.g. 2 for onboard ESP32 LED)
constexpr int  PIN_STATUS_LED     = -1;

// ============================================================================
// 3. MORSE TRAINER DEFAULTS & CONTROLS
// ============================================================================
constexpr int   INITIAL_WPM           = 10;    // Starting speed (words per minute)
constexpr int   MIN_WPM               = 5;     // Minimum allowed speed
constexpr int   MAX_WPM               = 25;    // Maximum allowed speed
constexpr int   MORSE_TONE_HZ         = 700;   // CW sidetone pitch (Hz) for passive buzzer
constexpr int   INITIAL_KEYER_MODE    = 0;     // 0 = STRAIGHT, 1 = FAST-KEY, 2 = PADDLE
constexpr float DIT_DAH_SPLIT_RATIO   = 2.0f;  // Straight key: < 2.0x = dit (.), >= 2.0x = dah (-)
constexpr float FAST_KEY_HOLD_RATIO   = 1.65f; // Fast-key: hold ratio that auto-fires dah (-)
constexpr float LETTER_GAP_MULTIPLIER = 3.4f;  // Idle dit-units before committing current letter
constexpr int   BTN_DEBOUNCE_MS       = 14;    // Fast debounce for clean keying
constexpr int   BTN_LONG_PRESS_MS     = 550;   // Hold duration on Button 2 / Menu actions
constexpr int   MENU_CHORD_HOLD_MS    = 550;   // Hold Button 1 + Button 2 together to open Menu
constexpr bool  INITIAL_SHOW_HINTS    = true;  // Show reference (. -) pattern at startup
constexpr char  INITIAL_DRILL[]       = "MORSE"; // Opening word at power-on
