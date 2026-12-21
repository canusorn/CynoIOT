/*
 * ===== วงจรการต่ออุปกรณ์ (Wiring) =====
 * ตัวอย่างนี้เขียนสำหรับ ESP8266 (ถ้าใช้ ESP32 ให้เปลี่ยน include และขา DHT)
 *
 * เซนเซอร์ DHT11/DHT22 (3 ขา):
 *   VCC  ──> 3.3V (หรือ 3-5V ตามสเปก)
 *   GND  ──> GND
 *   DATA ──> D7 (GPIO13) + ตัวต้านทาน pull-up 10kΩ ระหว่าง DATA กับ VCC
 *            (โมดูล DHT ส่วนใหญ่มี pull-up ในตัวแล้ว ไม่ต้องต่อเพิ่ม)
 *
 * ESP32: เปลี่ยน #include <ESP8266WiFi.h> เป็น <WiFi.h> และแก้ DHTPIN D7
 *        เป็น GPIO ที่ต้องการ (เช่น 4) — วงจรการต่อเดียวกัน
 *
 * ไฟเลี้ยง: USB 5V จากคอมพิวเตอร์/ charger เสียบที่พอร์ต USB ของบอร์ด
 */

#include <ESP8266WiFi.h> // เรียกใช้ไลบรารี WiFi สำหรับบอร์ด ESP8266
#include <cynoiot.h> // CynoIOT by IoTbundle
#include <DHT.h>  // DHT sensor library by Adafruit

#define DHTPIN D7
// Uncomment whatever type you're using!
#define DHTTYPE DHT11 // DHT 11
// #define DHTTYPE DHT22 // DHT 22  (AM2302), AM2321
//  #define DHTTYPE DHT21   // DHT 21 (AM2301)
DHT dht(DHTPIN, DHTTYPE);

const char ssid[] = "G6PD";
const char pass[] = "570610193";
// const char ssid[] = "Anusorn";
// const char pass[] = "0827705969";
const char email[] = "anusorn1998@gmail.com";

Cynoiot iot;

unsigned long previousMillis = 0;

void iotSetup()
{
    uint8_t numVariables = 2;
    String keyname[numVariables];
    keyname[0] = "humid";
    keyname[1] = "temp";
    iot.setkeyname(keyname, numVariables);

    Serial.print("Connecting to server.");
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

    dht.begin();
}

void loop()
{
    iot.handle();
    
    unsigned long currentMillis = millis();
    if (currentMillis - previousMillis >= 5000)
    {
        previousMillis = currentMillis;

        float humid = dht.readHumidity();
        float temp = dht.readTemperature();

        Serial.print(F("Humidity: "));
        Serial.print(humid);
        Serial.print(F("% \t Temperature: "));
        Serial.print(temp);
        Serial.println(F("°C "));

        if (isnan(humid) || isnan(temp))
        {
            Serial.println(F("Failed to read from DHT sensor!"));
            return;
        }
        float val[2];
        val[0] = humid;
        val[1] = temp;
        iot.update(val);
    }
}