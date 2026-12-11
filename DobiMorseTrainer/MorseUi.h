#pragma once

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string_view>

#include "MorseLogic.h"

namespace MorseUi {

struct TinyGlyph {
  uint8_t width;
  uint8_t rows[5];
};

// Crisp 5px pixel-art micro-font for compact HUD badges and tree labels on 128x64 OLED
constexpr TinyGlyph TINY_LETTERS[26] = {
    {3, {0b010, 0b101, 0b111, 0b101, 0b101}},           // A
    {3, {0b110, 0b101, 0b110, 0b101, 0b110}},           // B
    {3, {0b011, 0b100, 0b100, 0b100, 0b011}},           // C
    {3, {0b110, 0b101, 0b101, 0b101, 0b110}},           // D
    {3, {0b111, 0b100, 0b110, 0b100, 0b111}},           // E
    {3, {0b111, 0b100, 0b110, 0b100, 0b100}},           // F
    {4, {0b0111, 0b1000, 0b1011, 0b1001, 0b0111}},      // G
    {3, {0b101, 0b101, 0b111, 0b101, 0b101}},           // H
    {3, {0b111, 0b010, 0b010, 0b010, 0b111}},           // I
    {3, {0b001, 0b001, 0b001, 0b101, 0b010}},           // J
    {3, {0b101, 0b101, 0b110, 0b101, 0b101}},           // K
    {3, {0b100, 0b100, 0b100, 0b100, 0b111}},           // L
    {5, {0b10001, 0b11011, 0b10101, 0b10001, 0b10001}}, // M
    {4, {0b1001, 0b1101, 0b1011, 0b1001, 0b1001}},      // N
    {4, {0b0110, 0b1001, 0b1001, 0b1001, 0b0110}},      // O
    {3, {0b110, 0b101, 0b110, 0b100, 0b100}},           // P
    {4, {0b0110, 0b1001, 0b1001, 0b0110, 0b0011}},      // Q
    {4, {0b1110, 0b1001, 0b1110, 0b1010, 0b1001}},      // R
    {3, {0b011, 0b100, 0b010, 0b001, 0b110}},           // S
    {3, {0b111, 0b010, 0b010, 0b010, 0b010}},           // T
    {3, {0b101, 0b101, 0b101, 0b101, 0b111}},           // U
    {3, {0b101, 0b101, 0b101, 0b101, 0b010}},           // V
    {5, {0b10001, 0b10001, 0b10101, 0b11011, 0b10001}}, // W
    {3, {0b101, 0b101, 0b010, 0b101, 0b101}},           // X
    {3, {0b101, 0b101, 0b010, 0b010, 0b010}},           // Y
    {3, {0b111, 0b001, 0b010, 0b100, 0b111}},           // Z
};

constexpr TinyGlyph TINY_DIGITS[10] = {
    {3, {0b111, 0b101, 0b101, 0b101, 0b111}}, // 0
    {2, {0b11, 0b01, 0b01, 0b01, 0b01}},      // 1
    {3, {0b111, 0b001, 0b111, 0b100, 0b111}}, // 2
    {3, {0b111, 0b001, 0b111, 0b001, 0b111}}, // 3
    {3, {0b101, 0b101, 0b111, 0b001, 0b001}}, // 4
    {3, {0b111, 0b100, 0b111, 0b001, 0b111}}, // 5
    {3, {0b111, 0b100, 0b111, 0b101, 0b111}}, // 6
    {3, {0b111, 0b001, 0b010, 0b010, 0b010}}, // 7
    {3, {0b111, 0b101, 0b111, 0b101, 0b111}}, // 8
    {3, {0b111, 0b101, 0b111, 0b001, 0b111}}, // 9
};

inline bool lookupTinyGlyph(char ch, TinyGlyph& out) {
  const char c = toUpperAscii(ch);
  if (c >= 'A' && c <= 'Z') {
    out = TINY_LETTERS[c - 'A'];
    return true;
  }
  if (c >= '0' && c <= '9') {
    out = TINY_DIGITS[c - '0'];
    return true;
  }
  switch (c) {
    case ':': out = TinyGlyph{1, {0b0, 0b1, 0b0, 0b1, 0b0}}; return true;
    case '.': out = TinyGlyph{1, {0b0, 0b0, 0b0, 0b0, 0b1}}; return true;
    case '-': out = TinyGlyph{3, {0b000, 0b000, 0b111, 0b000, 0b000}}; return true;
    case '/': out = TinyGlyph{3, {0b001, 0b001, 0b010, 0b100, 0b100}}; return true;
    case '+': out = TinyGlyph{3, {0b000, 0b010, 0b111, 0b010, 0b000}}; return true;
    case '=': out = TinyGlyph{3, {0b000, 0b111, 0b000, 0b111, 0b000}}; return true;
    case '?': out = TinyGlyph{3, {0b110, 0b001, 0b010, 0b000, 0b010}}; return true;
    case '!': out = TinyGlyph{1, {0b1, 0b1, 0b1, 0b0, 0b1}}; return true;
    default: return false;
  }
}

inline int16_t drawTinyText(Adafruit_SSD1306& oled, int16_t x, int16_t y, const char* text, uint16_t color) {
  if (!text) return x;
  int16_t cx = x;
  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (text[i] == ' ') {
      cx += 3;
      continue;
    }
    TinyGlyph g{};
    if (!lookupTinyGlyph(text[i], g)) continue;
    for (uint8_t r = 0; r < 5; ++r) {
      const uint8_t bits = g.rows[r];
      for (uint8_t c = 0; c < g.width; ++c) {
        if ((bits >> (g.width - 1 - c)) & 0x01) {
          oled.drawPixel(cx + c, y + r, color);
        }
      }
    }
    cx += g.width + 1;
  }
  return cx;
}

