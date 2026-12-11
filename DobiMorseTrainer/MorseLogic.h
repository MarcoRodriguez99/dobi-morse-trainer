#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string_view>

enum class KeyerMode : uint8_t {
  Straight = 0, // BTN1 hold duration sets dit/dah (measures true 1:3 rhythm)
  FastKey  = 1, // BTN1 tap = dit, short hold auto-fires dah; BTN2 = Audio / Undo
  Paddle   = 2, // Dual paddle: BTN1 tap = dit (.), BTN2 tap = dah (-)
};

enum class HintsMode : uint8_t {
  On   = 0, // Always show target Morse pattern
  Auto = 1, // Hide at first; auto-reveal after a miss on current letter
  Off  = 2, // Memory mode (audio demo still available)
};

enum class DrillKind : uint8_t {
  CharDrill    = 0, // Sequence of individual characters
  WordPractice = 1, // Word or short phrase practice
  WeakFocus    = 2, // Workout targeting weak/struggle letters
};

struct MorseEntry {
  char        character;
  const char* pattern;
};

constexpr MorseEntry MORSE_TABLE[] = {
    {'A', ".-"},    {'B', "-..."},  {'C', "-.-."},  {'D', "-.."},   {'E', "."},     {'F', "..-."},
    {'G', "--."},   {'H', "...."},  {'I', ".."},    {'J', ".---"},  {'K', "-.-"},   {'L', ".-.."},
    {'M', "--"},    {'N', "-."},    {'O', "---"},   {'P', ".--."},  {'Q', "--.-"},  {'R', ".-."},
    {'S', "..."},   {'T', "-"},     {'U', "..-"},   {'V', "...-"},  {'W', ".--"},   {'X', "-..-"},
    {'Y', "-.--"},  {'Z', "--.."},  {'0', "-----"}, {'1', ".----"}, {'2', "..---"}, {'3', "...--"},
    {'4', "....-"}, {'5', "....."}, {'6', "-...."}, {'7', "--..."}, {'8', "---.."}, {'9', "----."},
};

// Curated English & CW vocabulary covering every letter A-Z multiple times
constexpr const char* CW_WORD_BANK[] = {
    "MORSE",  "RADIO",  "SIGNAL", "KEYER",  "BEACON", "PULSE",  "RELAY",  "WAVE",
    "KAYAK",  "RADAR",  "SPARK",  "DARK",   "BARK",   "TREK",   "DESK",   "TRACK",
    "QUEST",  "QUICK",  "QUIET",  "QUIZ",   "EQUAL",  "SQUAD",  "QUOTA",  "CLOCK",
    "PIXEL",  "INDEX",  "MIXER",  "OXIDE",  "RELAX",  "FIXED",  "APEX",   "BOXER",
    "ZERO",   "ZONE",   "ZEBRA",  "JAZZ",   "PRIZE",  "BLAZE",  "OZONE",  "GIZMO",
    "JUMP",   "JOIN",   "MAJOR",  "FJORD",  "ENJOY",  "JET",    "JUDGE",  "JOLT",
    "VOICE",  "VIVID",  "VALVE",  "ROVER",  "RIVER",  "BRAVO",  "SOLVE",  "CURVE",
    "FLASH",  "FIELD",  "FLAME",  "PILOT",  "LASER",  "ALPHA",  "CRAFT",  "CABLE",
    "OMEGA",  "GAMMA",  "STORM",  "CARGO",  "CLOUD",  "LUNAR",  "ULTRA",  "AUDIO",
    "SHIFT",  "SHINE",  "PHASE",  "NORTH",  "WATER",  "WATCH",  "CYBER",  "STUDY",
    "DOBI",   "DEBUG",  "BOARD",  "SOUND",  "CIVIC",  "CHECK",  "DELAY",  "SYNC",
};

