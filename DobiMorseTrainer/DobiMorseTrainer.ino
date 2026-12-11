#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <Wire.h>
#include <atomic>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

#include "DobiHttp.h"
#include "MorseLogic.h"
#include "MorseUi.h"

namespace {

constexpr uint32_t HEARTBEAT_INTERVAL_MS = 30000;
constexpr uint32_t MIN_SEND_GAP_MS       = 2000;
constexpr uint32_t ACTION_POLL_MS        = 3500;
constexpr uint32_t OLED_REFRESH_MS       = 30;    // ~33 FPS smooth pulse gauge & animations
constexpr uint32_t COMBO_ARM_MS          = 150;   // Dual-press overlap before arming menu chord
constexpr uint32_t MENU_IDLE_TIMEOUT_MS  = 15000; // Auto-close Quick Menu if left untouched
constexpr uint32_t TRANSIENT_MSG_MS      = 1900;  // Toast duration before restoring Coach tip
constexpr uint32_t VERDICT_FLASH_MS      = 420;   // Duration of [OK!] / [TRY] badge flash
constexpr uint32_t DOUBLE_DEMO_WINDOW_MS = 800;   // Second BTN2 tap plays entire word
constexpr size_t   MAX_DRILL_LEN         = 28;
constexpr size_t   MAX_FOCUS_LEN         = 7;
constexpr size_t   MAX_SYMBOL_BUF        = 6;
constexpr size_t   MAX_AUDIO_STEPS       = 180;

enum class ScreenState : uint8_t {
  Training,
  RoundSummary,
  EarQuiz,
  QuickMenu,
  MorseTree,
};

enum class CommandType : uint8_t {
  LoadDrill,
  EarQuiz,
  UpdateConfig,
};

struct TelemetrySnapshot {
  uint32_t roundId         = 0;
  bool     coachRequest    = false;
  int      targetWpm       = INITIAL_WPM;
  float    effectiveWpm    = 0.0f;
  float    accuracyPct     = 100.0f;
  float    dahToDitRatio   = 0.0f;
  float    avgDitMs        = 0.0f;
  float    avgDahMs        = 0.0f;
  float    timingJitterPct = 0.0f;
  int      worstCharAscii  = 0;
  int      weakChar1Ascii  = 0;
  int      weakChar2Ascii  = 0;
  int      weakChar3Ascii  = 0;
  bool     hintsEnabled    = INITIAL_SHOW_HINTS;
  uint8_t  keyerMode       = INITIAL_KEYER_MODE;
  long     appliedActionId = 0;
  char     topWeakStr[MAX_FOCUS_LEN + 1]   = {};
  char     activeDrill[MAX_DRILL_LEN + 1]  = {};
};

struct CoachCommand {
  long        actionId       = 0;
  CommandType type           = CommandType::LoadDrill;
  DrillKind   drillKind      = DrillKind::CharDrill;
  bool        fromChatAction = false;
  bool        playAudioIntro = false;
  int         wpm            = -1; // -1 = keep current
  int         hintsOpt       = -1; // -1 = keep, 0 = Off, 1 = On, 2 = Auto
  int         keyerOpt       = -1; // -1 = keep, 0 = Straight, 1 = FastKey, 2 = Paddle
  char        text[MAX_DRILL_LEN + 1]        = {};
  char        focusLetters[MAX_FOCUS_LEN + 1] = {};
  char        tip[72]                        = {};
};

struct AudioStep {
  uint16_t freqHz;
  uint16_t durationMs;
};

struct DebouncedButton {
  bool     stableState  = false;
  bool     lastRaw      = false;
  uint32_t lastBounceAt = 0;
  uint32_t pressedAt    = 0;
  uint32_t releasedAt   = 0;
  bool     justPressed  = false;
  bool     justReleased = false;
  bool     longHandled  = false;

  void update(bool rawPressed, uint32_t now) {
    justPressed  = false;
    justReleased = false;
    if (rawPressed != lastRaw) {
      lastRaw      = rawPressed;
      lastBounceAt = now;
    }
    if (now - lastBounceAt >= static_cast<uint32_t>(BTN_DEBOUNCE_MS) && rawPressed != stableState) {
      stableState = rawPressed;
      if (stableState) {
        pressedAt   = now;
        justPressed = true;
        longHandled = false;
      } else {
        releasedAt   = now;
        justReleased = true;
      }
    }
  }
};

Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, PIN_OLED_RST);
bool hasDisplay = false;

QueueHandle_t telemetryQueue = nullptr;
QueueHandle_t commandQueue   = nullptr;

std::atomic<bool> wifiConnected{false};
std::atomic<bool> dobiOnline{false};
bool networkConfigured = false;

// UI & Control State
ScreenState screenState     = ScreenState::Training;
ScreenState menuReturnState = ScreenState::Training;
uint8_t     menuIndex       = 0;
uint32_t    menuTouchedAt   = 0;

KeyerMode keyerMode = (INITIAL_KEYER_MODE == 2)
                          ? KeyerMode::Paddle
                          : (INITIAL_KEYER_MODE == 1 ? KeyerMode::FastKey : KeyerMode::Straight);
HintsMode hintsMode = INITIAL_SHOW_HINTS ? HintsMode::On : HintsMode::Off;
DrillKind drillKind = DrillKind::WordPractice;

DebouncedButton btnKey;
DebouncedButton btnFunc;
bool     comboArmed      = false;
bool     comboFired      = false;
uint32_t dualHoldStartAt = 0;

// Active Drill / Word State
char   currentDrill[MAX_DRILL_LEN + 1] = {};
char   focusLetters[MAX_FOCUS_LEN + 1] = {};
size_t drillLen   = 0;
size_t drillIndex = 0;
int    targetWpm  = clampWpm(INITIAL_WPM, MIN_WPM, MAX_WPM);
bool   revealTempHint = false;

// Live Keying Buffer
char     inputPattern[MAX_SYMBOL_BUF + 1] = {};
size_t   inputLen          = 0;
uint32_t lastKeyReleaseAt  = 0;
bool     manualToneActive  = false;
bool     straightClearDone = false;
uint32_t lastDemoTapAt     = 0;

// Verdict Flash Badge ([OK!] / [TRY])
int8_t   verdictFlashState = 0;
uint32_t verdictFlashUntil = 0;

// Morse Tree Explorer State
char     treePattern[MAX_SYMBOL_BUF + 1] = {};
size_t   treeLen        = 0;
uint32_t treeLastTapAt  = 0;
char     treeGlow[MAX_SYMBOL_BUF + 1]    = {};
uint32_t treeGlowUntil  = 0;

// Round & Session Weak-Letter Statistics
uint32_t roundId                = 0;
bool     coachRequestPending    = false;
bool     pendingCoachDrillReady = false;
bool     autoApplyWhenIdle      = false;
CoachCommand stagedCoachDrill{};
long     lastAppliedActionId    = 0;

uint32_t totalLetterAttempts    = 0;
uint32_t currentCharMisses      = 0;
uint8_t  roundMissByAscii[128]  = {};
uint16_t sessionMissByAscii[128] = {};
uint32_t ditCount               = 0;
uint32_t dahCount               = 0;
uint32_t ditSumMs               = 0;
uint32_t dahSumMs               = 0;
float    jitterErrorSumPct      = 0.0f;

// Frozen Round Summary Metrics
float lastAccuracyPct  = 100.0f;
float lastEffectiveWpm = 0.0f;
float lastDahDitRatio  = 0.0f;
char  lastWorstChar    = '\0';

// Ear Copy Quiz State
char earQuizWord[MAX_DRILL_LEN + 1] = {};
int  earQuizWpm      = INITIAL_WPM;
bool earQuizRevealed = false;

// Dual-Priority Footer Ticker (Persistent Coach Tip + Transient Status Toast)
char     persistentTip[72]   = "Hold B1+B2: Quick Menu";
uint32_t persistentTipAt     = 0;
char     transientToast[48]  = {};
uint32_t transientToastAt    = 0;
uint32_t transientToastUntil = 0;

// Non-blocking Audio Sequencer
AudioStep audioQueue[MAX_AUDIO_STEPS] = {};
size_t    audioCount         = 0;
size_t    audioIndex         = 0;
uint32_t  audioStepStartedAt = 0;
bool      audioPlaying       = false;

// Serial CLI Line Buffer
char   serialBuf[96] = {};
size_t serialLen     = 0;

