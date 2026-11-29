/*
 * Face Recognition Bot Berbasis ESP32 — Wokwi Simulation
 * Sistem Pencatatan Kehadiran Otomatis Berbasis Pengenalan Wajah Terintegrasi Cloud
 *
 * Gusti Muhammad Malvin Athallahsyah – 102022340306
 * Muhammad Naufal Julianto           – 102022340417
 *
 * Pemetaan simulasi (Wokwi tidak punya ESP32-CAM / kamera OV2640):
 *   ESP32-CAM          -> ESP32 DevKit (GPIO sama dengan rancangan)
 *   Sensor IR (GPIO13) -> Pushbutton ke GND (aktif LOW, sama seperti modul IR)
 *   Kamera + AI wajah  -> Potensiometer (GPIO34) memilih wajah yang "terlihat"
 *   Servo SG90 (GPIO14)-> Servo
 *   LED flash (GPIO4)  -> LED putih
 *
 * Integrasi cloud (opsional, otomatis dilewati jika kredensial belum diisi):
 *   Blynk IoT  : V0 = nama terakhir, V1 = jumlah hadir hari ini, V2 = log/status
 *   Telegram   : notifikasi nama & jam, peringatan wajah tidak dikenal
 *   G. Sheets  : rekap tanggal, jam, nama, NIM, status (via Apps Script Web App)
 */

// ===================== KONFIGURASI =====================
// Blynk: salin dari Blynk Console > Device Info (harus di atas #include Blynk)
#define BLYNK_TEMPLATE_ID   "TMPL_ISI_DISINI"
#define BLYNK_TEMPLATE_NAME "Face Recognition Bot"
#define BLYNK_AUTH_TOKEN    "ISI_AUTH_TOKEN"

const char* WIFI_SSID = "Wokwi-GUEST";   // Wi-Fi bawaan simulator Wokwi
const char* WIFI_PASS = "";

const char* TELEGRAM_BOT_TOKEN = "ISI_BOT_TOKEN";   // dari @BotFather
const char* TELEGRAM_CHAT_ID   = "ISI_CHAT_ID";     // dari @userinfobot

const char* GSHEET_URL = "ISI_URL_WEB_APP";  // https://script.google.com/macros/s/.../exec
// =======================================================

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <BlynkSimpleEsp32.h>
#include <ESP32Servo.h>
#include <time.h>

// ---------- Pin (sesuai slide "Diagram Hardware") ----------
const int PIN_IR    = 13;  // OUT sensor IR (aktif LOW)
const int PIN_SERVO = 14;  // sinyal servo (bukan GPIO12: strapping pin)
const int PIN_FLASH = 4;   // LED flash ESP32-CAM
const int PIN_FACE  = 34;  // potensiometer = simulasi kamera (ADC1, aman dengan Wi-Fi)

// ---------- Database wajah terdaftar ----------
struct Student {
  const char* name;
  const char* nim;
  bool hadir;  // sudah absen hari ini?
};

Student students[] = {
  {"Gusti Muhammad Malvin Athallahsyah", "102022340306", false},
  {"Muhammad Naufal Julianto",           "102022340417", false},
};
const int NUM_STUDENTS = sizeof(students) / sizeof(students[0]);
const int UNKNOWN = -1;

Servo gate;
int hadirCount = 0;
int lastYday = -1;
bool blynkEnabled = false;

// ===================== Util =====================
bool isConfigured(const char* s) {
  return s && strlen(s) > 0 && strncmp(s, "ISI_", 4) != 0;
}

String urlEncode(const String& s) {
  String out;
  const char* hex = "0123456789ABCDEF";
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else {
      out += '%';
      out += hex[(c >> 4) & 0xF];
      out += hex[c & 0xF];
    }
  }
  return out;
}

bool nowLocal(struct tm& t) {
  return getLocalTime(&t, 2000);
}

String fmtTime(const char* pattern) {
  struct tm t;
  if (!nowLocal(t)) return "--";
  char buf[32];
  strftime(buf, sizeof(buf), pattern, &t);
  return String(buf);
}

// Reset rekap harian saat tanggal berganti
void checkNewDay() {
  struct tm t;
  if (!nowLocal(t)) return;
  if (lastYday != -1 && t.tm_yday != lastYday) {
    hadirCount = 0;
    for (int i = 0; i < NUM_STUDENTS; i++) students[i].hadir = false;
    Serial.println("[INFO] Hari baru, rekap kehadiran di-reset.");
    if (blynkEnabled) Blynk.virtualWrite(V1, hadirCount);
  }
  lastYday = t.tm_yday;
}