constexpr char toUpperAscii(char c) {
  return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

constexpr const char* patternForChar(char c) {
  const char target = toUpperAscii(c);
  for (const auto& entry : MORSE_TABLE) {
    if (entry.character == target) return entry.pattern;
  }
  return nullptr;
}

constexpr char decodePattern(std::string_view pattern) {
  if (pattern.empty()) return '\0';
  for (const auto& entry : MORSE_TABLE) {
    if (pattern == entry.pattern) return entry.character;
  }
  return '?';
}

constexpr int clampWpm(int wpm, int minWpm, int maxWpm) {
  return wpm < minWpm ? minWpm : (wpm > maxWpm ? maxWpm : wpm);
}

constexpr uint32_t ditDurationMs(int wpm) {
  return wpm > 0 ? static_cast<uint32_t>(1200 / wpm) : 120U;
}

constexpr char classifySymbol(uint32_t pressMs, uint32_t ditMs, float splitRatio) {
  return static_cast<float>(pressMs) < static_cast<float>(ditMs) * splitRatio ? '.' : '-';
}

constexpr const char* keyerModeLabel(KeyerMode mode) {
  switch (mode) {
    case KeyerMode::Straight: return "STRAIGHT";
    case KeyerMode::FastKey:  return "FAST-KEY";
    case KeyerMode::Paddle:   return "PADDLE";
  }
  return "STRAIGHT";
}

constexpr const char* keyerModeShortTag(KeyerMode mode) {
  switch (mode) {
    case KeyerMode::Straight: return "KEY";
    case KeyerMode::FastKey:  return "FST";
    case KeyerMode::Paddle:   return "PAD";
  }
  return "KEY";
}

constexpr const char* hintsModeLabel(HintsMode mode) {
  switch (mode) {
    case HintsMode::On:   return "ON";
    case HintsMode::Auto: return "AUTO";
    case HintsMode::Off:  return "OFF";
  }
  return "ON";
}

constexpr const char* hintsModeShortTag(HintsMode mode) {
  switch (mode) {
    case HintsMode::On:   return "HNT";
    case HintsMode::Auto: return "AUT";
    case HintsMode::Off:  return "MEM";
  }
  return "HNT";
}

// Normalizes common UTF-8 Latin characters into clean printable ASCII for SSD1306
inline void normalizeForOled(const char* src, char* dst, size_t dstSize) {
  if (!dst || dstSize == 0) return;
  size_t out = 0;
  if (src) {
    for (size_t i = 0; src[i] != '\0' && out + 1 < dstSize; ++i) {
      const uint8_t b = static_cast<uint8_t>(src[i]);
      if (b >= 0x20 && b <= 0x7E) {
        dst[out++] = static_cast<char>(b);
      } else if (b == 0xC3 && src[i + 1] != '\0') {
        const uint8_t next = static_cast<uint8_t>(src[++i]);
        char mapped = '\0';
        switch (next) {
          case 0xA0: case 0xA1: case 0xA2: case 0xA4: mapped = 'a'; break;
          case 0x80: case 0x81: case 0x82: case 0x84: mapped = 'A'; break;
          case 0xA8: case 0xA9: case 0xAA: case 0xAB: mapped = 'e'; break;
          case 0x88: case 0x89: case 0x8A: case 0x8B: mapped = 'E'; break;
          case 0xAC: case 0xAD: case 0xAE: case 0xAF: mapped = 'i'; break;
          case 0x8C: case 0x8D: case 0x8E: case 0x8F: mapped = 'I'; break;
          case 0xB2: case 0xB3: case 0xB4: case 0xB6: mapped = 'o'; break;
          case 0x92: case 0x93: case 0x94: case 0x96: mapped = 'O'; break;
          case 0xB9: case 0xBA: case 0xBB: case 0xBC: mapped = 'u'; break;
          case 0x99: case 0x9A: case 0x9B: case 0x9C: mapped = 'U'; break;
          case 0xB1: mapped = 'n'; break;
          case 0x91: mapped = 'N'; break;
          default: break;
        }
        if (mapped != '\0') dst[out++] = mapped;
      } else if (b == 0xC2 && src[i + 1] != '\0') {
        ++i;
      } else if (b == 0xE2 && src[i + 1] != '\0' && src[i + 2] != '\0') {
        // Common UTF-8 dashes / quotes -> ASCII hyphen or apostrophe
        const uint8_t b1 = static_cast<uint8_t>(src[i + 1]);
        const uint8_t b2 = static_cast<uint8_t>(src[i + 2]);
        i += 2;
        if (b1 == 0x80 && (b2 == 0x93 || b2 == 0x94)) dst[out++] = '-';
        else if (b1 == 0x80 && (b2 == 0x98 || b2 == 0x99)) dst[out++] = '\'';
      }
    }
  }
  dst[out] = '\0';
}

// Strips everything except playable Morse characters (A-Z, 0-9)
inline size_t sanitizeDrill(const char* raw, char* out, size_t maxChars) {
  if (!out || maxChars == 0) return 0;
  char ascii[96] = {};
  normalizeForOled(raw, ascii, sizeof(ascii));
  size_t count = 0;
  for (size_t i = 0; ascii[i] != '\0' && count + 1 < maxChars; ++i) {
    const char upper = toUpperAscii(ascii[i]);
    if (patternForChar(upper) != nullptr) {
      out[count++] = upper;
    }
  }
  out[count] = '\0';
  return count;
}

// Returns true when text looks like spaced single characters (e.g. "E T A N K" or "K R N")
inline bool isSpacedSingleChars(const char* raw) {
  if (!raw) return false;
  char ascii[96] = {};
  normalizeForOled(raw, ascii, sizeof(ascii));
  size_t tokenLen   = 0;
  size_t tokenCount = 0;
  bool   hadSpace   = false;
  for (size_t i = 0;; ++i) {
    const char c     = ascii[i];
    const char upper = toUpperAscii(c);
    if (c != '\0' && patternForChar(upper) != nullptr) {
      ++tokenLen;
      if (tokenLen > 1) return false;
    } else {
      if (c == ' ') hadSpace = true;
      if (tokenLen > 0) {
        ++tokenCount;
        tokenLen = 0;
      }
      if (c == '\0') break;
    }
  }
  return hadSpace && tokenCount >= 2;
}

// Sanitizes words/phrases while optionally preserving single spaces between words
inline size_t sanitizePracticeText(const char* raw, char* out, size_t maxChars, bool preserveSpaces) {
  if (!out || maxChars == 0) return 0;
  if (!preserveSpaces) return sanitizeDrill(raw, out, maxChars);

  char ascii[96] = {};
  normalizeForOled(raw, ascii, sizeof(ascii));
  size_t count       = 0;
  bool   pendingSpace = false;
  for (size_t i = 0; ascii[i] != '\0' && count + 1 < maxChars; ++i) {
    const char c     = ascii[i];
    const char upper = toUpperAscii(c);
    if (patternForChar(upper) != nullptr) {
      if (pendingSpace && count > 0 && count + 2 < maxChars) {
        out[count++] = ' ';
      }
      pendingSpace = false;
      out[count++] = upper;
    } else if (c == ' ' || c == '-' || c == '_' || c == '/') {
      if (count > 0) pendingSpace = true;
    }
  }
  out[count] = '\0';
  return count;
}

// Repeats a sanitized word/phrase N times separated by single spaces within maxChars
inline size_t buildRepeatedWord(const char* rawWord, int repeatCount, char* out, size_t maxChars) {
  if (!out || maxChars == 0) return 0;
  char base[32] = {};
  const size_t baseLen = sanitizePracticeText(rawWord, base, sizeof(base), true);
  if (baseLen == 0) {
    out[0] = '\0';
    return 0;
  }
  const int reps = repeatCount < 1 ? 1 : (repeatCount > 4 ? 4 : repeatCount);
  size_t pos = 0;
  for (int r = 0; r < reps; ++r) {
    const size_t needed = baseLen + (pos > 0 ? 1U : 0U);
    if (pos + needed >= maxChars) {
      if (pos == 0) {
        memcpy(out, base, maxChars - 1);
        pos = maxChars - 1;
      }
      break;
    }
    if (pos > 0) out[pos++] = ' ';
    memcpy(out + pos, base, baseLen);
    pos += baseLen;
  }
  out[pos] = '\0';
  return pos;
}

inline size_t countPlayableChars(const char* text) {
  if (!text) return 0;
  size_t total = 0;
  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (patternForChar(text[i]) != nullptr) ++total;
  }
  return total;
}

