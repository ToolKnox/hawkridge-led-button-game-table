# Sources for bought-part dimensions and rules

Hawkridge keeps saved copies of these pages with SHA-256 sums (fetched 2026-12-25; copies saved for earlier
Hawkridge designs are byte-identical). Only
bought parts and rules come from these; every printed part, the firmware spec and the wiring are our own. The
comparable build by others was not opened for geometry, code or text. No source file is shipped.

| Id | What we use | Source (page) | File, sha256 (first 12) |
|---|---|---|---|
| S8 | KCD11 mini rocker cut-out 9-9.1 x 13.7-14 mm (O9 copy) | https://grabcad.com/library/rocker-switch-kcd1-11-2pin-15mm-x-10-5mm-1 | kcd1-11-grabcad.html, 8db1e0630a3e |
| S10 | ISO 273 clearance M3 3.4 (medium) | https://kernelcad.com/blog/metric-clearance-holes/ | iso273-kernelcad.html, 42f10bec1159 |
| S11 | M3 heat-set insert pilot 4.0 mm | https://www.cnckitchen.com/blog/are-our-heat-set-insert-datasheets-wrong | cnckitchen-insert-holes.html, 0562c87968f9 |
| S17 | ESP32-S3-DevKitC-1 v1.1 PCB 62.74 x 25.40, header rows 1.27 in from the edges, first pin 8.00 from the USB end | https://dl.espressif.com/dl/schematics/esp_idf/DXF_ESP32-S3-DevKitC-1_V1.1_20220429.pdf ; https://dl.espressif.com/dl/schematics/PCB_ESP32-S3-DevKitC-1_V1.1_20220429.pdf | esp32-s3-devkitc-1-v1.1-dims.pdf, 9d092400db6f ; esp32-s3-devkitc-1-v1.1-pcb.pdf, 3f67160841a5 |
| S17a | DevKitC-1: RGB LED GPIO38, GPIO35-37 octal PSRAM, USB/5V-pin/3V3 power exclusive (diode feed) | https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html | esp32-s3-devkitc-1-user-guide-v1.1.html, 6f286cda1e32 |
| S17b | ESP32-S3 strapping pins 0/3/45/46, ADC1 on GPIO1-10 | https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf | esp32-s3-datasheet.pdf, 2d5a7cb7fd55 |
| S28 | ISO 4762 M3: dk 5.5, k 3.0 | https://baouch.fr/telechargements/en/socket-head-cap-screw-dimensions-chart.pdf | iso4762-baouch.pdf, 4394e118efde |
| S31 | ISO 4032 M3 nut s 5.5, m 2.4 | ISO 4032:1999 sample (O9 copy) | iso4032-1999-sample.pdf, 71a1fa370935 |
| S32 | Sanwa OBSF-30 / OBSC-30 (clear): panel hole 30 +-0.1 mm, panel thickness 3.9 mm max | https://sanwa-d.shop/shopdetail/000000000109/ ; https://sanwa-d.shop/shopdetail/000000000177/ | sanwa-obsf-30.html, 60722211de08 ; sanwa-obsc-30.html, 1063a4f7b607 |
| S33 | Seimitsu PS-14-G 30 mm snap-in drawing: hole 30, panel 1.2-3.0 mm, flange 34.5, cap 26.2, 5.2 above the panel, housing 29.8, 33.2 seat to terminals (p. 1) | https://seimitsu.co.jp/wp-content/uploads/2023/11/寸法図用_PS-14-G.pdf | seimitsu-ps-14-g.pdf, 590a35cc5e4c |
| S34 | Sanwa-type snap-in fits 2.4-4.2 mm panels (secondary) | https://pactotech.com/support/builders | pactotech-builders.html, 099aa924f5e4 |
| S35 | Sanwa OBSF-30 overall diameter 33 mm (secondary) | https://qanba.com/products/sanwa-obsf-30 | qanba-sanwa-obsf-30.html, 91ade6ace61d |
| S36 | WS2812B on round 10 mm boards, "10mm*3mm", sold in packs (listing data only, no drawing) | AliExpress US 2251832697713690 ; amazon.com B0DY88KS79 (shop search) | saved search results |
| S37 | WS2812B: VDD 3.5-5.3 V abs max, characterised at 4.5-5.5 V, VIH 0.7 VDD (3.5 V at 5 V), bit timing, 5050 package | https://cdn-shop.adafruit.com/datasheets/WS2812B.pdf (p. 1-4) | ws2812b-datasheet.pdf, 670517e400d0 |
| S38 | About 20 mA per colour, 60 mA per pixel at full white; capacitor across the supply at the strip start | https://learn.adafruit.com/adafruit-neopixel-uberguide/powering-neopixels | adafruit-neopixel-uberguide-power.html, ea8c1356e36b |
| S39 | SN74AHCT125N: VIH 2.0 V at VCC 4.5-5.5 V (3.3 V logic in, 5 V out), DIP-14 pinout | https://www.ti.com/lit/ds/symlink/sn74ahct125.pdf (p. 1, 3, 5) | sn74ahct125-ti.pdf, 70f4346e34d9 |
| S40 | TM1637: logic supply 5 V typ, VIH 0.7 VDD, two-wire protocol with ACK on the ninth clock | https://www.makerguides.com/wp-content/uploads/2019/08/TM1637-Datasheet.pdf | tm1637-datasheet.pdf, 5f0e107b0398 |
| S41 | 1N5819 VF 0.45-0.60 V at 1 A (ESP32 feed diode) | https://www.diodes.com/assets/Datasheets/1N5817-1N5819.pdf | 1n5819-diodes.pdf, 973674801eaa |
| S42 | 1N4001 (checked and rejected: a diode-dropped first pixel at about 4.3 V is outside the WS2812B characterised range, S37) | https://www.onsemi.com/pdf/datasheet/1n4001-d.pdf | 1n4001-onsemi.pdf, 9d9ecea46669 |

Assumed, not from a maker drawing (marked ASSUMED in `cad/params.py`, listed in `docs/risks.md`): button flange
thickness (2.5), housing depth (21), switch block (12 x 12), snap-clip keep-out (r 17.5), plunger travel (4.0), the
push-on terminal keep-out; the 10 mm pixel board thickness split (1.6 + 1.4); the TM1637 module (PCB 42 x 24 x 1.2,
holes 2.2 at 2.5 from the edges, display 30 x 14 x 7.2); the DC jack (11.2 mm hole, DC-099 style); the 12 mm menu
button; the 2 x 8 cm board and its holes; the KY-006 buzzer module; the capacitor size; ESP32 module/USB envelopes;
the bumper feet.
