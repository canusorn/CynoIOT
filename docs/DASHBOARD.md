# Dashboard จากบอร์ด (Board default dashboard)

ปกติหน้า Overview ของอุปกรณ์จะสร้าง dashboard อัตโนมัติจากตัวแปรที่บอร์ดส่งขึ้นมา (ValueDisplay ทุกตัวแปร + OverviewChart ทุกตัวแปร) ถ้าอยากได้หน้าตาตามที่ต้องการ ต้องไปตั้งเองบนหน้าเว็บ หรือใช้ `setTemplate()` เพื่ออ้างถึงเทมเพลตที่บันทึกไว้ในฐานข้อมูลของ server

ด้วย `setDashboard()` บอร์ดสามารถส่ง dashboard เริ่มต้นเป็น JSON ไปให้ server ได้โดยตรง ไม่ต้องไปเพิ่มเทมเพลตในฐานข้อมูลเอง

## การใช้งาน

```cpp
const char DASHBOARD[] = R"rawliteral(
{
  "vars": [
    { "var": "t", "name": "อุณหภูมิ", "classifier": "°C" }
  ],
  "dashboard": [
    [ { "ValueDisplay": "t", "decimalPlaces": 1 } ],
    [ { "OverviewChart": ["t"] } ]
  ]
}
)rawliteral";

iot.setDashboard(DASHBOARD);
iot.connect(email);
```

- `setDashboard(const char*)` เก็บ pointer ของสตริง ไม่ copy ควรใส่ string literal (อยู่ใน flash ไม่กิน RAM) และสตริงต้องคงอยู่ตลอดการทำงาน
- `setDashboard(String)` copy สตริงเก็บใน RAM เหมาะกับกรณีสร้าง JSON ตอน runtime
- เรียกก่อน `connect()` และต้องเรียกหลัง `setkeyname()`
- ถ้าเรียกทั้ง `setTemplate()` และ `setDashboard()` ระบบจะใช้ `setDashboard()` เท่านั้น
- ขนาด JSON ไม่จำกัด ไลบรารีจะแบ่งส่งเป็น chunk ให้เอง (`DASHBOARD_CHUNK_SIZE` ปรับได้ผ่าน `#define` ก่อน include)

## พฤติกรรมบน server

- ส่งทุกครั้งที่เชื่อมต่อ server สำเร็จ ไปที่ topic `/<clientId>/template/dashboard/<index>/<total>` (ชุด chunk)
- server จะตรวจ JSON แล้วเก็บไว้เป็น **dashboard เริ่มต้นของอุปกรณ์** จะไม่ทับ dashboard ที่ผู้ใช้แก้ไขไว้แล้ว
- ใช้เป็น dashboard ใน 2 กรณี: อุปกรณ์ยังไม่มี dashboard เลย หรือผู้ใช้กดปุ่ม **Reset** บนหน้าเว็บ
- ถ้า JSON ผิดรูป หรือมี widget ที่ server ไม่รู้จัก server จะปฏิเสธทั้งชุดและเก็บค่าเดิมไว้ (ดู log ของ server)

## รูปแบบ JSON

| Key | จำเป็น | รายละเอียด |
|---|---|---|
| `vars` | ไม่ | ข้อมูลตัวแปร `{ var, name, classifier }` ถ้าไม่ใส่ server จะสร้างให้จาก widget |
| `dashboard` | ใช่ | array 2 มิติ: row แต่ละแถวเป็น array ของ widget |

### Widget

| Key | ค่า | ค่าเพิ่มเติม |
|---|---|---|
| `ValueDisplay` | ชื่อตัวแปร (string) | `decimalPlaces` (ค่าเริ่มต้น 2), `name` |
| `Gauge` | ชื่อตัวแปร (string) | `min` (0), `max` (100), `decimalPlaces` (2) |
| `Battery` | ชื่อตัวแปร (string) แสดงเป็นรูปแบตเตอรี่แนวนอน | `min` (0), `max` (100), `decimalPlaces` (2) |
| `OverviewChart` | array ของชื่อตัวแปร | `name` |
| `MultiValueDisplay` | array ของชื่อตัวแปร แสดงทุกค่าใน widget เดียว | `name`, `decimalPlaces` (2) |
| `ControlGPIO` | array ของ `{ gpio, mode, value }` | `name` |
| `Timer` | array ของตั้งเวลา | `name` |
| `OutputCondition` | array ของเงื่อนไขอัตโนมัติ | `name` |

ชื่อตัวแปรต้องตรงกับ keyname ที่ส่งให้ `setkeyname()` และรวมถึงตัวแปรแบบ calculated ที่สร้างบนหน้าเว็บได้ด้วย (ถ้ามีใน `vars`)

ตัวอย่างเต็ม: `examples/dashboard/dashboard.ino`