void configureButtonPin(int pin) {
  if (pin >= 34) {
    pinMode(pin, INPUT);
  } else {
    pinMode(pin, BTN_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
  }
}

bool readButtonRaw(int pin) {
  const int level = digitalRead(pin);
  return BTN_ACTIVE_LOW ? (level == LOW) : (level == HIGH);
}

void buzzerHwOn(uint16_t freqHz) {
  if (PIN_STATUS_LED >= 0) digitalWrite(PIN_STATUS_LED, HIGH);
  if (freqHz == 0) {
    if constexpr (BUZZER_IS_PASSIVE) {
      ledcWriteTone(PIN_BUZZER, 0);
    } else {
      digitalWrite(PIN_BUZZER, BUZZER_ACTIVE_HIGH ? LOW : HIGH);
    }
    return;
  }
  if constexpr (BUZZER_IS_PASSIVE) {
    ledcWriteTone(PIN_BUZZER, freqHz);
  } else {
    digitalWrite(PIN_BUZZER, BUZZER_ACTIVE_HIGH ? HIGH : LOW);
  }
}

void buzzerHwOff() {
  if (PIN_STATUS_LED >= 0) digitalWrite(PIN_STATUS_LED, LOW);
  if constexpr (BUZZER_IS_PASSIVE) {
    ledcWriteTone(PIN_BUZZER, 0);
  } else {
    digitalWrite(PIN_BUZZER, BUZZER_ACTIVE_HIGH ? LOW : HIGH);
  }
}

void stopAudioSequence() {
  audioPlaying = false;
  audioCount   = 0;
  audioIndex   = 0;
  if (!manualToneActive) buzzerHwOff();
}

void enqueueStep(uint16_t freqHz, uint16_t durationMs) {
  if (audioCount < MAX_AUDIO_STEPS && durationMs > 0) {
    audioQueue[audioCount++] = AudioStep{freqHz, durationMs};
  }
}

void startAudioQueue(uint32_t now) {
  if (audioCount == 0 || manualToneActive) return;
  audioPlaying       = true;
  audioIndex         = 0;
  audioStepStartedAt = now;
  if (audioQueue[0].freqHz > 0) buzzerHwOn(audioQueue[0].freqHz);
  else buzzerHwOff();
}

void updateAudioSequence(uint32_t now) {
  if (!audioPlaying || manualToneActive) return;
  if (now - audioStepStartedAt < audioQueue[audioIndex].durationMs) return;

  ++audioIndex;
  if (audioIndex >= audioCount) {
    stopAudioSequence();
    return;
  }
  audioStepStartedAt = now;
  if (audioQueue[audioIndex].freqHz > 0) buzzerHwOn(audioQueue[audioIndex].freqHz);
  else buzzerHwOff();
}

void playTonePulse(uint16_t freqHz, uint16_t durationMs, uint32_t now) {
  stopAudioSequence();
  enqueueStep(freqHz, durationMs);
  startAudioQueue(now);
}

void playUiChimeSuccess(uint32_t now) {
  stopAudioSequence();
  enqueueStep(880, 38);
  enqueueStep(1175, 52);
  startAudioQueue(now);
}

void playUiChimeError(uint32_t now) {
  stopAudioSequence();
  enqueueStep(250, 90);
  startAudioQueue(now);
}

void playUiChimeMenu(uint32_t now) {
  stopAudioSequence();
  enqueueStep(660, 35);
  enqueueStep(0, 15);
  enqueueStep(990, 45);
  startAudioQueue(now);
}

void playUiChimeRoundDone(uint32_t now) {
  stopAudioSequence();
  enqueueStep(659, 55);
  enqueueStep(0, 20);
  enqueueStep(880, 55);
  enqueueStep(0, 20);
  enqueueStep(1175, 105);
  startAudioQueue(now);
}

void playUiChimeCoachReady(uint32_t now) {
  stopAudioSequence();
  enqueueStep(587, 50);
  enqueueStep(0, 18);
  enqueueStep(784, 50);
  enqueueStep(0, 18);
  enqueueStep(1047, 85);
  startAudioQueue(now);
}

// Plays text in standard ITU Morse timing (1x dit, 3x dah, 3x letter gap, 7x word gap)
void playMorseTextAudio(const char* text, int wpm, uint32_t now) {
  if (!text || !text[0]) return;
  stopAudioSequence();
  const uint16_t unit = static_cast<uint16_t>(ditDurationMs(clampWpm(wpm, MIN_WPM, MAX_WPM)));
  bool prevWasChar = false;

  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (text[i] == ' ') {
      if (prevWasChar) {
        enqueueStep(0, static_cast<uint16_t>(unit * 7U));
        prevWasChar = false;
      }
      continue;
    }
    const char* pat = patternForChar(text[i]);
    if (!pat) continue;

    if (prevWasChar) {
      enqueueStep(0, static_cast<uint16_t>(unit * 3U));
    }
    for (size_t s = 0; pat[s] != '\0'; ++s) {
      const uint16_t dur = (pat[s] == '-') ? static_cast<uint16_t>(unit * 3U) : unit;
      enqueueStep(MORSE_TONE_HZ, dur);
      if (pat[s + 1] != '\0') enqueueStep(0, unit);
    }
    prevWasChar = true;
  }
  startAudioQueue(now);
}

void setCoachTip(const char* text, uint32_t now) {
  normalizeForOled(text, persistentTip, sizeof(persistentTip));
  persistentTipAt     = now;
  transientToastUntil = 0;
}

void showToast(const char* text, uint32_t now, uint32_t durationMs = TRANSIENT_MSG_MS) {
  normalizeForOled(text, transientToast, sizeof(transientToast));
  transientToastAt    = now;
  transientToastUntil = now + durationMs;
}

const char* activeFooterText(uint32_t now, uint32_t& outSince) {
  if (transientToast[0] != '\0' && static_cast<int32_t>(transientToastUntil - now) > 0) {
    outSince = transientToastAt;
    return transientToast;
  }
  outSince = persistentTipAt;
  return persistentTip;
}

void publishTelemetrySnapshot() {
  if (!telemetryQueue) return;
  TelemetrySnapshot snap;
  snap.roundId        = roundId;
  snap.coachRequest   = coachRequestPending;
  snap.targetWpm      = targetWpm;
  snap.effectiveWpm   = lastEffectiveWpm;
  snap.accuracyPct    = lastAccuracyPct;
  snap.dahToDitRatio  = lastDahDitRatio;
  snap.avgDitMs       = ditCount > 0 ? static_cast<float>(ditSumMs) / static_cast<float>(ditCount) : 0.0f;
  snap.avgDahMs       = dahCount > 0 ? static_cast<float>(dahSumMs) / static_cast<float>(dahCount) : 0.0f;
  const uint32_t syms = ditCount + dahCount;
  snap.timingJitterPct = syms > 0 ? (jitterErrorSumPct / static_cast<float>(syms)) : 0.0f;
  snap.worstCharAscii  = static_cast<int>(lastWorstChar);

  extractTopWeakLetters(sessionMissByAscii, snap.topWeakStr, sizeof(snap.topWeakStr));
  snap.weakChar1Ascii = snap.topWeakStr[0] ? static_cast<int>(snap.topWeakStr[0]) : 0;
  snap.weakChar2Ascii = (snap.topWeakStr[0] && snap.topWeakStr[1]) ? static_cast<int>(snap.topWeakStr[1]) : 0;
  snap.weakChar3Ascii = (snap.topWeakStr[0] && snap.topWeakStr[1] && snap.topWeakStr[2])
                            ? static_cast<int>(snap.topWeakStr[2])
                            : 0;

  snap.hintsEnabled    = (hintsMode != HintsMode::Off);
  snap.keyerMode       = static_cast<uint8_t>(keyerMode);
  snap.appliedActionId = lastAppliedActionId;
  strncpy(snap.activeDrill, currentDrill, sizeof(snap.activeDrill) - 1);
  xQueueOverwrite(telemetryQueue, &snap);
}

void advancePastSpaces() {
  while (drillIndex < drillLen && currentDrill[drillIndex] == ' ') {
    ++drillIndex;
  }
}

void resetRoundAccumulators() {
  drillIndex          = 0;
  advancePastSpaces();
  inputLen            = 0;
  inputPattern[0]     = '\0';
  revealTempHint      = false;
  verdictFlashState   = 0;
  totalLetterAttempts = 0;
  currentCharMisses   = 0;
  memset(roundMissByAscii, 0, sizeof(roundMissByAscii));
  ditCount            = 0;
  dahCount            = 0;
  ditSumMs            = 0;
  dahSumMs            = 0;
  jitterErrorSumPct   = 0.0f;
}

void applyHintsOption(int hintsOpt) {
  if (hintsOpt == 0) hintsMode = HintsMode::Off;
  else if (hintsOpt == 1) hintsMode = HintsMode::On;
  else if (hintsOpt == 2) hintsMode = HintsMode::Auto;
}

void applyKeyerOption(int keyerOpt) {
  if (keyerOpt == 0) keyerMode = KeyerMode::Straight;
  else if (keyerOpt == 1) keyerMode = KeyerMode::FastKey;
  else if (keyerOpt == 2) keyerMode = KeyerMode::Paddle;
}

void startDrill(const char* newDrill, DrillKind kind, const char* explicitFocus,
                int newWpm, int hintsOpt, const char* tip, bool playIntro, uint32_t now) {
  char clean[MAX_DRILL_LEN + 1] = {};
  const bool preserveSpaces = (kind != DrillKind::CharDrill);
  size_t len = sanitizePracticeText(newDrill, clean, sizeof(clean), preserveSpaces);
  if (len == 0 || countPlayableChars(clean) == 0) {
    len  = sanitizePracticeText(INITIAL_DRILL, clean, sizeof(clean), true);
    kind = DrillKind::WordPractice;
  }
  if (len == 0) {
    strcpy(clean, "MORSE");
    len = 5;
  }

  memcpy(currentDrill, clean, len + 1);
  drillLen  = len;
  drillKind = kind;
  if (newWpm > 0) {
    targetWpm = clampWpm(newWpm, MIN_WPM, MAX_WPM);
  }
  applyHintsOption(hintsOpt);

  // Set focus letters: explicit if provided, otherwise intersect drill with session weak letters
  focusLetters[0] = '\0';
  if (explicitFocus && explicitFocus[0] != '\0') {
    sanitizeUniqueLetters(explicitFocus, focusLetters, sizeof(focusLetters));
  } else {
    char sessionWeak[MAX_FOCUS_LEN + 1] = {};
    extractTopWeakLetters(sessionMissByAscii, sessionWeak, sizeof(sessionWeak));
    size_t fCount = 0;
    for (size_t i = 0; sessionWeak[i] != '\0' && fCount + 1 < sizeof(focusLetters); ++i) {
      if (containsChar(currentDrill, sessionWeak[i])) {
        focusLetters[fCount++] = sessionWeak[i];
        focusLetters[fCount]   = '\0';
      }
    }
  }

  resetRoundAccumulators();
  coachRequestPending    = false;
  pendingCoachDrillReady = false;
  autoApplyWhenIdle      = false;
  screenState            = ScreenState::Training;

  if (tip && tip[0] != '\0') {
    setCoachTip(tip, now);
  } else if (kind == DrillKind::WordPractice) {
    char defaultTip[64];
    snprintf(defaultTip, sizeof(defaultTip), "Word: %s | Hold 1+2: Menu", currentDrill);
    setCoachTip(defaultTip, now);
  } else if (kind == DrillKind::WeakFocus && focusLetters[0] != '\0') {
    char defaultTip[64];
    snprintf(defaultTip, sizeof(defaultTip), "Focus letters: %s | Hold 1+2: Menu", focusLetters);
    setCoachTip(defaultTip, now);
  } else {
    setCoachTip("Hold B1+B2: Quick Menu", now);
  }

  publishTelemetrySnapshot();
  if (playIntro) {
    playMorseTextAudio(currentDrill, targetWpm, now);
  }
}