inline int16_t measureTinyText(const char* text) {
  if (!text || !text[0]) return 0;
  int16_t w = 0;
  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (text[i] == ' ') {
      w += 3;
      continue;
    }
    TinyGlyph g{};
    if (lookupTinyGlyph(text[i], g)) w += g.width + 1;
  }
  return w > 0 ? (w - 1) : 0;
}

inline void drawTinyPill(Adafruit_SSD1306& oled, int16_t x, int16_t y, int16_t w, const char* label, bool filled) {
  if (filled) {
    oled.fillRect(x, y, w, 9, SSD1306_WHITE);
  } else {
    oled.drawRect(x, y, w, 9, SSD1306_WHITE);
  }
  const int16_t tw = measureTinyText(label);
  const int16_t tx = x + ((w - tw) / 2);
  drawTinyText(oled, tx, y + 2, label, filled ? SSD1306_BLACK : SSD1306_WHITE);
}

inline void drawTopModeTag(Adafruit_SSD1306& oled, const char* tag4) {
  oled.fillRoundRect(0, 0, 27, 11, 2, SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_BLACK);
  oled.setCursor(2, 2);
  oled.print(tag4);
  oled.setTextColor(SSD1306_WHITE);
}

inline void drawLinkBadge(Adafruit_SSD1306& oled, bool wifiUp, bool dobiUp) {
  if (dobiUp) {
    // AI link diamond + DOBI filled capsule
    oled.fillRoundRect(98, 1, 30, 9, 2, SSD1306_WHITE);
    oled.drawPixel(102, 3, SSD1306_BLACK);
    oled.drawFastHLine(101, 4, 3, SSD1306_BLACK);
    oled.drawFastHLine(100, 5, 5, SSD1306_BLACK);
    oled.drawFastHLine(101, 6, 3, SSD1306_BLACK);
    oled.drawPixel(102, 7, SSD1306_BLACK);
    drawTinyText(oled, 108, 3, "DOBI", SSD1306_BLACK);
  } else if (wifiUp) {
    // 3 signal bars + WIFI
    oled.drawFastVLine(99, 7, 2, SSD1306_WHITE);
    oled.drawFastVLine(101, 5, 4, SSD1306_WHITE);
    oled.drawFastVLine(103, 3, 6, SSD1306_WHITE);
    drawTinyText(oled, 107, 3, "WIFI", SSD1306_WHITE);
  } else {
    oled.drawRect(102, 1, 26, 9, SSD1306_WHITE);
    drawTinyText(oled, 106, 3, "LOCL", SSD1306_WHITE);
  }
}

inline void drawProgressRule(Adafruit_SSD1306& oled, float progressRatio) {
  for (int16_t x = 0; x < 128; x += 2) {
    oled.drawPixel(x, 13, SSD1306_WHITE);
  }
  float clamped = progressRatio < 0.0f ? 0.0f : (progressRatio > 1.0f ? 1.0f : progressRatio);
  const int16_t fillW = static_cast<int16_t>(clamped * 128.0f);
  if (fillW > 0) {
    oled.fillRect(0, 13, fillW, 2, SSD1306_WHITE);
  }
}

inline void drawFooterTicker(Adafruit_SSD1306& oled, const char* msg, uint32_t msgStartedAt, uint32_t now) {
  for (int16_t x = 0; x < 128; x += 3) {
    oled.drawPixel(x, 54, SSD1306_WHITE);
  }
  if (!msg || !msg[0]) return;
  const size_t len = strlen(msg);
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 56);
  if (len <= 21) {
    oled.print(msg);
    return;
  }
  const uint32_t elapsed   = now - msgStartedAt;
  const uint32_t pauseMs   = 950;
  const size_t   maxOffset = len - 21;
  size_t         offset    = 0;
  if (elapsed > pauseMs) {
    offset = ((elapsed - pauseMs) / 115U) % (maxOffset + 7U);
    if (offset > maxOffset) offset = maxOffset;
  }
  char window[22];
  strncpy(window, msg + offset, 21);
  window[21] = '\0';
  oled.print(window);
}

inline void drawInlineMorse(Adafruit_SSD1306& oled, int16_t x, int16_t y, const char* pattern, int16_t maxX = 126) {
  if (!pattern) return;
  int16_t cx = x;
  for (size_t i = 0; pattern[i] != '\0'; ++i) {
    if (pattern[i] == '.') {
      if (cx + 5 > maxX) break;
      oled.fillCircle(cx + 2, y + 2, 2, SSD1306_WHITE);
      cx += 8;
    } else if (pattern[i] == '-') {
      if (cx + 10 > maxX) break;
      oled.fillRoundRect(cx, y, 10, 5, 1, SSD1306_WHITE);
      cx += 13;
    }
  }
}

