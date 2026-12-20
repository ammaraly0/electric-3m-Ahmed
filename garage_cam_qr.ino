/*
  ESP32-CAM — قارئ QR للجراج الذكي (نسخة محسّنة)
  البورد: AI Thinker ESP32-CAM

  المكتبات:
    - esp32 by Espressif (Boards Manager)
    - ESP32QRCodeReader (ZIP من github.com/alvarowolfx/ESP32QRCodeReader)

  اللي اتعمل في النسخة دي:
    - FRAMESIZE_QVGA بدل VGA: ده كان سبب cam_hal: EV-VSYNC-OVF، الكاميرا
      كانت مش لاحقة تعالج الفريمات فمفيش فريم بيوصل للقراءة.
    - الواي فاي بقى بيوصل قبل ما القراءة تبدأ، بدل ما يقفلها ١٠ ثواني.
    - WiFi.setSleep(false): البوستات بقت أسرع.
    - إعادة الاتصال بقت كل ٣ ثواني بدل ما تقفل اللوب.
    - الكود ميتكررش غير لما يغيب عن الكادر، أو بعد ١٥ ثانية.
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ESP32QRCodeReader.h>

// ===== عدّل هنا بس لو غيّرت حاجة في سكتش الـ ESP32 =====
const char* ssid     = "SmartGarage";
const char* password = "garage1234";
const char* scanUrl  = "http://192.168.4.1/scan";

// ===== إعدادات =====
const unsigned long ABSENT_MS   = 1500;   // الكود يعتبر غاب بعد قد إيه
const unsigned long RESEND_MS   = 15000;  // نفس الكود يتبعت تاني بعد قد إيه
const int MAX_CODE_LEN = 12;

ESP32QRCodeReader reader(FRAMESIZE_QVGA);
struct QRCodeData qrCodeData;

String lastCode = "";
unsigned long lastSeenAt = 0;
unsigned long lastSentAt = 0;

void connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return;

  if (WiFi.getMode() != WIFI_STA) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(ssid, password);
  }

  Serial.print("بدور على شبكة ");
  Serial.println(ssid);

  for (int i = 0; i < 10 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nاتوصلت. IP الكاميرا: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nلسه مش لاقي الشبكة، هحاول تاني.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== قارئ QR شغال ===");
  Serial.printf("PSRAM free: %u\n", (unsigned)ESP.getFreePsram());

  // الواي فاي الأول عشان القراءة متبقاش واقفة وهو بيدور على الشبكة
  connectWifi();

  QRCodeReaderSetupErr err = reader.setup();
  if (err == SETUP_NO_PSRAM_ERROR) {
    Serial.println("مفيش PSRAM. البورد لازم يكون AI Thinker بـ PSRAM مفعّل.");
    while (true) delay(1000);
  }
  if (err == SETUP_CAMERA_INIT_ERROR) {
    Serial.println("Camera init failed. التغذية أو الكابل أو اختيار البورد.");
    while (true) delay(1000);
  }

  reader.setDebug(false);
  reader.begin();
  Serial.println("الكاميرا جاهزة. قرّب QR قدامها.");
}

void loop() {
  // إعادة اتصال من غير ما نوقف القراءة
  if (WiFi.status() != WL_CONNECTED) {
    static unsigned long lastTry = 0;
    if (millis() - lastTry > 3000) {
      lastTry = millis();
      connectWifi();
    }
  }

  if (!reader.receiveQrCode(&qrCodeData, 200)) {
    if (lastCode.length() && (millis() - lastSeenAt) > ABSENT_MS) {
      lastCode = "";   // الكود غاب، جاهز يتبعت تاني لما يرجع
    }
    return;
  }
  if (!qrCodeData.valid) return;

  String code((const char*)qrCodeData.payload);
  code.trim();
  if (code.length() == 0 || code.length() > MAX_CODE_LEN) return;

  lastSeenAt = millis();

  bool newSighting = (code != lastCode);
  bool resendDue   = (millis() - lastSentAt) > RESEND_MS;
  if (!newSighting && !resendDue) return;

  lastCode   = code;
  lastSentAt = millis();

  Serial.print("QR: ");
  Serial.println(code);

  if (WiFi.status() != WL_CONNECTED) {
    connectWifi();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("مفيش شبكة، الكود مش هيتبعت.");
      return;
    }
  }

  HTTPClient http;
  http.setConnectTimeout(2000);
  http.setTimeout(3000);
  http.begin(scanUrl);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  int httpCode = http.POST("code=" + code);
  if (httpCode > 0) {
    Serial.print("رد الـ ESP32: ");
    Serial.println(http.getString());
  } else {
    Serial.printf("فشل الإرسال: %d\n", httpCode);
  }
  http.end();
}