void finishRound(uint32_t now) {
  ++roundId;
  const size_t playableCount = countPlayableChars(currentDrill);
  const uint32_t attempts    = totalLetterAttempts >= playableCount ? totalLetterAttempts : playableCount;
  lastAccuracyPct = (attempts > 0)
                        ? (100.0f * static_cast<float>(playableCount) / static_cast<float>(attempts))
                        : 100.0f;
  if (lastAccuracyPct > 100.0f) lastAccuracyPct = 100.0f;

  const uint32_t weightedUnits = ditCount + (dahCount * 3U);
  const uint32_t totalPressMs  = ditSumMs + dahSumMs;
  if (keyerMode == KeyerMode::Straight && weightedUnits > 0 && totalPressMs > 0) {
    const float measuredUnitMs = static_cast<float>(totalPressMs) / static_cast<float>(weightedUnits);
    lastEffectiveWpm = measuredUnitMs > 1.0f ? (1200.0f / measuredUnitMs) : static_cast<float>(targetWpm);
  } else {
    lastEffectiveWpm = static_cast<float>(targetWpm);
  }

  if (keyerMode == KeyerMode::Straight && ditCount > 0 && dahCount > 0 && ditSumMs > 0) {
    const float avgDit = static_cast<float>(ditSumMs) / static_cast<float>(ditCount);
    const float avgDah = static_cast<float>(dahSumMs) / static_cast<float>(dahCount);
    lastDahDitRatio    = avgDit > 1.0f ? (avgDah / avgDit) : 0.0f;
  } else {
    lastDahDitRatio = 0.0f;
  }

  lastWorstChar     = '\0';
  uint8_t maxMisses = 0;
  for (int code = '0'; code <= 'Z'; ++code) {
    if (roundMissByAscii[code] > maxMisses) {
      maxMisses     = roundMissByAscii[code];
      lastWorstChar = static_cast<char>(code);
    }
  }

  // Gradually heal cumulative weak-letter score when a character in the drill was mastered cleanly
  char practicedSet[MAX_DRILL_LEN + 1] = {};
  sanitizeUniqueLetters(currentDrill, practicedSet, sizeof(practicedSet));
  for (size_t i = 0; practicedSet[i] != '\0'; ++i) {
    const uint8_t code = static_cast<uint8_t>(practicedSet[i]) & 0x7F;
    if (roundMissByAscii[code] == 0 && sessionMissByAscii[code] > 0) {
      --sessionMissByAscii[code];
    }
  }

  coachRequestPending    = true;
  pendingCoachDrillReady = false;
  autoApplyWhenIdle      = false;
  screenState            = ScreenState::RoundSummary;

  if (dobiOnline.load()) {
    setCoachTip("DOBI AI reviewing round | B1:Skip", now);
  } else {
    setCoachTip("B1:Next Word  B2:Retry  Hold2:Hear", now);
  }

  playUiChimeRoundDone(now);
  publishTelemetrySnapshot();

  char topWeak[MAX_FOCUS_LEN + 1] = {};
  extractTopWeakLetters(sessionMissByAscii, topWeak, sizeof(topWeak));
  Serial.printf("[Round #%lu] Acc=%.1f%% | EffWPM=%.1f | Ratio=%.2f | RoundHard=%c | SessionWeak=%s\n",
                static_cast<unsigned long>(roundId), lastAccuracyPct, lastEffectiveWpm,
                lastDahDitRatio, lastWorstChar ? lastWorstChar : '-',
                topWeak[0] ? topWeak : "none");
}

void evaluateCurrentPattern(uint32_t now) {
  advancePastSpaces();
  if (inputLen == 0 || drillIndex >= drillLen) return;

  const char target  = currentDrill[drillIndex];
  const char decoded = decodePattern(std::string_view(inputPattern, inputLen));
  ++totalLetterAttempts;

  if (decoded == target) {
    verdictFlashState = 1;
    verdictFlashUntil = now + VERDICT_FLASH_MS;

    inputLen          = 0;
    inputPattern[0]   = '\0';
    currentCharMisses = 0;
    revealTempHint    = false;
    ++drillIndex;
    advancePastSpaces();

    if (drillIndex >= drillLen) {
      finishRound(now);
    } else {
      playUiChimeSuccess(now);
    }
  } else {
    ++currentCharMisses;
    const uint8_t asciiIdx = static_cast<uint8_t>(target) & 0x7F;
    if (roundMissByAscii[asciiIdx] < 250) ++roundMissByAscii[asciiIdx];
    if (sessionMissByAscii[asciiIdx] < 500) sessionMissByAscii[asciiIdx] += 2;

    if (hintsMode == HintsMode::Auto || currentCharMisses >= 2) {
      revealTempHint = true;
    }

    verdictFlashState = -1;
    verdictFlashUntil = now + VERDICT_FLASH_MS;

    char msg[46];
    if (decoded == '?') {
      snprintf(msg, sizeof(msg), "No match (%s) - target '%c'", inputPattern, target);
    } else {
      snprintf(msg, sizeof(msg), "Sent '%c' (%s) - need '%c'", decoded, inputPattern, target);
    }
    showToast(msg, now);

    inputLen        = 0;
    inputPattern[0] = '\0';
    playUiChimeError(now);
    publishTelemetrySnapshot();
  }
}

void pushDiscreteSymbol(char sym, uint32_t now) {
  if (inputLen < MAX_SYMBOL_BUF) {
    inputPattern[inputLen++] = sym;
    inputPattern[inputLen]   = '\0';
  }
  lastKeyReleaseAt = now;
  if (sym == '.') ++ditCount;
  else ++dahCount;

  if (inputLen >= MAX_SYMBOL_BUF) {
    evaluateCurrentPattern(now);
  }
}

void recordStraightPulseSymbol(uint32_t pressMs, uint32_t now) {
  const uint32_t ditMs = ditDurationMs(targetWpm);
  const char     sym   = classifySymbol(pressMs, ditMs, DIT_DAH_SPLIT_RATIO);

  const float idealMs = (sym == '.') ? static_cast<float>(ditMs) : static_cast<float>(ditMs * 3U);
  const float errPct  = fabsf(static_cast<float>(pressMs) - idealMs) * 100.0f / idealMs;
  jitterErrorSumPct += errPct;

  if (sym == '.') {
    ++ditCount;
    ditSumMs += pressMs;
  } else {
    ++dahCount;
    dahSumMs += pressMs;
  }

  if (inputLen < MAX_SYMBOL_BUF) {
    inputPattern[inputLen++] = sym;
    inputPattern[inputLen]   = '\0';
  }

  // Only show timing warning toast when rhythm drifts noticeably (preserves Coach tip otherwise)
  const float units = static_cast<float>(pressMs) / static_cast<float>(ditMs);
  if (sym == '.' && units > 1.60f) {
    char msg[36];
    snprintf(msg, sizeof(msg), "Long dit (%.1fx, aim 1.0x)", units);
    showToast(msg, now, 1300);
  } else if (sym == '-' && units < 2.40f) {
    char msg[36];
    snprintf(msg, sizeof(msg), "Short dah (%.1fx, aim 3.0x)", units);
    showToast(msg, now, 1300);
  } else if (sym == '-' && units > 4.20f) {
    char msg[36];
    snprintf(msg, sizeof(msg), "Long dah (%.1fx, aim 3.0x)", units);
    showToast(msg, now, 1300);
  }

  if (inputLen >= MAX_SYMBOL_BUF) {
    evaluateCurrentPattern(now);
  }
}

void startLocalWeakWordDrill(uint32_t now) {
  char nextText[MAX_DRILL_LEN + 1]  = {};
  char nextFocus[MAX_FOCUS_LEN + 1] = {};
  const DrillKind kind = buildLocalSmartDrill(lastWorstChar, sessionMissByAscii, roundId + 1U,
                                              nextText, sizeof(nextText), nextFocus, sizeof(nextFocus));
  char tip[64];
  if (nextFocus[0] != '\0') {
    snprintf(tip, sizeof(tip), "Weak-letter word (%s): %s", nextFocus, nextText);
  } else {
    snprintf(tip, sizeof(tip), "Word practice: %s", nextText);
  }
  startDrill(nextText, kind, nextFocus, targetWpm, -1, tip, false, now);
  playUiChimeSuccess(now);
}

void cycleHintsMode(uint32_t now) {
  if (hintsMode == HintsMode::On) hintsMode = HintsMode::Auto;
  else if (hintsMode == HintsMode::Auto) hintsMode = HintsMode::Off;
  else hintsMode = HintsMode::On;

  revealTempHint = false;
  char msg[40];
  snprintf(msg, sizeof(msg), "Hints: %s", hintsModeLabel(hintsMode));
  showToast(msg, now);
  playUiChimeSuccess(now);
  publishTelemetrySnapshot();
}