inline size_t playableOrdinalAt(const char* text, size_t index) {
  if (!text) return 0;
  size_t ord = 0;
  for (size_t i = 0; text[i] != '\0' && i <= index; ++i) {
    if (patternForChar(text[i]) != nullptr) ++ord;
  }
  return ord;
}

inline bool containsChar(const char* setStr, char c) {
  if (!setStr || c == '\0') return false;
  const char target = toUpperAscii(c);
  for (size_t i = 0; setStr[i] != '\0'; ++i) {
    if (toUpperAscii(setStr[i]) == target) return true;
  }
  return false;
}

// Extracts unique A-Z / 0-9 letters in order (e.g. "k, r, K, y" -> "KRY")
inline size_t sanitizeUniqueLetters(const char* raw, char* out, size_t maxChars) {
  if (!out || maxChars == 0) return 0;
  char ascii[64] = {};
  normalizeForOled(raw, ascii, sizeof(ascii));
  size_t count = 0;
  out[0]       = '\0';
  for (size_t i = 0; ascii[i] != '\0' && count + 1 < maxChars; ++i) {
    const char upper = toUpperAscii(ascii[i]);
    if (patternForChar(upper) != nullptr && !containsChar(out, upper)) {
      out[count++] = upper;
      out[count]   = '\0';
    }
  }
  return count;
}

