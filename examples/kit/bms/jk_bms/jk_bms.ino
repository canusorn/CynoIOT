/*
   -JK BMS (BLE)-
   บอร์ด: ESP32-C3 0.42" OLED (SDA=GPIO8, SCL=GPIO9, I2C 0x3C)
   เชื่อมต่อ JK BMS (รุ่นใหม่ JK_B1A8S10P / JK-PB1A16S10P) ผ่าน Bluetooth LE
   service FFE0 / characteristic FFE1 (โมดูล BLE เป็น UART bridge)
   อ่านอย่างเดียว (read-only) ไม่มีคำสั่งตั้งค่า / balance / ปิด FET
   ส่งขึ้น cynoiot.com: v/i/p/soc/t/cap + c1..cN
   (แรงดันราย cell เป็นตัวแปร dynamic ตามจำนวน cell จริงของ BMS)

   วิธีใช้:
   1. เปิดหน้าเว็บของอุปกรณ์ (http://jk_bms.local) หน้าแรกจะมี dropdown รายชื่อ BMS ที่สแกนเจอ
   2. เลือก BMS แล้วกด "เชื่อมต่อ" -> บันทึก 3 ไบต์ท้ายของ MAC address ลง EEPROM
   3. ตอนรีสตาร์ท อุปกรณ์จะสแกนหา BMS แล้วเทียบ 3 ไบต์ท้ายกับค่าใน EEPROM ถ้าตรงกันจะเชื่อมต่อให้เอง
   4. ถ้าอยากเปลี่ยน BMS ให้กด "สแกนใหม่" แล้วเลือกตัวใหม่จาก dropdown
   5. ถ้ายังไม่เคยเลือก (ไม่มีค่าใน EEPROM) และสแกนเจอ JK BMS แค่ตัวเดียว จะเชื่อมต่อตัวนั้นให้เลย
      แต่จะไม่บันทึกลง EEPROM (ต้องเลือกจากหน้าเว็บเพื่อจำถาวร)

   หมายเหตุ: JK BMS ต่อได้ครั้งละ 1 อุปกรณ์ ถ้าแอปมือถือต่ออยู่ต้องปิดแอปก่อน

   บอร์ด ESP32-C3 0.42" OLED (จอ SSD1306 72x40 ที่ I2C 0x3C):
   GPIO0  - RESET (จัมเปอร์กับ GND ตอนเปิดเครื่องเพื่อล้าง EEPROM)
   SDA    - GPIO5
   SCL    - GPIO6

   ต้องติดตั้งไลบรารี: NimBLE-Arduino (h2zero) เวอร์ชั่น 2.6.0 ขึ้นไป, IotWebConf (canusorn/IotWebConf-iotbundle),
   Adafruit GFX Library, MQTT (ไม่ต้องมี Adafruit_SSD1306 — ไฟล์นี้มี driver SSD1306 72x40 ในตัว)
   คอมไพล์ด้วยบอร์ด "ESP32C3 Dev Module" เลือก USB CDC On Boot = Enabled, Partition Scheme = Huge APP
*/

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error "ตัวอย่างนี้สำหรับบอร์ด ESP32-C3 เท่านั้น (ต้องใช้ BLE + จอ 0.42 OLED)"
#endif

#include <WiFi.h>
#include <NetworkClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPUpdateServer.h>
#include <EEPROM.h>
#include <Wire.h>

#include <Adafruit_GFX.h>     // Adafruit GFX library by Adafruit (ใช้เป็น base ของ driver จอในไฟล์นี้)
#include <cynoiot.h>          // CynoIOT by IoTbundle
#include <NimBLEDevice.h>     // NimBLE-Arduino by h2zero

// IoTWebconfrom https://github.com/canusorn/IotWebConf-iotbundle
#include <IotWebConf.h>
#include <IotWebConfUsing.h>

// ---------- JK BMS BLE (UART bridge ของ JK BMS รุ่นใหม่) ----------
#define JK_SERVICE_UUID "ffe0"
#define JK_CHAR_UUID "ffe1"

// คำสั่งขอข้อมูล (20 ไบต์): AA 55 90 EB <cmd> 00 <token 14 ไบต์>
const uint8_t JK_GET_DEVICE_INFO[20] = {0xaa, 0x55, 0x90, 0xeb, 0x97, 0x00, 0xdf, 0x52, 0x88, 0x67, 0x9d, 0x0a, 0x09, 0x6b, 0x9a, 0xf6, 0x70, 0x9a, 0x17, 0xfd};
const uint8_t JK_GET_CELL_INFO[20] = {0xaa, 0x55, 0x90, 0xeb, 0x96, 0x00, 0x79, 0x62, 0x96, 0xed, 0xe3, 0xd0, 0x82, 0xa1, 0x9b, 0x5b, 0x3c, 0x9c, 0x4b, 0x5d};

const uint8_t JK_FRAME_HEADER[4] = {0x55, 0xaa, 0xeb, 0x90}; // header เฟรมข้อมูล (BMS -> ESP32)
const uint8_t JK_ACK_HEADER[4] = {0xaa, 0x55, 0x90, 0xeb};   // header เฟรม ACK เล็ก ๆ ที่ปนมาบางครั้ง
#define JK_TYPE_SETTINGS 0x01
#define JK_TYPE_CELL 0x02
#define JK_TYPE_DEVICE 0x03

#define JK_SCAN_TIME_SEC 6         // ระยะเวลาสแกน BLE แต่ละรอบ (วินาที)
#define JK_RESCAN_INTERVAL 15000UL // สแกนใหม่ทุก 15 วินาทีเมื่อยังไม่เชื่อมต่อ
#define JK_POLL_INTERVAL 5000UL    // ส่งคำสั่งขอข้อมูล (ถ้าจำเป็น) / ส่งขึ้นเว็บทุก 5 วินาที
#define JK_CELL_TIMEOUT 15000UL    // ถ้าไม่ได้เฟรม cell info นาน 15 วินาที ถือว่าข้อมูลค้าง
#define JK_MQTT_WATCHDOG 600000UL  // ถ้า MQTT หลุดนานเกิน 10 นาที (ทั้งที่ WiFi ต่ออยู่) ให้รีบูตกู้ TLS/stack
#define WD_EEPROM_ADDR (EEPROM_SIZE - 8) // จุดเก็บจำนวนครั้งที่ watchdog รีบูต (ท้าย EEPROM เลี่ยง config ของ IotWebConf)
#define JK_CONNECT_TIMEOUT 10000UL // เวลารอหา BMS ต่อการพยายามเชื่อมต่อ 1 ครั้ง (ส่งเข้า NimBLE setConnectTimeout, หน่วย ms)
#define JK_CONNECT_RETRIES 2          // จำนวนครั้งที่ NimBLE ลองใหม่เมื่อเชื่อมต่อไม่ติด
#define JK_CONNECT_WATCHDOG (JK_CONNECT_TIMEOUT * (JK_CONNECT_RETRIES + 1) + 5000UL) // watchdog ของ loop ต้องยาวกว่าเวลารวมของ NimBLE

#define MAX_BMS_LIST 10
#define JK_RX_BUFFER_SIZE 1024
#define MAX_CELLS 32     // cellMask เป็น bitmap 32-bit จึงรองรับสูงสุด 32 cell
#define MAX_CELL_VARS 26 // ตัวแปร MQTT: 6 ค่าหลัก + 26 cell = 32 (ขอบเขตตัวแปรของ Cynoiot)

// ---------- EEPROM (เก็บ 3 ไบต์ท้ายของ MAC address ของ BMS ที่เลือก) ----------
// IotWebConf เก็บ config ตั้งแต่ offset 0 (ไม่กี่ร้อยไบต์) เราจึงเก็บค่าของเราไว้ท้ายสุดของ EEPROM
#define EEPROM_SIZE 1024
#define BMS_EEPROM_ADDR (EEPROM_SIZE - 4)
#define BMS_EEPROM_MAGIC 0xB5

// ---------- จอ OLED 0.42" SSD1306 72x40 (driver อยู่ในไฟล์นี้ ไม่ต้องใช้ Adafruit_SSD1306) ----------
#define OLED_SDA 5
#define OLED_SCL 6
#define OLED_ADDR 0x3C
#define OLED_WIDTH 72
#define OLED_HEIGHT 40
#define OLED_COL_OFFSET 28 // จอ 72 คอลัมน์เริ่มที่ column 28 ของ SSD1306 (128 คอลัมน์)
#define OLED_WHITE 1
#define OLED_FLIP 0 // หมุนจอ 180 องศา (สำหรับติดตั้งบอร์ดคว่ำหัว เช่น สาย USB อยู่ด้านบน): 0 = ปกติ, 1 = หมุน

// GPIO0 = จัมเปอร์กับ GND ตอนเปิดเครื่องเพื่อล้าง EEPROM
#define RSTPIN 0