void cycleSpeedWpm(uint32_t now) {
  constexpr int SPEEDS[] = {6, 8, 10, 12, 14, 16, 18, 20, 25};
  int next = SPEEDS[0];
  for (size_t i = 0; i < sizeof(SPEEDS) / sizeof(SPEEDS[0]); ++i) {
    if (targetWpm < SPEEDS[i]) {
      next = SPEEDS[i];
      break;
    }
  }
  targetWpm       = clampWpm(next, MIN_WPM, MAX_WPM);
  inputLen        = 0;
  inputPattern[0] = '\0';
  playUiChimeSuccess(now);
  publishTelemetrySnapshot();
}

void cycleKeyerMode(uint32_t now) {
  if (keyerMode == KeyerMode::Straight) keyerMode = KeyerMode::FastKey;
  else if (keyerMode == KeyerMode::FastKey) keyerMode = KeyerMode::Paddle;
  else keyerMode = KeyerMode::Straight;

  inputLen        = 0;
  inputPattern[0] = '\0';
  playUiChimeSuccess(now);
  publishTelemetrySnapshot();
}

// ============================================================================
// OLED RENDER DISPATCHER (128x64, ALL ENGLISH)
// ============================================================================
void renderOled(uint32_t now) {
  if (!hasDisplay) return;
  oled.clearDisplay();

  uint32_t footerSince = 0;
  const char* footer   = activeFooterText(now, footerSince);

  switch (screenState) {
    case ScreenState::Training: {
      const uint32_t ditMs    = ditDurationMs(targetWpm);
      const float    maxUnits = 4.2f;
      const float    splitRat = (keyerMode == KeyerMode::FastKey ? FAST_KEY_HOLD_RATIO : DIT_DAH_SPLIT_RATIO);

      bool  liveHold   = false;
      char  liveSym    = '.';
      float holdRatio  = 0.0f;
      if (keyerMode == KeyerMode::Straight && btnKey.stableState && !comboArmed && !straightClearDone) {
        liveHold             = true;
        const uint32_t held  = now - btnKey.pressedAt;
        liveSym              = classifySymbol(held, ditMs, DIT_DAH_SPLIT_RATIO);
        holdRatio            = static_cast<float>(held) / (static_cast<float>(ditMs) * maxUnits);
      } else if (keyerMode == KeyerMode::FastKey && btnKey.stableState && !btnKey.longHandled && !comboArmed) {
        liveHold            = true;
        const uint32_t held = now - btnKey.pressedAt;
        liveSym             = '.';
        holdRatio           = static_cast<float>(held) / (static_cast<float>(ditMs) * maxUnits);
      }

      float gapRemain = 0.0f;
      if (!liveHold && inputLen > 0) {
        const float gapMs  = static_cast<float>(ditMs) * LETTER_GAP_MULTIPLIER;
        const uint32_t idl = now - lastKeyReleaseAt;
        gapRemain          = 1.0f - (static_cast<float>(idl) / gapMs);
        if (gapRemain < 0.0f) gapRemain = 0.0f;
      }

      const int8_t verdict = (verdictFlashState != 0 && static_cast<int32_t>(verdictFlashUntil - now) > 0)
                                 ? verdictFlashState
                                 : 0;

      MorseUi::TrainingView view{
          drillKind,
          keyerMode,
          hintsMode,
          wifiConnected.load(),
          dobiOnline.load(),
          targetWpm,
          currentDrill,
          drillLen,
          drillIndex,
          focusLetters,
          (hintsMode == HintsMode::On) || revealTempHint,
          inputPattern,
          inputLen,
          liveHold,
          liveSym,
          holdRatio,
          gapRemain,
          splitRat / maxUnits,
          verdict,
          footer,
          footerSince,
          now,
      };
      MorseUi::renderTrainingHud(oled, view);
      break;
    }

    case ScreenState::RoundSummary: {
      char topWeak[MAX_FOCUS_LEN + 1] = {};
      extractTopWeakLetters(sessionMissByAscii, topWeak, sizeof(topWeak));
      MorseUi::SummaryView view{
          roundId,
          wifiConnected.load(),
          dobiOnline.load(),
          lastAccuracyPct,
          lastEffectiveWpm,
          targetWpm,
          lastDahDitRatio,
          lastWorstChar,
          topWeak,
          coachRequestPending,
          pendingCoachDrillReady,
          stagedCoachDrill.text,
          stagedCoachDrill.wpm > 0 ? stagedCoachDrill.wpm : targetWpm,
          footer,
          footerSince,
          now,
      };
      MorseUi::renderSummaryHud(oled, view);
      break;
    }

    case ScreenState::EarQuiz: {
      MorseUi::EarQuizView view{
          wifiConnected.load(),
          dobiOnline.load(),
          earQuizWord,
          earQuizWpm,
          earQuizRevealed,
          audioPlaying,
          footer,
          footerSince,
          now,
      };
      MorseUi::renderEarQuizHud(oled, view);
      break;
    }

    case ScreenState::QuickMenu: {
      char topWeak[MAX_FOCUS_LEN + 1] = {};
      extractTopWeakLetters(sessionMissByAscii, topWeak, sizeof(topWeak));
      MorseUi::renderQuickMenuHud(oled, menuIndex, keyerMode, targetWpm, hintsMode, topWeak, now);
      break;
    }

    case ScreenState::MorseTree: {
      std::string_view lit;
      if (treeLen > 0) {
        lit = std::string_view(treePattern, treeLen);
      } else if (treeGlow[0] != '\0' && static_cast<int32_t>(treeGlowUntil - now) > 0) {
        lit = std::string_view(treeGlow);
      }
      char spot = '\0';
      if (drillIndex < drillLen && currentDrill[drillIndex] >= 'A' && currentDrill[drillIndex] <= 'Z') {
        spot = currentDrill[drillIndex];
      } else if (lastWorstChar >= 'A' && lastWorstChar <= 'Z') {
        spot = lastWorstChar;
      }
      MorseUi::renderMorseTreeHud(oled, lit, spot, now);
      break;
    }
  }

  oled.display();
}

// ============================================================================
// DOBI BACKGROUND NETWORK TASK (FreeRTOS Core 0 - never blocks keyer timing)
// ============================================================================
template <typename T>
void addMetric(JsonArray metrics, const char* name, T value, const char* unit) {
  JsonObject m = metrics.add<JsonObject>();
  m["name"]    = name;
  m["value"]   = value;
  if (unit) m["unit"] = unit;
}

bool sendDobiHeartbeat(const String& base, const TelemetrySnapshot& snap) {
  JsonDocument doc;
  JsonArray metrics = doc["metrics"].to<JsonArray>();
  addMetric(metrics, "round_id", snap.roundId, "id");
  addMetric(metrics, "coach_request", snap.coachRequest ? 1 : 0, "boolean");
  addMetric(metrics, "target_wpm", snap.targetWpm, "wpm");
  addMetric(metrics, "effective_wpm", roundf(snap.effectiveWpm * 10.0f) / 10.0f, "wpm");
  addMetric(metrics, "accuracy_pct", roundf(snap.accuracyPct * 10.0f) / 10.0f, "%");
  addMetric(metrics, "dah_to_dit_ratio", roundf(snap.dahToDitRatio * 100.0f) / 100.0f, "ratio");
  addMetric(metrics, "avg_dit_ms", roundf(snap.avgDitMs * 10.0f) / 10.0f, "ms");
  addMetric(metrics, "avg_dah_ms", roundf(snap.avgDahMs * 10.0f) / 10.0f, "ms");
  addMetric(metrics, "timing_jitter_pct", roundf(snap.timingJitterPct * 10.0f) / 10.0f, "%");
  addMetric(metrics, "worst_char_ascii", snap.worstCharAscii, "ascii");
  addMetric(metrics, "weak_char_1_ascii", snap.weakChar1Ascii, "ascii");
  addMetric(metrics, "weak_char_2_ascii", snap.weakChar2Ascii, "ascii");
  addMetric(metrics, "weak_char_3_ascii", snap.weakChar3Ascii, "ascii");
  addMetric(metrics, "hints_enabled", snap.hintsEnabled ? 1 : 0, "boolean");
  addMetric(metrics, "keyer_mode", snap.keyerMode, "mode");
  return requestDobi(DOBI_PROVISION_KEY, base + "/heartbeat", &doc, nullptr, DOBI_API_URL);
}

int parseHintsOption(JsonVariantConst v) {
  if (v.isNull()) return -1;
  if (v.is<bool>()) return v.as<bool>() ? 1 : 0;
  if (v.is<int>()) {
    const int n = v.as<int>();
    return n == 2 ? 2 : (n != 0 ? 1 : 0);
  }
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (strcasecmp(s, "show") == 0 || strcasecmp(s, "on") == 0 || strcasecmp(s, "true") == 0) return 1;
    if (strcasecmp(s, "auto") == 0) return 2;
    if (strcasecmp(s, "hide") == 0 || strcasecmp(s, "off") == 0 || strcasecmp(s, "false") == 0) return 0;
  }
  return -1;
}

int parseKeyerOption(JsonVariantConst v) {
  if (v.isNull()) return -1;
  if (v.is<int>()) {
    const int n = v.as<int>();
    return (n >= 0 && n <= 2) ? n : -1;
  }
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (strcasecmp(s, "straight") == 0 || strcasecmp(s, "key") == 0) return 0;
    if (strcasecmp(s, "fast") == 0 || strcasecmp(s, "fast-key") == 0 || strcasecmp(s, "fast_key") == 0) return 1;
    if (strcasecmp(s, "paddle") == 0 || strcasecmp(s, "iambic") == 0 || strcasecmp(s, "dual") == 0) return 2;
  }
  return -1;
}