// Extracts top N weak characters sorted by highest cumulative miss count
inline size_t extractTopWeakLetters(const uint16_t cumulativeMisses[128], char* out, size_t maxChars) {
  if (!out || maxChars == 0) return 0;
  size_t count = 0;
  out[0]       = '\0';
  while (count + 1 < maxChars) {
    uint16_t bestScore = 0;
    char     bestChar  = '\0';
    for (int code = '0'; code <= 'Z'; ++code) {
      const char candidate = static_cast<char>(code);
      if (patternForChar(candidate) == nullptr) continue;
      if (containsChar(out, candidate)) continue;
      if (cumulativeMisses[code] > bestScore) {
        bestScore = cumulativeMisses[code];
        bestChar  = candidate;
      }
    }
    if (bestChar == '\0' || bestScore == 0) break;
    out[count++] = bestChar;
    out[count]   = '\0';
  }
  return count;
}

// Picks a real English word from CW_WORD_BANK rich in the requested weak/focus letters
inline size_t selectWordForWeakLetters(const char* weakLetters, uint32_t seed, char* out, size_t maxChars) {
  if (!out || maxChars == 0) return 0;
  char targets[10] = {};
  const size_t targetCount = sanitizeUniqueLetters(weakLetters, targets, sizeof(targets));
  constexpr size_t BANK_SIZE = sizeof(CW_WORD_BANK) / sizeof(CW_WORD_BANK[0]);

  if (targetCount == 0) {
    const char* fallback = CW_WORD_BANK[seed % BANK_SIZE];
    return sanitizePracticeText(fallback, out, maxChars, false);
  }

  int bestScore = -1;
  size_t topIndices[12] = {};
  size_t topCount = 0;

  for (size_t w = 0; w < BANK_SIZE; ++w) {
    const char* word = CW_WORD_BANK[w];
    int distinctHits = 0;
    int totalHits    = 0;
    for (size_t t = 0; t < targetCount; ++t) {
      int charOccurrences = 0;
      for (size_t c = 0; word[c] != '\0'; ++c) {
        if (word[c] == targets[t]) ++charOccurrences;
      }
      if (charOccurrences > 0) {
        // Primary weak letter gets slightly higher weight
        const int weight = (t == 0) ? 4 : 3;
        distinctHits += weight;
        totalHits += charOccurrences;
      }
    }
    const int score = distinctHits * 10 + totalHits * 3;
    if (score <= 0) continue;

    if (score > bestScore) {
      bestScore     = score;
      topIndices[0] = w;
      topCount      = 1;
    } else if (score >= bestScore - 6 && topCount < 12) {
      topIndices[topCount++] = w;
    }
  }

  if (topCount > 0) {
    const char* chosen = CW_WORD_BANK[topIndices[seed % topCount]];
    // Also pair a second complementary word if there's a second weak letter not in `chosen`
    for (size_t t = 0; t < targetCount; ++t) {
      if (!containsChar(chosen, targets[t])) {
        for (size_t w = 0; w < BANK_SIZE; ++w) {
          const char* second = CW_WORD_BANK[(w + seed) % BANK_SIZE];
          if (containsChar(second, targets[t]) && strlen(chosen) + 1 + strlen(second) < maxChars) {
            char combined[32] = {};
            size_t p = 0;
            for (size_t i = 0; chosen[i] != '\0' && p + 1 < sizeof(combined); ++i) combined[p++] = chosen[i];
            if (p + 1 < sizeof(combined)) combined[p++] = ' ';
            for (size_t i = 0; second[i] != '\0' && p + 1 < sizeof(combined); ++i) combined[p++] = second[i];
            combined[p] = '\0';
            return sanitizePracticeText(combined, out, maxChars, true);
          }
        }
      }
    }
    return sanitizePracticeText(chosen, out, maxChars, true);
  }

  const char* fallback = CW_WORD_BANK[seed % BANK_SIZE];
  return sanitizePracticeText(fallback, out, maxChars, true);
}

