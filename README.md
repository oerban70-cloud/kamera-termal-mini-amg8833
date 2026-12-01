# Kamera Termal Mini 8x8 — ESP32 + AMG8833 + OLED SSD1306

Tanganmu hangat, tapi di mana titik paling panasnya? Kamera mungil ini
melihat panas, bukan cahaya: sensor inframerah AMG8833 membaca 64 titik
suhu sekaligus (grid 8x8), lalu ESP32 menggambarnya sebagai peta termal
di layar OLED mungil — lengkap dengan angka suhu tertinggi, terendah,
dan rata-rata. Arahkan ke telapak tangan, cangkir kopi, atau kabel yang
kepanasan, dan polanya langsung kelihatan.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/z_ZG67lTI2A

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, membaca sensor + menggambar peta |
| AMG8833 (modul Adafruit) | Sensor termal inframerah 8x8, I2C 0x69 |
| OLED SSD1306 128x64 I2C (0x3C) | Layar peta termal |
| Adaptor USB 5V 2A | Catu ESP32 via VIN |

## Wiring

| Dari | Ke |
|---|---|
| AMG8833 SDA | ESP32 GPIO21 |
| AMG8833 SCL | ESP32 GPIO22 |
| AMG8833 VCC | ESP32 3V3 |
| AMG8833 GND | GND |
| OLED SDA | ESP32 GPIO21 (bus I2C yang sama) |
| OLED SCL | ESP32 GPIO22 (bus I2C yang sama) |
| OLED VCC | ESP32 3V3 |
| OLED GND | GND |
| Adaptor 5V | ESP32 VIN 5V |
| Adaptor GND | GND |

Kedua modul berbagi bus I2C yang sama — alamatnya berbeda (AMG8833
0x69, OLED 0x3C), jadi tidak bentrok. Kalau modul AMG8833-mu beralamat
0x68 (ada varian yang begitu), ubah `ALAMAT_AMG8833` di sketch.

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

AMG8833 adalah sensor inframerah 8x8: tiap "piksel"-nya mengukur suhu
permukaan benda di depannya, tanpa disentuh, dengan sudut pandang
60 derajat. ESP32 membaca ke-64 suhu itu lewat I2C tiap 100 ms
(10 kali per detik), lalu mencari suhu tertinggi, terendah, dan
rata-ratanya.

Karena OLED hanya hitam-putih, "warna panas" diganti kepadatan isi
kotak: makin panas suatu titik, makin penuh kotaknya — kosong (dingin),
satu titik di tengah, pola kotak-kotak, sampai penuh (panas). Skala
peta 20–40 °C, jadi suhu ruangan terlihat kosong dan telapak tangan
(sekitar 33–36 °C) terlihat hampir penuh. Kotak paling panas berkedip
tiap 250 ms kalau suhunya melewati 37 °C, dan angka tertingginya
ditulis besar di samping peta. Serial Monitor juga mencetak MAX / MIN /
AVG tiap 1 detik.

## Konfigurasi

Semua angka penting ada di bagian atas sketch sebagai konstanta
bernama — tidak ada magic number di tengah kode:

- `ALAMAT_AMG8833 = 0x69` — alamat I2C sensor termal
- `ALAMAT_OLED = 0x3C` — alamat I2C OLED SSD1306
- `SUHU_MIN_C = 20.0` — bawah skala peta termal
- `SUHU_MAKS_C = 40.0` — atas skala peta termal
- `AMBANG_PANAS_C = 37.0` — di atas ini kotak paling panas berkedip
- `PERIODE_BACA_MS = 100` — baca sensor tiap 100 ms

Mau mengintip benda yang lebih panas (misalnya ujung solder)? Naikkan
`SUHU_MAKS_C` ke 80 — tapi ingat, AMG8833 hanya mengukur sampai
80 °C, dan di atas itu bacaannya tidak akurat lagi.

## Hasil compile terverifikasi

- Board: ESP32 DevKit (`esp32:esp32:esp32`), core 4.0.0
- Sketch: 330.001 byte (25%) dari program storage 1.310.720 byte
- RAM: 25.080 byte (7%) dari 327.680 byte
- Library: Adafruit AMG88xx 1.3.2, Adafruit SSD1306 2.5.18,
  Adafruit GFX 2.0.0, Adafruit BusIO 1.17.4,
  Adafruit Unified Sensor 1.1.15 (lihat folder `libraries/`)

## Batas alat ini

Ini kamera termal mini untuk benda dekat (tangan, minuman, kabel) —
bukan kamera termal beneran. Resolusinya cuma 8x8 piksel, jadi bentuk
benda tidak tajam, hanya pola panasnya. Dan sensor ini mengukur suhu
permukaan saja: benda mengkilap (logam, kaca) memantulkan inframerah
dari sekitarnya, jadi bacaannya bisa meleset.
