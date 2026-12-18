// RedPhone component test bench
// Serial commands (115200 baud):
//   h  - print current hook switch state
//   s  - SD card test (detect, write, read back, delete)
//   e  - play a test tone on the earpiece (DAC1 / GPIO25)
//   r  - play a test tone on the ringer/speaker (DAC2 / GPIO26)
//   m  - show microphone level for 5 seconds (ADC / GPIO34)
//   o  - ohmmeter: resistance of part between D34 and GND (2.2k pull-up)
//   j  - play a jingle on the earpiece
//   ?  - help
// Hook switch changes are reported automatically.

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

// ---- Pin map (30-pin ESP32 DevKit) ----
constexpr int PIN_HOOK     = 27;  // hook switch -> GND, internal pull-up
constexpr int PIN_EARPIECE = 25;  // DAC1
constexpr int PIN_RINGER   = 26;  // DAC2
constexpr int PIN_MIC      = 34;  // ADC1_CH6 (input only)
constexpr int PIN_SD_CS    = 5;
constexpr int PIN_SD_SCK   = 18;
constexpr int PIN_SD_MISO  = 19;
constexpr int PIN_SD_MOSI  = 23;

bool hookLastState;
unsigned long hookLastChange = 0;

// Verified: switch CLOSED (LOW) = handset on the cradle, OPEN (HIGH) = lifted.
const char* hookName(bool level) {
  return level == LOW ? "ON HOOK (hung up)" : "OFF HOOK (handset lifted)";
}

void printHelp() {
  Serial.println();
  Serial.println("=== RedPhone test bench ===");
  Serial.println(" h  hook switch state");
  Serial.println(" s  SD card test");
  Serial.println(" e  earpiece tone (GPIO25)");
  Serial.println(" r  ringer/speaker tone (GPIO26)");
  Serial.println(" m  mic level, 5 s (GPIO34)");
  Serial.println(" o  ohmmeter: part between D34 and GND");
  Serial.println(" j  play jingle on earpiece");
  Serial.println(" ?  this help");
}

void testSD() {
  Serial.println("[SD] Initializing...");
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  pinMode(PIN_SD_MISO, INPUT_PULLUP);
  Serial.printf("[SD] MISO idle level: %d\n", digitalRead(PIN_SD_MISO));
  bool ok = false;
  for (uint32_t hz : {4000000UL, 1000000UL, 400000UL}) {
    if (SD.begin(PIN_SD_CS, SPI, hz)) { Serial.printf("[SD] Mounted at %lu Hz\n", hz); ok = true; break; }
    Serial.printf("[SD] No card at %lu Hz\n", hz);
    SD.end();
  }
  if (!ok) {
    Serial.println("[SD] FAIL: card not detected. Check wiring, power, and that the card is FAT32.");
    return;
  }
  const char* types[] = {"NONE", "MMC", "SDSC", "SDHC", "UNKNOWN"};
  uint8_t t = SD.cardType();
  Serial.printf("[SD] Card type: %s\n", types[t <= 4 ? t : 4]);
  Serial.printf("[SD] Card size: %llu MB\n", SD.cardSize() / (1024ULL * 1024ULL));

  File f = SD.open("/redphone_test.txt", FILE_WRITE);
  if (!f) { Serial.println("[SD] FAIL: could not open file for writing"); SD.end(); return; }
  f.print("RedPhone SD test OK");
  f.close();

  f = SD.open("/redphone_test.txt");
  String content = f ? f.readString() : "";
  if (f) f.close();
  SD.remove("/redphone_test.txt");

  if (content == "RedPhone SD test OK") Serial.println("[SD] PASS: write/read/delete verified");
  else Serial.printf("[SD] FAIL: read back \"%s\"\n", content.c_str());
  SD.end();
}

// Simple sine tone through an on-chip DAC
void playTone(int pin, float freq, unsigned long ms) {
  Serial.printf("[TONE] %.0f Hz on GPIO%d for %lu ms\n", freq, pin, ms);
  const int sampleRate = 16000;
  const unsigned long period = 1000000UL / sampleRate;
  // Ramp the DC level 0 -> mid before and mid -> 0 after, to avoid clicks
  // and to keep the pin at 0V (no current through the coil) when idle.
  for (int i = 0; i <= 128; i++) { dacWrite(pin, i); delayMicroseconds(150); }
  unsigned long start = micros(), next = start;
  unsigned long n = 0;
  while (micros() - start < ms * 1000UL) {
    float v = sinf(2.0f * PI * freq * n / sampleRate);
    dacWrite(pin, (uint8_t)(128 + 100 * v));
    n++;
    next += period;
    while ((long)(micros() - next) < 0) {}
  }
  for (int i = 128; i >= 0; i--) { dacWrite(pin, i); delayMicroseconds(150); }
  Serial.println("[TONE] done");
}