// Contrastive Morse neighbor drill for distinguishing similar dot/dash patterns
inline size_t buildContrastiveDrill(const char* weakLetters, uint32_t seed, char* out, size_t maxChars) {
  char targets[8] = {};
  const size_t n = sanitizeUniqueLetters(weakLetters, targets, sizeof(targets));
  if (n == 0) {
    constexpr const char* PROGRESSION[] = {
        "ETANK", "MORSE", "RADIO", "SIGNAL", "KEYER", "QUEST", "PIXEL", "BRAVO",
    };
    const char* preset = PROGRESSION[seed % (sizeof(PROGRESSION) / sizeof(PROGRESSION[0]))];
    return sanitizeDrill(preset, out, maxChars);
  }

  const char primary   = targets[0];
  const char* neighbors = "ETANIMSKRO";
  switch (primary) {
    case 'E': case 'I': case 'S': case 'H': case '5': neighbors = "EISHTU"; break;
    case 'T': case 'M': case 'O': case '0':           neighbors = "TMOGAN"; break;
    case 'A': case 'U': case 'W': case 'J':           neighbors = "AUWRPJ"; break;
    case 'N': case 'D': case 'B': case '6':           neighbors = "NDBKRX"; break;
    case 'K': case 'R': case 'C': case 'Y':           neighbors = "KRNCYD"; break;
    case 'G': case 'Q': case 'Z': case '7':           neighbors = "GQMZOK"; break;
    case 'F': case 'L': case 'P':                     neighbors = "FLPRUW"; break;
    case 'V': case 'X': case '4':                     neighbors = "VXSUBD"; break;
    default: break;
  }

  const char secondary = (n >= 2) ? targets[1] : neighbors[(seed) % strlen(neighbors)];
  const char third     = (n >= 3) ? targets[2] : neighbors[(seed + 2U) % strlen(neighbors)];
  const char candidate[7] = {primary, secondary, primary, third, secondary, primary, '\0'};
  return sanitizeDrill(candidate, out, maxChars);
}

// Smart local next-round generator: alternates real words & contrastive drills for weak letters
inline DrillKind buildLocalSmartDrill(char roundWorstChar, const uint16_t cumulativeMisses[128],
                                      uint32_t roundSeed, char* outText, size_t maxText,
                                      char* outFocus, size_t maxFocus) {
  char focus[8] = {};
  if (roundWorstChar != '\0' && patternForChar(roundWorstChar) != nullptr) {
    focus[0] = toUpperAscii(roundWorstChar);
    focus[1] = '\0';
  }
  char topWeak[6] = {};
  extractTopWeakLetters(cumulativeMisses, topWeak, sizeof(topWeak));
  for (size_t i = 0; topWeak[i] != '\0' && strlen(focus) + 1 < sizeof(focus); ++i) {
    if (!containsChar(focus, topWeak[i])) {
      const size_t len = strlen(focus);
      focus[len]       = topWeak[i];
      focus[len + 1]   = '\0';
    }
  }
  if (outFocus && maxFocus > 0) {
    sanitizeUniqueLetters(focus, outFocus, maxFocus);
  }

  if (focus[0] != '\0') {
    selectWordForWeakLetters(focus, roundSeed, outText, maxText);
    return DrillKind::WeakFocus;
  }

  // Clean progression through real words when no errors exist
  selectWordForWeakLetters("", roundSeed, outText, maxText);
  return DrillKind::WordPractice;
}

static_assert(decodePattern(patternForChar('K')) == 'K');
static_assert(decodePattern(patternForChar('q')) == 'Q');
static_assert(decodePattern(patternForChar('0')) == '0');
static_assert(decodePattern("..-.-") == '?');
static_assert(ditDurationMs(10) == 120);
static_assert(classifySymbol(110, 120, 2.0f) == '.');
static_assert(classifySymbol(250, 120, 2.0f) == '-');
static_assert(clampWpm(3, 5, 25) == 5);
static_assert(clampWpm(30, 5, 25) == 25);
