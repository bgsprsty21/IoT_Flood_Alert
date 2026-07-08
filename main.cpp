#include <Arduino.h>
#include <ESP32Servo.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>

// ==========================================
// TAMBAHAN BARU: Variabel Lokasi Evakuasi Pejagoan
// ==========================================
const char* LINK_EVAKUASI = "https://maps.app.goo.gl/EA6KeU1E3yTkU7Am7";
const float LAT_EVAKUASI = -7.669651;
const float LON_EVAKUASI = 109.662125;

// ==========================================
// KREDENSIAL WI-FI & TELEGRAM
// ==========================================
const char* ssid = "OPPO A38";         // Ganti dengan nama Wi-Fi rumah/hotspot kamu
const char* password = "12345678";             // Ganti dengan password Wi-Fi kamu
#define BOTtoken "8796276967:AAFxtWhWhZSaz540xsf6DQ-qc9-NlbNsRqo"                  // Token HTTP API dari @BotFather
const String CHAT_ID = "7933706715";           // ID Telegram kamu

WiFiClientSecure client;
UniversalTelegramBot bot(BOTtoken, client);


// ==========================================
// DEFINISI PIN FISIK (TABEL RESMI BAB 3.3)
// ==========================================
const int trigPin = 5;
const int echoPin = 18;
const int rainPin = 19;
const int ledHijau = 25;
const int ledKuning = 26;
const int ledMerah = 27;
const int buzzer = 14;
const int servoPin = 13;


// Variabel Operasional
long durasi;
float jarak;
bool hujan;
Servo barrier;


String statusTerakhir = "";


// Variabel Pengendali Waktu (Non-Blocking / Millis)
unsigned long waktuTerakhirBaca = 0;
const unsigned long intervalBaca = 500;  // Interval baca sensor (500ms)


unsigned long waktuTerakhirBlink = 0;
const unsigned long intervalBlink = 150; // Kecepatan kedip LED & Buzzer saat bahaya (150ms)
bool keadaanBlink = LOW;

// ==========================================================================
// SELEKSI TAMBAHAN BARU: Variabel Timer untuk Notifikasi Berulang 3 Detik
// ==========================================================================
unsigned long waktuTerakhirNotif3Detik = 0;
const unsigned long intervalNotif3Detik = 3000; // Timer 3000ms (3 detik)