// ---- Jingle ----
// Plays one note (freq 0 = rest) around the DAC midpoint, with a short
// attack/release envelope so notes don't click. Assumes the pin is already
// ramped up to mid level (128).
void synthNote(int pin, float freq, unsigned long ms) {
  const int sampleRate = 16000;
  const unsigned long period = 1000000UL / sampleRate;
  const unsigned long total = (unsigned long)sampleRate * ms / 1000;
  const unsigned long fade = sampleRate / 100;  // 10 ms attack/release
  unsigned long next = micros();
  for (unsigned long n = 0; n < total; n++) {
    float env = 1.0f;
    if (n < fade) env = (float)n / fade;
    else if (n > total - fade) env = (float)(total - n) / fade;
    float v = freq > 0 ? sinf(2.0f * PI * freq * n / sampleRate) : 0.0f;
    dacWrite(pin, (uint8_t)(128 + 100 * env * v));
    next += period;
    while ((long)(micros() - next) < 0) {}
  }
}

void playJingle(int pin) {
  // An original little "message waiting" tune. {frequency Hz, duration ms}
  const float C5 = 523.25f, D5 = 587.33f, E5 = 659.25f, G5 = 783.99f,
              A5 = 880.00f, C6 = 1046.50f;
  const struct { float f; unsigned long ms; } notes[] = {
    {C5, 150}, {E5, 150}, {G5, 150}, {0, 60},
    {A5, 150}, {G5, 150}, {E5, 250}, {0, 120},
    {D5, 150}, {E5, 150}, {G5, 150}, {0, 60},
    {E5, 150}, {G5, 150}, {C6, 450},
  };
  Serial.printf("[JINGLE] Playing on GPIO%d\n", pin);
  for (int i = 0; i <= 128; i++) { dacWrite(pin, i); delayMicroseconds(150); }
  for (auto& n : notes) {
    synthNote(pin, n.f, n.ms);
    synthNote(pin, 0, 15);  // tiny gap so repeated notes are distinct
  }
  for (int i = 128; i >= 0; i--) { dacWrite(pin, i); delayMicroseconds(150); }
  Serial.println("[JINGLE] done");
}

void micLevel() {
  Serial.println("[MIC] Speak into the handset. Showing peak-to-peak level (0-4095):");
  unsigned long end = millis() + 5000;
  while (millis() < end) {
    int lo = 4095, hi = 0;
    unsigned long w = millis() + 100;
    while (millis() < w) {
      int v = analogRead(PIN_MIC);
      if (v < lo) lo = v;
      if (v > hi) hi = v;
    }
    int pp = hi - lo;
    Serial.printf("[MIC] %4d  mid=%4d |", pp, (hi + lo) / 2);
    for (int i = 0; i < pp / 40 && i < 50; i++) Serial.print('#');
    Serial.println();
  }
}

// Ohmmeter: unknown part between D34 and GND, 2.2k from 3V3 to D34.
void measureOhms() {
  const float RBIAS = 2200.0f, VCC = 3300.0f;
  uint32_t sum = 0;
  for (int i = 0; i < 64; i++) sum += analogReadMilliVolts(PIN_MIC);
  float mv = sum / 64.0f;
  Serial.printf("[OHM] D34 = %.0f mV -> ", mv);
  if (mv > VCC - 60) Serial.println("OPEN (no connection, or > ~100k)");
  else if (mv < 40) Serial.println("SHORT (< ~25 ohms)");
  else Serial.printf("about %.0f ohms\n", RBIAS * mv / (VCC - mv));
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_HOOK, INPUT_PULLUP);
  analogSetPinAttenuation(PIN_MIC, ADC_11db);
  dacWrite(PIN_EARPIECE, 0);
  dacWrite(PIN_RINGER, 0);
  hookLastState = digitalRead(PIN_HOOK);
  printHelp();
  Serial.printf("[HOOK] Initial: %s\n", hookName(hookLastState));
}

void loop() {
  // Debounced hook monitor
  bool s = digitalRead(PIN_HOOK);
  if (s != hookLastState && millis() - hookLastChange > 30) {
    hookLastState = s;
    hookLastChange = millis();
    Serial.printf("[HOOK] Changed: %s\n", hookName(s));
  }

  if (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'h': Serial.printf("[HOOK] %s\n", hookName(digitalRead(PIN_HOOK))); break;
      case 's': testSD(); break;
      case 'e': playTone(PIN_EARPIECE, 440, 1500); break;
      case 'r': playTone(PIN_RINGER, 880, 1500); break;
      case 'm': micLevel(); break;
      case 'o': measureOhms(); break;
      case 'j': playJingle(PIN_EARPIECE); break;
      case '?': printHelp(); break;
      default: break;
    }
  }
}