// ============================================================================
// 1. ACTIVE TRAINING HUD (128x64)
// ============================================================================
struct TrainingView {
  DrillKind   kind;
  KeyerMode   keyerMode;
  HintsMode   hintsMode;
  bool        wifiUp;
  bool        dobiUp;
  int         targetWpm;
  const char* drillText;
  size_t      drillLen;
  size_t      drillIndex;
  const char* focusLetters;
  bool        showRefPattern;
  const char* inputPattern;
  size_t      inputLen;
  bool        liveHoldActive;
  char        liveHoldSymbol;
  float       holdRatio;      // 0..1 across 4.2x dit scale while holding straight key
  float       gapRemainRatio; // 1..0 countdown before auto-commit
  float       splitScaleRatio;
  int8_t      flashVerdict;   // 1 = OK flash, -1 = ERR flash, 0 = none
  const char* footerText;
  uint32_t    footerSince;
  uint32_t    now;
};

inline void renderTrainingHud(Adafruit_SSD1306& oled, const TrainingView& v) {
  const char* modeTag = "DRIL";
  if (v.kind == DrillKind::WordPractice) modeTag = "WORD";
  else if (v.kind == DrillKind::WeakFocus) modeTag = "WEAK";
  drawTopModeTag(oled, modeTag);

  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(29, 2);
  oled.printf("%dWPM", v.targetWpm);

  drawTinyPill(oled, 60, 1, 16, keyerModeShortTag(v.keyerMode), false);
  drawTinyPill(oled, 78, 1, 17, v.hintsMode == HintsMode::Off ? "OFF" : hintsModeShortTag(v.hintsMode),
               v.hintsMode == HintsMode::On);
  drawLinkBadge(oled, v.wifiUp, v.dobiUp);

  const size_t totalPlayable = countPlayableChars(v.drillText);
  const size_t donePlayable  = v.drillIndex > 0 ? playableOrdinalAt(v.drillText, v.drillIndex - 1) : 0;
  const float  prog = totalPlayable > 0 ? static_cast<float>(donePlayable) / static_cast<float>(totalPlayable) : 0.0f;
  drawProgressRule(oled, prog);

  // --- Left Hero Target Letter Card (x=0..25, y=17..42) ---
  const char target      = (v.drillIndex < v.drillLen) ? v.drillText[v.drillIndex] : '-';
  const bool isFocusChar = containsChar(v.focusLetters, target);
  if (isFocusChar) {
    // Double-framed spotlight card for weak/focus letters
    oled.drawRoundRect(0, 17, 26, 26, 3, SSD1306_WHITE);
    oled.fillRoundRect(2, 19, 22, 22, 2, SSD1306_WHITE);
  } else {
    oled.fillRoundRect(0, 17, 26, 26, 3, SSD1306_WHITE);
  }
  oled.setTextColor(SSD1306_BLACK);
  oled.setTextSize(2);
  oled.setCursor(8, 23);
  oled.write(target);
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);

  // --- Right Upper Row: Sliding Word / Sequence Ribbon (x=30..126, y=16..26) ---
  constexpr size_t WINDOW_SLOTS = 12;
  size_t winStart = 0;
  if (v.drillLen > WINDOW_SLOTS && v.drillIndex > 4) {
    winStart = v.drillIndex - 4;
    if (winStart + WINDOW_SLOTS > v.drillLen) winStart = v.drillLen - WINDOW_SLOTS;
  }

  for (size_t s = 0; s < WINDOW_SLOTS && (winStart + s) < v.drillLen; ++s) {
    const size_t idx = winStart + s;
    const char   ch  = v.drillText[idx];
    const int16_t cx = static_cast<int16_t>(30 + s * 8);
    if (ch == ' ') {
      if (idx < v.drillIndex) oled.drawPixel(cx + 3, 25, SSD1306_WHITE);
      continue;
    }
    if (idx == v.drillIndex) {
      oled.fillRect(cx, 16, 7, 10, SSD1306_WHITE);
      oled.setTextColor(SSD1306_BLACK);
      oled.setCursor(cx + 1, 17);
      oled.write(ch);
      oled.setTextColor(SSD1306_WHITE);
    } else {
      oled.setCursor(cx + 1, 17);
      oled.write(ch);
      if (idx < v.drillIndex) {
        // Completed underline tick
        oled.drawFastHLine(cx + 1, 25, 5, SSD1306_WHITE);
      } else if (containsChar(v.focusLetters, ch)) {
        // Upcoming weak/focus letter marker dots
        oled.drawPixel(cx + 2, 25, SSD1306_WHITE);
        oled.drawPixel(cx + 4, 25, SSD1306_WHITE);
      }
    }
  }

  // --- Right Middle: Vertically Aligned Reference & Live Morse Tracks (x=30..98) ---
  const char* refPat = patternForChar(target);
  const size_t refLen = refPat ? strlen(refPat) : 0;

  char effectiveInput[8] = {};
  size_t effLen = 0;
  if (v.inputPattern && v.inputLen > 0) {
    effLen = v.inputLen > 6 ? 6 : v.inputLen;
    memcpy(effectiveInput, v.inputPattern, effLen);
  }
  if (v.liveHoldActive && effLen < 6) {
    effectiveInput[effLen++] = v.liveHoldSymbol;
  }
  effectiveInput[effLen] = '\0';

  const size_t maxSyms = (v.showRefPattern && refLen > effLen) ? refLen : effLen;
  int16_t slotX[6] = {};
  int16_t runX = 30;
  for (size_t i = 0; i < maxSyms && i < 6; ++i) {
    slotX[i] = runX;
    const bool refDash = v.showRefPattern && i < refLen && refPat[i] == '-';
    const bool inDash  = i < effLen && effectiveInput[i] == '-';
    const int16_t slotW = (refDash || inDash) ? 10 : 5;
    runX += slotW + 3;
  }

  // Track A: Reference Pattern (y=29..32)
  if (v.showRefPattern && refPat) {
    for (size_t i = 0; i < refLen && i < 6; ++i) {
      const int16_t sx      = slotX[i];
      const bool    matched = (i < v.inputLen && v.inputPattern[i] == refPat[i]);
      if (refPat[i] == '.') {
        if (matched) oled.fillCircle(sx + 2, 30, 2, SSD1306_WHITE);
        else oled.drawCircle(sx + 2, 30, 2, SSD1306_WHITE);
      } else {
        if (matched) oled.fillRect(sx, 29, 10, 4, SSD1306_WHITE);
        else oled.drawRect(sx, 29, 10, 4, SSD1306_WHITE);
      }
    }
  } else {
    drawTinyText(oled, 30, 29, v.keyerMode == KeyerMode::Paddle ? "MEMORY MODE" : "MEMORY  B2:HEAR",
                 SSD1306_WHITE);
  }

  // Track B: Live Input Pattern (y=37..40)
  if (effLen > 0) {
    for (size_t i = 0; i < effLen && i < 6; ++i) {
      const int16_t sx     = slotX[i];
      const bool    isLive = v.liveHoldActive && (i + 1 == effLen);
      if (effectiveInput[i] == '.') {
        if (isLive) {
          oled.drawCircle(sx + 2, 38, 2, SSD1306_WHITE);
          oled.drawPixel(sx + 2, 38, SSD1306_WHITE);
        } else {
          oled.fillCircle(sx + 2, 38, 2, SSD1306_WHITE);
        }
      } else {
        if (isLive) {
          oled.drawRect(sx, 37, 10, 4, SSD1306_WHITE);
          oled.fillRect(sx + 2, 38, 6, 2, SSD1306_WHITE);
        } else {
          oled.fillRect(sx, 37, 10, 4, SSD1306_WHITE);
        }
      }
    }
  } else if (v.focusLetters && v.focusLetters[0] != '\0') {
    char focLine[20] = "FOCUS: ";
    size_t p = strlen(focLine);
    for (size_t i = 0; v.focusLetters[i] != '\0' && p + 2 < sizeof(focLine); ++i) {
      focLine[p++] = v.focusLetters[i];
      if (v.focusLetters[i + 1] != '\0' && p + 2 < sizeof(focLine)) focLine[p++] = ' ';
    }
    focLine[p] = '\0';
    drawTinyText(oled, 30, 37, focLine, SSD1306_WHITE);
  } else {
    const char* idleGuide = (v.keyerMode == KeyerMode::Paddle) ? "B1:DIT  B2:DAH" : "B1:KEY  B2:DEMO";
    drawTinyText(oled, 30, 37, idleGuide, SSD1306_WHITE);
  }

  // Right Live Decoder / Verdict Pill (x=102..127, y=29..42)
  if (effLen > 0) {
    const char preview = decodePattern(std::string_view(effectiveInput, effLen));
    const bool matches = (preview == target);
    if (matches) {
      oled.fillRoundRect(103, 30, 25, 12, 2, SSD1306_WHITE);
      oled.setTextColor(SSD1306_BLACK);
    } else {
      oled.drawRoundRect(103, 30, 25, 12, 2, SSD1306_WHITE);
      oled.setTextColor(SSD1306_WHITE);
    }
    oled.setCursor(108, 32);
    oled.printf("=%c", preview);
    oled.setTextColor(SSD1306_WHITE);
  } else if (v.flashVerdict > 0) {
    oled.fillRoundRect(103, 30, 25, 12, 2, SSD1306_WHITE);
    oled.setTextColor(SSD1306_BLACK);
    oled.setCursor(107, 32);
    oled.print("OK!");
    oled.setTextColor(SSD1306_WHITE);
  } else if (v.flashVerdict < 0) {
    oled.drawRoundRect(103, 30, 25, 12, 2, SSD1306_WHITE);
    oled.setCursor(105, 32);
    oled.print("TRY");
  } else if (totalPlayable > 0) {
    const unsigned curOrd = static_cast<unsigned>(playableOrdinalAt(v.drillText, v.drillIndex));
    char countBuf[10];
    snprintf(countBuf, sizeof(countBuf), "%u/%u", curOrd, static_cast<unsigned>(totalPlayable));
    const int16_t tw = measureTinyText(countBuf);
    drawTinyText(oled, 127 - tw, 35, countBuf, SSD1306_WHITE);
  }

  // --- Full-Width Precision Timing & Commit Gauge (x=0..127, y=46..51) ---
  constexpr int16_t barX = 0;
  constexpr int16_t barY = 46;
  constexpr int16_t barW = 128;
  constexpr int16_t barH = 6;
  constexpr float   MAX_UNITS = 4.2f;

  const int16_t tickDitX   = barX + static_cast<int16_t>((1.0f / MAX_UNITS) * barW);
  const int16_t tickSplitX = barX + static_cast<int16_t>(v.splitScaleRatio * barW);
  const int16_t tickDahX   = barX + static_cast<int16_t>((3.0f / MAX_UNITS) * barW);

  oled.drawRect(barX, barY, barW, barH, SSD1306_WHITE);
  oled.drawFastVLine(tickDitX, barY - 2, 2, SSD1306_WHITE);
  oled.drawFastVLine(tickSplitX, barY - 2, barH + 3, SSD1306_WHITE);
  oled.drawFastVLine(tickDahX, barY - 2, 2, SSD1306_WHITE);

  if (v.liveHoldActive) {
    const float r = v.holdRatio < 0.0f ? 0.0f : (v.holdRatio > 1.0f ? 1.0f : v.holdRatio);
    const int16_t fillW = static_cast<int16_t>(r * static_cast<float>(barW - 2));
    if (fillW > 0) oled.fillRect(barX + 1, barY + 1, fillW, barH - 2, SSD1306_WHITE);
  } else if (v.inputLen > 0) {
    const float r = v.gapRemainRatio < 0.0f ? 0.0f : (v.gapRemainRatio > 1.0f ? 1.0f : v.gapRemainRatio);
    const int16_t fillW = static_cast<int16_t>(r * static_cast<float>(barW - 2));
    for (int16_t gx = 1; gx <= fillW; gx += 2) {
      oled.drawFastVLine(barX + gx, barY + 1, barH - 2, SSD1306_WHITE);
    }
  }

  drawFooterTicker(oled, v.footerText, v.footerSince, v.now);
}

