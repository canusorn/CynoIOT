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

#ifdef ESP8266
#include <ESP8266WiFi.h>
#elif defined(ESP32)
#include <WiFi.h>
#endif

#include <cynoiot.h>

const char ssid[] = "G6PD_2.4G";
const char pass[] = "570610193";
const char email[] = "anusorn1998@gmail.com";

Cynoiot iot;
unsigned long previousMillis = 0;

void printLibraryTime()
{
    Serial.print("CynoIOT timestamp: ");
    Serial.print(iot.getTime());
    Serial.print(" | time: ");

    if (iot.getHour() < 10) Serial.print("0");
    Serial.print(iot.getHour());
    Serial.print(":");
    if (iot.getMinute() < 10) Serial.print("0");
    Serial.print(iot.getMinute());
    Serial.print(":");
    if (iot.getSecond() < 10) Serial.print("0");
    Serial.println(iot.getSecond());
}

void iotSetup()
{
    uint8_t numVariables = 2;
    String keyname[numVariables] = {"humid", "temp"};
    iot.setkeyname(keyname, numVariables);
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

        float val[2] = {random(70, 80), random(20, 30)};
        iot.update(val);
        printLibraryTime();
    }
}