// Fungsi internal untuk membaca pantulan sensor ultrasonik
float bacaJarak() {
    digitalWrite(trigPin, LOW);
    delayMicroseconds(2);
    digitalWrite(trigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(trigPin, LOW);
   
    durasi = pulseIn(echoPin, HIGH);
    return durasi * 0.034 / 2;
}


// Fungsi untuk menghubungkan ke Wi-Fi
void setupWiFi() {
    Serial.print("Menghubungkan ke Wi-Fi: ");
    Serial.println(ssid);
    WiFi.begin(ssid, password);
   
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("");
    Serial.println("Wi-Fi Terhubung!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
}


// Fungsi untuk mengirim notifikasi ke Telegram (Diperbarui untuk menyertakan link evakuasi)
void kirimNotifikasiTelegram(String status, float jrk, bool hjn) {
    String pesan = "⚠️ *NOTIFIKASI SISTEM BANJIR* ⚠️\n\n";
    pesan += "Status Sistem: *" + status + "*\n";
    pesan += "Ketinggian Air: " + String(jrk) + " cm\n";
    pesan += "Kondisi Cuaca: " + String(hjn ? "☔ HUJAN" : "☀️ KERING") + "\n\n";
   
    if (status == "AMAN") {
        pesan += "✅ Kondisi lingkungan terpantau aman.";
    } else if (status == "SIAGA") {
        pesan += "🟡 *STATUS SIAGA!* Siapkan barang berharga. Titik pengungsian Pejagoan telah dibuka:\n";
        pesan += "📍 [Lokasi Evakuasi Pejagoan](" + String(LINK_EVAKUASI) + ")";
    } else if (status == "WASPADA") {
        pesan += "🟠 *PERINGATAN WASPADA!* Pintu air dibuka 45 derajat. Harap pantau jalur evakuasi mandiri Anda:\n";
        pesan += "📍 [Lokasi Evakuasi Pejagoan](" + String(LINK_EVAKUASI) + ")";
    } else if (status == "BAHAYA") {
        pesan += "🚨 *DARURAT! SEGERA EVAKUASI!* Pintu air dibuka PENUH, alarm aktif! Segera mengungsi ke lokasi aman:\n";
        pesan += "📍 [Lokasi Evakuasi Pejagoan](" + String(LINK_EVAKUASI) + ")";
    }

    if (bot.sendMessage(CHAT_ID, pesan, "Markdown")) {
        Serial.println("Notifikasi Telegram berhasil dikirim!");
    } else {
        Serial.println("Gagal mengirim notifikasi Telegram.");
    }
}


void setup() {
    Serial.begin(115200);
   
    // Inisialisasi Mode Pin Perangkat Keras
    pinMode(trigPin, OUTPUT);
    pinMode(echoPin, INPUT);
    pinMode(rainPin, INPUT);
    pinMode(ledHijau, OUTPUT);
    pinMode(ledKuning, OUTPUT);
    pinMode(ledMerah, OUTPUT);
    pinMode(buzzer, OUTPUT);
   
    // Konfigurasi Awal Lengan Motor Servo Pintu Air
    barrier.attach(servoPin);
    barrier.write(0);
   
    // Hubungkan internet & siapkan sertifikat keamanan Telegram
    setupWiFi();
    client.setInsecure(); // Mengabaikan validasi SSL untuk memudahkan koneksi
   
    // Kirim pesan startup ke Telegram
    bot.sendMessage(CHAT_ID, "🤖 *Sistem Monitoring Banjir Telah Aktif!*", "Markdown");
}


void loop() {
    // Pastikan Wi-Fi tetap terhubung
    if (WiFi.status() != WL_CONNECTED) {
        setupWiFi();
    }

    unsigned long waktuSekarang = millis();
    static String statusSekarang = "AMAN";


    // ==========================================
    // BLOK 1: PEMBACAAN SENSOR & KLASIFIKASI (Tiap 500ms)
    // ==========================================
    if (waktuSekarang - waktuTerakhirBaca >= intervalBaca) {
        waktuTerakhirBaca = waktuSekarang;

        jarak = bacaJarak();
        hujan = (digitalRead(rainPin) == LOW);
       
        // Matriks Klasifikasi Status Risiko Banjir
        if (jarak <= 5) {
            statusSekarang = "BAHAYA";
        } else if (jarak > 5 && jarak <= 10) {
            statusSekarang = "WASPADA";
        } else if ((jarak > 10 && jarak <= 15) || (jarak > 15 && hujan)) {
            statusSekarang = "SIAGA";
        } else {
            statusSekarang = "AMAN";
        }
       
        // Tampilkan data di Serial Monitor
        Serial.print("Jarak Air: ");
        Serial.print(jarak);
        Serial.print(" cm | Status Hujan: ");
        Serial.print(hujan ? "HUJAN" : "KERING");
        Serial.print(" | Status Sistem: ");
        Serial.println(statusSekarang);
       
        // Kirim Telegram jika ada perubahan status
        if (statusSekarang != statusTerakhir) {
            kirimNotifikasiTelegram(statusSekarang, jarak, hujan);
            statusTerakhir = statusSekarang;
            waktuTerakhirNotif3Detik = waktuSekarang; // Sinkronisasi ulang timer darurat saat status berubah
        }
    }


    // ==========================================
    // BLOK 2: KONTROL OUTPUT AKTUATOR
    // ==========================================
    if (statusSekarang == "AMAN") {
        digitalWrite(ledHijau, HIGH);
        digitalWrite(ledKuning, LOW);
        digitalWrite(ledMerah, LOW);
        digitalWrite(buzzer, LOW);
        barrier.write(0);
    }
    else if (statusSekarang == "SIAGA") {
        digitalWrite(ledHijau, LOW);
        digitalWrite(ledKuning, HIGH);
        digitalWrite(ledMerah, LOW);
        digitalWrite(buzzer, LOW);
        barrier.write(0);
    }
    else if (statusSekarang == "WASPADA") {
        digitalWrite(ledHijau, LOW);
        digitalWrite(ledKuning, HIGH);
        digitalWrite(ledMerah, HIGH);
        digitalWrite(buzzer, LOW);
        barrier.write(45);
    }
    else if (statusSekarang == "BAHAYA") {
        digitalWrite(ledHijau, LOW);
        digitalWrite(ledKuning, LOW);
        barrier.write(90); // Buka pintu air penuh 90 derajat

        // Mekanisme kedip LED & bunyi alarm putus-putus tanpa delay taktil
        if (waktuSekarang - waktuTerakhirBlink >= intervalBlink) {
            waktuTerakhirBlink = waktuSekarang;
            keadaanBlink = !keadaanBlink; // Tukar status HIGH / LOW
           
            digitalWrite(ledMerah, keadaanBlink);
            digitalWrite(buzzer, keadaanBlink);
        }
    }

    // ==========================================================================
    // SELEKSI TAMBAHAN BARU: Mengirim Notifikasi Telegram Berkala Setiap 3 Detik
    // saat LED Indikator Peringatan Aktif (Status SIAGA, WASPADA, atau BAHAYA)
    // ==========================================================================
    if (statusSekarang != "AMAN") { 
        if (waktuSekarang - waktuTerakhirNotif3Detik >= intervalNotif3Detik) {
            waktuTerakhirNotif3Detik = waktuSekarang;
            Serial.println("[REMINDER] Mengirim ulang update status darurat via Telegram...");
            kirimNotifikasiTelegram(statusSekarang, jarak, hujan);
        }
    } else {
        waktuTerakhirNotif3Detik = waktuSekarang; // Menjaga timer tetap fresh saat kondisi normal (AMAN)
    }
}

// ==========================================
// TAMBAHAN BARU: Fungsi Pembuat Notifikasi Otomatis
// ==========================================
String dapatkanPesanEvakuasi(int statusBencana) {
  String pesan = "";
  
  if (statusBencana == 1) { // WASPADA
    pesan = "[PERINGATAN WASPADA] Air mulai meningkat. Harap pantau jalur evakuasi mandiri Anda: " + String(LINK_EVAKUASI);
  } 
  else if (statusBencana == 2) { // SIAGA
    pesan = "[STATUS SIAGA] Siapkan barang berharga. Titik pengungsian Pejagoan telah dibuka: " + String(LINK_EVAKUASI);
  } 
  else if (statusBencana == 3) { // BAHAYA / EVAKUASI
    pesan = "[DARURAT! SEGERA EVAKUASI] Air mencapai titik kritis. Segera mengungsi ke lokasi aman: " + String(LINK_EVAKUASI);
  }
  
  return pesan;
}
