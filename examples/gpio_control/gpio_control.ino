/*
 * ===== วงจรการต่ออุปกรณ์ (Wiring) =====
 * LED ต่อที่ขา LED:
 *
 * ESP8266: LED = D4 (GPIO2) — LED ในบอร์ด NodeMCU/Wemos ต่ออยู่ในตัว ไม่ต้องต่อเพิ่ม
 *          (ถ้าต่อ LED นอก: D4 ── 220Ω ── LED(+) ── LED(-) ── GND)
 * ESP32:   LED = GPIO2 — LED ในบอร์ด DevKit ส่วนใหญ่ต่ออยู่ในตัว
 *          (ถ้าต่อ LED นอก: GPIO2 ── 220Ω ── LED(+) ── LED(-) ── GND)
 *
 * ไฟเลี้ยง:
 *   USB 5V จากคอมพิวเตอร์/ charger เสียบที่พอร์ต USB ของบอร์ด
 *   หรือ DC 5-12V ที่ขา VIN ของบอร์ด (ดูคู่มือบอร์ดที่ใช้)
 */

#ifdef ESP8266
#include <ESP8266WiFi.h> // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP8266

#elif defined(ESP32)
#include <WiFi.h> // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP32
#endif

#include <cynoiot.h> // CynoIOT by IoTbundle

#ifdef ESP8266
#define LED D4 // GPIO2 — LED ในบอร์ด NodeMCU/Wemos
#elif defined(ESP32)
#define LED 2  // LED ในบอร์ด DevKit ส่วนใหญ่
#endif

const char ssid[] = "G6PD_2.4G";
const char pass[] = "570610193";
const char email[] = "anusorn1998@gmail.com";

Cynoiot iot;

unsigned long previousMillis = 0;
bool ledState = 0;

void iotSetup()
{
    uint8_t numVariables = 2;
    String keyname[numVariables] = {"humid", "temp"};
    iot.setkeyname(keyname, numVariables);
    
    iot.connect(email);
}

void setup()
{
    pinMode(LED, OUTPUT);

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

        float val[2] = {random(70, 80), random(20, 30)};
        iot.update(val);

        ledState = !digitalRead(LED);          // สลับสถานะ LED
        digitalWrite(LED, ledState);           // เปิด/ปิด LED
        iot.gpioUpdate(LED, ledState);         // อัพเดท pin ไปยัง server
    }
}