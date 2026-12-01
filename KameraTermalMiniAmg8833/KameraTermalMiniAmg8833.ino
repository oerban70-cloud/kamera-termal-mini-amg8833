/*
  Kamera Termal Mini 8x8 dengan AMG8833 + OLED SSD1306
  ===================================================
  Cara kerja:
  Sensor inframerah AMG8833 membaca suhu 64 titik sekaligus (grid
  8x8, sudut pandang 60 derajat). ESP32 membaca ke-64 suhu itu lewat
  bus I2C, mencari suhu tertinggi dan terendah, lalu menggambar peta
  termal di OLED SSD1306 128x64: tiap kotak mewakili satu titik sensor,
  makin panas makin penuh isi kotaknya (kosong - titik - kotak-kotak -
  penuh). Kotak paling panas berkedip dan suhunya ditulis besar di
  samping peta, lengkap dengan suhu tertinggi, terendah, dan rata-rata.

  OLED hanya hitam-putih, jadi "warna panas" diganti kepadatan isi:
  level 0 = kotak kosong (dingin), level 1 = satu titik di tengah,
  level 2 = pola kotak-kotak, level 3 = kotak penuh (panas).

  Wiring (lihat schematic.png):
    AMG8833 SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
    OLED SDA    -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
    (kedua modul berbagi bus I2C yang sama: AMG8833 alamat 0x69,
     OLED alamat 0x3C — alamat berbeda, jadi tidak bentrok)
    ESP32 VIN   -> USB 5V

  Video penjelasan (60 detik): link menyusul setelah upload
  Repo: https://github.com/oerban70-cloud/kamera-termal-mini-amg8833
*/

#include <Wire.h>
#include <Adafruit_AMG88xx.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------- Konfigurasi pin I2C ----------
const uint8_t PIN_SDA = 21;  // SDA bus I2C -> AMG8833 SDA + OLED SDA
const uint8_t PIN_SCL = 22;  // SCL bus I2C -> AMG8833 SCL + OLED SCL

// ---------- Konfigurasi sensor AMG8833 ----------
const uint8_t ALAMAT_AMG8833 = 0x69;  // alamat I2C AMG8833 (modul Adafruit)
const uint8_t JUMLAH_KOLOM   = 8;     // grid sensor 8 kolom
const uint8_t JUMLAH_BARIS   = 8;     // grid sensor 8 baris
const uint8_t JUMLAH_PIKSEL  = 64;    // 8 x 8 titik suhu
const float   SUHU_MIN_C     = 20.0;  // bawah skala peta (ruangan dingin)
const float   SUHU_MAKS_C    = 40.0;  // atas skala peta (telapak tangan)
const float   AMBANG_PANAS_C = 37.0;  // di atas ini = titik panas, berkedip

// ---------- Konfigurasi OLED ----------
const uint8_t ALAMAT_OLED    = 0x3C;  // alamat I2C OLED SSD1306
const uint8_t LEBAR_OLED     = 128;   // piksel
const uint8_t TINGGI_OLED    = 64;    // piksel
const int8_t  PIN_RESET_OLED = -1;    // OLED tanpa pin reset terpisah

// ---------- Tata letak peta termal di OLED (piksel) ----------
const uint8_t UKURAN_SEL_PX   = 7;   // tiap kotak peta 7x7 piksel
const uint8_t JARAK_SEL_PX    = 1;   // celah 1 piksel antar kotak
const uint8_t POSISI_PETA_X   = 2;   // peta mulai x=2 (lebar 64 piksel)
const uint8_t POSISI_PETA_Y   = 0;   // peta mulai y=0 (tinggi 64 piksel)
const uint8_t POSISI_TEKS_X   = 72;  // angka suhu mulai x=72
const uint8_t BARIS_MAX_Y     = 8;   // baris teks "MAX"
const uint8_t BARIS_MIN_Y     = 28;  // baris teks "MIN"
const uint8_t BARIS_RATA_Y    = 48;  // baris teks "AVG"
const uint8_t TEKS_UKURAN_KECIL = 1;  // font 6x8
const uint8_t TEKS_UKURAN_BESAR = 2;  // font 12x16 untuk angka MAX