const char* firstNonEmptyParam(JsonObjectConst params, const char* k1, const char* k2 = nullptr,
                               const char* k3 = nullptr, const char* k4 = nullptr) {
  const char* keys[4] = {k1, k2, k3, k4};
  for (const char* k : keys) {
    if (!k) continue;
    const char* val = params[k] | "";
    if (val && val[0] != '\0') return val;
  }
  return "";
}

void pollDobiActions(const String& base) {
  JsonDocument response;
  if (!requestDobi(DOBI_PROVISION_KEY, base + "/actions", nullptr, &response, DOBI_API_URL)) {
    return;
  }
  JsonObjectConst action = response["data"][0].as<JsonObjectConst>();
  const long id = action["id"] | 0L;
  if (id <= 0) return;

  const char* actionType = action["action_type"] | "";
  JsonObjectConst params = action["parameters"].as<JsonObjectConst>();

  static long lastHandledId = 0;
  static JsonDocument cachedReply;

  if (id != lastHandledId) {
    cachedReply.clear();
    const char* error = nullptr;
    bool waitApply    = false;

    TelemetrySnapshot snap{};
    const bool hasSnap = (telemetryQueue && xQueuePeek(telemetryQueue, &snap, 0));
    const int  curWpm  = hasSnap ? snap.targetWpm : INITIAL_WPM;

    // 1. NEW ACTION: practice_word (send a word or phrase built around weak/target letters)
    if (strcmp(actionType, "practice_word") == 0) {
      CoachCommand cmd{};
      cmd.actionId       = id;
      cmd.type           = CommandType::LoadDrill;
      cmd.drillKind      = DrillKind::WordPractice;
      cmd.fromChatAction = true;

      const char* rawWord  = firstNonEmptyParam(params, "word", "words", "text", "drill");
      const int   repeats  = params["repeat"] | 1;
      if (buildRepeatedWord(rawWord, repeats, cmd.text, sizeof(cmd.text)) == 0 ||
          countPlayableChars(cmd.text) == 0) {
        error = "Parameter 'word' must contain at least one A-Z or 0-9 character";
      } else {
        const char* rawFocus = firstNonEmptyParam(params, "focus_letters", "weak_letters", "letters");
        sanitizeUniqueLetters(rawFocus, cmd.focusLetters, sizeof(cmd.focusLetters));
        if (cmd.focusLetters[0] != '\0') cmd.drillKind = DrillKind::WeakFocus;

        cmd.wpm            = clampWpm(params["wpm"] | curWpm, MIN_WPM, MAX_WPM);
        cmd.hintsOpt       = parseHintsOption(params["hints"]);
        cmd.playAudioIntro = params["play_audio"] | false;

        char defaultTip[72];
        if (cmd.focusLetters[0] != '\0') {
          snprintf(defaultTip, sizeof(defaultTip), "DOBI Word: %s (focus %s)", cmd.text, cmd.focusLetters);
        } else {
          snprintf(defaultTip, sizeof(defaultTip), "DOBI Word: %s", cmd.text);
        }
        normalizeForOled(params["tip"] | defaultTip, cmd.tip, sizeof(cmd.tip));

        xQueueOverwrite(commandQueue, &cmd);
        waitApply = true;

        cachedReply["result"]["applied_word"]  = cmd.text;
        cachedReply["result"]["focus_letters"] = cmd.focusLetters;
        cachedReply["result"]["wpm"]           = cmd.wpm;
        cachedReply["result"]["weak_letters"]  = snap.topWeakStr;
      }
    }
    // 2. NEW ACTION: practice_weak_letters (targeted workout using words or contrastive letters)
    else if (strcmp(actionType, "practice_weak_letters") == 0) {
      CoachCommand cmd{};
      cmd.actionId       = id;
      cmd.type           = CommandType::LoadDrill;
      cmd.drillKind      = DrillKind::WeakFocus;
      cmd.fromChatAction = true;

      const char* rawLetters = firstNonEmptyParam(params, "letters", "weak_letters", "focus_letters");
      sanitizeUniqueLetters(rawLetters, cmd.focusLetters, sizeof(cmd.focusLetters));
      if (cmd.focusLetters[0] == '\0' && snap.topWeakStr[0] != '\0') {
        strncpy(cmd.focusLetters, snap.topWeakStr, sizeof(cmd.focusLetters) - 1);
      }

      const char* explicitWord = firstNonEmptyParam(params, "word", "words", "drill");
      const char* style        = params["style"] | "words";
      const int   repeats      = params["repeat"] | 1;

      if (explicitWord[0] != '\0') {
        buildRepeatedWord(explicitWord, repeats, cmd.text, sizeof(cmd.text));
      } else if (strcasecmp(style, "contrast") == 0) {
        buildContrastiveDrill(cmd.focusLetters, snap.roundId + static_cast<uint32_t>(id),
                              cmd.text, sizeof(cmd.text));
      } else {
        char picked[MAX_DRILL_LEN + 1] = {};
        selectWordForWeakLetters(cmd.focusLetters, snap.roundId + static_cast<uint32_t>(id),
                                 picked, sizeof(picked));
        buildRepeatedWord(picked, repeats, cmd.text, sizeof(cmd.text));
      }

      if (countPlayableChars(cmd.text) == 0) {
        error = "Could not build weak-letter drill from provided parameters";
      } else {
        cmd.wpm            = clampWpm(params["wpm"] | curWpm, MIN_WPM, MAX_WPM);
        cmd.hintsOpt       = parseHintsOption(params["hints"]);
        cmd.playAudioIntro = params["play_audio"] | false;

        char defaultTip[72];
        if (cmd.focusLetters[0] != '\0') {
          snprintf(defaultTip, sizeof(defaultTip), "Weak-letter focus (%s): %s", cmd.focusLetters, cmd.text);
        } else {
          snprintf(defaultTip, sizeof(defaultTip), "DOBI Focus Workout: %s", cmd.text);
        }
        normalizeForOled(params["tip"] | defaultTip, cmd.tip, sizeof(cmd.tip));

        xQueueOverwrite(commandQueue, &cmd);
        waitApply = true;

        cachedReply["result"]["applied_drill"] = cmd.text;
        cachedReply["result"]["focus_letters"] = cmd.focusLetters;
        cachedReply["result"]["style"]         = style;
        cachedReply["result"]["wpm"]           = cmd.wpm;
        cachedReply["result"]["weak_letters"]  = snap.topWeakStr;
      }
    }
    // 3. UPGRADED ACTION: load_cw_drill (autonomous round coach + custom sequence/word drills)
    else if (strcmp(actionType, "load_cw_drill") == 0) {
      CoachCommand cmd{};
      cmd.actionId       = id;
      cmd.type           = CommandType::LoadDrill;
      cmd.fromChatAction = false;

      const char* rawDrill = firstNonEmptyParam(params, "drill", "word", "text");
      const bool  charList = isSpacedSingleChars(rawDrill);
      cmd.drillKind        = charList ? DrillKind::CharDrill : DrillKind::WordPractice;

      if (sanitizePracticeText(rawDrill, cmd.text, sizeof(cmd.text), !charList) == 0 ||
          countPlayableChars(cmd.text) == 0) {
        error = "Parameter 'drill' must include at least one A-Z or 0-9 character";
      } else {
        const char* rawFocus = firstNonEmptyParam(params, "focus_letters", "weak_letters");
        sanitizeUniqueLetters(rawFocus, cmd.focusLetters, sizeof(cmd.focusLetters));
        if (cmd.focusLetters[0] != '\0') cmd.drillKind = DrillKind::WeakFocus;

        cmd.wpm      = clampWpm(params["wpm"] | curWpm, MIN_WPM, MAX_WPM);
        cmd.hintsOpt = parseHintsOption(params["hints"]);
        normalizeForOled(params["tip"] | "New DOBI Coach drill ready!", cmd.tip, sizeof(cmd.tip));

        xQueueOverwrite(commandQueue, &cmd);
        waitApply = true;

        cachedReply["result"]["applied_drill"] = cmd.text;
        cachedReply["result"]["wpm"]           = cmd.wpm;
        cachedReply["result"]["weak_letters"]  = snap.topWeakStr;
        if (cmd.hintsOpt >= 0) {
          cachedReply["result"]["hints"] = cmd.hintsOpt == 2 ? "auto" : (cmd.hintsOpt == 1 ? "show" : "hide");
        }
      }
    }
    // 4. UPGRADED ACTION: play_ear_quiz (mystery RX listening challenge)
    else if (strcmp(actionType, "play_ear_quiz") == 0) {
      CoachCommand cmd{};
      cmd.actionId = id;
      cmd.type     = CommandType::EarQuiz;

      const char* rawText = firstNonEmptyParam(params, "text", "word");
      if (sanitizeDrill(rawText, cmd.text, sizeof(cmd.text)) == 0) {
        error = "Parameter 'text' must contain A-Z or 0-9 characters";
      } else {
        cmd.wpm = clampWpm(params["wpm"] | curWpm, MIN_WPM, MAX_WPM);
        normalizeForOled(params["tip"] | "Listen closely & decode by ear!", cmd.tip, sizeof(cmd.tip));

        xQueueOverwrite(commandQueue, &cmd);
        waitApply = true;

        cachedReply["result"]["quiz_length"] = strlen(cmd.text);
        cachedReply["result"]["wpm"]         = cmd.wpm;
      }
    }
    // 5. NEW ACTION: set_trainer_config (remote adjustment of WPM, keyer mode, or hints)
    else if (strcmp(actionType, "set_trainer_config") == 0) {
      CoachCommand cmd{};
      cmd.actionId  = id;
      cmd.type      = CommandType::UpdateConfig;
      cmd.wpm       = params["wpm"].isNull() ? -1 : clampWpm(params["wpm"] | curWpm, MIN_WPM, MAX_WPM);
      cmd.hintsOpt  = parseHintsOption(params["hints"]);
      cmd.keyerOpt  = parseKeyerOption(params["keyer_mode"]);
      normalizeForOled(params["tip"] | "Trainer settings updated by DOBI", cmd.tip, sizeof(cmd.tip));

      xQueueOverwrite(commandQueue, &cmd);
      waitApply = true;

      cachedReply["result"]["wpm"] = cmd.wpm > 0 ? cmd.wpm : curWpm;
    }
    // 6. DIAGNOSTIC ACTION: status_check
    else if (strcmp(actionType, "status_check") == 0) {
      cachedReply["result"]["round_id"]         = snap.roundId;
      cachedReply["result"]["target_wpm"]       = snap.targetWpm;
      cachedReply["result"]["effective_wpm"]    = snap.effectiveWpm;
      cachedReply["result"]["accuracy_pct"]     = snap.accuracyPct;
      cachedReply["result"]["dah_to_dit_ratio"] = snap.dahToDitRatio;
      cachedReply["result"]["weak_letters"]     = snap.topWeakStr;
      cachedReply["result"]["active_drill"]     = snap.activeDrill;
      cachedReply["result"]["coach_ready"]      = !snap.coachRequest;
    } else {
      error = "Unsupported action_type for DobiMorseTrainer";
    }

    cachedReply["status"] = error ? "failed" : "completed";
    if (error) cachedReply["error_message"] = error;
    lastHandledId = id;

    if (!error && waitApply) {
      for (int wait = 0; wait < 15; ++wait) {
        TelemetrySnapshot latest;
        if (xQueuePeek(telemetryQueue, &latest, 0) && latest.appliedActionId == id) break;
        vTaskDelay(pdMS_TO_TICKS(20));
      }
    }
    Serial.printf("[DOBI Action] id=%ld type=%s -> %s\n", id, actionType, error ? error : "completed");
  }

  requestDobi(DOBI_PROVISION_KEY, base + "/actions/" + String(id) + "/result", &cachedReply, nullptr, DOBI_API_URL);
}