// ============================================================================
// 2. ROUND SUMMARY DASHBOARD (128x64)
// ============================================================================
struct SummaryView {
  uint32_t    roundId;
  bool        wifiUp;
  bool        dobiUp;
  float       accuracyPct;
  float       effectiveWpm;
  int         targetWpm;
  float       dahDitRatio;
  char        roundWorstChar;
  const char* topWeakLetters;
  bool        coachWaiting;
  bool        coachReady;
  const char* stagedText;
  int         stagedWpm;
  const char* footerText;
  uint32_t    footerSince;
  uint32_t    now;
};

inline void renderSummaryHud(Adafruit_SSD1306& oled, const SummaryView& v) {
  drawTopModeTag(oled, "DONE");
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(31, 2);
  oled.printf("ROUND #%lu", static_cast<unsigned long>(v.roundId));
  drawLinkBadge(oled, v.wifiUp, v.dobiUp);
  drawProgressRule(oled, v.accuracyPct / 100.0f);

  // Left Accuracy Score Card (x=0..43, y=17..36)
  oled.drawRoundRect(0, 17, 44, 19, 3, SSD1306_WHITE);
  const int pctInt = static_cast<int>(v.accuracyPct + 0.5f);
  if (pctInt >= 100) {
    oled.setTextSize(1);
    oled.setCursor(6, 23);
    oled.print("100%");
  } else {
    oled.setTextSize(2);
    oled.setCursor(5, 19);
    oled.printf("%2d", pctInt < 0 ? 0 : pctInt);
    oled.setTextSize(1);
    oled.setCursor(31, 24);
    oled.write('%');
  }

  // Right Speed & Ratio Metrics (x=48..127)
  oled.setTextSize(1);
  oled.setCursor(48, 18);
  oled.printf("SPD %.1f/%dW", v.effectiveWpm, v.targetWpm);

  oled.setCursor(48, 28);
  if (v.dahDitRatio > 0.05f) {
    const char* grade = (v.dahDitRatio < 2.4f) ? "SHRT" : (v.dahDitRatio > 3.7f ? "LONG" : "GOOD");
    oled.printf("1:%.1f %s", v.dahDitRatio, grade);
  } else {
    oled.print("AUTO TIMING");
  }

  // Weak Letter Spotlight Row (y=39..50)
  if (v.roundWorstChar != '\0') {
    drawTinyText(oled, 0, 42, "HARD:", SSD1306_WHITE);
    oled.fillRoundRect(25, 39, 13, 11, 2, SSD1306_WHITE);
    oled.setTextColor(SSD1306_BLACK);
    oled.setCursor(29, 41);
    oled.write(v.roundWorstChar);
    oled.setTextColor(SSD1306_WHITE);
    drawInlineMorse(oled, 43, 42, patternForChar(v.roundWorstChar), 96);
  } else if (v.topWeakLetters && v.topWeakLetters[0] != '\0') {
    char buf[26];
    snprintf(buf, sizeof(buf), "CLEAN! WEAK:%s", v.topWeakLetters);
    drawTinyText(oled, 0, 42, buf, SSD1306_WHITE);
  } else {
    drawTinyText(oled, 0, 42, "CLEAN ROUND! GREAT RHYTHM", SSD1306_WHITE);
  }

  // Right prompt pill on row 40
  if (v.coachReady) {
    drawTinyPill(oled, 98, 40, 30, "NEXT!", true);
  } else if (v.coachWaiting && v.dobiUp) {
    const uint8_t phase = static_cast<uint8_t>((v.now / 320U) % 3U);
    drawTinyPill(oled, 98, 40, 30, phase == 0 ? "AI." : (phase == 1 ? "AI.." : "AI..."), false);
  } else {
    drawTinyPill(oled, 98, 40, 30, "B1:GO", false);
  }

  drawFooterTicker(oled, v.footerText, v.footerSince, v.now);
}