// ---------- Konfigurasi pewaktuan ----------
const uint32_t PERIODE_BACA_MS   = 100;   // baca sensor tiap 100 ms (10 Hz)
const uint32_t PERIODE_SERIAL_MS = 1000;  // kirim suhu tiap 1 detik
const uint32_t PERIODE_KEDIP_MS  = 250;   // kotak panas berkedip tiap 250 ms
const uint32_t BAUD_SERIAL       = 115200;

// ---------- State ----------
float   suhuPiksel[JUMLAH_PIKSEL];
float   suhuTertinggiC = 0.0;
float   suhuTerendahC  = 0.0;
float   suhuRataRataC  = 0.0;
uint8_t indeksTitikPanas = 0;  // indeks piksel paling panas (0-63)
uint32_t waktuBacaTerakhirMs = 0;
uint32_t waktuSerialTerakhirMs = 0;

Adafruit_AMG88xx sensorTermal;
Adafruit_SSD1306 oled(LEBAR_OLED, TINGGI_OLED, &Wire, PIN_RESET_OLED);

// Ubah suhu (derajat C) menjadi level isi kotak 0-3.
// Di bawah SUHU_MIN_C = 0 (kosong), di atas SUHU_MAKS_C = 3 (penuh).
uint8_t suhuKeLevel(float suhuC) {
  if (suhuC <= SUHU_MIN_C) {
    return 0;
  }
  if (suhuC >= SUHU_MAKS_C) {
    return 3;
  }
  const float rentangC = SUHU_MAKS_C - SUHU_MIN_C;
  return (uint8_t)((suhuC - SUHU_MIN_C) / rentangC * 4.0);
}

// Gambar satu kotak peta di (x, y) dengan level isi 0-3.
// Level 1 = satu titik di tengah, level 2 = pola kotak-kotak 2x2,
// level 3 = kotak penuh. Bingkai kotak selalu digambar.
void gambarSel(uint8_t x, uint8_t y, uint8_t level) {
  oled.drawRect(x, y, UKURAN_SEL_PX, UKURAN_SEL_PX, SSD1306_WHITE);
  if (level == 1) {
    oled.fillRect(x + 3, y + 3, 2, 2, SSD1306_WHITE);
  } else if (level == 2) {
    oled.fillRect(x + 1, y + 1, 2, 2, SSD1306_WHITE);
    oled.fillRect(x + 4, y + 4, 2, 2, SSD1306_WHITE);
    oled.fillRect(x + 4, y + 1, 1, 1, SSD1306_WHITE);
    oled.fillRect(x + 1, y + 4, 1, 1, SSD1306_WHITE);
  } else if (level >= 3) {
    oled.fillRect(x + 1, y + 1, UKURAN_SEL_PX - 2, UKURAN_SEL_PX - 2,
                  SSD1306_WHITE);
  }
}

// Baca 64 suhu dari sensor, hitung tertinggi, terendah, rata-rata,
// dan ingat indeks titik paling panas untuk efek kedip.
void bacaSuhu() {
  sensorTermal.readPixels(suhuPiksel, JUMLAH_PIKSEL);
  suhuTertinggiC = suhuPiksel[0];
  suhuTerendahC = suhuPiksel[0];
  float jumlahC = 0.0;
  indeksTitikPanas = 0;
  for (uint8_t i = 0; i < JUMLAH_PIKSEL; i++) {
    if (suhuPiksel[i] > suhuTertinggiC) {
      suhuTertinggiC = suhuPiksel[i];
      indeksTitikPanas = i;
    }
    if (suhuPiksel[i] < suhuTerendahC) {
      suhuTerendahC = suhuPiksel[i];
    }
    jumlahC += suhuPiksel[i];
  }
  suhuRataRataC = jumlahC / JUMLAH_PIKSEL;
}