const char thingName[] = "jk_bms";
const char wifiInitialApPassword[] = "iotbundle";

#define STRING_LEN 128
#define NUMBER_LEN 32

DNSServer dnsServer;
WebServer server(80);
HTTPUpdateServer httpUpdater;

char emailParamValue[STRING_LEN];

IotWebConf iotWebConf(thingName, &dnsServer, &server, wifiInitialApPassword); // version defind in iotbundle.h file
// -- You can also use namespace formats e.g.: iotwebconf::TextParameter
IotWebConfParameterGroup login = IotWebConfParameterGroup("login", "ล็อกอิน(สมัครที่เว็บก่อนนะครับ)");

IotWebConfTextParameter emailParam = IotWebConfTextParameter("อีเมลล์ (ระวังห้ามใส่เว้นวรรค)", "emailParam", emailParamValue, STRING_LEN);

Cynoiot iot;

// ---------- driver SSD1306 72x40 สำหรับจอ 0.42" (ใช้ Adafruit_GFX เป็น base) ----------
// ไลบรารี Adafruit_SSD1306 ทั่วไปไม่รองรับ 72x40 (column offset 28) จึงเขียน driver ขั้นต่ำเอง
// method ชื่อเดียวกับ Adafruit_SSD1306 (begin/clearDisplay/display/drawBitmap) เพื่อให้โค้ดเดิมใช้ได้
class Oled72x40 : public Adafruit_GFX
{
public:
    Oled72x40() : Adafruit_GFX(OLED_WIDTH, OLED_HEIGHT), _ok(false) {}

    bool begin()
    {
        Wire.begin(OLED_SDA, OLED_SCL);
        Wire.setClock(400000);
        Wire.setTimeOut(20); // กัน loop ค้างถ้าจอไม่ตอบ
        Wire.beginTransmission(OLED_ADDR);
        if (Wire.endTransmission() != 0)
        {
            _ok = false;
            return false;
        }
        cmd(0xAE);          // display off
        cmd(0xD5, 0x80);    // clock div
        cmd(0xA8, OLED_HEIGHT - 1); // multiplex
        cmd(0xD3, 0x00);    // display offset
        cmd(0x40);          // start line 0
        cmd(0x8D, 0x14);    // charge pump on
        cmd(0x20, 0x00);    // horizontal addressing
#if OLED_FLIP
        cmd(0xA0);          // segment remap กลับซ้าย-ขวา (หมุนจอ 180 องศา)
        cmd(0xC0);          // COM scan กลับบน-ล่าง
#else
        cmd(0xA1);          // segment remap
        cmd(0xC8);          // COM scan dec
#endif
        cmd(0xDA, 0x12);    // COM pins
        cmd(0x81, 0xCF);    // contrast
        cmd(0xD9, 0xF1);    // precharge
        cmd(0xDB, 0x40);    // vcomh
        cmd(0xA4);          // display on resume
        cmd(0xA6);          // normal (not inverted)
        cmd(0x2E);          // deactivate scroll
        cmd(0xAF);          // display on
        memset(_fb, 0, sizeof(_fb));
        _ok = true;
        return true;
    }

    bool ok() const { return _ok; }

    void clearDisplay() { memset(_fb, 0, sizeof(_fb)); }

    void display()
    {
        if (!_ok)
            return;
        // กำหนดช่วง column/page แล้วส่ง framebuffer ทั้งหมด
        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x00);
        Wire.write(0x21);
        Wire.write(OLED_COL_OFFSET);
        Wire.write(OLED_COL_OFFSET + OLED_WIDTH - 1);
        Wire.write(0x22);
        Wire.write(0);
        Wire.write(OLED_HEIGHT / 8 - 1);
        Wire.endTransmission();

        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x40);
        // ส่งเป็นช่วง ๆ ช่วงละ 120 ไบต์ เพราะ buffer ภายในของ Wire จำกัด 128 ไบต์
        // (ส่งทั้ง 360 ไบต์ในครั้งเดียว ส่วนเกินจะถูกทิ้งเงียบ ๆ ทำให้จอครึ่งล่างเป็นลายจุด)
        for (uint16_t off = 0; off < sizeof(_fb); off += 120)
        {
            uint16_t n = sizeof(_fb) - off;
            if (n > 120)
                n = 120;
            Wire.beginTransmission(OLED_ADDR);
            Wire.write(0x40);
            Wire.write(_fb + off, n);
            Wire.endTransmission();
        }
    }

    void drawPixel(int16_t x, int16_t y, uint16_t color) override
    {
        if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT)
            return;
        if (color)
            _fb[x + (y / 8) * OLED_WIDTH] |= (1 << (y & 7));
        else
            _fb[x + (y / 8) * OLED_WIDTH] &= ~(1 << (y & 7));
    }

private:
    void cmd(uint8_t c)
    {
        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x00);
        Wire.write(c);
        Wire.endTransmission();
    }
    void cmd(uint8_t c, uint8_t v)
    {
        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x00);
        Wire.write(c);
        Wire.write(v);
        Wire.endTransmission();
    }
    uint8_t _fb[OLED_WIDTH * OLED_HEIGHT / 8];
    bool _ok;
};

Oled72x40 oled;

// ---------- รายการ BMS ที่สแกนเจอ ----------
struct BmsDevice
{
    String name;
    uint8_t mac[6]; // ตาม NimBLEAddress: mac[0]=ไบต์ท้ายของ MAC ที่แสดง, mac[5]=ไบต์แรก
    int8_t rssi;
    bool isJk; // true = JK BMS (โปรโตคอล JK อ่านค่าได้), false = BMS ยี่ห้ออื่นที่ขึ้น list ให้เห็นเท่านั้น
};

BmsDevice bmsList[MAX_BMS_LIST];
uint8_t bmsCount = 0;

NimBLEScan *pScan = NULL;
NimBLEClient *pClient = NULL;
NimBLERemoteCharacteristic *pChar = NULL;

bool scanning = false;       // กำลังสแกน BLE
bool connecting = false;     // กำลังพยายามเชื่อมต่อ
bool needDiscover = false;  // เชื่อมต่อสำเร็จแล้ว รอให้ loop ทำ service discovery
bool bmsConnected = false;   // เชื่อมต่อ BMS สำเร็จ
bool hasSavedSuffix = false; // มีค่า BMS ที่บันทึกไว้ใน EEPROM
bool dataValid = false;      // ได้รับเฟรม cell info ที่ถูกต้องแล้ว
uint8_t savedSuffix[3];      // 3 ไบต์ท้ายของ MAC ที่บันทึกไว้
uint8_t targetMac[6];        // MAC ของ BMS ที่กำลังจะเชื่อมต่อ
String connectedName = "";
String connectedAddr = "";

// ค่าที่อ่านได้จาก BMS
float volt = NAN, curr = NAN, power = NAN, temp = NAN, cap = NAN, soc = NAN;
uint8_t cellCount = 0;
float cellVolt[MAX_CELLS];                           // แรงดันแต่ละ cell (V)
float cellMin = NAN, cellMax = NAN, cellDelta = NAN; // min/max/ส่วนต่างของ cell
uint32_t balanceMask = 0;                            // บิต cell ที่กำลัง balance (จาก cellMask)
uint8_t registeredCells = 0; // จำนวนตัวแปร c1..cN ที่ลงทะเบียนกับ Cynoiot แล้ว
bool mqttEverConnected = false;     // เคยต่อ MQTT สำเร็จแล้วหรือยัง (ตั้งแต่บูต)
unsigned long lastMqttOkMillis = 0; // เวลาล่าสุดที่ MQTT ออนไลน์
String deviceId = "";

// buffer สำหรับประกอบ notification ย่อย ๆ เป็นเฟรมเดียว
uint8_t rxBuffer[JK_RX_BUFFER_SIZE];
uint16_t rxLen = 0;

unsigned long previousMillis = 0;
unsigned long lastScanMillis = 0;
unsigned long lastCellMillis = 0;
unsigned long lastReqMillis = 0;
unsigned long connectStartMillis = 0;
uint8_t sampleUpdate, updateValue = 5;

