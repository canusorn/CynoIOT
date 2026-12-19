# Device Link — รับค่าจากอุปกรณ์อื่นใน user เดียวกัน

ปกติบอร์ดแต่ละตัวส่งค่าตัวแปรหลัก (`setkeyname` + `update`) ขึ้น server ของตัวเองอย่างเดียว ด้วย **Device Link** บอร์ดหนึ่งสามารถขออ่านค่าบางตัวแปรจากอุปกรณ์อื่นใน **user (อีเมล) เดียวกัน** ได้ โดยเจ้าของอุปกรณ์ต้นทางต้องกดอนุญาติบนหน้าเว็บก่อน อุปกรณ์อื่นจึงจะไม่สามารถอ่านค่าเองได้โดยไม่ได้รับอนุญาต

- อุปกรณ์ **ต้นทาง (source)** = อุปกรณ์ที่ส่งค่า (`update()`)
- อุปกรณ์ **ผู้รับ (target)** = อุปกรณ์ที่ขออ่านค่า (`addDeviceLink()`)
- บอร์ดต้นทาง **ไม่ต้องแก้โค้ด** ทั้งสิ้น ยังส่งค่าด้วย `update()` เหมือนเดิม
- อ่านได้เฉพาะ **ตัวแปรหลัก** ของอุปกรณ์ต้นทาง (ชื่อที่ใส่ใน `setkeyname()`) และเฉพาะตัวแปรที่เจ้าของอนุญาติ

ดูตัวอย่างฉบับเต็มได้ที่ `examples/device_link_send` (ฝั่งผู้ส่ง) และ `examples/device_link_receive` (ฝั่งผู้รับ)

## การใช้งาน

```cpp
// espid ของอุปกรณ์ต้นทาง (ดูได้จาก Serial Monitor ของบอร์ดนั้น: Serial.println(iot.getClientId()))
const char SOURCE_ESPID[] = "ESP32-0_1a2b3c4d5e6f";

Cynoiot iot;

// 1) event function: ถูกเรียกเมื่อได้รับค่าใหม่จากอุปกรณ์อื่น
void onDeviceValue(String espid, String key, float value)
{
  // espid = อุปกรณ์ที่ส่งมา, key = ชื่อตัวแปร, value = ค่า
  if (key == "volt" && value < 11)
  {
    // ทำอะไรบางอย่าง
  }
}

void setup()
{
  // ... เชื่อม WiFi ...

  String keyname[] = {"battery"}; // ตัวแปรหลักของบอร์ดนี้เอง (ถ้ามี)
  iot.setkeyname(keyname, 1);
  iot.connect(email);

  // 2) ขออ่านค่า: เลือกอุปกรณ์ + ตัวแปรที่ต้องการ
  iot.addDeviceLink(SOURCE_ESPID, "volt");

  // 3) ตั้ง event function
  iot.setDeviceCallback(onDeviceValue);
}

void loop()
{
  iot.handle(); // callback ถูกเรียกจากตรงนี้

  // 4) อ่านค่าล่าสุดได้ทุกเมื่อ
  float volt = iot.readDevice(SOURCE_ESPID, "volt");
  if (!isnan(volt))
  {
    // ใช้ค่า
  }
}
```

## API

| ฟังก์ชัน | คำอธิบาย |
|---|---|
| `bool addDeviceLink(String espid, String key)` | ขออ่านตัวแปร `key` จากอุปกรณ์ `espid` |
| `bool addDeviceLink(String espid, String key[], uint8_t numKeys)` | ขออ่านหลายตัวแปรจากอุปกรณ์เดียวกัน |
| `void setDeviceCallback(DeviceCallbackFunction callback)` | ตั้ง event function `(String espid, String key, float value)` |
| `float readDevice(String espid, String key)` | ค่าล่าสุดที่ได้รับ คืน `NAN` ถ้ายังไม่เคยได้รับ (ตรวจด้วย `isnan()`) |
| `String getDeviceLinkStatus(String espid)` | `""` ยังไม่ตอบ, `"pending"` รอเจ้าของตัดสินใจ, `"approved"` อนุญาตแล้ว, `"denied"` ปฏิเสธ, คืน `""` ถ้าไม่ได้ตั้ง link นี้ |

- `addDeviceLink()` คืน `false` เมื่อ espid หรือชื่อตัวแปรไม่ถูกต้อง (ว่าง, ยาวเกิน 32 ตัวอักษร, มี `:` `,` หรือเว้นวรรค), ขอจากตัวเอง, หรือลิสต์เต็ม
- เรียก `addDeviceLink()` ก่อนหรือหลัง `connect()` ก็ได้ ถ้าเรียกซ้ำกับ espid เดิม รายการตัวแปรจะถูกแทนที่ด้วยชุดใหม่
- ชื่อตัวแปรต้องตรงกับที่อุปกรณ์ต้นทางใส่ใน `setkeyname()` ถ้าชื่อไม่ตรงจะไม่มีค่าส่งมา (ไม่มี error)