// Gambar peta termal 8x8 + angka suhu di OLED.
// Kotak paling panas berkedip (hilang-timbul tiap 250 ms) bila suhunya
// melewati ambang panas, supaya langsung ketahuan.
void gambarPetaTermal() {
  oled.clearDisplay();
  const bool kedipNyala = (millis() / PERIODE_KEDIP_MS) % 2 == 0;
  for (uint8_t baris = 0; baris < JUMLAH_BARIS; baris++) {
    for (uint8_t kolom = 0; kolom < JUMLAH_KOLOM; kolom++) {
      const uint8_t i = baris * JUMLAH_KOLOM + kolom;
      const uint8_t x = POSISI_PETA_X + kolom * (UKURAN_SEL_PX + JARAK_SEL_PX);
      const uint8_t y = POSISI_PETA_Y + baris * (UKURAN_SEL_PX + JARAK_SEL_PX);
      if (i == indeksTitikPanas && suhuTertinggiC >= AMBANG_PANAS_C &&
          !kedipNyala) {
        // fase kedip mati: kotak panas disembunyikan sesaat
        continue;
      }
      gambarSel(x, y, suhuKeLevel(suhuPiksel[i]));
    }
  }
  // Angka suhu di kanan peta: MAX besar, MIN dan AVG kecil.
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(TEKS_UKURAN_KECIL);
  oled.setCursor(POSISI_TEKS_X, BARIS_MAX_Y - 7);
  oled.print("MAX");
  oled.setTextSize(TEKS_UKURAN_BESAR);
  oled.setCursor(POSISI_TEKS_X, BARIS_MAX_Y);
  oled.print(suhuTertinggiC, 1);
  oled.setTextSize(TEKS_UKURAN_KECIL);
  oled.setCursor(POSISI_TEKS_X, BARIS_MIN_Y);
  oled.print("MIN ");
  oled.print(suhuTerendahC, 1);
  oled.setCursor(POSISI_TEKS_X, BARIS_RATA_Y);
  oled.print("AVG ");
  oled.print(suhuRataRataC, 1);
  oled.display();
}

void setup() {
  Serial.begin(BAUD_SERIAL);
  Wire.begin(PIN_SDA, PIN_SCL);

  if (!sensorTermal.begin(ALAMAT_AMG8833, &Wire)) {
    Serial.println("AMG8833 tidak ketemu! Cek wiring I2C (SDA 21, SCL 22).");
    while (true) {
      delay(1000);
    }
  }
  if (!oled.begin(SSD1306_SWITCHCAPVCC, ALAMAT_OLED)) {
    Serial.println("OLED SSD1306 tidak ketemu! Cek wiring I2C (alamat 0x3C).");
    while (true) {
      delay(1000);
    }
  }
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(TEKS_UKURAN_BESAR);
  oled.setCursor(10, 24);
  oled.print("TERMAL 8x8");
  oled.display();
  delay(1000);
  Serial.println("Kamera termal mini siap. Arahkan ke telapak tangan.");
}

void loop() {
  const uint32_t sekarangMs = millis();
  if (sekarangMs - waktuBacaTerakhirMs >= PERIODE_BACA_MS) {
    waktuBacaTerakhirMs = sekarangMs;
    bacaSuhu();
    gambarPetaTermal();
  }
  if (sekarangMs - waktuSerialTerakhirMs >= PERIODE_SERIAL_MS) {
    waktuSerialTerakhirMs = sekarangMs;
    Serial.print("MAX ");
    Serial.print(suhuTertinggiC, 1);
    Serial.print(" C  MIN ");
    Serial.print(suhuTerendahC, 1);
    Serial.print(" C  AVG ");
    Serial.print(suhuRataRataC, 1);
    Serial.println(" C");
  }
}
