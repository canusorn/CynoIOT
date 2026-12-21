/*
 * ===== วงจรการต่ออุปกรณ์ (Wiring) — ESP32 =====
 * LED ที่ GPIO2 (ค่าที่ได้รับเกินเกณฑ์ให้ LED ติด):
 *   GPIO2 ── 220Ω ── LED ขา + (Anode)
 *   LED ขา - (Cathode) ── GND
 *   (DevKit ส่วนใหญ่มี LED ในตัวที่ GPIO2 อยู่แล้ว ไม่ต้องต่อเพิ่ม)
 *
 * ไฟเลี้ยง:
 *   USB 5V จากคอมพิวเตอร์/ charger เสียบที่พอร์ต USB ของบอร์ด
 *   หรือ DC 5-12V ที่ขา VIN ของบอร์ด (ดูคู่มือบอร์ดที่ใช้)
 */

/*
 * การส่งข้อมูลระหว่างอุปกรณ์ - ตัวอย่างฝั่งผู้รับ (อุปกรณ์ที่ขออ่านค่า)

 * ขั้นตอน
 *   1. อัปโหลดตัวอย่าง device_link_send ไปที่บอร์ดอีกบอร์ด (ผู้ส่ง) แล้วเปิด Serial Monitor เพื่อดู espid ของบอร์ดนั้น
 *   2. นำ espid มาใส่ที่ SOURCE_ESPID ด้านล่าง
 *   3. อัปโหลดโค้ดนี้ไปที่บอร์ดนี้ (ผู้รับ)
 *   4. เปิดหน้าเว็บ CynoIoT > เลือกอุปกรณ์ผู้ส่ง > แท็บ "การอนุญาติ" > กดอนุญาติ
 *   5. ค่าจากอุปกรณ์ผู้ส่งจะเข้ามาที่ฟังก์ชัน onDeviceValue()

 * บอร์ดทั้งสองต้องใช้อีเมล (user) เดียวกัน
 */

#ifdef ESP8266
#include <ESP8266WiFi.h>  // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP8266
#elif defined(ESP32)
#include <WiFi.h>  // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP32
#endif

#include <cynoiot.h>  // CynoIOT by IoTbundle

#define LED 2  // ขา LED บอร์ดส่วนใหญ่เป็นขา 2 (สังเกตการกระพริบ)

const char ssid[] = "YOUR_WIFI_SSID";      // ชื่อ WiFi
const char pass[] = "YOUR_WIFI_PASSWORD";  // รหัสผ่าน WiFi
const char email[] = "you@example.com";    // อีเมลที่ใช้กับ CynoIoT (ต้องเป็น user เดียวกับอุปกรณ์ต้นทาง)

// espid ของอุปกรณ์ต้นทาง (ดูได้จาก Serial Monitor ของอุปกรณ์นั้นตอนเปิด)
const char SOURCE_ESPID[] = "ESP32-0_1a2b3c4d5e6f";

Cynoiot iot;  // สร้างอ็อบเจ็กต์ CynoIOT

unsigned long previousMillis = 0;  // ตัวแปรเก็บเวลาล่าสุดที่อ่านค่า

// ฟังก์ชันนี้จะถูกเรียกอัตโนมัติเมื่อได้รับค่าใหม่จากอุปกรณ์อื่น (event function)
// espid = อุปกรณ์ที่ส่งค่ามา, key = ชื่อตัวแปร, value = ค่าที่ได้รับ
void onDeviceValue(String espid, String key, float value)
{
    Serial.println("From " + espid + " : " + key + " = " + String(value, 2));

    if (key == "volt")
    {
        if (value > 18)
            digitalWrite(LED, HIGH);  // ค่าเกิน 18 เปิด LED
        else
            digitalWrite(LED, LOW);  // ค่าไม่เกิน 18 ปิด LED
    }
}

// ฟังก์ชันตั้งค่าการเชื่อมต่อกับ CynoIOT
void iotSetup()
{
    // บอร์ดนี้มีตัวแปรหลักของตัวเอง 1 ตัว สำหรับส่งค่าที่อ่านได้ไปแสดงบนหน้าเว็บ
    uint8_t numVariables = 1;
    String keyname[numVariables] = {"battery"};
    iot.setkeyname(keyname, numVariables);

    iot.connect(email);

    // ขออ่านค่า "volt" จากอุปกรณ์ต้นทาง (เลือกได้ว่าจะอ่านตัวแปรไหนจากตัวแปรหลักของอุปกรณ์นั้น)
    // ถ้าอยากอ่านหลายค่า: String keys[] = {"volt", "temp"}; iot.addDeviceLink(SOURCE_ESPID, keys, 2);
    if (!iot.addDeviceLink(SOURCE_ESPID, "volt"))
    {
        Serial.println("addDeviceLink failed (espid หรือ key ไม่ถูกต้อง)");
    }
}

// ฟังก์ชันที่ทำงานครั้งแรกเมื่อเริ่มต้นอุปกรณ์
void setup()
{
    pinMode(LED, OUTPUT);  // กำหนดให้ขา LED เป็นเอาต์พุต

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

    iot.setDeviceCallback(onDeviceValue);  // ตั้งฟังก์ชันที่จะถูกเรียกเมื่อได้รับค่าใหม่จากอุปกรณ์อื่น
}

// ฟังก์ชันที่ทำงานวนซ้ำตลอดเวลา
void loop()
{
    iot.handle();  // จัดการการเชื่อมต่อกับ CynoIOT (callback จะถูกเรียกจากตรงนี้)

    unsigned long currentMillis = millis();
    if (currentMillis - previousMillis >= 5000)  // ทำทุก 5 วินาที
    {
        previousMillis = currentMillis;

        // อ่านค่าล่าสุดที่ได้รับจากอุปกรณ์อื่นได้ทุกเมื่อ ไม่ต้องรอ callback
        float volt = iot.readDevice(SOURCE_ESPID, "volt");

        // ยังไม่เคยได้รับค่า readDevice จะคืน NAN ให้ตรวจด้วย isnan() ก่อนใช้เสมอ
        if (isnan(volt))
        {
            Serial.println("volt: ยังไม่ได้รับค่า (สถานะการอนุญาติ: " + iot.getDeviceLinkStatus(SOURCE_ESPID) + ")");
        }
        else
        {
            Serial.println("volt ล่าสุด = " + String(volt, 2) + " V");

            // นำค่าไปใช้ต่อ แล้วส่งเป็นตัวแปรของบอร์ดนี้ไปแสดงบนหน้าเว็บ
            float val[1] = {volt};
            iot.update(val);
        }
    }
}
