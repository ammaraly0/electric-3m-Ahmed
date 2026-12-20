/*
  ESP32 — عقل الجراج الذكي (نسخة QR، ٥ أماكن، من غير لابتوب)

  اللي بيعمله:
    1) بيعمل شبكة واي فاي بنفسه (Access Point) اسمها SmartGarage
    2) عليه سيرفر صغير بيستقبل كود الـ QR من الكاميرا على /scan
    3) بيحسب الدخول والخروج والمدة بنفسه في الذاكرة
    4) بيحرك السيرفو (البوابة)، والليدات، والبيبر
    5) بيعرض على الشاشة: عدد العربيات، الأماكن الفاضية، وآخر حركة

  المكتبات المطلوبة:
    Adafruit GFX Library + Adafruit SSD1306 + ESP32Servo
    (WebServer و WiFi جايين مع esp32 core)

  ملاحظة: شاشة OLED بترسم إنجليزي بس، فكل اللي عليها إنجليزي.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>

// ===== الشبكة اللي الـ ESP32 بيعملها =====
const char* apSsid = "SmartGarage";
const char* apPass = "garage1234";        // 8 حروف على الأقل

// ===== عدد الأماكن =====
const int SPOTS = 5;

// ===== الأرجل =====
#define SERVO_PIN 18
#define LED_GREEN 25
#define LED_RED   26
#define BUZZER    27
#define I2C_SDA   21
#define I2C_SCL   22

// ===== إعدادات الحركة =====
const int SERVO_CLOSED = 0;
const int SERVO_OPEN   = 90;
const unsigned long GATE_OPEN_MS  = 2500;    // البوابة تفضل مفتوحة قد إيه
const unsigned long SAME_CODE_MS  = 15000;   // نفس الكود يتجاهل 15 ثانية
const unsigned long MIN_STAY_MS   = 30000;   // ممنوع خروج قبل 30 ثانية من الدخول
const int MAX_CODE_LEN = 12;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Servo gate;
WebServer server(80);

struct Slot {
  bool used;
  String plate;
  unsigned long entryMs;
};
Slot slots[SPOTS];

struct Seen {
  String code;
  unsigned long at;
};
Seen seen[8];

bool gateOpen = false;
unsigned long gateOpenedAt = 0;
String lastMsg = "READY";

int freeCount() {
  int n = 0;
  for (int i = 0; i < SPOTS; i++) if (!slots[i].used) n++;
  return n;
}

int findSlot(const String& code) {
  for (int i = 0; i < SPOTS; i++)
    if (slots[i].used && slots[i].plate == code) return i;
  return -1;
}

// بيمنع إن نفس العربية تتقرا مرتين ورا بعض وتتسجل خروج غلط
bool isDuplicate(const String& code) {
  unsigned long now = millis();
  for (int i = 0; i < 8; i++) {
    if (seen[i].code == code) {
      if (now - seen[i].at < SAME_CODE_MS) return true;
      seen[i].at = now;
      return false;
    }
  }
  for (int i = 0; i < 8; i++) {
    if (seen[i].code.length() == 0) {
      seen[i].code = code;
      seen[i].at = now;
      return false;
    }
  }
  seen[0].code = code;
  seen[0].at = now;
  return false;
}

void openGate() {
  gate.write(SERVO_OPEN);
  gateOpen = true;
  gateOpenedAt = millis();
}

void beep(int times, int ms) {
  for (int i = 0; i < times; i++) {
    digitalWrite(BUZZER, HIGH);
    delay(ms);
    digitalWrite(BUZZER, LOW);
    delay(80);
  }
}

void draw() {
  int used = SPOTS - freeCount();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("GARAGE  ");
  display.print(used);
  display.print("/");
  display.println(SPOTS);
  display.setCursor(0, 12);
  display.print("Free: ");
  display.println(freeCount());
  display.drawFastHLine(0, 24, 128, SSD1306_WHITE);
  display.setCursor(0, 28);
  display.println(lastMsg);
  int y = 40;
  for (int i = 0; i < SPOTS && y < 62; i++) {
    if (!slots[i].used) continue;
    unsigned long mins = (millis() - slots[i].entryMs) / 60000UL;
    display.setCursor(0, y);
    display.print(slots[i].plate);
    display.print("  ");
    display.print(mins);
    display.println("m");
    y += 10;
  }
  display.display();
}

String processCode(const String& raw) {
  String code = raw;
  code.trim();
  if (code.length() == 0 || code.length() > MAX_CODE_LEN) return "BAD";
  if (isDuplicate(code)) return "DUP";

  unsigned long now = millis();
  int idx = findSlot(code);

  if (idx >= 0) {                       // العربية جوه => خروج
    unsigned long stay = now - slots[idx].entryMs;
    if (stay < MIN_STAY_MS) return "WAIT";
    slots[idx].used = false;
    lastMsg = "OUT " + code;
    openGate();
    beep(1, 120);
    draw();
    return "OUT " + code + " " + String(stay / 1000UL) + "s";
  }

  if (freeCount() == 0) {               // مفيش مكان
    lastMsg = "FULL";
    beep(1, 700);
    draw();
    return "FULL";
  }

  for (int i = 0; i < SPOTS; i++) {     // دخول
    if (!slots[i].used) {
      slots[i].used = true;
      slots[i].plate = code;
      slots[i].entryMs = now;
      break;
    }
  }
  lastMsg = "IN " + code;
  openGate();
  beep(1, 120);
  draw();
  return "IN " + code + " free=" + String(freeCount());
}

void handleScan() {
  String code = server.arg("code");
  if (code.length() == 0) code = server.arg("plain");
  String reply = processCode(code);
  Serial.print("SCAN ");
  Serial.println(reply);
  server.send(200, "text/plain", reply);
}

void handleStatus() {
  String out = "used=" + String(SPOTS - freeCount()) + "/" + String(SPOTS);
  out += " free=" + String(freeCount()) + "\n";
  for (int i = 0; i < SPOTS; i++) {
    if (!slots[i].used) continue;
    out += slots[i].plate + " " + String((millis() - slots[i].entryMs) / 1000UL) + "s\n";
  }
  server.send(200, "text/plain", out);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== ESP32 garage ===");

  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_RED, LOW);
  digitalWrite(BUZZER, LOW);

  gate.setPeriodHertz(50);
  gate.attach(SERVO_PIN, 500, 2400);
  gate.write(SERVO_CLOSED);

  Wire.begin(I2C_SDA, I2C_SCL);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("الشاشة مش ردت على 0x3C. جرّب 0x3D.");
  }

  for (int i = 0; i < SPOTS; i++) slots[i].used = false;
  for (int i = 0; i < 8; i++) seen[i].at = 0;

  WiFi.mode(WIFI_AP);
  WiFi.softAP(apSsid, apPass);
  Serial.print("الشبكة: ");
  Serial.print(apSsid);
  Serial.print("  IP: ");
  Serial.println(WiFi.softAPIP());

  server.on("/scan", handleScan);
  server.on("/status", handleStatus);
  server.on("/", handleStatus);
  server.begin();
  Serial.println("السيرفر شغال على المنفذ 80");

  draw();
}

void loop() {
  server.handleClient();

  if (gateOpen && (millis() - gateOpenedAt > GATE_OPEN_MS)) {
    gate.write(SERVO_CLOSED);
    gateOpen = false;
  }

  digitalWrite(LED_GREEN, freeCount() > 0 ? HIGH : LOW);
  digitalWrite(LED_RED, freeCount() == 0 ? HIGH : LOW);
}