// ============================================================================
// 3. EAR COPY QUIZ SCREEN (128x64)
// ============================================================================
struct EarQuizView {
  bool        wifiUp;
  bool        dobiUp;
  const char* secretWord;
  int         quizWpm;
  bool        revealed;
  bool        audioPlaying;
  const char* footerText;
  uint32_t    footerSince;
  uint32_t    now;
};

inline void renderEarQuizHud(Adafruit_SSD1306& oled, const EarQuizView& v) {
  drawTopModeTag(oled, "QUIZ");
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(31, 2);
  oled.printf("EAR %dWPM", v.quizWpm);
  drawLinkBadge(oled, v.wifiUp, v.dobiUp);
  drawProgressRule(oled, v.revealed ? 1.0f : 0.5f);

  const size_t len = v.secretWord ? strlen(v.secretWord) : 0;
  const size_t showN = len > 8 ? 8 : len;
  const int16_t tileW = 13;
  const int16_t gap   = 2;
  const int16_t totalW = showN > 0 ? static_cast<int16_t>(showN * tileW + (showN - 1) * gap) : 0;
  int16_t startX = (128 - totalW) / 2;
  if (startX < 0) startX = 0;

  for (size_t i = 0; i < showN; ++i) {
    const int16_t tx = startX + static_cast<int16_t>(i * (tileW + gap));
    const char ch = v.secretWord[i];
    if (ch == ' ') continue;
    if (v.revealed) {
      oled.fillRoundRect(tx, 19, tileW, 17, 2, SSD1306_WHITE);
      oled.setTextColor(SSD1306_BLACK);
      oled.setCursor(tx + 4, 24);
      oled.write(ch);
      oled.setTextColor(SSD1306_WHITE);
    } else {
      oled.drawRoundRect(tx, 19, tileW, 17, 2, SSD1306_WHITE);
      const bool wave = v.audioPlaying && (((v.now / 140U) + i) % 2U == 0U);
      oled.setCursor(tx + 4, wave ? 23 : 24);
      oled.write('?');
    }
  }

  if (v.revealed) {
    drawTinyText(oled, 2, 42, "B1:BACK  B2:HEAR  HOLD2:KEY", SSD1306_WHITE);
  } else {
    drawTinyText(oled, 2, 42, "B2:REPLAY  HOLD2:SLOW  B1:SHOW", SSD1306_WHITE);
  }

  drawFooterTicker(oled, v.footerText, v.footerSince, v.now);
}