### เรื่อง `payload.volt`

ใน C++ ไม่สามารถทำ property แบบ dynamic อย่าง `payload.volt` ได้ จึงให้วิธีที่ให้ผลเทียบเท่า โดยเลือกได้ว่าจะใช้แบบ event (`callback`) หรืออ่านเองตอนต้องการ (`readDevice`):

```cpp
float volt  = iot.readDevice(SOURCE_ESPID, "volt");   // แทน payload.volt
float temp  = iot.readDevice(SOURCE_ESPID, "temp");   // แทน payload.temp
```

ถ้าต้องการให้เขียนสั้นแบบมีจุดได้ ให้สร้างตัวแปรเก็บค่าเองใน callback:

```cpp
float volt = NAN;
void onDeviceValue(String espid, String key, float value)
{
  if (key == "volt") volt = value; // จากนั้นใช้ "volt" ใน loop ได้เลย
}
```

## ขั้นตอนการขออนุญาติ

1. บอร์ดผู้รับส่งคำขอไปที่ server ทุกครั้งที่เชื่อมต่อ server สำเร็จ (และเมื่อมีการ `addDeviceLink()` หลังเชื่อมต่อ)
2. ถ้ายังไม่เคยอนุญาติ หน้าเว็บของ **อุปกรณ์ต้นทาง** จะมีคำขอในแท็บ **การอนุญาติ** ให้เจ้าของกด **อนุญาติ** หรือ **ไม่อนุญาติ**
3. เมื่ออนุญาติ ระบบจะจดจำไว้ ผู้รับจะได้รับค่าตั้งแต่รอบถัดไปที่อุปกรณ์ต้นทาง `update()` และได้รับต่อเนื่องแม้ reboot
4. เจ้าของกด **ปฏิเสธ** หรือ **ลบ** ในแท็บการอนุญาติได้ตลอดเวลา การเปลี่ยนแปลงมีผลภายใน ~30 วินาที
5. ถ้าเพิ่มตัวแปรใหม่ใน `addDeviceLink()` ของ link ที่อนุญาติแล้ว ตัวแปรใหม่จะกลายเป็นคำขอใหม่ (ตัวแปรเดิมยังส่งมาเหมือนเดิม)

เช็กสถานะจากโค้ดได้: `iot.getDeviceLinkStatus(SOURCE_ESPID)` เพื่อทำ LED กระพริบรอ หรือแสดงข้อความว่ารออนุญาติ

## ข้อจำกัด

- อุปกรณ์ทั้งสองต้องอยู่ใน user เดียวกัน (ใช้อีเมลเดียวกันใน `connect()`) ข้าม user ไม่ได้
- อ่านได้เฉพาะตัวแปรหลักที่เป็นตัวเลข จาก `update()` ค่าประเภทอื่น (เช่น Event `eventUpdate()`) ไม่ส่งผ่าน device link
- ค่าถึงผู้รับ **ตอนที่อุปกรณ์ต้นทางส่งค่า** ถ้าต้นทางส่งทุก 5 วินาที ผู้รับก็ได้รับทุก 5 วินาที ถ้าต้นทางออฟไลน์ ผู้รับจะไม่ได้รับค่าใหม่ (`readDevice` ยังคืนค่าล่าสุดเดิม)
- ESP8266: link สูงสุด 4 อุปกรณ์ เก็บค่าล่าสุดได้ 16 ค่า / ESP32: link สูงสุด 8 อุปกรณ์ เก็บค่าล่าสุดได้ 32 ค่า (override ได้ด้วย `#define MAX_DEVICE_LINKS` / `MAX_DEVICE_VALUES` ก่อน `#include <cynoiot.h>`)

## รูปแบบข้อความบน MQTT (สำหรับ debug)

| ทิศทาง | Topic | Payload |
|---|---|---|
| ผู้รับ → server | `/<target>/link/request` | `<source>:<key1>,<key2>` |
| server → ผู้รับ | `/<target>/link/status` | `<source>:pending` หรือ `approved` หรือ `denied` |
| server → ผู้รับ | `/<target>/link/data` | `<source>:<key>:<value>[,<key>:<value>...]` |
| server → เว็บ/แอปของอุปกรณ์ต้นทาง | `/<source>/link/notify` | JSON `{"from":...,"status":...,"pendingVars":[...],"approvedVars":[...]}` |

server เป็นฝ่ายกรองค่าและส่งต่อให้ผู้รับเอง อุปกรณ์ผู้รับจึง subscribe topic ของอุปกรณ์อื่นเองไม่ได้ (broker ปฏิเสธ)