bool telemetryChanged(const TelemetrySnapshot& a, const TelemetrySnapshot& b) {
  return a.roundId != b.roundId || a.coachRequest != b.coachRequest || a.targetWpm != b.targetWpm ||
         a.hintsEnabled != b.hintsEnabled || a.keyerMode != b.keyerMode ||
         a.weakChar1Ascii != b.weakChar1Ascii;
}

void dobiNetworkTask(void*) {
  const String base = String("/api/devices/") + DOBI_DEVICE_ID;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  bool     wasWifi    = false;
  bool     lastSendOk = false;
  uint32_t lastSendAt = millis() - HEARTBEAT_INTERVAL_MS;
  uint32_t lastPollAt = millis() - ACTION_POLL_MS;
  TelemetrySnapshot published{};

  for (;;) {
    const bool connected = (WiFi.status() == WL_CONNECTED);
    wifiConnected.store(connected);

    if (connected != wasWifi) {
      wasWifi = connected;
      Serial.println(connected ? "[Wi-Fi] Connected" : "[Wi-Fi] Disconnected");
      if (connected) {
        configTime(0, 0, "pool.ntp.org");
      } else {
        dobiOnline.store(false);
        lastSendOk = false;
      }
    }

    if (connected && time(nullptr) >= 1700000000) {
      const uint32_t now = millis();
      TelemetrySnapshot current;
      if (xQueuePeek(telemetryQueue, &current, 0)) {
        const bool     changed   = telemetryChanged(current, published);
        const uint32_t sinceSend = now - lastSendAt;
        if ((!lastSendOk && sinceSend >= ACTION_POLL_MS) ||
            (changed && sinceSend >= MIN_SEND_GAP_MS) ||
            (sinceSend >= HEARTBEAT_INTERVAL_MS)) {
          lastSendOk = sendDobiHeartbeat(base, current);
          lastSendAt = millis();
          dobiOnline.store(lastSendOk);
          if (lastSendOk) published = current;
        }
      }

      if (millis() - lastPollAt >= ACTION_POLL_MS) {
        pollDobiActions(base);
        lastPollAt = millis();
      }
    }

    vTaskDelay(pdMS_TO_TICKS(40));
  }
}

void processIncomingCoachCommands(uint32_t now) {
  if (!commandQueue) return;

  // Apply a staged live command as soon as the operator finishes the in-progress character
  if (autoApplyWhenIdle && screenState == ScreenState::Training && inputLen == 0 &&
      !btnKey.stableState && !btnFunc.stableState) {
    autoApplyWhenIdle = false;
    startDrill(stagedCoachDrill.text, stagedCoachDrill.drillKind, stagedCoachDrill.focusLetters,
               stagedCoachDrill.wpm, stagedCoachDrill.hintsOpt, stagedCoachDrill.tip,
               stagedCoachDrill.playAudioIntro, now);
    if (!stagedCoachDrill.playAudioIntro) playUiChimeCoachReady(now);
    return;
  }

  CoachCommand cmd;
  if (!xQueueReceive(commandQueue, &cmd, 0)) return;

  lastAppliedActionId = cmd.actionId;

  if (cmd.type == CommandType::UpdateConfig) {
    if (cmd.wpm > 0) targetWpm = clampWpm(cmd.wpm, MIN_WPM, MAX_WPM);
    applyHintsOption(cmd.hintsOpt);
    applyKeyerOption(cmd.keyerOpt);
    if (cmd.tip[0] != '\0') setCoachTip(cmd.tip, now);
    playUiChimeCoachReady(now);
    publishTelemetrySnapshot();
    return;
  }

  if (cmd.type == CommandType::EarQuiz) {
    manualToneActive = false;
    buzzerHwOff();
    strncpy(earQuizWord, cmd.text, sizeof(earQuizWord) - 1);
    earQuizWord[sizeof(earQuizWord) - 1] = '\0';
    earQuizWpm      = cmd.wpm > 0 ? cmd.wpm : targetWpm;
    earQuizRevealed = false;
    screenState     = ScreenState::EarQuiz;
    setCoachTip(cmd.tip[0] ? cmd.tip : "Listen closely & decode by ear!", now);
    publishTelemetrySnapshot();
    playMorseTextAudio(earQuizWord, earQuizWpm, now);
    return;
  }

  // LoadDrill (practice_word, practice_weak_letters, load_cw_drill):
  // - If user just finished a round and is reading their RoundSummary score while waiting for
  //   autonomous coach feedback (coachRequestPending == true), stage it on Summary screen.
  // - Otherwise (chat command while idle, or Training idle), apply immediately!
  const bool waitingOnSummary = (screenState == ScreenState::RoundSummary && coachRequestPending);
  coachRequestPending         = false;

  if (waitingOnSummary) {
    stagedCoachDrill       = cmd;
    pendingCoachDrillReady = true;
    char readyMsg[72];
    if (cmd.tip[0] != '\0') {
      snprintf(readyMsg, sizeof(readyMsg), "Next: %s | %s", cmd.text, cmd.tip);
    } else {
      snprintf(readyMsg, sizeof(readyMsg), "Coach ready: %s (%dW) - Tap B1", cmd.text, cmd.wpm);
    }
    setCoachTip(readyMsg, now);
    playUiChimeCoachReady(now);
    publishTelemetrySnapshot();
  } else if (inputLen == 0 && !btnKey.stableState && !btnFunc.stableState) {
    startDrill(cmd.text, cmd.drillKind, cmd.focusLetters, cmd.wpm, cmd.hintsOpt,
               cmd.tip, cmd.playAudioIntro, now);
    if (!cmd.playAudioIntro) playUiChimeCoachReady(now);
  } else {
    stagedCoachDrill       = cmd;
    pendingCoachDrillReady = true;
    autoApplyWhenIdle      = true;
    publishTelemetrySnapshot();
  }
}