// ---------- หน้าจอ ----------
const uint8_t logo_bmp[] = { // 'cyno', 33x30px
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xc0, 0x01, 0xf8, 0x00, 0x1f,
    0xff, 0xff, 0xfc, 0x00, 0x1f, 0xff, 0xff, 0xfc, 0x00, 0x1f, 0xff, 0xff, 0xfc, 0x00, 0x1f, 0xf8,
    0x0f, 0xfe, 0x00, 0x3f, 0xf0, 0x07, 0xfe, 0x00, 0x3f, 0xf0, 0x07, 0xfe, 0x00, 0x3f, 0xe0, 0x03,
    0xfe, 0x00, 0x3f, 0xc0, 0x01, 0xfe, 0x00, 0x3f, 0x80, 0x00, 0xfe, 0x00, 0x7f, 0x00, 0x00, 0x7f,
    0x00, 0x7f, 0x00, 0x00, 0x7f, 0x00, 0x7e, 0x00, 0x00, 0x3f, 0x00, 0x7e, 0x00, 0x00, 0x3f, 0x00,
    0x7e, 0x38, 0x0e, 0x3f, 0x00, 0x3e, 0x38, 0x0e, 0x3e, 0x00, 0x0e, 0x10, 0x04, 0x38, 0x00, 0x0e,
    0x00, 0x00, 0x38, 0x00, 0x0e, 0x00, 0x00, 0x38, 0x00, 0x0e, 0x03, 0x20, 0x38, 0x00, 0x0e, 0x07,
    0xf0, 0x38, 0x00, 0x0e, 0x03, 0xe0, 0x30, 0x00, 0x06, 0x01, 0xc0, 0x30, 0x00, 0x07, 0x01, 0xc0,
    0x70, 0x00, 0x03, 0xff, 0xff, 0xe0, 0x00, 0x01, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x7f, 0xff, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t wifi_on[] = {0x00, 0x3c, 0x42, 0x99, 0x24, 0x00, 0x18, 0x18};                                                 // 'wifi-1', 8x8px
const uint8_t wifi_off[] = {0x01, 0x3e, 0x46, 0x99, 0x34, 0x20, 0x58, 0x98};                                                // 'wifi_nointernet-1', 8x8px
const uint8_t wifi_ap[] = {0x41, 0x00, 0x80, 0x80, 0xa2, 0x80, 0xaa, 0x80, 0xaa, 0x80, 0x88, 0x80, 0x49, 0x00, 0x08, 0x00}; // 'router-2', 9x8px
const uint8_t wifi_nointernet[] = {0x03, 0x7b, 0x87, 0x33, 0x4b, 0x00, 0x33, 0x33};                                         // 'wifi-off-1', 8x8px
uint8_t t_connecting;
iotwebconf::NetworkState prev_state = iotwebconf::Boot;
uint8_t displaytime;
String noti;
uint16_t timer_nointernet;
uint8_t numVariables;

// Static HTML stored in flash memory
const char htmlTemplate[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="th">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1, user-scalable=no">
    <title>CynoIoT JK BMS</title>
    <style>
        body {
            font-family: Arial, sans-serif;
            max-width: 500px;
            margin: 20px auto;
            padding: 20px;
            background: #f5f5f5;
        }
        .container {
            background: white;
            padding: 30px;
            border-radius: 10px;
            box-shadow: 0 2px 10px rgba(0,0,0,0.1);
        }
        h1 {
            color: #333;
            margin-bottom: 20px;
            font-size: 24px;
        }
        h2 {
            color: #333;
            margin: 20px 0 10px;
            font-size: 18px;
        }
        ul {
            list-style: none;
            padding: 0;
            margin: 10px 0;
        }
        li {
            padding: 6px 0;
            border-bottom: 1px solid #eee;
            color: #555;
        }
        li:last-child {
            border-bottom: none;
        }
        button, select {
            border: none;
            padding: 12px 16px;
            border-radius: 5px;
            cursor: pointer;
            font-size: 16px;
        }
        button {
            background: #007bff;
            color: white;
            margin-top: 12px;
            margin-right: 8px;
        }
        button:hover {
            background: #0056b3;
        }
        button.btn2 {
            background: #6c757d;
        }
        button.btn2:hover {
            background: #545b62;
        }
        select {
            background: white;
            border: 1px solid #ccc;
            color: #333;
            width: 100%;
            margin-top: 8px;
        }
        .link {
            display: block;
            text-align: center;
            background: #dc3545;
            color: white;
            text-decoration: none;
            padding: 12px 24px;
            border-radius: 5px;
            margin-top: 20px;
            font-size: 16px;
            cursor: pointer;
        }
        .link:hover {
            background: #c82333;
            text-decoration: none;
        }
        .ok { color: #28a745; }
        .err { color: #dc3545; }
        .muted { color: #888; font-size: 14px; }
    </style>
    <script>
    if (%STATE% == 0) {
        location.href='/config';
    }
    </script>
</head>
<body>
    <div class="container">
        <h1>CynoIoT JK BMS</h1>
        <ul>
            <li>Device name: %THING_NAME%</li>
            <li>อีเมลล์: %EMAIL%</li>
            <li>WIFI SSID: %SSID%</li>
            <li>RSSI: %RSSI% dBm</li>
            <li>ESP ID: <a href='https://cynoiot.com/device/%ESP_ID%' target='_blank'>%ESP_ID%</a></li>
            <li>Version: %VERSION%</li>
        </ul>

        <h2>BMS</h2>
        <div id="bmsbox">กำลังโหลด...</div>

        <h2>ค่าที่อ่านได้จาก BMS</h2>
        <ul>
            <li>แรงดันรวม: <span id="v">-</span> V</li>
            <li>กระแส: <span id="i">-</span> A</li>
            <li>กำลังไฟ: <span id="p">-</span> W</li>
            <li>SOC: <span id="soc">-</span> %</li>
            <li>อุณหภูมิ MOS: <span id="t">-</span> &deg;C</li>
            <li>ความจุคงเหลือ: <span id="c">-</span> Ah</li>
        </ul>

        <h2>แรงดันแต่ละ Cell</h2>
        <ul id="celllist"><li class="muted">-</li></ul>

        <a class="link" href='/config'>configure page แก้ไขข้อมูล wifi และ user</a>
        <button type='button' onclick="location.href='/reboot';">รีบูทอุปกรณ์</button>
    </div>
    <script>
    var esc=(s)=>{return String(s).replace(/[&<>"']/g,(c)=>{return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
    var render=(d)=>{
        var box=document.getElementById('bmsbox');
        var h='';
        if(d.connected){
            h+='<p class="ok">เชื่อมต่อ: <b>'+esc(d.name)+'</b> ('+esc(d.addr)+')'+(d.valid?'':' - รอข้อมูล...')+'</p>';
            if(!d.saved){h+='<p class="muted">เชื่อมต่ออัตโนมัติ (ยังไม่บันทึก) - เลือกจากด้านล่างแล้วกด "เชื่อมต่อ BMS นี้" เพื่อจำถาวร</p>';}
        }else if(d.connecting){
            h+='<p>กำลังเชื่อมต่อ '+esc(d.addr)+' ...</p>';
        }else{
            h+='<p class="err">ยังไม่เชื่อมต่อ BMS</p>';
            if(d.saved){h+='<p class="muted">บันทึกไว้: '+esc(d.saved_addr)+' (กำลังรอสแกนหา)</p>';}
        }
        if(d.list && d.list.length>0){
            h+='<form action="/selectbms" method="get"><select name="addr">';
            for(var k=0;k<d.list.length;k++){
                var o=d.list[k];
                h+='<option value="'+esc(o.a)+'"'+(o.a===d.cur?' selected':'')+'>'+esc(o.n)+' ('+o.r+' dBm)</option>';
            }
            h+='</select><button type="submit">เชื่อมต่อ BMS นี้</button></form>';
        }else{
            h+='<p class="muted">ไม่พบ BMS ในรอบสแกนนี้</p>';
        }
        h+='<button type="button" class="btn2" onclick="rescan()">สแกนหา BMS ใหม่</button>';
        h+='<p class="muted">'+esc(d.scanstate||'')+'</p>';
        box.innerHTML=h;
    }
    var rescan=()=>{
        var b=document.getElementById('bmsbox');
        if(b){b.innerHTML='<p>กำลังสแกนหา BMS...</p>';}
        fetch('/rescan').then(load).catch(load);
    }
    var load=()=>{
        fetch('/bmsjson').then(r=>r.json()).then(render).catch(()=>{
            document.getElementById('bmsbox').innerHTML='<p>ไม่สามารถโหลดข้อมูล BMS</p>';
        });
    }
    var loadValues=()=>{
        fetch('/bmsvalues').then(r=>r.json()).then((d)=>{
            var m={'v':'volt','i':'curr','p':'power','soc':'soc','t':'temp','c':'cap'};
            for(var k in m){
                var e=document.getElementById(k);
                var val=d[m[k]];
                if(e){e.textContent=(val===null||val===undefined)?'-':val;}
            }
            var cl=document.getElementById('celllist');
            if(cl){
                if(d.cellVolt && d.cellVolt.length){
                    cl.innerHTML='';
                    for(var k=0;k<d.cellVolt.length;k++){
                        var li=document.createElement('li');
                        li.textContent='Cell '+(k+1)+': '+d.cellVolt[k].toFixed(3)+' V'+(((d.balance||0)>>k)&1?' (balance)':'');
                        cl.appendChild(li);
                    }
                }else{
                    cl.innerHTML='<li class="muted">ยังไม่มีข้อมูล cell</li>';
                }
            }
        }).catch(()=>{});
    }
    load(); loadValues();
    setInterval(load, 3000);
    setInterval(loadValues, 3000);
    </script>
</body>
</html>
)rawliteral";

// -- Method declarations.
void handleRoot();
void display_update();
void clearEEPROM();
void reboot();
bool jkSend(const uint8_t frame[20]);
void connectToBms(const uint8_t mac[6]);
void jkDiscoverServices();
// -- Callback methods.
void wifiConnected();
void configSaved();
bool formValidator(iotwebconf::WebRequestWrapper *webRequestWrapper);

// ---------- helper อ่านค่า little-endian จาก payload ----------
uint32_t leU32(const uint8_t *p, uint16_t off) { return (uint32_t)p[off] | ((uint32_t)p[off + 1] << 8) | ((uint32_t)p[off + 2] << 16) | ((uint32_t)p[off + 3] << 24); }
int32_t leI32(const uint8_t *p, uint16_t off) { return (int32_t)leU32(p, off); }
uint16_t leU16(const uint8_t *p, uint16_t off) { return (uint16_t)(p[off] | (p[off + 1] << 8)); }
int16_t leI16(const uint8_t *p, uint16_t off) { return (int16_t)leU16(p, off); }

// ---------- EEPROM ----------
// เรียก EEPROM.begin() ทุกครั้งก่อนใช้งาน เพราะ IotWebConf อาจเรียก EEPROM.end() หลังบันทึก config
bool loadSavedSuffix()
{
    EEPROM.begin(EEPROM_SIZE);
    if (EEPROM.read(BMS_EEPROM_ADDR) != BMS_EEPROM_MAGIC)
        return false;
    for (uint8_t i = 0; i < 3; i++)
        savedSuffix[i] = EEPROM.read(BMS_EEPROM_ADDR + 1 + i);
    return true;
}

void saveSuffix(const uint8_t mac[6])
{
    EEPROM.begin(EEPROM_SIZE);
    EEPROM.write(BMS_EEPROM_ADDR, BMS_EEPROM_MAGIC);
    // เก็บเฉพาะ 3 ไบต์ท้ายของ MAC (mac[0..2] = ไบต์ท้าย 3 ไบต์)
    for (uint8_t i = 0; i < 3; i++)
        EEPROM.write(BMS_EEPROM_ADDR + 1 + i, mac[i]);
    EEPROM.commit();
    memcpy(savedSuffix, mac, 3);
    hasSavedSuffix = true;
}

// ---------- แปลง MAC เป็นสตริง "aa:bb:cc:dd:ee:ff" (mac[5] = ไบต์แรก) ----------
String macToString(const uint8_t mac[6])
{
    char buf[18];
    snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
    return String(buf);
}

bool parseMacString(const String &s, uint8_t out[6])
{
    if (s.length() != 17)
        return false;
    uint8_t idx = 5; // ไบต์แรกของสตริง = mac[5]
    for (uint8_t i = 0; i < 6; i++)
    {
        int v = strtol(s.substring(i * 3, i * 3 + 2).c_str(), NULL, 16);
        out[idx--] = (uint8_t)v;
    }
    return true;
}

bool isSameSuffix(const uint8_t mac[6], const uint8_t suffix[3])
{
    return mac[0] == suffix[0] && mac[1] == suffix[1] && mac[2] == suffix[2];
}

// ---------- เพิ่มอุปกรณ์ลงรายการ (ถ้าซ้ำให้อัปเดต rssi) ----------
void addBmsToList(const String &name, const uint8_t mac[6], int8_t rssi, bool isJk)
{
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        if (memcmp(bmsList[i].mac, mac, 6) == 0)
        {
            bmsList[i].rssi = rssi;
            bmsList[i].isJk = isJk;
            if (name.length() > 0 && name != bmsList[i].name)
                bmsList[i].name = name;
            return;
        }
    }
    if (bmsCount >= MAX_BMS_LIST)
        return;
    BmsDevice &d = bmsList[bmsCount++];
    d.name = name;
    memcpy(d.mac, mac, 6);
    d.rssi = rssi;
    d.isJk = isJk;
}

// ---------- ตรวจว่าน่าจะเป็น BMS หรือไม่ (ใช้คัดรายการใน dropdown) ----------
// แสดงทุกอุปกรณ์ที่น่าจะเป็น BMS: ชื่อมี "jk" (JK BMS รุ่นใหม่, อ่านค่าได้), ชื่อมี "bms"
// (ยี่ห้ออื่น เช่น xiaoxiang จะขึ้น list ให้เห็น แต่โปรโตคอล JK อ่านค่าไม่ได้), หรือ advertise service FFE0
// คืนค่า true ถ้าน่าจะเป็น BMS (ขึ้น list) และกำหนด isJk = true ถ้าเป็น JK BMS ที่โปรโตคอลนี้คุยได้
bool looksLikeBms(const String &name, bool hasFfe0, bool &isJk)
{
    String lower = name;
    lower.toLowerCase();
    isJk = (lower.indexOf("jk") >= 0) || hasFfe0; // ชื่อมี jk หรือ advertise service FFE0 (UART bridge ของ JK)
    if (isJk)
        return true;
    if (lower.indexOf("bms") >= 0)
        return true; // BMS ยี่ห้ออื่น: ขึ้น list ให้เห็น แต่ไม่นับเป็น JK
    return false;
}

// ---------- ประกอบ notification เป็นเฟรมแล้ว decode ----------
void handleJkFrame(uint8_t type, const uint8_t *payload, uint16_t len)
{
    if (type == JK_TYPE_CELL && len >= 0xC2)
    {
        uint32_t cellMask = leU32(payload, 0x40);
        balanceMask = cellMask; // เก็บบิต balance ไว้แสดงผล
        cellCount = 0;
        while (cellMask)
        { // นับจำนวน bit ที่เป็น 1
            cellCount += cellMask & 1;
            cellMask >>= 1;
        }
        // แรงดันแต่ละ cell เริ่มที่ offset 0x04 (u16 little-endian หน่วย mV)
        // จำกัดไม่เกิน 30 cell เพื่อไม่ให้ล้ำเข้ามาที่ cellMask ที่ offset 0x40
        uint8_t n = cellCount;
        if (n > MAX_CELLS)
            n = MAX_CELLS;
        if (n > 30)
            n = 30;
        if (n > 0)
        {
            cellMin = NAN;
            cellMax = NAN;
            for (uint8_t i = 0; i < n; i++)
            {
                cellVolt[i] = leU16(payload, 0x04 + i * 2) / 1000.0;
                if (isnan(cellMin) || cellVolt[i] < cellMin)
                    cellMin = cellVolt[i];
                if (isnan(cellMax) || cellVolt[i] > cellMax)
                    cellMax = cellVolt[i];
            }
            cellDelta = cellMax - cellMin;
        }
        volt = leU32(payload, 0x90) / 1000.0;
        power = leI32(payload, 0x94) / 1000.0;
        curr = leI32(payload, 0x98) / 1000.0;
        temp = leI16(payload, 0x8A) / 10.0;
        soc = payload[0xA7];
        cap = leI32(payload, 0xA8) / 1000.0;
        lastCellMillis = millis();
        dataValid = true;
    }
    else if (type == JK_TYPE_DEVICE && len >= 0x10)
    {
        char buf[17];
        memcpy(buf, payload, 16);
        buf[16] = 0;
        deviceId = String(buf);
        deviceId = deviceId.substring(0, 16);
        int sp = deviceId.indexOf(' ');
        if (sp > 0)
            deviceId = deviceId.substring(0, sp);
        deviceId.trim();
    }
}

// หาตำแหน่ง header ถัดไป (เฟรมข้อมูลหรือ ACK) ตั้งแต่ตำแหน่ง from
int findNextHeader(const uint8_t *buf, uint16_t len, uint16_t from)
{
    for (uint16_t i = from; i + 4 <= len; i++)
    {
        bool isFrame = memcmp(buf + i, JK_FRAME_HEADER, 4) == 0;
        bool isAck = memcmp(buf + i, JK_ACK_HEADER, 4) == 0;
        if (isFrame || isAck)
            return i;
    }
    return -1;
}

void feedRx(const uint8_t *data, uint16_t len)
{
    // ต่อข้อมูลใหม่ต่อท้าย buffer
    if (rxLen + len > JK_RX_BUFFER_SIZE)
        rxLen = 0; // buffer เต็ม -> ทิ้งทั้งหมด
    if (len > JK_RX_BUFFER_SIZE)
        return;
    memcpy(rxBuffer + rxLen, data, len);
    rxLen += len;

    // ตัดเฟรมที่ header ถัดไป (เฟรมไม่มี length field)
    while (rxLen >= 8)
    {
        int start = -1;
        for (uint16_t i = 0; i + 4 <= rxLen; i++)
        {
            if (memcmp(rxBuffer + i, JK_FRAME_HEADER, 4) == 0)
            {
                start = i;
                break;
            }
        }
        if (start < 0)
        {
            // ไม่พบ header: เก็บ 3 ไบต์ท้ายไว้ อาจเป็น header ที่ถูกตัดขาด
            if (rxLen > 3)
            {
                memmove(rxBuffer, rxBuffer + rxLen - 3, 3);
                rxLen = 3;
            }
            break;
        }
        if (start > 0)
        {
            memmove(rxBuffer, rxBuffer + start, rxLen - start);
            rxLen -= start;
        }
        int nxt = findNextHeader(rxBuffer, rxLen, 4);
        if (nxt < 0)
            break; // เฟรมยังไม่ครบ รอ notification ถัดไป
        uint16_t segLen = nxt;
        // ตรวจ checksum: ผลรวมทุกไบต์ยกเว้นไบต์สุดท้าย & 0xFF
        uint8_t sum = 0;
        for (uint16_t i = 0; i < segLen - 1; i++)
            sum += rxBuffer[i];
        if (sum == rxBuffer[segLen - 1])
        {
            handleJkFrame(rxBuffer[4], rxBuffer + 6, segLen - 7);
        }
        else
        {
            Serial.println("[BLE] bad frame (checksum)");
        }
        // ทิ้งเฟรมนี้ไป (ถ้า checksum ผิดก็ทิ้งเช่นกัน)
        memmove(rxBuffer, rxBuffer + segLen, rxLen - segLen);
        rxLen -= segLen;
    }
}

// ---------- BLE callbacks ----------
void notifyCB(NimBLERemoteCharacteristic *pCharacteristic, uint8_t *pData, size_t length, bool isNotify)
{
    (void)pCharacteristic;
    (void)isNotify;
    feedRx(pData, (uint16_t)length);
}

// เมื่อเชื่อมต่อสำเร็จ (เรียกจาก NimBLE host task): ตั้ง flag ให้ loop ทำ service discovery
// ไม่ควรเรียก getService()/subscribe() ภายใน callback นี้เพราะอาจ deadlock กับ host task
void onConnect(NimBLEClient *pClient)
{
    (void)pClient;
    Serial.println("[BLE] connected, discovering services in loop...");
    needDiscover = true;
}

// ทำ service discovery + subscribe (เรียกจาก loop เท่านั้น)
void jkDiscoverServices()
{
    needDiscover = false;
    if (!pClient || !pClient->isConnected())
    {
        connecting = false;
        return;
    }
    NimBLERemoteService *pSvc = pClient->getService(JK_SERVICE_UUID);
    if (pSvc == NULL)
    {
        Serial.println("[BLE] service FFE0 not found");
        pClient->disconnect();
        return;
    }
    pChar = pSvc->getCharacteristic(JK_CHAR_UUID);
    if (pChar == NULL)
    {
        Serial.println("[BLE] characteristic FFE1 not found");
        pClient->disconnect();
        return;
    }
    if (!pChar->subscribe(true, notifyCB, true))
    {
        if (!pChar->subscribe(true, notifyCB, false))
        {
            Serial.println("[BLE] subscribe failed");
            pClient->disconnect();
            return;
        }
    }
    bmsConnected = true;
    connecting = false;
    connectedAddr = macToString(targetMac);
    // หาชื่อจากรายการที่สแกนเจอ
    connectedName = "";
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        if (memcmp(bmsList[i].mac, targetMac, 6) == 0)
        {
            connectedName = bmsList[i].name;
            break;
        }
    }
    if (connectedName == "")
        connectedName = "JK BMS";
    Serial.println("[BLE] connected to " + connectedName + " [" + connectedAddr + "]");
    // ส่งคำสั่งแรก: device info (BMS จะเริ่มสตรีม cell info หลังจากนี้)
    jkSend(JK_GET_DEVICE_INFO);
    jkSend(JK_GET_CELL_INFO);
    lastReqMillis = millis();
    lastCellMillis = millis();
}

void onDisconnect(NimBLEClient *pClient, int reason)
{
    // ข้ามถ้าเป็น client เก่าที่ถูกแทนที่ด้วยการเชื่อมต่อใหม่แล้ว
    if (pClient != NULL && pClient != ::pClient)
    {
        Serial.println("[BLE] old client disconnected, ignored");
        return;
    }
    Serial.println("[BLE] disconnected, reason=" + String(reason));
    bmsConnected = false;
    connecting = false;
    needDiscover = false;
    dataValid = false;
    pChar = NULL;
    rxLen = 0;
    connectedName = "";
    connectedAddr = "";
    volt = curr = power = temp = cap = soc = NAN;
    lastScanMillis = millis() - JK_RESCAN_INTERVAL; // ให้เริ่มสแกนใหม่ทันทีใน loop
}

void onConnectFail(NimBLEClient *pClient, int reason)
{
    if (pClient != NULL && pClient != ::pClient)
    {
        Serial.println("[BLE] old client connect failed, ignored");
        return;
    }
    Serial.println("[BLE] connect failed, reason=" + String(reason));
    connecting = false;
    needDiscover = false;
    bmsConnected = false;
    pChar = NULL;
    lastScanMillis = millis() - JK_RESCAN_INTERVAL; // ให้เริ่มสแกนใหม่ทันทีใน loop
}

class JkClientCallbacks : public NimBLEClientCallbacks
{
    void onConnect(NimBLEClient *pClient) override { ::onConnect(pClient); }
    void onDisconnect(NimBLEClient *pClient, int reason) override { ::onDisconnect(pClient, reason); }
    void onConnectFail(NimBLEClient *pClient, int reason) override { ::onConnectFail(pClient, reason); }
};

JkClientCallbacks clientCB;

// รับเหตุการณ์จากการสแกน (ใช้ debug สาเหตุที่สแกนจบ)
class JkScanCallbacks : public NimBLEScanCallbacks
{
    void onScanEnd(const NimBLEScanResults &scanResults, int reason) override
    {
        Serial.println("[BLE] onScanEnd reason=" + String(reason) + " count=" + String(scanResults.getCount()));
    }
};
JkScanCallbacks scanCB;

// ---------- เริ่มสแกน BLE (ไม่บล็อก loop) ----------
void startScan()
{
    if (scanning || !pScan)
        return;
    pScan->clearResults();
    // ไม่ล้าง bmsList: สะสมรายชื่อ BMS ที่เคยเจอไว้ เพื่อให้ dropdown มีรายการให้เลือก
    // แม้รอบสแกนปัจจุบันจะไม่เจออุปกรณ์ (BMS บางตัว advertise ไม่สม่ำเสมอ)
    pScan->setActiveScan(true);
    pScan->setInterval(100);
    pScan->setWindow(99);
    pScan->setDuplicateFilter(false); // ปิดกรองซ้ำในระดับ controller (ให้เจออุปกรณ์ที่ advertise ไม่สม่ำเสมอ)
    bool ok = pScan->start(JK_SCAN_TIME_SEC, false);
    if (!ok)
    {
        // host ยังไม่พร้อม (เช่น BLE_HS_ENOTSYNCED / EBUSY) -> ลองใหม่ใน loop หลัง 1 วินาที
        Serial.println("[BLE] scan start failed");
        lastScanMillis = millis() - JK_RESCAN_INTERVAL + 1000;
        return;
    }
    scanning = true;
    lastScanMillis = millis();
    Serial.println("[BLE] scan start");
}

// ---------- สแกนเสร็จ: สร้างรายการ BMS แล้วเชื่อมต่ออัตโนมัติถ้าตรงกับค่าที่บันทึกไว้ ----------
void finishScan()
{
    scanning = false;
    NimBLEScanResults results = pScan->getResults();
    Serial.println("[BLE] scan done, " + String(results.getCount()) + " devices total");
    for (int i = 0; i < results.getCount(); i++)
    {
        const NimBLEAdvertisedDevice *dev = results.getDevice(i);
        String name = "";
        if (dev->haveName())
            name = String(dev->getName().c_str());
        uint8_t mac[6];
        memcpy(mac, dev->getAddress().getBase()->val, 6);
        bool hasFfe0 = dev->isAdvertisingService(NimBLEUUID(JK_SERVICE_UUID));
        Serial.println("  " + macToString(mac) + "  " + (name.length() ? name : "(no name)") + "  " + String(dev->getRSSI()) + " dBm" + (hasFfe0 ? "  [FFE0]" : ""));
        bool isJk = false;
        if (looksLikeBms(name, hasFfe0, isJk))
        {
            addBmsToList(name.length() ? name : "(no name)", mac, dev->getRSSI(), isJk);
        }
    }
    pScan->clearResults(); // คืนหน่วยความจำ
    Serial.println("[BLE] found " + String(bmsCount) + " BMS");
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        Serial.println("  " + macToString(bmsList[i].mac) + "  " + bmsList[i].name + "  " + String(bmsList[i].rssi) + " dBm" + (bmsList[i].isJk ? "" : "  [not JK]"));
    }

    if (bmsConnected || connecting)
        return;

    if (hasSavedSuffix)
    {
        // auto-connect: เทียบ 3 ไบต์ท้ายของ MAC กับค่าที่บันทึกไว้ใน EEPROM
        for (uint8_t i = 0; i < bmsCount; i++)
        {
            if (isSameSuffix(bmsList[i].mac, savedSuffix))
            {
                Serial.println("[BLE] saved BMS found -> auto connect " + macToString(bmsList[i].mac));
                connectToBms(bmsList[i].mac);
                break;
            }
        }
    }
    else
    {
        // ยังไม่เคยเลือก BMS ใน EEPROM: ถ้าเจอ JK BMS แค่ตัวเดียว ให้เชื่อมต่อตัวนั้นเลย
        // (ชั่วคราวเท่านั้น ไม่บันทึก EEPROM — ผู้ใช้ต้องเลือกเองจากหน้าเว็บเพื่อจำถาวร)
        uint8_t jkCount = 0, jkIdx = 0;
        for (uint8_t i = 0; i < bmsCount; i++)
        {
            if (bmsList[i].isJk)
            {
                jkCount++;
                jkIdx = i;
            }
        }
        if (jkCount == 1)
        {
            Serial.println("[BLE] no saved BMS, only 1 JK BMS found -> auto connect (not saved) " + macToString(bmsList[jkIdx].mac));
            connectToBms(bmsList[jkIdx].mac);
        }
    }
}

// ---------- เริ่มเชื่อมต่อ BMS (async, ไม่บล็อก loop) ----------
void connectToBms(const uint8_t mac[6])
{
    if (connecting)
        return;
    if (pClient)
    {
        if (pClient->isConnected())
            pClient->disconnect();
        NimBLEDevice::deleteClient(pClient);
        pClient = NULL;
    }
    pChar = NULL;
    rxLen = 0;
    bmsConnected = false;
    dataValid = false;

    pClient = NimBLEDevice::createClient();
    // setConnectTimeout() รับหน่วยเป็น "มิลลิวินาที" (ส่งเข้า ble_gap_connect() เป็นระยะเวลารอจนเจออุปกรณ์เป้าหมาย)
    // ต้องส่ง 10000 (10 วินาที) ตรง ๆ ห้ามหาร 1000 (ได้ 10 ms ทำให้เชื่อมต่อ BMS ที่ advertise ไม่ถี่ไม่ติด)
    pClient->setConnectTimeout(JK_CONNECT_TIMEOUT);
    pClient->setConnectRetries(JK_CONNECT_RETRIES); // BMS บางครั้งตอบ connect ไม่ติดในครั้งแรก
    pClient->setClientCallbacks(&clientCB, false);
    memcpy(targetMac, mac, 6);
    connecting = true;
    connectStartMillis = millis();
    // asyncConnect = true -> return ทันที, ผลลัพธ์จะมาทาง callback onConnect / onConnectFail
    bool ok = pClient->connect(NimBLEAddress(mac, BLE_ADDR_PUBLIC), true, true, true);
    if (!ok)
    {
        Serial.println("[BLE] connect start failed");
        connecting = false;
        NimBLEDevice::deleteClient(pClient);
        pClient = NULL;
    }
    else
    {
        Serial.println("[BLE] connecting to " + macToString(mac) + " ...");
    }
}

// ---------- ส่งคำสั่งขอข้อมูล ----------
bool jkSend(const uint8_t frame[20])
{
    if (!bmsConnected || !pChar)
        return false;
    if (pChar->writeValue(frame, 20, true))
        return true;
    return pChar->writeValue(frame, 20, false); // ถ้า write-with-response ไม่ได้ ลองแบบไม่ต้องการ response
}

// ---------- เลือก BMS จากหน้าเว็บ: บันทึก 3 ไบต์ท้ายลง EEPROM แล้วเชื่อมต่อ ----------
void handleSelectBms()
{
    String addr = server.arg("addr");
    uint8_t mac[6];
    if (!server.hasArg("addr") || !parseMacString(addr, mac))
    {
        server.send(200, "text/plain", "MAC address ไม่ถูกต้อง");
        return;
    }
    String name = "";
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        if (memcmp(bmsList[i].mac, mac, 6) == 0)
        {
            name = bmsList[i].name;
            break;
        }
    }
    saveSuffix(mac);
    Serial.println("[WEB] select BMS " + name + " " + addr + " -> saved suffix to EEPROM");
    connectToBms(mac);
    server.send(200, "text/html", "<html><body><p>บันทึกและกำลังเชื่อมต่อ <b>" + name + "</b> (" + addr + ")</p><script>setTimeout(function(){location.href='/';},2000);</script></body></html>");
}

void handleRescan()
{
    startScan();
    server.send(200, "text/html", "<html><body>กำลังสแกนหา BMS...<script>setTimeout(function(){location.href='/';},6000);</script></body></html>");
}

// ---------- JSON สำหรับหน้าเว็บ ----------
void handleBmsJson()
{
    String s = "{";
    s += "\"connected\":" + String(bmsConnected ? 1 : 0);
    s += ",\"connecting\":" + String(connecting ? 1 : 0);
    s += ",\"valid\":" + String(dataValid ? 1 : 0);
    s += ",\"name\":\"" + connectedName + "\"";
    s += ",\"addr\":\"" + connectedAddr + "\"";
    s += ",\"saved\":" + String(hasSavedSuffix ? 1 : 0);
    String savedAddr = "";
    if (hasSavedSuffix)
    {
        // แสดงเฉพาะ 3 ไบต์ท้ายที่จำได้ (ไม่ได้เก็บ MAC เต็ม)
        char buf[12];
        snprintf(buf, sizeof(buf), "..:%02x:%02x:%02x", savedSuffix[2], savedSuffix[1], savedSuffix[0]);
        savedAddr = String(buf);
    }
    s += ",\"saved_addr\":\"" + savedAddr + "\"";
    s += ",\"cur\":\"" + (bmsConnected ? connectedAddr : (connecting ? macToString(targetMac) : String(""))) + "\"";
    s += ",\"scanning\":" + String(scanning ? 1 : 0);
    String scanstate = scanning ? "กำลังสแกนหา BMS..." : (bmsConnected ? "เชื่อมต่อแล้ว" : "สแกนใหม่อัตโนมัติทุก 15 วินาที เมื่อยังไม่เชื่อมต่อ");
    s += ",\"scanstate\":\"" + scanstate + "\"";
    s += ",\"list\":[";
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        if (i)
            s += ",";
        String nm = bmsList[i].name;
        nm.replace("\\", "\\\\");
        nm.replace("\"", "\\\"");
        s += "{\"a\":\"" + macToString(bmsList[i].mac) + "\",\"n\":\"" + nm + "\",\"r\":" + String(bmsList[i].rssi) + "}";
    }
    s += "]}";
    server.send(200, "application/json", s);
}

void handleBmsValues()
{
    String s = "{";
    s += "\"volt\":" + (isnan(volt) ? String("null") : String(volt, 2));
    s += ",\"curr\":" + (isnan(curr) ? String("null") : String(curr, 2));
    s += ",\"power\":" + (isnan(power) ? String("null") : String(power, 1));
    s += ",\"soc\":" + (isnan(soc) ? String("null") : String(soc, 0));
    s += ",\"temp\":" + (isnan(temp) ? String("null") : String(temp, 1));
    s += ",\"cap\":" + (isnan(cap) ? String("null") : String(cap, 2));
    s += ",\"cellCount\":" + String(cellCount);
    s += ",\"cellMin\":" + (isnan(cellMin) ? String("null") : String(cellMin, 3));
    s += ",\"cellMax\":" + (isnan(cellMax) ? String("null") : String(cellMax, 3));
    s += ",\"cellDelta\":" + (isnan(cellDelta) ? String("null") : String(cellDelta, 3));
    s += ",\"balance\":" + String(balanceMask);
    s += ",\"cellVolt\":[";
    for (uint8_t i = 0; i < cellCount && i < MAX_CELLS; i++)
    {
        if (i)
            s += ",";
        s += String(cellVolt[i], 3);
    }
    s += "]";
    s += "}";
    server.send(200, "application/json", s);
}

// ลงทะเบียนตัวแปร MQTT แบบ dynamic: c1..cN ตามจำนวน cell จริงที่อ่านได้จาก BMS
// (6 ค่าหลัก + cell ต้องไม่เกิน 32 ตัวแปร ซึ่งเป็นขอบเขตของ Cynoiot)
void updateCellVariables()
{
    uint8_t n = cellCount;
    if (n > MAX_CELL_VARS)
        n = MAX_CELL_VARS;
    if (n == 0 || n == registeredCells)
        return;

    String keyname[6 + MAX_CELL_VARS];
    keyname[0] = "v";
    keyname[1] = "i";
    keyname[2] = "p";
    keyname[3] = "soc";
    keyname[4] = "t";
    keyname[5] = "cap";
    for (uint8_t i = 0; i < n; i++)
        keyname[6 + i] = "c" + String(i + 1);
    numVariables = 6 + n;
    iot.setkeyname(keyname, numVariables);
    registeredCells = n;
    Serial.println("[MQTT] publish " + String(numVariables) + " variables (cells=" + String(n) + ")");
}

// ---------- ตั้งค่า CynoIOT ----------
void iotSetup()
{
    numVariables = 6;
    String keyname[numVariables] = {"v", "i", "p", "soc", "t", "cap"};
    iot.setkeyname(keyname, numVariables);

    const uint8_t version = 1;      // เวอร์ชั่นโปรเจคนี้
    iot.setTemplate("jk_bms", version); // เลือกเทมเพลตแดชบอร์ด

    Serial.println("ClinetID:" + String(iot.getClientId()));
}

void setup()
{
    Serial.begin(115200);

    //------Display LOGO at start------
    if (!oled.begin())
        Serial.println("[OLED] init FAILED (I2C 0x3C at SDA=5/SCL=6 ไม่ตอบ) - จอจะไม่แสดง แต่ระบบทำงานต่อ");
    else
        Serial.println("[OLED] init OK (72x40 @ SDA=5/SCL=6)");
    oled.clearDisplay();
    oled.drawBitmap((OLED_WIDTH - 33) / 2, 0, logo_bmp, 33, 30, 1); // call the drawBitmap function and pass it the array from above
    oled.setTextSize(1);
    oled.setTextColor(OLED_WHITE);
    oled.setCursor(0, 32);
    oled.print(" CYNOIOT");
    oled.display();

    // for clear eeprom jump GPIO0 to GND
    pinMode(RSTPIN, INPUT_PULLUP);
    if (digitalRead(RSTPIN) == false)
    {
        delay(1000);
        if (digitalRead(RSTPIN) == false)
        {
            oled.clearDisplay();
            oled.setCursor(0, 0);
            oled.print("Clear All data\n rebooting");
            oled.display();
            delay(1000);
            clearEEPROM();
        }
    }

    login.addItem(&emailParam);
    iotWebConf.addParameterGroup(&login);
    iotWebConf.setConfigSavedCallback(&configSaved);
    iotWebConf.setFormValidator(&formValidator);
    iotWebConf.getApTimeoutParameter()->visible = false;
    iotWebConf.setWifiConnectionCallback(&wifiConnected);

    // ---------- BLE (init ก่อน WiFi ตามคำแนะนำของ Espressif เรื่อง coexistence บน C3) ----------
    // หมายเหตุ: ต้อง init() ก่อนเรียก API อื่นของ NimBLE ไม่งั้นจะ crash (null callback)
    NimBLEDevice::init(thingName);
    pScan = NimBLEDevice::getScan();
    pScan->setScanCallbacks(&scanCB, false);

    // อ่าน 3 ไบต์ท้ายของ MAC ที่บันทึกไว้ (ถ้ามี) แล้วเริ่มสแกนหา BMS ใน loop
    hasSavedSuffix = loadSavedSuffix();
    if (hasSavedSuffix)
    {
        Serial.println("[EEPROM] saved BMS suffix: " + String(savedSuffix[2], HEX) + ":" + String(savedSuffix[1], HEX) + ":" + String(savedSuffix[0], HEX));
    }
    Serial.println("[WATCHDOG] past reboots: " + String([]() { uint32_t n; EEPROM.begin(EEPROM_SIZE); EEPROM.get(WD_EEPROM_ADDR, n); return n; }()));
    // เริ่มสแกนรอบแรกใน loop() หลัง WiFi เริ่มทำงานแล้ว (BLE กับ WiFi ใช้ radio ร่วมกัน)
    lastScanMillis = millis() - JK_RESCAN_INTERVAL;

    // -- Define how to handle updateServer calls.
    iotWebConf.setupUpdateServer(
        [](const char *updatePath)
        {
            httpUpdater.setup(&server, updatePath);
        },
        [](const char *userName, char *password)
        {
            httpUpdater.updateCredentials(userName, password);
        });

    // -- Initializing the configuration.
    iotWebConf.init();

    // -- Set up required URL handlers on the web server.
    server.on("/", handleRoot);
    server.on("/config", []
              { iotWebConf.handleConfig(); });
    server.on("/selectbms", handleSelectBms);
    server.on("/rescan", handleRescan);
    server.on("/bmsjson", handleBmsJson);
    server.on("/bmsvalues", handleBmsValues);
    server.on("/cleareeprom", clearEEPROM);
    server.on("/reboot", reboot);
    server.onNotFound([]()
                      { iotWebConf.handleNotFound(); });

    Serial.println("Ready.");

    iotSetup();
}

void loop()
{
    iotWebConf.doLoop();
    server.handleClient();
    iot.handle();

    // กำลังสแกนอยู่? เมื่อสแกนเสร็จให้สร้างรายการ (ไม่บล็อก loop)
    if (scanning && !pScan->isScanning())
    {
        finishScan();
    }

    // เชื่อมต่อสำเร็จ (จาก callback) -> ทำ service discovery + subscribe ที่นี่
    if (needDiscover)
    {
        jkDiscoverServices();
    }

    // ถ้าเชื่อมต่อนานเกินไปโดยไม่มี callback ให้ยกเลิกและลองใหม่ (ยาวกว่าเวลารวมของ NimBLE: timeout × (retries+1))
    if (connecting && millis() - connectStartMillis > JK_CONNECT_WATCHDOG)
    {
        Serial.println("[BLE] connect timeout");
        connecting = false;
        needDiscover = false;
        if (pClient)
        {
            // deleteClient จะยกเลิกการเชื่อมต่อที่ค้างอยู่ด้วย (ถ้าเชื่อมแล้วจะ disconnect ก่อน)
            NimBLEDevice::deleteClient(pClient);
            pClient = NULL;
        }
        pChar = NULL;
        lastScanMillis = millis() - JK_RESCAN_INTERVAL; // ให้สแกนใหม่ทันที
    }

    // ยังไม่เชื่อมต่อ: สแกนหา BMS ใหม่เป็นระยะ (เพื่อหา BMS ที่บันทึกไว้ และอัปเดต dropdown)
    if (!scanning && !bmsConnected && !connecting && millis() - lastScanMillis >= JK_RESCAN_INTERVAL)
    {
        startScan();
    }

    // เชื่อมต่อแล้ว: ขอข้อมูล / ส่งขึ้นเว็บทุก 5 วินาที
    unsigned long now = millis();
    if (now - previousMillis >= JK_POLL_INTERVAL)
    {
        previousMillis = now;
        // watchdog: เคยออนไลน์แล้วแต่ MQTT หลุดนานเกิน 10 นาที (ทั้งที่ WiFi ต่ออยู่) -> รีบูตกู้ TLS/stack
        if (iot.status())
        {
            mqttEverConnected = true;
            lastMqttOkMillis = now;
        }
        else if (mqttEverConnected && now - lastMqttOkMillis > JK_MQTT_WATCHDOG)
        {
            uint32_t n;
            EEPROM.begin(EEPROM_SIZE);
            EEPROM.get(WD_EEPROM_ADDR, n);
            EEPROM.put(WD_EEPROM_ADDR, n + 1);
            EEPROM.commit();
            Serial.println("[WATCHDOG] MQTT down > 10 min while WiFi up, rebooting (#" + String(n + 1) + ")");
            delay(100);
            ESP.restart();
        }
        if (bmsConnected)
        {
            // BMS สตรีม cell info มาเองทุก ~1 วินาที ถ้าไม่ได้เฟรมนาน 15 วินาที ให้ส่งคำสั่งเตือน
            if (!dataValid || now - lastCellMillis > JK_CELL_TIMEOUT)
            {
                Serial.println("[BLE] no cell data, send request");
                jkSend(JK_GET_CELL_INFO);
            }
            if (dataValid && now - lastCellMillis <= JK_CELL_TIMEOUT)
            {
                updateCellVariables();
                float val[numVariables];
                val[0] = volt;
                val[1] = curr;
                val[2] = power;
                val[3] = soc;
                val[4] = temp;
                val[5] = cap;
                for (uint8_t i = 0; i < registeredCells; i++)
                    val[6 + i] = cellVolt[i];
                iot.update(val);
                Serial.println("V=" + String(volt, 3) + " I=" + String(curr, 3) + " P=" + String(power, 1) + " SOC=" + String(soc, 0) + " T=" + String(temp, 1) + " cells=" + String(cellCount) + " dV=" + String(cellDelta * 1000, 0) + "mV");
            }
            else
            {
                Serial.println("[BLE] connected but no data");
            }
        }
        display_update();
    }
}

// ---- ฟังก์ชันแสดงผลฝ่านจอ OLED (72x40, ฟอนต์ 6x8 => 12 ตัวอักษร/บรรทัด, 5 บรรทัด) ----
void display_update()
{
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setCursor(0, 0);

    if (bmsConnected && dataValid)
    {
        // ไอคอนแบตเตอรี่แนวตั้งฝั่งซ้าย (เหมือนในมือถือ) ระดับการเติม = SOC
        uint8_t pct = 0;
        if (!isnan(soc))
        {
            pct = (uint8_t)roundf(soc);
            if (pct > 100)
                pct = 100;
        }
        oled.drawRect(5, 8, 16, 30, 1); // ตัวแบต x5-20, y8-37
        oled.fillRect(9, 5, 6, 4, 1);   // ขั้วบน
        uint8_t fh = pct * 28 / 100;    // ความสูงของส่วนเติมในช่อง y9-36 (28px)
        if (fh > 0)
            oled.fillRect(7, 37 - fh, 12, fh, 1);

        // เปอร์เซ็นต์แบตตัวใหญ่ฝั่งขวา
        oled.setTextSize(2);
        if (soc >= 99.5f)
        {
            oled.setTextSize(1);
            oled.setCursor(35, 12);
            oled.print("100%");
        }
        else
        {
            char buf[8];
            snprintf(buf, sizeof(buf), "%.0f%%", soc);
            oled.setCursor(29, 12);
            oled.print(buf);
        }
        // กำลังไฟใต้เปอร์เซ็นต์ (ไม่มีทศนิยม)
        oled.setTextSize(1);
        char line[12];
        snprintf(line, sizeof(line), "%+.0fW", power);
        oled.setCursor(46 - strlen(line) * 3, 30);
        oled.print(line);
    }
    else if (bmsConnected)
    {
        oled.println("BMS connected");
        oled.println("waiting data...");
    }
    else if (connecting)
    {
        oled.println("BMS");
        oled.println("connecting..");
    }
    else
    {
        // ไม่เชื่อมต่อ: แสดงสถานะการสแกน + BMS ที่บันทึกไว้ใน EEPROM (3 ไบต์ท้าย)
        oled.println("-BMS-");
        if (scanning)
        {
            oled.println("scanning..");
        }
        else if (bmsCount == 0)
        {
            oled.println("no BMS found");
        }
        else
        {
            oled.printf("found %d BMS\n", bmsCount);
        }
        if (hasSavedSuffix)
        {
            oled.printf("saved ..%02X:%02X:%02X\n", savedSuffix[2], savedSuffix[1], savedSuffix[0]);
            oled.print("waiting..");
        }
        else
        {
            oled.println("no saved BMS");
            oled.print("select on web");
        }
    }

    // display status
    iotwebconf::NetworkState curr_state = iotWebConf.getState();
    if (curr_state == iotwebconf::NotConfigured || curr_state == iotwebconf::ApMode)
        oled.drawBitmap(OLED_WIDTH - 9, 0, wifi_ap, 9, 8, 1);
    else if (curr_state == iotwebconf::Connecting)
    {
        if (t_connecting == 1)
        {
            oled.drawBitmap(OLED_WIDTH - 8, 0, wifi_on, 8, 8, 1);
            t_connecting = 0;
        }
        else
        {
            t_connecting = 1;
        }
    }
    else if (curr_state == iotwebconf::OnLine)
    {
        if (iot.status())
        {
            oled.drawBitmap(OLED_WIDTH - 8, 0, wifi_on, 8, 8, 1);
        }
        else
        {
            oled.drawBitmap(OLED_WIDTH - 8, 0, wifi_nointernet, 8, 8, 1);
        }
    }
    else if (curr_state == iotwebconf::OffLine)
        oled.drawBitmap(OLED_WIDTH - 8, 0, wifi_off, 8, 8, 1);

    // แจ้งเตือนสถานะ (แทนที่หน้าจอชั่วคราว)
    if (iot.noti != "" && displaytime == 0)
    {
        displaytime = 3;
        noti = iot.noti;
        iot.noti = "";
    }

    // ตรวจสถานะ wifi ที่เปลี่ยน (เหมือนเทมเพลต)
    if (curr_state == iotwebconf::Boot)
    {
        prev_state = curr_state;
    }
    else if (curr_state == iotwebconf::NotConfigured)
    {
        if (prev_state == iotwebconf::Boot)
        {
            displaytime = 5;
            prev_state = curr_state;
            noti = "-State-\n\nno config\nstay in\nAP Mode";
        }
    }
    else if (curr_state == iotwebconf::ApMode)
    {
        if (prev_state == iotwebconf::Boot)
        {
            displaytime = 5;
            prev_state = curr_state;
            noti = "-State-\n\nAP Mode\nfor 30 sec";
        }
        else if (prev_state == iotwebconf::Connecting)
        {
            displaytime = 5;
            prev_state = curr_state;
            noti = "-State-\n\nX  can't\nconnect\nwifi\ngo AP Mode";
        }
        else if (prev_state == iotwebconf::OnLine)
        {
            displaytime = 10;
            prev_state = curr_state;
            noti = "-State-\n\nX  wifi\ndisconnect\ngo AP Mode";
        }
    }
    else if (curr_state == iotwebconf::Connecting)
    {
        if (prev_state == iotwebconf::ApMode)
        {
            displaytime = 5;
            prev_state = curr_state;
            noti = "-State-\n\nwifi\nconnecting";
        }
        else if (prev_state == iotwebconf::OnLine)
        {
            displaytime = 10;
            prev_state = curr_state;
            noti = "-State-\n\nX  wifi\ndisconnect\nreconnecting";
        }
    }
    else if (curr_state == iotwebconf::OnLine)
    {
        if (prev_state == iotwebconf::Connecting)
        {
            displaytime = 5;
            prev_state = curr_state;
            noti = "-State-\n\nwifi\nconnect\nsuccess\n" + String(WiFi.RSSI()) + " dBm";
        }
    }

    if (displaytime)
    {
        displaytime--;
        oled.clearDisplay();
        oled.setCursor(0, 0);
        oled.print(noti);
        Serial.println(noti);
    }

    oled.display();
}

void handleRoot()
{
    // -- Let IotWebConf test and handle captive portal requests.
    if (iotWebConf.handleCaptivePortal())
    {
        // -- Captive portal request were already served.
        return;
    }

    String s = FPSTR(htmlTemplate);
    s.replace("%STATE%", String(iotWebConf.getState()));          // Replace state placeholder
    s.replace("%THING_NAME%", String(iotWebConf.getThingName())); // Replace device name
    s.replace("%EMAIL%", String(emailParamValue));                // Replace email
    s.replace("%SSID%", String(iotWebConf.getSSID()));            // Replace SSID
    s.replace("%RSSI%", String(WiFi.RSSI()));                     // Replace RSSI
    s.replace("%ESP_ID%", String(iot.getClientId()));             // Replace ESP ID
    s.replace("%VERSION%", String(IOTVERSION));                   // Replace version

    server.send(200, "text/html", s);
}

void configSaved()
{
    Serial.println("Configuration was updated.");
}

void wifiConnected()
{
    Serial.println("WiFi was connected.");
    MDNS.begin(iotWebConf.getThingName());
    MDNS.addService("http", "tcp", 80);

    Serial.printf("Ready! Open http://%s.local in your browser\n", String(iotWebConf.getThingName()).c_str());
    if ((String)emailParamValue != "")
    {
        // เริ่มเชื่อมต่อ หลังจากต่อไวไฟได้
        Serial.println("login");
        iot.connect((String)emailParamValue);
    }
}

bool formValidator(iotwebconf::WebRequestWrapper *webRequestWrapper)
{
    Serial.println("Validating form.");
    bool valid = true;
    return valid;
}

void clearEEPROM()
{
    EEPROM.begin(EEPROM_SIZE);
    // write a 0 to all bytes of the EEPROM
    for (int i = 0; i < EEPROM_SIZE; i++)
    {
        EEPROM.write(i, 0);
    }
    EEPROM.commit();
    EEPROM.end();
    server.send(200, "text/plain", "Clear all data\nrebooting");
    delay(1000);
    ESP.restart();
}

void reboot()
{
    server.send(200, "text/plain", "rebooting");
    delay(1000);
    ESP.restart();
}
