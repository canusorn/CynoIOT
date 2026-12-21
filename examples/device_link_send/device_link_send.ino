/*
 * ===== วงจรการต่ออุปกรณ์ (Wiring) — ESP32 =====
 * ตัวอย่างนี้ไม่มีการต่ออุปกรณ์ภายนอก — ส่งค่าจำลอง iot.update()
 *
 * ไฟเลี้ยง:
 *   USB 5V จากคอมพิวเตอร์/ charger เสียบที่พอร์ต USB ของบอร์ด
 *   หรือ DC 5-12V ที่ขา VIN ของบอร์ด (ดูคู่มือบอร์ดที่ใช้)
 */

/*
 * การส่งข้อมูลระหว่างอุปกรณ์ - ตัวอย่างฝั่งผู้ส่ง (อุปกรณ์ต้นทาง)

 * บอร์ดนี้ไม่ต้องเขียนโค้ดพิเศษใด ๆ แค่ส่งค่าด้วย iot.update(val) ตามปกติ
 * อุปกรณ์อื่นใน user เดียวกันจะขออ่านค่า "volt" จากบอร์ดนี้ได้ผ่าน addDeviceLink()
 * และเราต้องกดอนุญาติในแท็บ "การอนุญาติ" บนหน้าเว็บของบอร์ดนี้ก่อน

 * คู่กับตัวอย่าง device_link_receive
 */

#ifdef ESP8266
#include <ESP8266WiFi.h>  // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP8266
#elif defined(ESP32)
#include <WiFi.h>  // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP32
#endif

#include <cynoiot.h>  // CynoIOT by IoTbundle

const char ssid[] = "YOUR_WIFI_SSID";      // ชื่อ WiFi
const char pass[] = "YOUR_WIFI_PASSWORD";  // รหัสผ่าน WiFi
const char email[] = "you@example.com";    // อีเมลที่ใช้กับ CynoIoT (ต้องเป็น user เดียวกับอุปกรณ์ที่ขออ่านค่า)

Cynoiot iot;  // สร้างอ็อบเจ็กต์ CynoIOT

unsigned long previousMillis = 0;  // ตัวแปรเก็บเวลาล่าสุดที่ส่งข้อมูล

// ฟังก์ชันตั้งค่าการเชื่อมต่อกับ CynoIOT
void iotSetup()
{
    uint8_t numVariables = 1;
    String keyname[numVariables] = {"volt"};  // ชื่อตัวแปรหลัก อุปกรณ์อื่นจะขออ่านค่าด้วยชื่อนี้
    iot.setkeyname(keyname, numVariables);

    iot.connect(email);
}

// ฟังก์ชันที่ทำงานครั้งแรกเมื่อเริ่มต้นอุปกรณ์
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

    // espid ของบอร์ดนี้ ให้คัดลอกไปใส่ในโค้ดของอุปกรณ์ที่ขออ่านค่า (device_link_receive)
    Serial.println("\nThis device id (espid): " + iot.getClientId());
}

// ฟังก์ชันที่ทำงานวนซ้ำตลอดเวลา
void loop()
{
    iot.handle();  // จัดการการเชื่อมต่อกับ CynoIOT

    unsigned long currentMillis = millis();
    if (currentMillis - previousMillis >= 2000)  // ส่งค่าทุก 2 วินาที
    {
        previousMillis = currentMillis;

        float val[1] = {(float)random(110, 230) / 10};  // ค่าจำลอง 11.0 - 23.0
        iot.update(val);  // ส่งข้อมูลไปยังเซิร์ฟเวอร์ (อุปกรณ์ที่อนุญาตแล้วจะได้รับค่านี้ด้วย)
    }
}
