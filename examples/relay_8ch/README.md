# Relay 8 channels — ESP32 / ESP32-S2 Mini

ตัวอย่างนี้ควบคุม relay 8 ช่องผ่าน CynoIOT event `relay1` ถึง `relay8` โดยรับค่า `0/1` หรือ `off/on` และส่งสถานะ logical ON/OFF กลับไปที่ server ทุก 5 วินาที

## GPIO ที่ใช้

| Relay | WEMOS/LOLIN ESP32-S2 Mini | ESP32 ทั่วไป |
|---|---|---|
| 1 | GPIO3 | GPIO4 |
| 2 | GPIO6 | GPIO5 |
| 3 | GPIO8 | GPIO13 |
| 4 | GPIO10 | GPIO14 |
| 5 | GPIO13 | GPIO16 |
| 6 | GPIO14 | GPIO17 |
| 7 | GPIO17 | GPIO18 |
| 8 | GPIO21 | GPIO19 |

สำหรับ S2 Mini เลือกเฉพาะขาที่ datasheet ระบุ `At Reset = blank` (ไม่มี IE/WPU/WPD) จึงเป็น high-impedance ตอน boot GPIO1/2 ไม่ใช้เพราะ At Reset = IE GPIO13/14 เป็น ADC2 และ GPIO17 เป็น DAC1 แต่ใช้เป็น digital output ได้

## Active high / active low

ใน `.ino` ตั้ง flag:

```cpp
#define RELAY_ACTIVE_LOW false  // default: active high, ON = HIGH
// #define RELAY_ACTIVE_LOW true   // active low, ON = LOW
```

สถานะ `ON/OFF` ที่ส่งไป CynoIOT เป็น logical state ไม่ขึ้นกับ active high/low

## สถานะตอน boot: high-impedance

เป้าหมายของ example คือให้ขาเป็น **high-impedance ตอน boot ไม่ใช่ LOW**:

- S2 Mini pin list ใช้เฉพาะขาที่ datasheet ระบุ `At Reset = blank` (ไม่มี IE/WPU/WPD)
- GPIO1/2 ไม่ใช้เพราะ At Reset = IE
- GPIO18 มี R4 10k pull-up ไป 3V3 และ GPIO0 มี internal pull-up จึงหลีกเลี่ยง
- GPIO26–32 และ GPIO43/44 มี pull-up แต่ไม่ได้ breakout บน S2 Mini; GPIO39 อาจมี pull-up ถ้า JTAG eFuse เปิด

ขาจะคงเป็น `INPUT` จนกว่าจะได้รับ event แรกแล้วจึงเปิด output driver

หมายเหตุ: high-impedance หมายถึง output driver ปิดและไม่มี internal pull ถ้า relay module มี pull-up/pull-down ที่ขา IN เอง ระดับที่วัดได้จะขึ้นกับ relay module ด้วย

## การคอมไพล์

```text
arduino-cli compile --fqbn esp32:esp32:lolin_s2_mini --library "path/to/CynoIOT" --library "path/to/MQTT" examples/relay_8ch/relay_8ch.ino
arduino-cli compile --fqbn esp32:esp32:esp32 --library "path/to/CynoIOT" --library "path/to/MQTT" examples/relay_8ch/relay_8ch.ino
```

ถ้า Arduino CLI detect library อัตโนมัติอยู่แล้ว สามารถตัด `--library` ออกได้

เปลี่ยน `ssid`, `pass` และ `email` ก่อนอัปโหลด