// ===================== Cloud =====================
void sendTelegram(const String& text) {
  if (!isConfigured(TELEGRAM_BOT_TOKEN) || !isConfigured(TELEGRAM_CHAT_ID)) {
    Serial.println("  [Telegram] dilewati (token/chat id belum diisi)");
    return;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/sendMessage";
  http.begin(client, url);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  String body = "chat_id=" + urlEncode(TELEGRAM_CHAT_ID) + "&text=" + urlEncode(text);
  int code = http.POST(body);
  Serial.printf("  [Telegram] HTTP %d\n", code);
  http.end();
}

void sendSheets(const String& nama, const String& nim, const String& status) {
  if (!isConfigured(GSHEET_URL)) {
    Serial.println("  [Sheets] dilewati (URL Web App belum diisi)");
    return;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);  // Apps Script me-redirect
  String url = String(GSHEET_URL) +
               "?tanggal=" + urlEncode(fmtTime("%Y-%m-%d")) +
               "&jam="     + urlEncode(fmtTime("%H:%M:%S")) +
               "&nama="    + urlEncode(nama) +
               "&nim="     + urlEncode(nim) +
               "&status="  + urlEncode(status);
  http.begin(client, url);
  int code = http.GET();
  Serial.printf("  [Sheets] HTTP %d\n", code);
  http.end();
}

void sendBlynk(const String& nama, const String& log) {
  if (!blynkEnabled) {
    Serial.println("  [Blynk] dilewati (auth token belum diisi / offline)");
    return;
  }
  if (nama.length()) Blynk.virtualWrite(V0, nama);
  Blynk.virtualWrite(V1, hadirCount);
  Blynk.virtualWrite(V2, log);
  Serial.println("  [Blynk] terkirim");
}

// ===================== Aktuator =====================
void flashCapture() {
  digitalWrite(PIN_FLASH, HIGH);
  delay(250);
  digitalWrite(PIN_FLASH, LOW);
}

void blinkWarning() {
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_FLASH, HIGH); delay(120);
    digitalWrite(PIN_FLASH, LOW);  delay(120);
  }
}

void servoSuccess() {
  gate.write(90);   // lengan naik = absen berhasil
  delay(1500);
  gate.write(0);
}

// ===================== "Face recognition" =====================
// Simulasi: posisi potensiometer menentukan wajah yang ditangkap kamera.
//   kiri  1/3 -> mahasiswa #1
//   tengah    -> mahasiswa #2
//   kanan 1/3 -> wajah tidak dikenal
int recognizeFace() {
  int raw = analogRead(PIN_FACE);            // 0..4095
  int zone = map(raw, 0, 4096, 0, NUM_STUDENTS + 1);
  if (zone >= NUM_STUDENTS) return UNKNOWN;
  return zone;
}

void processAttendance() {
  Serial.println("\n[IR] Mahasiswa terdeteksi, mengambil foto...");
  flashCapture();
  Serial.println("[CAM] Memproses wajah...");
  delay(600);  // simulasi waktu inferensi

  checkNewDay();
  String jam = fmtTime("%H:%M:%S");
  String tgl = fmtTime("%d-%m-%Y");
  int id = recognizeFace();

  if (id == UNKNOWN) {
    Serial.println("[HASIL] Wajah TIDAK DIKENAL");
    blinkWarning();
    sendBlynk("", "Wajah tidak dikenal " + jam);
    sendTelegram("⚠️ PERINGATAN: wajah tidak dikenal terdeteksi\n🕒 " + tgl + " " + jam);
    sendSheets("Tidak dikenal", "-", "Ditolak");
    return;
  }

  Student& s = students[id];
  if (s.hadir) {
    Serial.printf("[HASIL] %s sudah absen hari ini\n", s.name);
    blinkWarning();
    sendBlynk("", String(s.name) + " sudah absen");
    return;
  }

  s.hadir = true;
  hadirCount++;
  Serial.printf("[HASIL] Dikenali: %s (%s) — HADIR #%d\n", s.name, s.nim, hadirCount);
  servoSuccess();
  sendBlynk(s.name, String(s.name) + " hadir " + jam);
  sendTelegram(String("✅ Absen berhasil\n👤 ") + s.name + "\n🆔 " + s.nim +
               "\n🕒 " + tgl + " " + jam +
               "\n📊 Hadir hari ini: " + hadirCount);
  sendSheets(s.name, s.nim, "Hadir");
}

// ===================== Setup & Loop =====================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_IR, INPUT_PULLUP);
  pinMode(PIN_FLASH, OUTPUT);
  analogReadResolution(12);

  gate.setPeriodHertz(50);
  gate.attach(PIN_SERVO, 500, 2400);
  gate.write(0);

  Serial.println("\n=== Face Recognition Bot (Wokwi) ===");
  Serial.print("Menghubungkan Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }
  Serial.println(" OK, IP " + WiFi.localIP().toString());

  configTime(7 * 3600, 0, "pool.ntp.org", "time.google.com");  // WIB (UTC+7)
  Serial.println("Waktu: " + fmtTime("%d-%m-%Y %H:%M:%S"));
  checkNewDay();

  if (isConfigured(BLYNK_AUTH_TOKEN)) {
    Blynk.config(BLYNK_AUTH_TOKEN);
    blynkEnabled = Blynk.connect(5000);
    Serial.println(blynkEnabled ? "Blynk: terhubung" : "Blynk: gagal terhubung");
    if (blynkEnabled) {
      Blynk.virtualWrite(V1, hadirCount);
      Blynk.virtualWrite(V2, "Alat online");
    }
  } else {
    Serial.println("Blynk: dilewati (auth token belum diisi)");
  }

  Serial.println("Siap. Tekan tombol IR untuk memindai wajah.");
  Serial.println("Putar potensiometer untuk memilih wajah: kiri=Malvin, tengah=Naufal, kanan=tidak dikenal.");
}

void loop() {
  if (blynkEnabled) Blynk.run();

  static bool prevDetected = false;
  bool detected = digitalRead(PIN_IR) == LOW;  // modul IR: LOW = ada objek

  if (detected && !prevDetected) {
    delay(30);  // debounce
    if (digitalRead(PIN_IR) == LOW) processAttendance();
  }
  prevDetected = detected;
  delay(10);
}