// ============================================================================
// USB SERIAL BENCH CONSOLE (115200 BAUD, ALL ENGLISH)
// ============================================================================
void handleSerialLine(char* line, uint32_t now) {
  while (*line == ' ' || *line == '\t') ++line;
  if (*line == '\0') return;

  char* arg = line;
  while (*arg != '\0' && *arg != ' ') ++arg;
  if (*arg == ' ') {
    *arg = '\0';
    ++arg;
    while (*arg == ' ') ++arg;
  }

  if (strcasecmp(line, "HELP") == 0) {
    Serial.println("Commands: WORD <text> | WEAK [letters] | QUIZ <word> | WPM <5-25> | MODE <straight|fast|paddle> | TREE | STATUS");
  } else if (strcasecmp(line, "WORD") == 0 && *arg) {
    startDrill(arg, DrillKind::WordPractice, nullptr, targetWpm, -1, "Serial word loaded", false, now);
    playUiChimeCoachReady(now);
    Serial.printf("[Serial] Loaded word: %s\n", currentDrill);
  } else if (strcasecmp(line, "WEAK") == 0) {
    char foc[MAX_FOCUS_LEN + 1] = {};
    sanitizeUniqueLetters(arg, foc, sizeof(foc));
    if (foc[0] == '\0') extractTopWeakLetters(sessionMissByAscii, foc, sizeof(foc));
    char picked[MAX_DRILL_LEN + 1] = {};
    selectWordForWeakLetters(foc, roundId + 1U, picked, sizeof(picked));
    startDrill(picked, DrillKind::WeakFocus, foc, targetWpm, -1, "Weak-letter workout", false, now);
    playUiChimeCoachReady(now);
    Serial.printf("[Serial] Weak-letter word (%s): %s\n", foc[0] ? foc : "auto", currentDrill);
  } else if (strcasecmp(line, "QUIZ") == 0 && *arg) {
    if (sanitizeDrill(arg, earQuizWord, sizeof(earQuizWord)) > 0) {
      earQuizWpm      = targetWpm;
      earQuizRevealed = false;
      screenState     = ScreenState::EarQuiz;
      setCoachTip("Listen closely & decode by ear!", now);
      playMorseTextAudio(earQuizWord, earQuizWpm, now);
      Serial.println("[Serial] Ear quiz started");
    }
  } else if (strcasecmp(line, "WPM") == 0 && *arg) {
    targetWpm = clampWpm(atoi(arg), MIN_WPM, MAX_WPM);
    showToast("Speed updated via Serial", now);
    publishTelemetrySnapshot();
    Serial.printf("[Serial] Target WPM = %d\n", targetWpm);
  } else if (strcasecmp(line, "MODE") == 0 && *arg) {
    if (strcasecmp(arg, "paddle") == 0) keyerMode = KeyerMode::Paddle;
    else if (strcasecmp(arg, "fast") == 0) keyerMode = KeyerMode::FastKey;
    else keyerMode = KeyerMode::Straight;
    publishTelemetrySnapshot();
    Serial.printf("[Serial] Keyer mode = %s\n", keyerModeLabel(keyerMode));
  } else if (strcasecmp(line, "TREE") == 0) {
    menuReturnState = ScreenState::Training;
    treeLen         = 0;
    treePattern[0]  = '\0';
    screenState     = ScreenState::MorseTree;
    Serial.println("[Serial] Opened Morse Tree Map");
  } else if (strcasecmp(line, "STATUS") == 0) {
    char topWeak[MAX_FOCUS_LEN + 1] = {};
    extractTopWeakLetters(sessionMissByAscii, topWeak, sizeof(topWeak));
    Serial.printf("Status | Drill=\"%s\" (%u/%u) | WPM=%d | Mode=%s | Hints=%s | Weak=%s | DOBI=%s\n",
                  currentDrill, static_cast<unsigned>(drillIndex), static_cast<unsigned>(drillLen),
                  targetWpm, keyerModeLabel(keyerMode), hintsModeLabel(hintsMode),
                  topWeak[0] ? topWeak : "none", dobiOnline.load() ? "ONLINE" : "LOCAL");
  } else {
    Serial.println("Unknown command. Type HELP for options.");
  }
}

void pollSerialConsole(uint32_t now) {
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (serialLen > 0) {
        serialBuf[serialLen] = '\0';
        handleSerialLine(serialBuf, now);
        serialLen = 0;
      }
    } else if (serialLen + 1 < sizeof(serialBuf) && c >= 0x20 && c <= 0x7E) {
      serialBuf[serialLen++] = c;
    }
  }
}

// ============================================================================
// SCREEN-SPECIFIC BUTTON CONTROLLERS
// ============================================================================
void updateTrainingControls(uint32_t now) {
  const uint32_t ditMs = ditDurationMs(targetWpm);

  // --- Keyer Mode 2: Dual Paddle (BTN1 = Dit ., BTN2 = Dah -) ---
  if (keyerMode == KeyerMode::Paddle) {
    if (btnKey.justPressed && !btnFunc.stableState) {
      playTonePulse(MORSE_TONE_HZ, static_cast<uint16_t>(ditMs), now);
      pushDiscreteSymbol('.', now);
    }
    if (btnFunc.justPressed && !btnKey.stableState) {
      playTonePulse(MORSE_TONE_HZ, static_cast<uint16_t>(ditMs * 3U), now);
      pushDiscreteSymbol('-', now);
    }
  }
  // --- Keyer Mode 1: Fast-Key (BTN1 tap = Dit ., short hold auto-fires Dah -; BTN2 = Audio/Undo) ---
  else if (keyerMode == KeyerMode::FastKey) {
    if (btnKey.justPressed) {
      stopAudioSequence();
      manualToneActive = true;
      buzzerHwOn(MORSE_TONE_HZ);
    }
    const uint32_t fastDahMs = static_cast<uint32_t>(static_cast<float>(ditMs) * FAST_KEY_HOLD_RATIO);
    if (btnKey.stableState && !btnKey.longHandled && !btnFunc.stableState &&
        (now - btnKey.pressedAt >= fastDahMs)) {
      btnKey.longHandled = true;
      manualToneActive   = false;
      playTonePulse(590, 35, now); // Subtle pitch step confirming dah registered
      pushDiscreteSymbol('-', now);
    }
    if (btnKey.justReleased) {
      if (!btnKey.longHandled && manualToneActive) {
        manualToneActive = false;
        buzzerHwOff();
        pushDiscreteSymbol('.', now);
      } else {
        manualToneActive = false;
        buzzerHwOff();
        lastKeyReleaseAt = now;
      }
    }
  }
  // --- Keyer Mode 0: Classic Straight Key (measures human dit/dah duration & 1:3 ratio) ---
  else {
    if (btnKey.justPressed) {
      stopAudioSequence();
      manualToneActive  = true;
      straightClearDone = false;
      buzzerHwOn(MORSE_TONE_HZ);
    }
    // Long safety hold (>= 8x dit and >= 900 ms) cancels current uncommitted symbol buffer
    const uint32_t cancelHoldMs = (ditMs * 8U > 900U) ? (ditMs * 8U) : 900U;
    if (btnKey.stableState && manualToneActive && !straightClearDone &&
        (now - btnKey.pressedAt >= cancelHoldMs)) {
      straightClearDone = true;
      manualToneActive  = false;
      inputLen          = 0;
      inputPattern[0]   = '\0';
      playTonePulse(320, 60, now);
      showToast("Input cleared", now, 1200);
    }
    if (btnKey.justReleased) {
      if (manualToneActive && !straightClearDone) {
        manualToneActive = false;
        buzzerHwOff();
        lastKeyReleaseAt       = now;
        const uint32_t pressMs = btnKey.releasedAt - btnKey.pressedAt;
        recordStraightPulseSymbol(pressMs, now);
      } else {
        manualToneActive  = false;
        straightClearDone = false;
        buzzerHwOff();
      }
    }
  }

  // --- BTN2 Secondary Actions in Straight & Fast-Key Modes ---
  if (keyerMode != KeyerMode::Paddle) {
    if (btnFunc.stableState && !btnFunc.longHandled && !btnKey.stableState &&
        (now - btnFunc.pressedAt >= static_cast<uint32_t>(BTN_LONG_PRESS_MS))) {
      btnFunc.longHandled = true;
      cycleHintsMode(now);
    }
    if (btnFunc.justReleased && !btnFunc.longHandled && !btnKey.stableState) {
      if (inputLen > 0) {
        // Quick undo of uncommitted symbols without miss penalty
        inputLen        = 0;
        inputPattern[0] = '\0';
        playTonePulse(360, 45, now);
        showToast("Cleared buffer", now, 1100);
      } else if (drillIndex < drillLen) {
        if (lastDemoTapAt > 0 && (now - lastDemoTapAt <= DOUBLE_DEMO_WINDOW_MS)) {
          lastDemoTapAt = 0;
          char msg[40];
          snprintf(msg, sizeof(msg), "Playing all: %s", currentDrill);
          showToast(msg, now);
          playMorseTextAudio(currentDrill, targetWpm, now);
        } else {
          lastDemoTapAt     = now;
          const char target = currentDrill[drillIndex];
          const char one[2] = {target, '\0'};
          char msg[36];
          snprintf(msg, sizeof(msg), "Audio '%c' (%s) | 2x:All", target, patternForChar(target));
          showToast(msg, now);
          playMorseTextAudio(one, targetWpm, now);
        }
      }
    }
  }

  // --- Auto-commit buffered symbols once inter-character silence window elapses ---
  if (!btnKey.stableState && !btnFunc.stableState && inputLen > 0) {
    const uint32_t gapMs = static_cast<uint32_t>(static_cast<float>(ditMs) * LETTER_GAP_MULTIPLIER);
    if (now - lastKeyReleaseAt >= gapMs) {
      evaluateCurrentPattern(now);
    }
  }
}

void updateSummaryControls(uint32_t now) {
  if (btnKey.justPressed && !btnFunc.stableState) {
    if (pendingCoachDrillReady) {
      startDrill(stagedCoachDrill.text, stagedCoachDrill.drillKind, stagedCoachDrill.focusLetters,
                 stagedCoachDrill.wpm, stagedCoachDrill.hintsOpt, stagedCoachDrill.tip,
                 stagedCoachDrill.playAudioIntro, now);
    } else {
      startLocalWeakWordDrill(now);
    }
  } else if (btnFunc.stableState && !btnFunc.longHandled && !btnKey.stableState &&
             (now - btnFunc.pressedAt >= static_cast<uint32_t>(BTN_LONG_PRESS_MS))) {
    btnFunc.longHandled = true;
    showToast("Playing round audio...", now);
    playMorseTextAudio(currentDrill, targetWpm, now);
  } else if (btnFunc.justReleased && !btnFunc.longHandled && !btnKey.stableState) {
    startDrill(currentDrill, drillKind, focusLetters, targetWpm, -1, "Retrying same drill", false, now);
  }
}

