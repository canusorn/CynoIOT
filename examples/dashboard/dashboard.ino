/*
 * ===== วงจรการต่ออุปกรณ์ (Wiring) — ESP32 =====
 * ตัวอย่างนี้ไม่มีการต่ออุปกรณ์ภายนอก — ใช้ค่าจำลองในโค้ด
 *
 * ไฟเลี้ยง:
 *   USB 5V จากคอมพิวเตอร์/ charger เสียบที่พอร์ต USB ของบอร์ด
 *   หรือ DC 5-12V ที่ขา VIN ของบอร์ด (ดูคู่มือบอร์ดที่ใช้)
 *
 * ตัวอย่างการต่อเซนเซอร์/รีเลย์ ดูในโฟลเดอร์ sensor/ และ kit/
 */

// ตัวอย่างการส่ง dashboard เริ่มต้นจากบอร์ดไปให้ server ด้วย iot.setDashboard()
// dashboard จะถูกใช้เมื่ออุปกรณ์ยังไม่มี dashboard ของตัวเอง และเมื่อผู้ใช้กด Reset บนหน้าเว็บ
// JSON มีโครงเดียวกับ dashboard บนเว็บ ดูรายละเอียดใน docs/DASHBOARD.md

#ifdef ESP8266
#include <ESP8266WiFi.h>
#elif defined(ESP32)
#include <WiFi.h>
#endif

#include <cynoiot.h>

const char ssid[] = "your-ssid";
const char pass[] = "your-password";
const char email[] = "you@example.com";

Cynoiot iot;
unsigned long previousMillis = 0;

// ใส่เป็น string literal เพื่อให้อยู่ใน flash ไม่กิน RAM
const char DASHBOARD[] = R"rawliteral(
{
  "vars": [
    { "var": "t", "name": "อุณหภูมิ", "classifier": "°C" },
    { "var": "h", "name": "ความชื้น", "classifier": "%RH" }
  ],
  "dashboard": [
    [
      { "ValueDisplay": "t", "decimalPlaces": 1 },
      { "ValueDisplay": "h", "decimalPlaces": 0 },
      { "Gauge": "h", "min": 0, "max": 100 }
    ],
    [
      { "OverviewChart": ["t", "h"] }
    ]
  ]
}
)rawliteral";

void iotSetup()
{
    uint8_t numVariables = 2;
    String keyname[numVariables] = {"t", "h"};
    iot.setkeyname(keyname, numVariables);
    iot.setDashboard(DASHBOARD);
    iot.connect(email);
}

void setup()
{
    Serial.begin(115200);
    Serial.println();
    Serial.print("Wifi connecting to ");
    Serial.print(ssid);

    WiFi.begin(ssid, pass);
    while (WiFi.status() != WL_CONNECTED)
    {
        Serial.print(".");
        delay(1000);
    }

    Serial.print("\nWiFi connected, IP address: ");
    Serial.println(WiFi.localIP());

    Serial.print("Connecting to server.");
    iotSetup();
}

void loop()
{
    iot.handle();

    unsigned long currentMillis = millis();
    if (currentMillis - previousMillis >= 5000)
    {
        previousMillis = currentMillis;

        float val[2] = {random(200, 300) / 10.0, random(70, 80)};
        iot.update(val);
    }
}
