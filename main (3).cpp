#include <Arduino.h>

// ============================================================
// CYBER-GREEN — ESP32 Hardware Controller
// MakeOHI/O 2026 — Environmental Cybersecurity Simulation
// ============================================================
// NOTE: Physical buttons removed — all control via website Web Serial.
// Future implementation: add physical buttons to GPIOs 25, 26, 33, 27.
//
// Web Serial Protocol (115200 baud, newline-terminated):
//
//  LED Control:     L:<zone>:<state>
//    Zones:  0=facility, 1=river, 2=vegetation, 3=city, 4=wildlife
//    States: 0=off, 1=dim, 2=red pulse, 3=blue flash
//
//  Attack Select:   A=Oldsmar FL, B=Aliquippa PA, C=Muleshoe TX, D=Arkansas City KS
//  Run Simulation:  S
//  Reset:           R
// ============================================================

// ---- Forward declarations ----
void allOff();
void setPWM(int zone, int brightness);
void applyLED(int zone);
void updateFlash();
void handleSerial();
void startupCascade();
void showImpactLED(int zone);

// ---- LED PINS ----
// IMPORTANT: GPIO 2 is the ESP32 onboard LED — do NOT use it
// Zone 0: Facility   — GPIO 14 (Blue LED)
// Zone 1: River      — GPIO 15 (Red LED)
// Zone 2: Vegetation — GPIO 13 (Red LED)  ← moved from GPIO 2
// Zone 3: City       — GPIO 4  (Red LED)
// Zone 4: Animals    — GPIO 17 (Red LED)
const int LED_PINS[5] = { 14, 15, 13, 4, 17 };

// ---- LEDC PWM ----
const int PWM_FREQ       = 5000;
const int PWM_RESOLUTION = 8; // 0-255

// ---- STATE ----
int  ledState[5]    = {0, 0, 0, 0, 0};
char selectedAttack = 0;
bool simRunning     = false;

// Flash / pulse timing
unsigned long lastFlash  = 0;
bool          flashOn    = false;
const int     FLASH_MS   = 300;

unsigned long lastPulse  = 0;
bool          pulsePhase = false;
const int     PULSE_MS   = 600;

String serialBuf = "";

// ============================================================
void setup() {
  Serial.begin(115200);

  // Disable onboard LED so it doesn't interfere
  pinMode(2, OUTPUT);
  digitalWrite(2, LOW);

  for (int i = 0; i < 5; i++) {
    ledcSetup(i, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(LED_PINS[i], i);
    ledcWrite(i, 0);
  }

  startupCascade();
  Serial.println("CYBER-GREEN ESP32 READY");
  Serial.println("A/B/C/D=attack  S=start  R=reset");
  Serial.println("Web Serial: L:<zone>:<state>  zones:0-4  states:0=off 1=dim 2=pulse 3=flash");
}

// ============================================================
void loop() {
  handleSerial();
  updateFlash();
}

// ============================================================
void setPWM(int zone, int brightness) {
  if (zone < 0 || zone > 4) return;
  ledcWrite(zone, brightness);
}

// ============================================================
void startupCascade() {
  // Light each LED one by one so you can verify all 5 are working
  for (int i = 0; i < 5; i++) {
    setPWM(i, 255);
    delay(200);
    setPWM(i, 0);
    delay(100);
  }
  // Then all on together briefly
  for (int i = 0; i < 5; i++) setPWM(i, 255);
  delay(400);
  allOff();
}

// ============================================================
void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      serialBuf.trim();
      if (serialBuf.length() == 0) { serialBuf = ""; return; }
      String line = serialBuf;
      serialBuf = "";

      // LED command: L:<zone>:<state>
      if (line.startsWith("L:")) {
        int c1 = line.indexOf(':', 0);
        int c2 = line.indexOf(':', c1 + 1);
        if (c1 >= 0 && c2 > c1) {
          int zone  = line.substring(c1 + 1, c2).toInt();
          int state = line.substring(c2 + 1).toInt();
          if (zone >= 0 && zone < 5) {
            ledState[zone] = state;
            applyLED(zone);
          }
        }
        return;
      }

      char cmd = line.charAt(0);

      // Attack selection
      if (cmd == 'A' || cmd == 'B' || cmd == 'C' || cmd == 'D') {
        selectedAttack = cmd;
        simRunning = false;
        allOff();
        Serial.print("ATTACK_SELECTED:");
        Serial.println(cmd);
        return;
      }

      if (cmd == 'S') {
        simRunning = true;
        Serial.println("SIM_START");
        return;
      }

      if (cmd == 'R') {
        simRunning = false;
        allOff();
        Serial.println("RESET_OK");
        return;
      }

      // Impact zone buttons from website: 1=water/river, 2=vegetation, 3=city, 4=wildlife
      // Turn on ONLY that zone's LED, turn all others off
      if (cmd >= '1' && cmd <= '4') {
        showImpactLED(cmd - '0');
        return;
      }
      serialBuf += c;
      if (serialBuf.length() > 32) serialBuf = "";
    }
  }
}

// ============================================================
// showImpactLED — turns on ONLY the selected zone LED, all others off
// zone: 1=river, 2=vegetation, 3=city, 4=animals
void showImpactLED(int zone) {
  // Map impact zone (1-4) to LED index (1-4)
  // Zone 0 (facility) is never highlighted by impact buttons
  for (int i = 0; i < 5; i++) {
    ledState[i] = 0;
    setPWM(i, 0);
  }
  if (zone >= 1 && zone <= 4) {
    ledState[zone] = 2; // red pulse
    setPWM(zone, 255);  // turn on immediately
  }
  Serial.print("IMPACT_ZONE:");
  Serial.println(zone);
}

// ============================================================
void applyLED(int zone) {
  switch (ledState[zone]) {
    case 0: setPWM(zone, 0);   break; // off
    case 1: setPWM(zone, 120); break; // dim
    case 2: setPWM(zone, 255); break; // on full — updateFlash pulses it
    case 3: setPWM(zone, 255); break; // on full — updateFlash flashes it
  }
}

// ============================================================
void updateFlash() {
  unsigned long now = millis();
  if (now - lastFlash >= (unsigned long)FLASH_MS) { lastFlash = now; flashOn = !flashOn; }
  if (now - lastPulse >= (unsigned long)PULSE_MS)  { lastPulse = now; pulsePhase = !pulsePhase; }
  for (int i = 0; i < 5; i++) {
    if      (ledState[i] == 3) setPWM(i, flashOn    ? 255 : 0);
    else if (ledState[i] == 2) setPWM(i, pulsePhase ? 255 : 80);
  }
}

// ============================================================
void allOff() {
  for (int i = 0; i < 5; i++) {
    ledState[i] = 0;
    setPWM(i, 0);
  }
}