// ============================================================================
// 4. QUICK CONTROLS MENU (128x64)
// ============================================================================
inline void renderQuickMenuHud(Adafruit_SSD1306& oled, uint8_t selectedIdx, KeyerMode keyer,
                               int wpm, HintsMode hints, const char* topWeak, uint32_t now) {
  drawTopModeTag(oled, "MENU");
  drawTinyText(oled, 32, 3, "B1:NEXT   B2:SELECT", SSD1306_WHITE);
  drawProgressRule(oled, 1.0f);

  char items[7][22];
  snprintf(items[0], sizeof(items[0]), "Resume Practice");
  snprintf(items[1], sizeof(items[1]), "Keyer: %s", keyerModeLabel(keyer));
  snprintf(items[2], sizeof(items[2]), "Speed: %d WPM", wpm);
  snprintf(items[3], sizeof(items[3]), "Hints: %s", hintsModeLabel(hints));
  snprintf(items[4], sizeof(items[4]), "Hear Full Word");
  if (topWeak && topWeak[0]) {
    snprintf(items[5], sizeof(items[5]), "Practice Weak (%s)", topWeak);
  } else {
    snprintf(items[5], sizeof(items[5]), "New Word Workout");
  }
  snprintf(items[6], sizeof(items[6]), "Morse Tree Map");

  constexpr uint8_t TOTAL_ITEMS = 7;
  constexpr uint8_t VISIBLE_ROWS = 4;
  uint8_t scrollTop = 0;
  if (selectedIdx >= VISIBLE_ROWS) {
    scrollTop = selectedIdx - (VISIBLE_ROWS - 1);
  }

  oled.setTextSize(1);
  for (uint8_t row = 0; row < VISIBLE_ROWS && (scrollTop + row) < TOTAL_ITEMS; ++row) {
    const uint8_t idx = scrollTop + row;
    const int16_t ry  = static_cast<int16_t>(17 + row * 9);
    const bool    sel = (idx == selectedIdx);
    if (sel) {
      oled.fillRoundRect(0, ry - 1, 124, 9, 2, SSD1306_WHITE);
      oled.setTextColor(SSD1306_BLACK);
    } else {
      oled.setTextColor(SSD1306_WHITE);
    }
    oled.setCursor(3, ry);
    oled.print(items[idx]);
  }
  oled.setTextColor(SSD1306_WHITE);

  // Scrollbar track on far right (x=126)
  oled.drawFastVLine(126, 17, 35, SSD1306_WHITE);
  const int16_t thumbY = 17 + static_cast<int16_t>((selectedIdx * 27) / (TOTAL_ITEMS - 1));
  oled.fillRect(125, thumbY, 3, 8, SSD1306_WHITE);

  const char* desc = "Return to current drill";
  switch (selectedIdx) {
    case 1:
      if (keyer == KeyerMode::Straight) desc = "Hold B1=Dah (measures 1:3)";
      else if (keyer == KeyerMode::FastKey) desc = "Auto-Dah on hold, B2=Audio";
      else desc = "B1=Dit(.)  B2=Dah(-) fast";
      break;
    case 2: desc = "Adjust target Morse WPM"; break;
    case 3:
      if (hints == HintsMode::On) desc = "Show target dots & dashes";
      else if (hints == HintsMode::Auto) desc = "Hide first, show if missed";
      else desc = "Pure memory + audio demo";
      break;
    case 4: desc = "Listen to entire word/drill"; break;
    case 5: desc = "Load word for weak letters"; break;
    case 6: desc = "Interactive 26-letter tree"; break;
    default: break;
  }
  drawFooterTicker(oled, desc, now, now);
}