void updateEarQuizControls(uint32_t now) {
  if (btnFunc.stableState && !btnFunc.longHandled && !btnKey.stableState &&
      (now - btnFunc.pressedAt >= static_cast<uint32_t>(BTN_LONG_PRESS_MS))) {
    btnFunc.longHandled = true;
    if (!earQuizRevealed) {
      const int slowWpm = clampWpm(earQuizWpm - 3, MIN_WPM, MAX_WPM);
      char msg[36];
      snprintf(msg, sizeof(msg), "Slow replay (%d WPM)", slowWpm);
      showToast(msg, now);
      playMorseTextAudio(earQuizWord, slowWpm, now);
    } else {
      // Load the revealed quiz word right into active keying practice!
      startDrill(earQuizWord, DrillKind::WordPractice, nullptr, earQuizWpm, -1,
                 "Practice keying quiz word!", false, now);
      playUiChimeSuccess(now);
    }
  } else if (btnFunc.justReleased && !btnFunc.longHandled) {
    playMorseTextAudio(earQuizWord, earQuizWpm, now);
  } else if (btnKey.justPressed && !btnFunc.stableState) {
    if (!earQuizRevealed) {
      earQuizRevealed = true;
      setCoachTip("Answer revealed! Hold B2 to key it", now);
      playUiChimeSuccess(now);
    } else {
      screenState = ScreenState::Training;
      setCoachTip("Back to Morse practice", now);
    }
  }
}

void updateQuickMenuControls(uint32_t now) {
  if (now - menuTouchedAt >= MENU_IDLE_TIMEOUT_MS) {
    screenState = menuReturnState;
    return;
  }

  // Long hold on BTN1 closes menu quickly
  if (btnKey.stableState && !btnKey.longHandled && !btnFunc.stableState &&
      (now - btnKey.pressedAt >= static_cast<uint32_t>(BTN_LONG_PRESS_MS))) {
    btnKey.longHandled = true;
    screenState        = menuReturnState;
    playUiChimeSuccess(now);
    return;
  }

  if (btnKey.justReleased && !btnKey.longHandled && !btnFunc.stableState) {
    menuIndex     = (menuIndex + 1U) % 7U;
    menuTouchedAt = now;
    playTonePulse(780, 22, now);
  }

  if (btnFunc.justReleased && !btnFunc.longHandled && !btnKey.stableState) {
    menuTouchedAt = now;
    switch (menuIndex) {
      case 0: // Resume
        screenState = menuReturnState;
        playUiChimeSuccess(now);
        break;
      case 1: // Keyer Mode
        cycleKeyerMode(now);
        break;
      case 2: // Speed WPM
        cycleSpeedWpm(now);
        break;
      case 3: // Hints
        cycleHintsMode(now);
        break;
      case 4: // Hear Full Word
        screenState = ScreenState::Training;
        showToast("Playing full word...", now);
        playMorseTextAudio(currentDrill, targetWpm, now);
        break;
      case 5: // Practice Weak Letters / New Word Workout
        startLocalWeakWordDrill(now);
        break;
      case 6: // Open Morse Tree Map
        treeLen        = 0;
        treePattern[0] = '\0';
        treeGlow[0]    = '\0';
        screenState    = ScreenState::MorseTree;
        playUiChimeMenu(now);
        break;
    }
  }
}

void updateMorseTreeControls(uint32_t now) {
  const uint16_t unit = static_cast<uint16_t>(ditDurationMs(targetWpm));

  if (btnFunc.stableState && !btnFunc.longHandled && !btnKey.stableState &&
      (now - btnFunc.pressedAt >= static_cast<uint32_t>(BTN_LONG_PRESS_MS))) {
    btnFunc.longHandled = true;
    screenState         = menuReturnState;
    playUiChimeSuccess(now);
    return;
  }

  if (btnKey.justPressed && !btnFunc.stableState) {
    treeGlow[0] = '\0';
    if (treeLen < 4) {
      treePattern[treeLen++] = '.';
      treePattern[treeLen]   = '\0';
    }
    treeLastTapAt = now;
    playTonePulse(MORSE_TONE_HZ, unit, now);
  }

  if (btnFunc.justReleased && !btnFunc.longHandled && !btnKey.stableState) {
    treeGlow[0] = '\0';
    if (treeLen < 4) {
      treePattern[treeLen++] = '-';
      treePattern[treeLen]   = '\0';
    }
    treeLastTapAt = now;
    playTonePulse(MORSE_TONE_HZ, static_cast<uint16_t>(unit * 2U), now);
  }

  if (!btnKey.stableState && !btnFunc.stableState && treeLen > 0 && (now - treeLastTapAt >= 360U)) {
    strncpy(treeGlow, treePattern, sizeof(treeGlow) - 1);
    treeGlow[sizeof(treeGlow) - 1] = '\0';
    treeGlowUntil  = now + 650U;
    treeLen        = 0;
    treePattern[0] = '\0';
  }
}

} // namespace

void setup() {
  Serial.begin(115200);

  configureButtonPin(PIN_BTN_KEY);
  configureButtonPin(PIN_BTN_FUNC);

  if (PIN_STATUS_LED >= 0) {
    pinMode(PIN_STATUS_LED, OUTPUT);
    digitalWrite(PIN_STATUS_LED, LOW);
  }

  if constexpr (BUZZER_IS_PASSIVE) {
    ledcAttach(PIN_BUZZER, MORSE_TONE_HZ, 8);
    ledcWriteTone(PIN_BUZZER, 0);
  } else {
    pinMode(PIN_BUZZER, OUTPUT);
    digitalWrite(PIN_BUZZER, BUZZER_ACTIVE_HIGH ? LOW : HIGH);
  }

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  const uint8_t addresses[] = {OLED_ADDR_PRIMARY, OLED_ADDR_FALLBACK};
  for (uint8_t addr : addresses) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      hasDisplay = oled.begin(SSD1306_SWITCHCAPVCC, addr, false, false);
      if (hasDisplay) break;
    }
  }
  if (hasDisplay) {
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextWrap(false);
  } else {
    Serial.println("[OLED] SSD1306 not found on I2C. Check PIN_OLED_SDA / PIN_OLED_SCL in config.h");
  }

  telemetryQueue = xQueueCreate(1, sizeof(TelemetrySnapshot));
  commandQueue   = xQueueCreate(1, sizeof(CoachCommand));

  const bool initialChars = isSpacedSingleChars(INITIAL_DRILL);
  startDrill(INITIAL_DRILL, initialChars ? DrillKind::CharDrill : DrillKind::WordPractice,
             nullptr, INITIAL_WPM, INITIAL_SHOW_HINTS ? 1 : 0,
             "B1:Key  B2:Audio | Hold 1+2:Menu", false, millis());

  const char* volatile ssidCheck = WIFI_SSID;
  const char* volatile keyCheck  = DOBI_PROVISION_KEY;
  networkConfigured = ssidCheck[0] != '\0' && validDeviceId(DOBI_DEVICE_ID) && keyCheck[0] != '\0';
  if (networkConfigured) {
    xTaskCreatePinnedToCore(dobiNetworkTask, "DobiMorseNet", 8192, nullptr, 1, nullptr, 0);
    Serial.println("[DOBI Morse Trainer] Started with background DOBI AI Coach task (type HELP for Serial CLI)");
  } else {
    Serial.println("[DOBI Morse Trainer] Local mode active (configure WIFI_SSID & DOBI_PROVISION_KEY for cloud AI; type HELP for CLI)");
  }

  renderOled(millis());
}

void loop() {
  const uint32_t now = millis();

  btnKey.update(readButtonRaw(PIN_BTN_KEY), now);
  btnFunc.update(readButtonRaw(PIN_BTN_FUNC), now);

  pollSerialConsole(now);
  processIncomingCoachCommands(now);

  // --- Global Dual-Button Chord (Hold BTN1 + BTN2 together -> Quick Menu / Exit) ---
  if (btnKey.stableState && btnFunc.stableState) {
    if (dualHoldStartAt == 0) {
      dualHoldStartAt = now;
    } else if (!comboArmed && (now - dualHoldStartAt >= COMBO_ARM_MS)) {
      comboArmed          = true;
      manualToneActive    = false;
      buzzerHwOff();
      inputLen            = 0;
      inputPattern[0]     = '\0';
      treeLen             = 0;
      treePattern[0]      = '\0';
      btnKey.longHandled  = true;
      btnFunc.longHandled = true;
    } else if (comboArmed && !comboFired &&
               (now - dualHoldStartAt >= static_cast<uint32_t>(MENU_CHORD_HOLD_MS))) {
      comboFired = true;
      if (screenState == ScreenState::QuickMenu || screenState == ScreenState::MorseTree) {
        screenState = menuReturnState;
        playUiChimeSuccess(now);
      } else {
        menuReturnState = (screenState == ScreenState::EarQuiz) ? ScreenState::Training : screenState;
        menuIndex       = 0;
        menuTouchedAt   = now;
        screenState     = ScreenState::QuickMenu;
        playUiChimeMenu(now);
      }
    }
  } else {
    dualHoldStartAt = 0;
    if (!btnKey.stableState && !btnFunc.stableState) {
      comboArmed = false;
      comboFired = false;
    }
  }

  if (!comboArmed && !comboFired) {
    switch (screenState) {
      case ScreenState::Training:     updateTrainingControls(now); break;
      case ScreenState::RoundSummary: updateSummaryControls(now); break;
      case ScreenState::EarQuiz:      updateEarQuizControls(now); break;
      case ScreenState::QuickMenu:    updateQuickMenuControls(now); break;
      case ScreenState::MorseTree:    updateMorseTreeControls(now); break;
    }
  }

  updateAudioSequence(now);

  static uint32_t lastOledRefresh = 0;
  if (now - lastOledRefresh >= OLED_REFRESH_MS) {
    renderOled(now);
    lastOledRefresh = now;
  }

  delay(2);
}
