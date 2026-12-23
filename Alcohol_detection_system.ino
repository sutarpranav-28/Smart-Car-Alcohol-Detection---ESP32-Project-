/*
  ESP32 Smart Vehicle Alcohol Detection & Driver Safety System - FINAL CODE

  Sensors / parts: MQ3, IR sensor, vibration sensor, SG90 servo,
                   16x2 I2C LCD, buzzer, RGB LED (red + blue)

  Behaviour
   - MQ3        : alcohol level shown as 0-100 % on the LCD.
                  At ALERT_PERCENT or more the buzzer sounds (until it falls
                  below RELEASE_PERCENT).
   - IR sensor  : something detected -> LED RED, servo STOPS, buzzer beeps 1 s.
                  nothing detected   -> LED BLUE, servo keeps rotating.
   - Vibration  : hit detected -> buzzer buzzes for 1 s and LCD shows V:HIT.
   - LCD line 1 : Alcohol percentage + status (OK / !!)
     LCD line 2 : IR:Y/N  M:RUN/OFF  V:OK/HIT   (all shown at once)

  Wiring
   MQ3       : VCC->VIN (5V), GND->GND,
               AO -> 10k -> GPIO34, and 20k from GPIO34 to GND (divider)
   IR        : VCC->3V3, GND->GND, OUT->GPIO27
   Vibration : purple(+)->3V3, black->GND, red(S)->GPIO26
   Servo     : brown->GND, red->VIN (5V), orange->GPIO18
   LCD       : GND->GND, VCC->VIN (5V), SDA->GPIO21, SCL->GPIO22
   Buzzer    : "+"->GPIO25, "-"->GND
   RGB LED   : red->220R->GPIO32, blue->220R->GPIO33, long leg->GND
   All GND pins joined together.

  Libraries: LiquidCrystal I2C (Frank de Brabander), ESP32Servo
  Note: the alcohol percentage is a RELATIVE level (0-100), not true BAC.
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>

// ---------- Pins ----------
#define MQ3_PIN     34
#define IR_PIN      27
#define VIB_PIN     26
#define BUZZER_PIN  25
#define RED_PIN     32
#define BLUE_PIN    33
#define SERVO_PIN   18

// ---------- Options ----------
#define LED_COMMON_ANODE        false  // true if RGB LED long leg goes to 3V3
#define STOP_MOTOR_ON_ALCOHOL   true   // servo also stops when alcohol alert is on
#define RED_LED_ON_ALCOHOL      true   // LED also turns red on alcohol alert

// ---------- MQ3 settings ----------
#define WARMUP_SECONDS     30    // use 60+ for better accuracy
#define FULL_SCALE_DELTA   1000  // rise above baseline that equals 100 %
#define ALERT_PERCENT      30    // alcohol alert starts at this %
#define RELEASE_PERCENT    20    // alcohol alert stops below this %
#define MQ3_INTERVAL_MS    100   // how often the MQ3 is read

// ---------- IR / vibration / servo settings ----------
#define IR_BEEP_MS         1000  // buzzer time when IR detects
#define IR_DEBOUNCE_MS     60    // IR signal must stay stable this long
#define VIB_BUZZ_MS        1000  // buzzer time when vibration detected
#define COOLDOWN_MS        400   // ignore vibration briefly after any buzz
#define WINDOW_MS          300   // time window for counting vibration changes
#define HITS_NEEDED        2     // signal changes needed inside the window
#define SERVO_STEP_MS      10    // servo speed (smaller = faster)
#define SERVO_STEP_DEG     5     // degrees per move (bigger = faster)

LiquidCrystal_I2C *lcd;
Servo myServo;

// MQ3
int baseline = 0;
float smoothDelta = 0;
int percent = 0;
int rawMQ = 0;
int peakDelta = 0;
bool alcoholAlert = false;
unsigned long lastMQ = 0;

// servo
int angle = 0;
int stepDeg = SERVO_STEP_DEG;
unsigned long lastServoMove = 0;

// IR
bool irDetected = false;
bool lastIr = false;
bool irCandidate = false;
unsigned long irChangeTime = 0;

// buzzer / vibration
unsigned long buzzerUntil = 0;
unsigned long vibAlertUntil = 0;
unsigned long lastBuzzOnTime = 0;
int lastVib;
int changes = 0;
unsigned long windowStart = 0;

// misc
unsigned long lastPrint = 0;
char lastL1[17] = "";
char lastL2[17] = "";

// ---------- LED ----------
void ledWrite(int pin, bool on) {
  digitalWrite(pin, LED_COMMON_ANODE ? !on : on);
}
void ledRed()  { ledWrite(RED_PIN, true);  ledWrite(BLUE_PIN, false); }
void ledBlue() { ledWrite(RED_PIN, false); ledWrite(BLUE_PIN, true);  }

// ---------- LCD (redraws only when text changes) ----------
void lcdShow(const char* l1, const char* l2) {
  char b1[17], b2[17];
  snprintf(b1, sizeof(b1), "%-16s", l1);
  snprintf(b2, sizeof(b2), "%-16s", l2);
  if (strcmp(b1, lastL1) != 0) {
    lcd->setCursor(0, 0);
    lcd->print(b1);
    strcpy(lastL1, b1);
  }
  if (strcmp(b2, lastL2) != 0) {
    lcd->setCursor(0, 1);
    lcd->print(b2);
    strcpy(lastL2, b2);
  }
}

// ---------- MQ3 (fast read, no delays so servo/IR stay responsive) ----------
int readMQ() {
  long sum = 0;
  for (int i = 0; i < 16; i++) sum += analogRead(MQ3_PIN);
  return sum / 16;
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);

  pinMode(IR_PIN, INPUT);
  pinMode(VIB_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);
  pinMode(BLUE_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  ledBlue();

  analogReadResolution(12);
  analogSetPinAttenuation(MQ3_PIN, ADC_11db);

  Wire.begin(21, 22);

  // Find LCD address automatically
  byte address = 0;
  for (byte a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      address = a;
      break;
    }
  }
  if (address == 0) {
    Serial.println("No I2C device found! Check LCD wiring.");
    while (true) delay(1000);
  }

  lcd = new LiquidCrystal_I2C(address, 16, 2);
  lcd->init();
  lcd->backlight();
  lcd->clear();

  // MQ3 warm-up countdown
  for (int s = WARMUP_SECONDS; s > 0; s--) {
    char l2[17];
    snprintf(l2, sizeof(l2), "Wait: %d s", s);
    lcdShow("MQ3 warming up", l2);
    delay(1000);
  }

  // Calibrate baseline in clean air
  lcdShow("Calibrating...", "Keep air clean");
  long sum = 0;
  for (int i = 0; i < 50; i++) {
    sum += readMQ();
    delay(20);
  }
  baseline = sum / 50;
  Serial.print("Baseline: ");
  Serial.println(baseline);

  // Short beep = ready
  digitalWrite(BUZZER_PIN, HIGH);
  delay(150);
  digitalWrite(BUZZER_PIN, LOW);

  lcdShow("System Ready", "Starting...");
  delay(1200);

  myServo.setPeriodHertz(50);
  myServo.attach(SERVO_PIN, 500, 2400);
  myServo.write(angle);

  lastVib = digitalRead(VIB_PIN);
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // ===== MQ3: alcohol percentage =====
  if (now - lastMQ >= MQ3_INTERVAL_MS) {
    lastMQ = now;
    rawMQ = readMQ();
    int delta = rawMQ - baseline;
    if (delta < 0) delta = 0;
    if (delta > peakDelta) peakDelta = delta;

    smoothDelta = 0.7 * smoothDelta + 0.3 * delta;

    percent = (int)(smoothDelta * 100.0 / FULL_SCALE_DELTA);
    if (percent > 100) percent = 100;
    if (percent < 0)   percent = 0;

    if (!alcoholAlert && percent >= ALERT_PERCENT) {
      alcoholAlert = true;
      Serial.println("ALCOHOL ALERT ON");
    } else if (alcoholAlert && percent < RELEASE_PERCENT) {
      alcoholAlert = false;
      Serial.println("Alcohol alert off");
    }
  }

  // ===== IR sensor (LOW = something detected), debounced =====
  bool irRaw = (digitalRead(IR_PIN) == LOW);
  if (irRaw != irCandidate) {
    irCandidate = irRaw;
    irChangeTime = now;
  }
  if (now - irChangeTime >= IR_DEBOUNCE_MS) {
    irDetected = irCandidate;
  }

  if (irDetected && !lastIr) {
    buzzerUntil = now + IR_BEEP_MS;   // beep 1 second on new detection
    Serial.println("IR detected: servo stopped, buzzer 1s");
  }
  if (!irDetected && lastIr) {
    Serial.println("IR clear");
  }
  lastIr = irDetected;

  // ===== LED =====
  if (irDetected || (RED_LED_ON_ALCOHOL && alcoholAlert)) ledRed();
  else                                                    ledBlue();

  // ===== Servo: keeps rotating unless IR (or alcohol) stops it =====
  bool motorRunning = !irDetected && !(STOP_MOTOR_ON_ALCOHOL && alcoholAlert);
  if (motorRunning && now - lastServoMove >= SERVO_STEP_MS) {
    lastServoMove = now;
    angle += stepDeg;
    if (angle >= 180) { angle = 180; stepDeg = -SERVO_STEP_DEG; }
    if (angle <= 0)   { angle = 0;   stepDeg =  SERVO_STEP_DEG; }
    myServo.write(angle);
  }

  // ===== Vibration sensor =====
  int v = digitalRead(VIB_PIN);
  bool buzzerOn = (now < buzzerUntil) || alcoholAlert;
  if (buzzerOn) lastBuzzOnTime = now;

  // Ignore the sensor while the buzzer is on and briefly after,
  // because the buzzer itself shakes the board.
  if (now - lastBuzzOnTime < COOLDOWN_MS) {
    lastVib = v;
    changes = 0;
  } else if (v != lastVib) {
    lastVib = v;
    if (changes == 0 || now - windowStart > WINDOW_MS) {
      changes = 1;
      windowStart = now;
    } else {
      changes++;
    }

    if (changes >= HITS_NEEDED) {
      changes = 0;
      buzzerUntil = now + VIB_BUZZ_MS;
      vibAlertUntil = now + VIB_BUZZ_MS;
      Serial.println("Vibration detected: buzzer ON");
    }
  }

  // ===== Buzzer =====
  buzzerOn = (now < buzzerUntil) || alcoholAlert;
  digitalWrite(BUZZER_PIN, buzzerOn ? HIGH : LOW);

  // ===== LCD =====
  bool vibAlert = (now < vibAlertUntil);
  char l1[17], l2[17];
  snprintf(l1, sizeof(l1), "Alcohol:%3d%% %s", percent, alcoholAlert ? "!!" : "OK");
  snprintf(l2, sizeof(l2), "IR:%c M:%s V:%s",
           irDetected ? 'Y' : 'N',
           motorRunning ? "RUN" : "OFF",
           vibAlert ? "HIT" : "OK");
  lcdShow(l1, l2);

  // ===== Serial debug (115200 baud) =====
  if (now - lastPrint > 500) {
    lastPrint = now;
    Serial.print("MQ3 raw: ");      Serial.print(rawMQ);
    Serial.print("  base: ");       Serial.print(baseline);
    Serial.print("  peak rise: ");  Serial.print(peakDelta);
    Serial.print("  alcohol: ");    Serial.print(percent);
    Serial.print("%  IR: ");        Serial.print(irDetected ? "YES" : "no");
    Serial.print("  vib raw: ");    Serial.println(v);
  }
}