// ============================================================================
// 5. INTERACTIVE 26-LETTER MORSE BINARY TREE MAP (128x64, ENGLISH)
// ============================================================================
enum class TreeNodeShape : uint8_t { DotCircle, DashHoriz, DashVert };

struct TreeNode {
  char          letter;
  const char*   pattern;
  int16_t       x;
  int16_t       y;
  int16_t       labelX;
  int16_t       labelY;
  TreeNodeShape shape;
  int8_t        parentIdx;
};

constexpr int16_t TREE_ROOT_X = 61;
constexpr int16_t TREE_ROOT_Y = 15;

constexpr TreeNode MORSE_TREE_NODES[26] = {
    {'T', "-",    46, 15, 45,  8, TreeNodeShape::DashHoriz, -1},
    {'M', "--",   27, 15, 25,  8, TreeNodeShape::DashHoriz,  0},
    {'O', "---",   9, 15,  7,  8, TreeNodeShape::DashHoriz,  1},
    {'G', "--.",  27, 23, 31, 21, TreeNodeShape::DotCircle,  1},
    {'Q', "--.-",  9, 23,  1, 21, TreeNodeShape::DashHoriz,  3},
    {'Z', "--..", 27, 30, 31, 28, TreeNodeShape::DotCircle,  3},
    {'N', "-.",   46, 39, 50, 37, TreeNodeShape::DotCircle,  0},
    {'K', "-.-",  27, 39, 26, 32, TreeNodeShape::DashHoriz,  6},
    {'Y', "-.--",  9, 39,  8, 32, TreeNodeShape::DashHoriz,  7},
    {'C', "-.-.", 27, 47, 31, 45, TreeNodeShape::DotCircle,  7},
    {'D', "-..",  46, 54, 50, 52, TreeNodeShape::DotCircle,  6},
    {'X', "-..-", 27, 54, 19, 52, TreeNodeShape::DashHoriz, 10},
    {'B', "-...", 46, 61, 39, 59, TreeNodeShape::DotCircle, 10},
    {'E', ".",    74, 15, 73,  8, TreeNodeShape::DotCircle, -1},
    {'I', "..",   90, 15, 89,  8, TreeNodeShape::DotCircle, 13},
    {'S', "...", 106, 15,105,  8, TreeNodeShape::DotCircle, 14},
    {'H', "....",121, 15,120,  8, TreeNodeShape::DotCircle, 15},
    {'U', "..-",  90, 24, 83, 22, TreeNodeShape::DashVert,  14},
    {'F', "..-.", 90, 33, 94, 31, TreeNodeShape::DotCircle, 17},
    {'V', "...-",106, 24,110, 22, TreeNodeShape::DashVert,  15},
    {'A', ".-",   74, 41, 67, 39, TreeNodeShape::DashVert,  13},
    {'R', ".-.",  90, 41, 88, 45, TreeNodeShape::DotCircle, 20},
    {'L', ".-..",106, 41,110, 39, TreeNodeShape::DotCircle, 21},
    {'W', ".--",  74, 53, 65, 51, TreeNodeShape::DashVert,  20},
    {'P', ".--.", 90, 53, 94, 51, TreeNodeShape::DotCircle, 23},
    {'J', ".---", 74, 60, 78, 59, TreeNodeShape::DashVert,  23},
};

inline bool isPrefixOfPattern(const char* nodePat, std::string_view activePat) {
  if (activePat.empty()) return false;
  const size_t nLen = strlen(nodePat);
  return nLen <= activePat.size() && activePat.substr(0, nLen) == nodePat;
}

inline void renderMorseTreeHud(Adafruit_SSD1306& oled, std::string_view activePattern,
                               char spotlightLetter, uint32_t now) {
  // Top split header around central antenna: left shows target/controls, right shows live decode
  char leftHdr[14];
  if (spotlightLetter >= 'A' && spotlightLetter <= 'Z') {
    snprintf(leftHdr, sizeof(leftHdr), "FIND:%c", spotlightLetter);
  } else {
    snprintf(leftHdr, sizeof(leftHdr), "B1:. B2:-");
  }
  drawTinyText(oled, 0, 1, leftHdr, SSD1306_WHITE);

  if (!activePattern.empty()) {
    char patBuf[8] = {};
    const size_t n = activePattern.size() > 5 ? 5 : activePattern.size();
    memcpy(patBuf, activePattern.data(), n);
    patBuf[n] = '\0';
    char rightHdr[14];
    snprintf(rightHdr, sizeof(rightHdr), "%s=%c", patBuf, decodePattern(activePattern));
    drawTinyText(oled, 70, 1, rightHdr, SSD1306_WHITE);
  } else {
    drawTinyText(oled, 70, 1, "1+2:EXIT", SSD1306_WHITE);
  }

  // Central antenna icon
  oled.drawTriangle(TREE_ROOT_X - 4, 1, TREE_ROOT_X + 4, 1, TREE_ROOT_X, 6, SSD1306_WHITE);
  oled.drawFastVLine(TREE_ROOT_X, 1, TREE_ROOT_Y, SSD1306_WHITE);
  if (!activePattern.empty()) {
    oled.drawFastVLine(TREE_ROOT_X - 1, 6, TREE_ROOT_Y - 5, SSD1306_WHITE);
  }

  // Draw connecting branches
  for (size_t i = 0; i < 26; ++i) {
    const TreeNode& node = MORSE_TREE_NODES[i];
    const bool      lit  = isPrefixOfPattern(node.pattern, activePattern);
    const int16_t   px   = (node.parentIdx < 0) ? TREE_ROOT_X : MORSE_TREE_NODES[node.parentIdx].x;
    const int16_t   py   = (node.parentIdx < 0) ? TREE_ROOT_Y : MORSE_TREE_NODES[node.parentIdx].y;
    oled.drawLine(px, py, node.x, node.y, SSD1306_WHITE);
    if (lit) {
      if (py == node.y) oled.drawLine(px, py - 1, node.x, node.y - 1, SSD1306_WHITE);
      else if (px == node.x) oled.drawLine(px - 1, py, node.x - 1, node.y, SSD1306_WHITE);
    }
  }

  const bool blinkOn = ((now / 240U) % 2U) == 0U;
  for (size_t i = 0; i < 26; ++i) {
    const TreeNode& node     = MORSE_TREE_NODES[i];
    const bool      onPath   = isPrefixOfPattern(node.pattern, activePattern);
    const bool      isTip    = onPath && (strlen(node.pattern) == activePattern.size());
    const bool      isTarget = (spotlightLetter == node.letter);
    const bool      filled   = onPath || (isTarget && blinkOn);

    switch (node.shape) {
      case TreeNodeShape::DotCircle:
        if (filled) {
          oled.fillCircle(node.x, node.y, isTip ? 3 : 2, SSD1306_WHITE);
        } else {
          oled.fillCircle(node.x, node.y, 2, SSD1306_BLACK);
          oled.drawCircle(node.x, node.y, 2, SSD1306_WHITE);
        }
        break;
      case TreeNodeShape::DashHoriz:
        if (filled) {
          const int16_t w = isTip ? 9 : 7;
          const int16_t h = isTip ? 5 : 4;
          oled.fillRect(node.x - w / 2, node.y - h / 2, w, h, SSD1306_WHITE);
        } else {
          oled.fillRect(node.x - 3, node.y - 2, 7, 4, SSD1306_BLACK);
          oled.drawRect(node.x - 3, node.y - 2, 7, 4, SSD1306_WHITE);
        }
        break;
      case TreeNodeShape::DashVert:
        if (filled) {
          const int16_t w = isTip ? 5 : 4;
          const int16_t h = isTip ? 8 : 6;
          oled.fillRect(node.x - w / 2, node.y - h / 2, w, h, SSD1306_WHITE);
        } else {
          oled.fillRect(node.x - 2, node.y - 3, 4, 6, SSD1306_BLACK);
          oled.drawRect(node.x - 2, node.y - 3, 4, 6, SSD1306_WHITE);
        }
        break;
    }

    const TinyGlyph& g = TINY_LETTERS[node.letter - 'A'];
    const bool invLabel = isTip || (isTarget && blinkOn);
    if (invLabel) {
      oled.fillRect(node.labelX - 1, node.labelY - 1, g.width + 2, 7, SSD1306_WHITE);
    }
    char one[2] = {node.letter, '\0'};
    drawTinyText(oled, node.labelX, node.labelY, one, invLabel ? SSD1306_BLACK : SSD1306_WHITE);
  }
}

} // namespace MorseUi
