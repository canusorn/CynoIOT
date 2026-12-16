/*
   -Xiaoxiang BMS (BLE)-
   บอร์ด: ESP32-C3 0.42" OLED (SDA=GPIO5, SCL=GPIO6, I2C 0x3C)
   เชื่อมต่อ Xiaoxiang Smart BMS (8-24S, โมดูล BLE ชิป TI CC2541) ผ่าน Bluetooth LE
   service FFF0 / notify FFF1 (BMS -> ESP32) / write FFF2 (ESP32 -> BMS)
   อ่านอย่างเดียว (read-only) ไม่มีคำสั่งตั้งค่า / balance / ปิด FET
   ส่งขึ้น cynoiot.com: v/i/p/soc/t/cap + c1..cN
   (แรงดันราย cell เป็นตัวแปร dynamic ตามจำนวน cell จริงของ BMS)

   วิธีใช้:
   1. เปิดหน้าเว็บของอุปกรณ์ (http://xiaoxiang_bms.local) หน้าแรกจะมี dropdown รายชื่อ BMS ที่สแกนเจอ
   2. เลือก BMS แล้วกด "เชื่อมต่อ" -> บันทึก 3 ไบต์ท้ายของ MAC address ลง EEPROM
   3. ตอนรีสตาร์ท อุปกรณ์จะสแกนหา BMS แล้วเทียบ 3 ไบต์ท้ายกับค่าใน EEPROM ถ้าตรงกันจะเชื่อมต่อให้เอง
   4. ถ้าอยากเปลี่ยน BMS ให้กด "สแกนใหม่" แล้วเลือกตัวใหม่จาก dropdown
   5. ถ้ายังไม่เคยเลือก (ไม่มีค่าใน EEPROM) และสแกนเจอ Xiaoxiang BMS แค่ตัวเดียว จะเชื่อมต่อตัวนั้นให้เลย
      แต่จะไม่บันทึกลง EEPROM (ต้องเลือกจากหน้าเว็บเพื่อจำถาวร)

   หมายเหตุ: Xiaoxiang BMS ต่อได้ครั้งละ 1 อุปกรณ์ ถ้าแอปมือถือต่ออยู่ต้องปิดแอปก่อน

   โปรโตคอล (ตรวจกับ BMS จริงแล้ว ตรงกับ kolins-cz/Smart-BMS-Bluetooth-ESP32):
     คำสั่ง (ESP32 -> BMS)  : DD A5 <cmd> <len> <data...> <chkH> <chkL> 77
     ตอบกลับ (BMS -> ESP32) : DD <cmd> <status> <len> <data...> <chkH> <chkL> 77
     checksum 16 bit = 0x10000 - ผลรวม(cmd+len+data) ส่งแบบ big-endian
     status 0x00 = สำเร็จ, 0x80 = ปฏิเสธ (checksum/คำสั่งผิด)
     cmd 0x03 = ข้อมูลพื้นฐาน (แรงดัน กระแส ความจุ SOC สถานะ MOS อุณหภูมิ)
     cmd 0x04 = แรงดันแต่ละ cell (u16 big-endian หน่วย mV)
     ข้อมูลทุกฟิลด์เป็น big-endian (ต่างจาก JK BMS ที่เป็น little-endian)
     BMS ไม่สตรีมเอง ต้อง poll ทุก 2 วินาที สลับ cmd 0x03 -> 0x04

   บอร์ด ESP32-C3 0.42" OLED (จอ SSD1306 72x40 ที่ I2C 0x3C):
   GPIO0  - RESET (จัมเปอร์กับ GND ตอนเปิดเครื่องเพื่อล้าง EEPROM)
   SDA    - GPIO5
   SCL    - GPIO6

   ต้องติดตั้งไลบรารี: IotWebConf (canusorn/IotWebConf-iotbundle),
   Adafruit GFX Library, MQTT (ไม่ต้องมี Adafruit_SSD1306 — ไฟล์นี้มี driver SSD1306 72x40 ในตัว)
   ใช้ BLE ผ่าน Bluedroid (BLEDevice.h — มากับ ESP32 core ไม่ต้องติดตั้งเพิ่ม)

   หมายเหตุสำคัญด้านสถาปัตยกรรม (จากการทดสอบกับบอร์ดจริง ESP32-C3 rev 0.4):
   1. ไม่ใช้ NimBLE-Arduino — NimBLE สร้าง connection กับ BMS (โมดูล CC2541) ไม่สำเร็จเลย
      (BLE_HS_ETIMEOUT ทุกครั้ง แม้ RSSI ดี แม้ปิด WiFi แม้ปรับพารามิเตอร์) ส่วน Bluedroid เชื่อมติดปกติ
   2. ต้อง connect BLE ก่อนเริ่ม WiFi เสมอ (bootstrap-first) — เมื่อ WiFi driver ถูก init แล้ว
      การ connect จะล้มเหลวเสมอ (ทั้ง NimBLE และ Bluedroid) จึงสแกน+เชื่อมใน setup ก่อน iotWebConf.init()
   3. เมื่อ BLE หลุดต้อง reconnect แบบ bleQuiet: หยุด WiFi แบบสมบูรณ์ (esp_wifi_deinit) ระงับ IotWebConf/เว็บ/MQTT
      เริ่ม BLE stack ใหม่ แล้วสแกน+เชื่อม จึงค่อยเปิด WiFi กลับ (WiFi.mode(WIFI_STA) จะ esp_wifi_init ใหม่ให้เอง)
   4. ต้องใช้ UUID 128-bit เต็มรูปแบบ (BLEUUID("fff0") แบบสั้นบน Bluedroid ตีความผิด ทำให้หา service ไม่เจอ)

   คอมไพล์ด้วยบอร์ด "ESP32C3 Dev Module" เลือก USB CDC On Boot = Enabled, Partition Scheme = Huge APP
*/

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error "ตัวอย่างนี้สำหรับบอร์ด ESP32-C3 เท่านั้น (ต้องใช้ BLE + จอ 0.42 OLED)"
#endif

#include <WiFi.h>
#include <esp_wifi.h>        // esp_wifi_deinit ระหว่าง reconnect BLE (บน C3 WiFi/BT แชร์วิทยุ)
#include <NetworkClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPUpdateServer.h>
#include <EEPROM.h>
#include <Wire.h>

#include <Adafruit_GFX.h>     // Adafruit GFX library by Adafruit (ใช้เป็น base ของ driver จอในไฟล์นี้)
#include <cynoiot.h>          // CynoIOT by IoTbundle
#include <BLEDevice.h>        // Bluedroid BLE (มากับ ESP32 core)
#include <BLEUtils.h>
#include <BLEClient.h>
#include <BLEScan.h>

// IoTWebconfrom https://github.com/canusorn/IotWebConf-iotbundle
#include <IotWebConf.h>
#include <IotWebConfUsing.h>

// ---------- Xiaoxiang BMS BLE (โมดูล CC2541 service FFF0) ----------
// หมายเหตุ: ต้องใช้ UUID 128-bit เต็มรูปแบบ เพราะ BLEUUID(String) ของ Bluedroid ตีความสตริงสั้น "fff0" เป็น 128-bit ผิดรูป
#define XX_SERVICE_UUID "0000ff00-0000-1000-8000-00805f9b34fb"     // FFF0
#define XX_CHAR_NOTIFY_UUID "0000ff01-0000-1000-8000-00805f9b34fb" // FFF1 (BMS -> ESP32, notify)
#define XX_CHAR_WRITE_UUID "0000ff02-0000-1000-8000-00805f9b34fb"  // FFF2 (ESP32 -> BMS, write)

// byte ควบคุมเฟรม
#define XX_FRAME_START 0xDD
#define XX_FRAME_END 0x77
#define XX_FLAG_REQUEST 0xA5
#define XX_STATUS_OK 0x00
#define XX_STATUS_REJECTED 0x80

// คำสั่งอ่านข้อมูล (ไม่มี data -> เฟรมคำสั่งยาว 7 ไบต์: DD A5 cmd 00 chkH chkL 77)
#define XX_CMD_BASIC_INFO 0x03
#define XX_CMD_CELL_VOLTAGES 0x04
#define XX_REQUEST_LEN 7
#define XX_RESPONSE_HEADER_LEN 4 // DD cmd status len

#define XX_SCAN_TIME_SEC 6          // ระยะเวลาสแกน BLE แต่ละรอบ (วินาที)
#define XX_RESCAN_INTERVAL 15000UL  // สแกนใหม่ทุก 15 วินาทีเมื่อยังไม่เชื่อมต่อ
#define XX_REQUEST_INTERVAL 2000UL  // ถาม BMS ทุก 2 วินาที (Xiaoxiang ไม่สตรีมเอง ต้อง poll)
#define XX_REPLY_TIMEOUT 1500UL     // ถ้าส่งคำสั่งแล้วไม่ตอบใน 1.5 วินาที ถือว่าคำสั่งหาย
#define XX_PUBLISH_INTERVAL 5000UL  // ส่งค่าขึ้นเว็บ / อัปเดตจอทุก 5 วินาที
#define XX_DATA_TIMEOUT 15000UL     // ถ้าไม่ได้ข้อมูลใหม่นาน 15 วินาที ถือว่าข้อมูลค้าง
#define XX_MQTT_WATCHDOG 600000UL   // ถ้า MQTT หลุดนานเกิน 10 นาที (ทั้งที่ WiFi ต่ออยู่) ให้รีบูตกู้ TLS/stack
#define WD_EEPROM_ADDR (EEPROM_SIZE - 8) // จุดเก็บจำนวนครั้งที่ watchdog รีบูต (ท้าย EEPROM เลี่ยง config ของ IotWebConf)
#define XX_CONNECT_TIMEOUT 10000UL  // เวลาสูงสุดของการ connect 1 ครั้ง (ส่งเข้า Bluedroid connect(), หน่วย ms)
#define XX_FIRST_REQUEST_DELAY 500UL // รอหลัง subscribe ก่อนส่งคำสั่งแรก (โมดูลบางตัวต้องให้เวลา)

#define MAX_BMS_LIST 10
#define MAX_CELLS 32     // Xiaoxiang รองรับ 8-32S
#define MAX_CELL_VARS 26 // ตัวแปร MQTT: 6 ค่าหลัก + 26 cell = 32 (ขอบเขตตัวแปรของ Cynoiot)
#define XX_RX_BUFFER_SIZE 512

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

const char thingName[] = "xiaoxiang_bms";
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
    uint8_t mac[6]; // mac[0]=ไบต์สุดท้ายของ MAC ที่แสดง, mac[5]=ไบต์แรก (ตาม convention เดิมของไฟล์นี้)
    uint8_t addrType; // BLE address type จาก scan (0=public, 1=random) ต้องใช้ให้ตรงตอน connect ไม่งั้นจะ timeout
    int8_t rssi;
    bool isXx; // true = Xiaoxiang BMS (โปรโตคอลนี้อ่านค่าได้), false = BMS ยี่ห้ออื่นที่ขึ้น list ให้เห็นเท่านั้น
};

BmsDevice bmsList[MAX_BMS_LIST];
uint8_t bmsCount = 0;

BLEScan *pScan = NULL;
BLEClient *pClient = NULL;
BLERemoteCharacteristic *pNotifyChar = NULL; // FFF1 (BMS -> ESP32)
BLERemoteCharacteristic *pWriteChar = NULL;  // FFF2 (ESP32 -> BMS)
volatile bool scanDone = false;   // สแกนรอบล่าสุดจบแล้ว (ตั้งจาก scan complete callback)
BLEScanResults scanResults;       // ผลสแกนล่าสุด (คัดลอกมาใน callback)
bool haveScanResults = false;

bool scanning = false;       // กำลังสแกน BLE
bool connecting = false;     // กำลังพยายามเชื่อมต่อ (ช่วง bleQuiet — WiFi ปิดอยู่)
bool wantConnect = false;    // มีคำสั่งขอเชื่อมต่อค้างไว้ (loop จะประมวลผลแบบ blocking ใน bleQuiet)
bool bleQuiet = false;       // ช่วงเงียบวิทยุ: ปิด WiFi + ระงับ IotWebConf/เว็บ/MQTT เพื่อให้ BLE connect สำเร็จ
bool bmsConnected = false;   // เชื่อมต่อ BMS สำเร็จ (subscribe แล้ว)
bool hasSavedSuffix = false; // มีค่า BMS ที่บันทึกไว้ใน EEPROM
bool dataValid = false;      // ได้รับเฟรมข้อมูลที่ถูกต้องแล้ว
uint8_t savedSuffix[3];      // 3 ไบต์ท้ายของ MAC ที่บันทึกไว้
uint8_t targetMac[6];        // MAC ของ BMS ที่กำลังจะเชื่อมต่อ
uint8_t targetAddrType = 0; // address type ของ BMS ที่กำลังจะเชื่อมต่อ (จาก scan)
String connectedName = "";
String connectedAddr = "";

// ค่าที่อ่านได้จาก BMS
float volt = NAN, curr = NAN, power = NAN, temp = NAN, cap = NAN, soc = NAN;
float nominalCap = NAN;  // ความจุพาดหมาย (Ah)
float tempMax = NAN;     // อุณหภูมิสูงสุดของเซนเซอร์ทั้งหมด (°C)
float cellMin = NAN, cellMax = NAN, cellDelta = NAN;
float cellVolt[MAX_CELLS]; // แรงดันแต่ละ cell (V)
uint8_t cellCount = 0;
uint8_t registeredCells = 0; // จำนวนตัวแปร c1..cN ที่ลงทะเบียนกับ Cynoiot แล้ว
bool mqttEverConnected = false;     // เคยต่อ MQTT สำเร็จแล้วหรือยัง (ตั้งแต่บูต)
unsigned long lastMqttOkMillis = 0; // เวลาล่าสุดที่ MQTT ออนไลน์
uint8_t ntcCount = 0;
uint8_t mosChargeOn = 0, mosDischargeOn = 0; // สถานะ MOS (1 = เปิด)
uint16_t protectionBits = 0; // bitfield การป้องกัน (0 = ไม่มีการป้องกันทำงาน)
uint32_t balanceBits = 0;     // bitfield cell ที่กำลัง balance (bit n = cell n+1)
uint16_t cycleCount = 0;
float firmwareVer = NAN;
String productionDate = "";
String deviceId = "";

// ---------- state machine การขอข้อมูล ----------
// Xiaoxiang ไม่สตรีมข้อมูลเอง ต้องถามทุกครั้ง: ส่ง cmd 0x03 -> พอได้คำตอบส่ง cmd 0x04 -> ขึ้นรอบใหม่เมื่อครบ XX_REQUEST_INTERVAL
volatile uint8_t pendingCmd = 0; // คำสั่งที่รอคำตอบอยู่ (0 = ว่าง) เขียนจาก notify callback
volatile uint8_t nextCmd = 0;    // คำสั่งถัดไปที่ต้องส่ง (ตั้งจาก callback แล้วให้ loop เป็นผู้ส่งจริง กัน deadlock กับ host task)
unsigned long pendingMillis = 0; // เวลาที่ส่งคำสั่งล่าสุด
uint8_t replyFailCount = 0;

// buffer สำหรับประกอบ notification ย่อย ๆ เป็นเฟรมเดียว (เข้าถึงจาก 2 task -> ต้อง lock ด้วย rxMux)
uint8_t rxBuffer[XX_RX_BUFFER_SIZE];
uint16_t rxLen = 0;
portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;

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
    <title>CynoIoT Xiaoxiang BMS</title>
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
        <h1>CynoIoT Xiaoxiang BMS</h1>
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
            <li>อุณหภูมิ: <span id="t">-</span> &deg;C (สูงสุด <span id="tmax">-</span> &deg;C)</li>
            <li>ความจุคงเหลือ: <span id="c">-</span> / <span id="cn">-</span> Ah</li>
            <li>Cell: <span id="cells">-</span></li>
            <li>Cell min/max/delta: <span id="cmin">-</span> / <span id="cmax">-</span> / <span id="cdelta">-</span> V</li>
            <li>MOS: <span id="mos">-</span></li>
            <li>การป้องกัน: <span id="prot">-</span></li>
            <li>รอบชาร์จ: <span id="cyc">-</span> &nbsp; เฟิร์มแวร์: <span id="fw">-</span> &nbsp; ผลิต: <span id="date">-</span></li>
        </ul>
        <ul id="celllist" style="font-size:13px;line-height:1.6"></ul>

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
            var m={'v':'volt','i':'curr','p':'power','soc':'soc','t':'temp','c':'cap','tmax':'tempMax','cn':'nominalCap',
                   'cells':'cellCount','cmin':'cellMin','cmax':'cellMax','cdelta':'cellDelta','cyc':'cycleCount','fw':'firmware','date':'date'};
            for(var k in m){
                var e=document.getElementById(k);
                var val=d[m[k]];
                if(e){e.textContent=(val===null||val===undefined)?'-':val;}
            }
            var fmt=(a)=>{return (a===null||a===undefined)?'-':a;};
            document.getElementById('mos').textContent=(d.mos===null||d.mos===undefined)?'-':('ชาร์จ '+(d.mos&1?'ON':'OFF')+' / คาย '+(d.mos&2?'ON':'OFF'));
            document.getElementById('prot').textContent=fmt(d.protection);
            var cl=document.getElementById('celllist');
            if(cl){
                if(d.cellVolt && d.cellVolt.length){
                    cl.innerHTML='';
                    for(var k=0;k<d.cellVolt.length;k++){
                        var li=document.createElement('li');
                        li.textContent='Cell '+(k+1)+': '+d.cellVolt[k].toFixed(3)+' V'+((d.balanceBits>>k)&1?' (balance)':'');
                        cl.appendChild(li);
                    }
                }else{cl.innerHTML='';}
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
bool xxSend(uint8_t cmd);
void connectToBms(const uint8_t mac[6], uint8_t addrType);
bool xxDiscoverServices();
bool connectBlocking(BLEAdvertisedDevice *dev);
void scanCompleteCB(BLEScanResults results);
void afterConnectAttempt(bool success);
void xxPoll();
void handleBmsJson();
void handleBmsValues();
String protectionText();
void parseBasicInfo(const uint8_t *d, uint16_t len);
void parseCellVoltages(const uint8_t *d, uint16_t len);
void handleXxFrame(uint8_t cmd, uint8_t status, const uint8_t *data, uint16_t len);
// -- Callback methods.
void wifiConnected();
void configSaved();
bool formValidator(iotwebconf::WebRequestWrapper *webRequestWrapper);

// ---------- helper อ่านค่า big-endian จาก payload (Xiaoxiang ใช้ big-endian ทุกฟิลด์) ----------
uint16_t beU16(const uint8_t *p, uint16_t off) { return (uint16_t)((p[off] << 8) | p[off + 1]); }
int16_t beI16(const uint8_t *p, uint16_t off) { return (int16_t)beU16(p, off); }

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
    // เก็บเฉพาะ 3 ไบต์แรกของ MAC (mac[0..2] = ไบต์แรกที่แสดงผล)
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
    snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(buf);
}

bool parseMacString(const String &s, uint8_t out[6])
{
    if (s.length() != 17)
        return false;
    uint8_t idx = 0; // ไบต์แรกของสตริง = mac[0] (convention เดียวกับ finishScan/macToString)
    for (uint8_t i = 0; i < 6; i++)
    {
        int v = strtol(s.substring(i * 3, i * 3 + 2).c_str(), NULL, 16);
        out[idx++] = (uint8_t)v;
    }
    return true;
}

bool isSameSuffix(const uint8_t mac[6], const uint8_t suffix[3])
{
    return mac[0] == suffix[0] && mac[1] == suffix[1] && mac[2] == suffix[2];
}

// ---------- เพิ่มอุปกรณ์ลงรายการ (ถ้าซ้ำให้อัปเดต rssi) ----------
void addBmsToList(const String &name, const uint8_t mac[6], uint8_t addrType, int8_t rssi, bool isXx)
{
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        if (memcmp(bmsList[i].mac, mac, 6) == 0)
        {
            bmsList[i].rssi = rssi;
            bmsList[i].isXx = isXx;
            bmsList[i].addrType = addrType;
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
    d.addrType = addrType;
    d.rssi = rssi;
    d.isXx = isXx;
}

// ---------- ตรวจว่าน่าจะเป็น BMS หรือไม่ (ใช้คัดรายการใน dropdown) ----------
// แสดงทุกอุปกรณ์ที่น่าจะเป็น BMS: ชื่อมี "xiaoxiang" หรือ advertise service FFF0 นับเป็น Xiaoxiang (อ่านค่าได้)
// ชื่อมี "bms" แต่ไม่ใช่ Xiaoxiang (เช่น JK, JBD) ขึ้น list ให้เห็น แต่โปรโตคอลนี้อ่านค่าไม่ได้
bool looksLikeBms(const String &name, bool hasFff0, bool &isXx)
{
    String lower = name;
    lower.toLowerCase();
    isXx = (lower.indexOf("xiaoxiang") >= 0) || hasFff0;
    if (isXx)
        return true;
    if (lower.indexOf("bms") >= 0)
        return true; // BMS ยี่ห้ออื่น: ขึ้น list ให้เห็น แต่ไม่นับเป็น Xiaoxiang
    return false;
}

// ---------- decode เฟรมที่ตรวจ checksum ผ่านแล้ว ----------
// data = ช่วง data ของเฟรม (ไม่รวม header / checksum / 0x77), len = ค่าในช่อง length
void handleXxFrame(uint8_t cmd, uint8_t status, const uint8_t *data, uint16_t len)
{
    if (status != XX_STATUS_OK)
    {
        Serial.printf("[BLE] BMS rejected cmd 0x%02X (status 0x%02X)\n", cmd, status);
        if (pendingCmd == cmd)
            pendingCmd = 0; // ไม่ต้องรอคำตอบอื่น ให้เริ่มรอบใหม่
        return;
    }
    if (cmd == XX_CMD_BASIC_INFO && len >= 23)
        parseBasicInfo(data, len);
    else if (cmd == XX_CMD_CELL_VOLTAGES && len >= 2)
        parseCellVoltages(data, len);
}

// cmd 0x03: ข้อมูลพื้นฐาน (ทุกฟิลด์ big-endian)
//  0-1  u16 แรงดันรวม ×10 mV         2-3  i16 กระแส ×10 mA (+ ชาร์จ / - คาย)
//  4-5  u16 ความจุคงเหลือ ×10 mAh    6-7  u16 ความจุพาดหมาย ×10 mAh
//  8-9  u16 จำนวนรอบ                 10-11 u16 วันผลิต (ปี>>9+2000, เดือน>>5&0F, วัน&1F)
//  12-13 u16 balance cell 1-16        14-15 u16 balance cell 17-32
//  16-17 u16 protection               18   u8 เวอร์ชันเฟิร์มแวร์ ÷10
//  19   u8 RSOC (%)                   20   u8 MOS (bit0 ชาร์จ, bit1 คาย)
//  21   u8 จำนวน cell                 22   u8 จำนวน NTC
//  23+  u16 × NTC อุณหภูมิ 0.1 K (÷10 - 273.15 -> °C)
void parseBasicInfo(const uint8_t *d, uint16_t len)
{
    volt = beU16(d, 0) * 10 / 1000.0;
    curr = beI16(d, 2) * 10 / 1000.0;
    power = volt * curr;
    cap = beU16(d, 4) * 10 / 1000.0;
    nominalCap = beU16(d, 6) * 10 / 1000.0;
    cycleCount = beU16(d, 8);
    uint16_t dateRaw = beU16(d, 10);
    char buf[11];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", ((dateRaw >> 9) + 2000), (dateRaw >> 5) & 0x0F, dateRaw & 0x1F);
    productionDate = String(buf);
    balanceBits = beU16(d, 12) | ((uint32_t)beU16(d, 14) << 16); // bit n = cell n+1 (คำแรก cell 1-16, คำที่สอง cell 17-32)
    protectionBits = beU16(d, 16);
    firmwareVer = d[18] / 10.0;
    soc = d[19];
    mosChargeOn = d[20] & 0x01;
    mosDischargeOn = d[20] & 0x02;
    cellCount = d[21];
    if (cellCount > MAX_CELLS)
        cellCount = MAX_CELLS;
    ntcCount = d[22];
    temp = NAN;
    tempMax = NAN;
    for (uint8_t i = 0; i < ntcCount && len >= (uint16_t)(23 + i * 2 + 2); i++)
    {
        float t = beU16(d, 23 + i * 2) / 10.0 - 273.15;
        if (i == 0)
            temp = t; // เซนเซอร์ตัวแรกเป็นค่าหลักที่ส่งขึ้นเว็บ
        if (isnan(tempMax) || t > tempMax)
            tempMax = t;
    }
    Serial.printf("[BMS] V=%.2f I=%.2f SOC=%.0f%% T=%.1f cells=%u ntc=%u\n", volt, curr, soc, temp, cellCount, ntcCount);
    if (pendingCmd == XX_CMD_BASIC_INFO)
    {
        pendingCmd = 0;
        nextCmd = XX_CMD_CELL_VOLTAGES; // ให้ loop ส่งคำสั่งถัดไป (ห้าม write จาก callback ของ host task)
    }
}

// cmd 0x04: แรงดันแต่ละ cell (u16 big-endian หน่วย mV) บางเฟิร์มแวร์ต่อท้าย balance bitmap 2 ไบต์
void parseCellVoltages(const uint8_t *d, uint16_t len)
{
    uint8_t n = len / 2;
    if (cellCount > 0 && cellCount < n)
        n = cellCount; // ตัด bitmap ที่ต่อท้าย (ถ้ามี) ให้เหลือเฉพาะจำนวน cell จริง
    if (n > MAX_CELLS)
        n = MAX_CELLS;
    cellMin = NAN;
    cellMax = NAN;
    for (uint8_t i = 0; i < n; i++)
    {
        cellVolt[i] = beU16(d, i * 2) / 1000.0;
        if (isnan(cellMin) || cellVolt[i] < cellMin)
            cellMin = cellVolt[i];
        if (isnan(cellMax) || cellVolt[i] > cellMax)
            cellMax = cellVolt[i];
    }
    if (cellCount == 0)
        cellCount = n;
    cellDelta = cellMax - cellMin;
    lastCellMillis = millis();
    dataValid = true;
    replyFailCount = 0;
    if (pendingCmd == XX_CMD_CELL_VOLTAGES)
        pendingCmd = 0;
}

// ---------- ประกอบ notification เป็นเฟรม (เฟรม Xiaoxiang มี length field จึงตัดตามความยาวได้แม่นยำ) ----------
// เฟรมตอบกลับ: DD <cmd> <status> <len> <data[len]> <chkH> <chkL> 77  รวมยาว 7 + len ไบต์
// notify callback ของ Bluedroid ทำงานใน task อื่น การแก้ rxBuffer/rxLen จึงต้องกัน race กับ loop (xxSend เคลียร์ rxLen)
// หลักการ: สกัดเฟรมสมบูรณ์ออกจาก buffer ภายใต้ spinlock แล้วตรวจ checksum/decode นอก lock
void feedRx(const uint8_t *data, uint16_t len)
{
    bool firstPass = true;
    while (true)
    {
        uint8_t frame[XX_RX_BUFFER_SIZE];
        uint16_t frameLen = 0;
        uint8_t fcmd = 0, fstatus = 0;
        bool haveFrame = false;

        portENTER_CRITICAL(&rxMux);
        if (firstPass)
        {
            firstPass = false;
            // ต่อข้อมูลใหม่ต่อท้าย buffer (รอบแรกเท่านั้น)
            if (rxLen + len > XX_RX_BUFFER_SIZE)
                rxLen = 0; // buffer เต็ม -> ทิ้งทั้งหมด
            if (len <= XX_RX_BUFFER_SIZE)
            {
                memcpy(rxBuffer + rxLen, data, len);
                rxLen += len;
            }
        }

        // สกัดเฟรมที่สมบูรณ์ 1 เฟรม (ถ้ามี) ออกจาก buffer
        while (rxLen >= XX_REQUEST_LEN)
        {
            // ข้ามไปหา 0xDD ตัวแรก (อาจเป็น header หรือข้อมูลที่เหลือจากเฟรมเสียหาย)
            uint16_t start = 0;
            while (start < rxLen && rxBuffer[start] != XX_FRAME_START)
                start++;
            if (start > 0)
            {
                memmove(rxBuffer, rxBuffer + start, rxLen - start);
                rxLen -= start;
            }
            if (rxLen < XX_REQUEST_LEN)
                break;

            uint8_t dlen = rxBuffer[3];
            uint16_t flen = XX_RESPONSE_HEADER_LEN + dlen + 3;
            if (flen > XX_RX_BUFFER_SIZE)
            {
                // ความยาวไม่สมเหตุผล -> 0-DD นี้ไม่ใช่ header จริง ข้ามไป 1 ไบต์
                memmove(rxBuffer, rxBuffer + 1, rxLen - 1);
                rxLen -= 1;
                continue;
            }
            if (rxLen < flen)
            {
                // เฟรมยังไม่ครบ: ถ้ามี 0-DD อื่นอยู่หลัง แปลว่าอันแรกเป็นข้อมูลปนมา -> ข้ามไปลองอันถัดไป
                uint16_t next = 1;
                while (next < rxLen && rxBuffer[next] != XX_FRAME_START)
                    next++;
                if (next < rxLen)
                {
                    memmove(rxBuffer, rxBuffer + next, rxLen - next);
                    rxLen -= next;
                    continue;
                }
                break; // ไม่มี 0-DD ถัดไป -> รอ notification ถัดไปให้เฟรมครบ
            }

            if (rxBuffer[flen - 1] != XX_FRAME_END)
            {
                // ปลายเฟรมไม่ใช่ 0x77 -> ไม่ใช่ header จริง ข้ามไป 1 ไบต์แล้วลองใหม่
                memmove(rxBuffer, rxBuffer + 1, rxLen - 1);
                rxLen -= 1;
                continue;
            }

            // เฟรมสมบูรณ์: คัดลอกออกมาแล้วตัดออกจาก buffer (จะตรวจ checksum นอก lock)
            memcpy(frame, rxBuffer, flen);
            frameLen = flen;
            fcmd = rxBuffer[1];
            fstatus = rxBuffer[2];
            memmove(rxBuffer, rxBuffer + flen, rxLen - flen);
            rxLen -= flen;
            haveFrame = true;
            break;
        }
        portEXIT_CRITICAL(&rxMux);

        if (!haveFrame)
            break; // ไม่มีเฟรมสมบูรณ์เหลือแล้ว

        // ตรวจ checksum และ decode นอก lock (0x10000 - ผลรวม(status+len+data) เก็บ 16 บิตล่าง big-endian)
        uint16_t sum = 0;
        for (uint16_t i = 2; i < frameLen - 3; i++)
            sum += frame[i];
        uint16_t expected = (uint16_t)(0x10000 - (uint32_t)sum);
        uint16_t got = ((uint16_t)frame[frameLen - 3] << 8) | frame[frameLen - 2];
        if (got == expected)
        {
            handleXxFrame(fcmd, fstatus, frame + XX_RESPONSE_HEADER_LEN, frameLen - XX_RESPONSE_HEADER_LEN - 3);
        }
        else
        {
            Serial.printf("[BLE] bad checksum (got 0x%04X expected 0x%04X)\n", got, expected);
        }
        // วนตรวจเฟรมถัดไปที่อาจอยู่ใน buffer อยู่แล้ว
    }
}

// ---------- BLE callbacks ----------
void notifyCB(BLERemoteCharacteristic *pCharacteristic, uint8_t *pData, size_t length, bool isNotify)
{
    (void)pCharacteristic;
    (void)isNotify;
    feedRx(pData, (uint16_t)length);
}

// ทำ service discovery + subscribe (เรียกจาก connectBlocking เท่านั้น — blocking)
// คืน true ถ้าพร้อมใช้งาน (เชื่อมต่อ + subscribe สำเร็จ)
bool xxDiscoverServices()
{
    if (!pClient || !pClient->isConnected())
    {
        return false;
    }
    BLERemoteService *pSvc = pClient->getService(BLEUUID(XX_SERVICE_UUID));
    if (pSvc == NULL)
    {
        Serial.println("[BLE] service FFF0 not found");
        return false;
    }
    pNotifyChar = pSvc->getCharacteristic(BLEUUID(XX_CHAR_NOTIFY_UUID));
    if (pNotifyChar == NULL)
    {
        Serial.println("[BLE] characteristic FFF1 (notify) not found");
        return false;
    }
    pWriteChar = pSvc->getCharacteristic(BLEUUID(XX_CHAR_WRITE_UUID));
    if (pWriteChar == NULL)
    {
        Serial.println("[BLE] characteristic FFF2 (write) not found");
        return false;
    }
    // สมัครรับ notification (notify จะเข้าที่ notifyCB ใน task ของ Bluedroid)
    pNotifyChar->registerForNotify(notifyCB);
    // ตั้ง MTU หลังเชื่อมสำเร็จ (เทียบเท่า bleblu: ห้ามตั้งก่อน connect — อาจกระทบการเชื่อมกับ CC2541)
    pClient->setMTU(517);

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
        connectedName = "Xiaoxiang BMS";
    Serial.println("[BLE] connected to " + connectedName + " [" + connectedAddr + "]");

    // อ่าน FFF1 ครั้งเดียวหลังเชื่อมต่อ: reference implementation (kolins-cz) ทำเช่นนี้ ไม่งั้นโมดูลบางตัวจะไม่ตอบ write แรก
    String v = pNotifyChar->readValue();
    Serial.println("[BLE] read FFF1: " + String(v.length()) + " bytes");
    // ส่งคำสั่งแรกใน loop หลังพักเล็กน้อย (XX_FIRST_REQUEST_DELAY)
    pendingCmd = 0;
    nextCmd = 0;
    replyFailCount = 0;
    portENTER_CRITICAL(&rxMux);
    rxLen = 0;
    portEXIT_CRITICAL(&rxMux);
    lastReqMillis = millis() - XX_REQUEST_INTERVAL + XX_FIRST_REQUEST_DELAY;
    lastCellMillis = millis();
    return true;
}

// ---------- หลังเชื่อมต่อเสร็จ ไม่ว่าสำเร็จหรือล้มเหลว: ล้างสถานะ ----------
void afterConnectAttempt(bool success)
{
    connecting = false;
    if (success)
        return;
    bmsConnected = false;
    pNotifyChar = NULL;
    pWriteChar = NULL;
    pendingCmd = 0;
    nextCmd = 0;
    portENTER_CRITICAL(&rxMux);
    rxLen = 0;
    portEXIT_CRITICAL(&rxMux);
    lastScanMillis = millis() - XX_RESCAN_INTERVAL; // ให้เริ่มสแกนใหม่ทันทีใน loop
}

// ---------- callback เมื่อบอร์ดปลายทางปลดการเชื่อมต่อเอง ----------
class XxClientCallbacks : public BLEClientCallbacks
{
    void onDisconnect(BLEClient *client) override
    {
        Serial.println("[BLE] disconnected by peer");
        bmsConnected = false;
        connecting = false;
        dataValid = false;
        pNotifyChar = NULL;
        pWriteChar = NULL;
        pendingCmd = 0;
        nextCmd = 0;
        connectedName = "";
        connectedAddr = "";
        volt = curr = power = temp = cap = soc = NAN;
        portENTER_CRITICAL(&rxMux);
        rxLen = 0;
        portEXIT_CRITICAL(&rxMux);
        lastScanMillis = millis() - XX_RESCAN_INTERVAL; // ให้เริ่มสแกนใหม่ทันทีใน loop
    }
};
XxClientCallbacks clientCB;

// ---------- เชื่อมต่อ BMS + service discovery + subscribe (blocking — เรียกในช่วง bleQuiet เท่านั้น) ----------
bool connectBlocking(BLEAdvertisedDevice *dev)
{
    Serial.println("[BLE] connecting to " + String(dev->getAddress().toString().c_str()) + " ...");

    // connect ด้วย device object จากผลสแกน (วิธีเดียวกับ bootstrap ที่พิสูจน์ว่าสำเร็จ)
    // connect แบบ address (BLEAddress) บนบอร์ดนี้ FAILED ทุกครั้ง
    bool ok = false;
    try
    {
        ok = pClient->connect(dev);
    }
    catch (std::exception &e)
    {
        Serial.println("[BLE] connect exception: " + String(e.what()));
    }
    catch (...)
    {
        Serial.println("[BLE] connect exception (unknown)");
    }
    Serial.println("[BLE] connect() -> " + String(ok ? "OK" : "FAILED"));
    if (!ok || !pClient->isConnected())
    {
        Serial.println("[BLE] connect failed or not connected");
        return false;
    }
    return xxDiscoverServices();
}

// ---------- สแกนเสร็จ (callback ของ Bluedroid ทำงานใน BT task -> ให้ loop เป็นผู้ประมวลผล) ----------
void scanCompleteCB(BLEScanResults results)
{
    scanResults = results;
    haveScanResults = true;
    scanDone = true;
}

// ---------- เริ่มสแกน BLE (ไม่บล็อก loop) ----------
void startScan()
{
    if (scanning || !pScan)
        return;
    // ไม่ล้าง bmsList: สะสมรายชื่อ BMS ที่เคยเจอไว้ เพื่อให้ dropdown มีรายการให้เลือก
    // แม้รอบสแกนปัจจุบันจะไม่เจออุปกรณ์ (BMS บางตัว advertise ไม่สม่ำเสมอ)
    pScan->setActiveScan(true);
    scanDone = false;
    haveScanResults = false;
    bool ok = pScan->start(XX_SCAN_TIME_SEC, scanCompleteCB, false);
    if (!ok)
    {
        // BT stack ยัง busy (เช่นเพิ่งจบ connect) -> ลองใหม่ใน loop หลัง 3 วินาที
        Serial.println("[BLE] scan start failed");
        lastScanMillis = millis() - XX_RESCAN_INTERVAL + 3000;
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
    Serial.println("[BLE] scan done, " + String(scanResults.getCount()) + " devices total");
    for (int i = 0; i < scanResults.getCount(); i++)
    {
        BLEAdvertisedDevice dev = scanResults.getDevice(i);
        String name = "";
        if (dev.haveName())
        {
            name = dev.getName();
            // บางอุปกรณ์ส่งชื่อมาพร้อมขยะ/ตัดขาด — เก็บเฉพาะตัวอักษรที่พิมพ์ได้ สุดที่ 20 ตัว
            String clean = "";
            for (unsigned int k = 0; k < name.length() && k < 20; k++)
            {
                char c = name.charAt(k);
                if (c >= 32 && c < 127)
                    clean += c;
            }
            name = clean;
        }
        // แปลง MAC ให้อยู่ในลำดับเดียวกับ convention ของไฟล์นี้ (mac[0] = ไบต์แรกที่แสดง, native ของ Bluedroid กลับลำดับ)
        uint8_t mac[6];
        uint8_t *native = dev.getAddress().getNative();
        for (uint8_t k = 0; k < 6; k++)
            mac[k] = native[5 - k];
        // ตรวจว่า advertise service FFF0 หรือไม่
        bool hasFff0 = false;
        if (dev.haveServiceUUID())
        {
            for (int s = 0; s < dev.getServiceUUIDCount(); s++)
                if (dev.getServiceUUID(s).equals(BLEUUID(XX_SERVICE_UUID)))
                    hasFff0 = true;
        }
        Serial.println("  " + macToString(mac) + "  " + (name.length() ? name : "(no name)") + "  " + String(dev.getRSSI()) + " dBm" + (hasFff0 ? "  [FFF0]" : ""));
        bool isXx = false;
        if (looksLikeBms(name, hasFff0, isXx))
        {
            addBmsToList(name.length() ? name : "(no name)", mac, dev.getAddress().getType(), dev.getRSSI(), isXx);
        }
    }
    Serial.println("[BLE] found " + String(bmsCount) + " BMS");
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        Serial.println("  " + macToString(bmsList[i].mac) + "  " + bmsList[i].name + "  " + String(bmsList[i].rssi) + " dBm" + (bmsList[i].isXx ? "" : "  [not Xiaoxiang]"));
    }

    if (bmsConnected || connecting)
        return;

    // ไม่เริ่ม connect ระหว่างสแกนรอบถัดไปยังไม่เริ่ม — หยุดสแกนระหว่างพยายามเชื่อมต่อ (ลดการแย่งวิทยุ)
    if (scanning)
        return;

    if (hasSavedSuffix)
    {
        // auto-connect: เทียบ 3 ไบต์ท้ายของ MAC กับค่าที่บันทึกไว้ใน EEPROM
        for (uint8_t i = 0; i < bmsCount; i++)
        {
            if (isSameSuffix(bmsList[i].mac, savedSuffix))
            {
                Serial.println("[BLE] saved BMS found -> auto connect " + macToString(bmsList[i].mac));
                connectToBms(bmsList[i].mac, bmsList[i].addrType);
                break;
            }
        }
    }
    else
    {
        // ยังไม่เคยเลือก BMS ใน EEPROM: ถ้าเจอ Xiaoxiang BMS แค่ตัวเดียว ให้เชื่อมต่อตัวนั้นเลย
        // (ชั่วคราวเท่านั้น ไม่บันทึก EEPROM — ผู้ใช้ต้องเลือกเองจากหน้าเว็บเพื่อจำถาวร)
        uint8_t xxCount = 0, xxIdx = 0;
        for (uint8_t i = 0; i < bmsCount; i++)
        {
            if (bmsList[i].isXx)
            {
                xxCount++;
                xxIdx = i;
            }
        }
        if (xxCount == 1)
        {
            Serial.println("[BLE] no saved BMS, only 1 Xiaoxiang BMS found -> auto connect (not saved) " + macToString(bmsList[xxIdx].mac));
            connectToBms(bmsList[xxIdx].mac, bmsList[xxIdx].addrType);
        }
    }
}

// ---------- เริ่มเชื่อมต่อ BMS (ตั้งคำสั่งค้างไว้ — loop จะเข้าช่วง bleQuiet แล้ว connect แบบ blocking) ----------
void connectToBms(const uint8_t mac[6], uint8_t addrType)
{
    if (connecting || wantConnect)
        return;
    if (pClient == NULL)
        pClient = BLEDevice::createClient();
    pClient->setClientCallbacks(&clientCB);
    memcpy(targetMac, mac, 6);
    targetAddrType = addrType;
    wantConnect = true;
    connecting = true;
    connectStartMillis = millis();
    // หยุดสแกนที่ยังค้าง (Bluedroid ไม่ยอม open ขณะ scan ทำงาน)
    if (pScan && pScan->isScanning())
        pScan->stop();
    scanning = false;
}

// ---------- ส่งคำสั่งอ่านข้อมูลไปที่ BMS (เฟรมคำสั่ง: DD A5 cmd 00 chkH chkL 77) ----------
// เรียกจาก loop เท่านั้น (ไม่ใช่จาก notify callback) เพราะ write-with-response รอผลจาก host task
bool xxSend(uint8_t cmd)
{
    if (!bmsConnected || !pWriteChar)
        return false;
    uint8_t frame[XX_REQUEST_LEN] = {XX_FRAME_START, XX_FLAG_REQUEST, cmd, 0x00, 0x00, 0x00, XX_FRAME_END};
    uint16_t sum = (uint16_t)(cmd + 0x00); // cmd + len + data (ไม่มี data)
    uint16_t chk = (uint16_t)(0x10000 - (uint32_t)sum);
    frame[4] = chk >> 8;
    frame[5] = chk & 0xFF;

    // Bluedroid writeValue คืนค่าเป็น void และ throw หากล้มเหลว จึงต้องครอบด้วย try/catch
    bool ok = false;
    try
    {
        pWriteChar->writeValue(frame, XX_REQUEST_LEN, true);
        ok = true;
    }
    catch (...)
    {
        try
        {
            pWriteChar->writeValue(frame, XX_REQUEST_LEN, false);
            ok = true;
        }
        catch (...)
        {
            ok = false;
        }
    }
    if (ok)
    {
        pendingCmd = cmd;
        pendingMillis = millis();
        lastReqMillis = pendingMillis;
        portENTER_CRITICAL(&rxMux);
        rxLen = 0; // ทิ้ง notification ค้างจากรอบก่อน
        portEXIT_CRITICAL(&rxMux);
        Serial.printf("[BLE] send cmd 0x%02X\n", cmd);
    }
    else
    {
        Serial.printf("[BLE] write cmd 0x%02X failed\n", cmd);
        replyFailCount++;
    }
    return ok;
}

// ---------- state machine การถามข้อมูล (เรียกทุกรอบของ loop) ----------
// ว่าง        : ครบ XX_REQUEST_INTERVAL แล้ว -> ส่ง cmd 0x03 (basic info)
// ได้ 0x03 แล้ว: callback ตั้ง nextCmd = 0x04 -> ส่งต่อทันที
// ได้ 0x04 แล้ว: ครบรอบ รอขึ้นรอบใหม่
// ไม่ตอบ     : เกิน XX_REPLY_TIMEOUT -> สลับโหมด write แล้วลองใหม่
void xxPoll()
{
    if (!bmsConnected)
        return;
    unsigned long now = millis();

    // ส่งคำสั่งถัดไปที่ callback ขอมา (ส่งจาก loop กันการแย่งทรัพยากร BLE กับ Bluedroid task)
    if (nextCmd)
    {
        uint8_t c = nextCmd;
        nextCmd = 0;
        if (!pendingCmd)
            xxSend(c);
        return;
    }

    if (pendingCmd)
    {
        if (now - pendingMillis >= XX_REPLY_TIMEOUT)
        {
            Serial.printf("[BLE] cmd 0x%02X no reply\n", pendingCmd);
            pendingCmd = 0;
            replyFailCount++;
            portENTER_CRITICAL(&rxMux);
            rxLen = 0;
            portEXIT_CRITICAL(&rxMux);
            lastReqMillis = now - XX_REQUEST_INTERVAL + 300; // ลองใหม่อีก ~300 ms
        }
        return;
    }

    if (now - lastReqMillis >= XX_REQUEST_INTERVAL)
        xxSend(XX_CMD_BASIC_INFO);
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
    uint8_t addrType = BLE_ADDR_PUBLIC; // ค่า default ถ้าไม่มีใน list (ปกติ BMS ที่เลือกจะอยู่ใน list จากการ scan)
    for (uint8_t i = 0; i < bmsCount; i++)
    {
        if (memcmp(bmsList[i].mac, mac, 6) == 0)
        {
            name = bmsList[i].name;
            addrType = bmsList[i].addrType;
            break;
        }
    }
    saveSuffix(mac);
    Serial.println("[WEB] select BMS " + name + " " + addr + " (addr type " + String(addrType) + ") -> saved suffix to EEPROM");
    connectToBms(mac, addrType);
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
    // ตัวแปรเดียวกับที่ส่งขึ้น CynoIOT (volt/curr/power/soc/temp/cap) + ข้อมูลเสริมของ Xiaoxiang สำหรับหน้าเว็บ
    String s = "{";
    s += "\"volt\":" + (isnan(volt) ? String("null") : String(volt, 2));
    s += ",\"curr\":" + (isnan(curr) ? String("null") : String(curr, 2));
    s += ",\"power\":" + (isnan(power) ? String("null") : String(power, 1));
    s += ",\"soc\":" + (isnan(soc) ? String("null") : String(soc, 0));
    s += ",\"temp\":" + (isnan(temp) ? String("null") : String(temp, 1));
    s += ",\"cap\":" + (isnan(cap) ? String("null") : String(cap, 2));
    s += ",\"tempMax\":" + (isnan(tempMax) ? String("null") : String(tempMax, 1));
    s += ",\"nominalCap\":" + (isnan(nominalCap) ? String("null") : String(nominalCap, 2));
    s += ",\"cellCount\":" + String(cellCount);
    s += ",\"cellMin\":" + (isnan(cellMin) ? String("null") : String(cellMin, 3));
    s += ",\"cellMax\":" + (isnan(cellMax) ? String("null") : String(cellMax, 3));
    s += ",\"cellDelta\":" + (isnan(cellDelta) ? String("null") : String(cellDelta, 3));
    s += ",\"mos\":" + String((mosChargeOn ? 1 : 0) | (mosDischargeOn ? 2 : 0));
    s += ",\"protection\":\"" + protectionText() + "\"";
    s += ",\"balanceBits\":" + String(balanceBits);
    s += ",\"cycleCount\":" + String(cycleCount);
    s += ",\"firmware\":" + (isnan(firmwareVer) ? String("null") : String(firmwareVer, 1));
    s += ",\"date\":\"" + productionDate + "\"";
    s += ",\"cellVolt\":[";
    for (uint8_t i = 0; i < cellCount && i < MAX_CELLS; i++)
    {
        if (i)
            s += ",";
        s += String(cellVolt[i], 3);
    }
    s += "]}";
    server.send(200, "application/json", s);
}

// ---------- แปลง protection bitfield เป็นข้อความ (bit ตาม README ของโปรโตคอล) ----------
String protectionText()
{
    if (protectionBits == 0)
        return "ไม่มี";
    String s = "";
    const char *names[13] = {"cell แรงดันเกิน", "cell แรงดันต่ำเกิน", "แพ็กแรงดันเกิน", "แพ็กแรงดันต่ำเกิน",
                             "ชาร์จอุณหภูมิสูงเกิน", "ชาร์จอุณหภูมิต่ำเกิน", "คายอุณหภูมิสูงเกิน", "คายอุณหภูมิต่ำเกิน",
                             "ชาร์จกระแสเกิน", "คายกระแสเกิน", "short circuit", "IC error", "MOS lock"};
    for (uint8_t i = 0; i < 13; i++)
    {
        if (protectionBits & (1 << i))
        {
            if (s.length())
                s += ", ";
            s += names[i];
        }
    }
    return s;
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

    const uint8_t version = 1;             // เวอร์ชั่นโปรเจคนี้
    iot.setTemplate("xiaoxiang_bms", version); // เลือกเทมเพลตแดชบอร์ด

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

    // ---------- BLE (Bluedroid) — ทำก่อน WiFi เสมอ ----------
    // พิสูจน์แล้ว: บน ESP32-C3 จังหวะสร้าง connection BLE จะล้มเหลวหาก WiFi driver ถูก init อยู่
    // (แม้ WiFi จะ stop แล้ว) จึงต้อง scan + connect ก่อนเริ่ม WiFi และตอน reconnect ต้อง esp_wifi_deinit จริง
    BLEDevice::init(thingName);
    pScan = BLEDevice::getScan();

    // อ่าน 3 ไบต์ท้ายของ MAC ที่บันทึกไว้ (ถ้ามี) แล้วสแกน + เชื่อมต่อ BMS ก่อนเริ่ม WiFi
    hasSavedSuffix = loadSavedSuffix();
    if (hasSavedSuffix)
    {
        Serial.println("[EEPROM] saved BMS suffix: " + String(savedSuffix[2], HEX) + ":" + String(savedSuffix[1], HEX) + ":" + String(savedSuffix[0], HEX));
    }
    else
    {
        Serial.println("[EEPROM] no saved BMS (เลือกจากหน้าเว็บเพื่อจำถาวร)");
    }
    Serial.println("[WATCHDOG] past reboots: " + String([]() { uint32_t n; EEPROM.begin(EEPROM_SIZE); EEPROM.get(WD_EEPROM_ADDR, n); return n; }()));

    // ---------- bootstrap: สแกน + เชื่อมต่อ BMS ก่อน WiFi (blocking ได้เพราะยังอยู่ใน setup) ----------
    {
        pScan->setActiveScan(true);
        Serial.println("[BLE] bootstrap scan (before WiFi start) ...");
        BLEScanResults *r = pScan->start(8, false);
        Serial.println("[BLE] bootstrap scan done, " + String(r->getCount()) + " devices");
        for (int i = 0; i < r->getCount() && i < 15; i++)
        {
            BLEAdvertisedDevice dev = r->getDevice(i);
            String nm = dev.haveName() ? dev.getName() : String("(no name)");
            Serial.println("  " + dev.getAddress().toString() + "  " + nm + "  " + String(dev.getRSSI()) + " dBm");
        }
        // เลือกเป้าหมาย: 3 ไบต์ท้ายตรงกับที่บันทึกไว้ หรือถ้ายังไม่เคยบันทึกและเจอ xiaoxiang ตัวเดียว
        BLEAdvertisedDevice *targetDev = NULL;
        bool found = false;
        int xxCount = 0, xxIdx = -1;
        for (int i = 0; i < r->getCount(); i++)
        {
            BLEAdvertisedDevice dev = r->getDevice(i);
            uint8_t *native = dev.getAddress().getNative();
            uint8_t mac[6];
            for (uint8_t k = 0; k < 6; k++)
                mac[5 - k] = native[k];
            if (hasSavedSuffix && isSameSuffix(mac, savedSuffix))
            {
                targetDev = new BLEAdvertisedDevice(dev); // คัดลอก object จากผลสแกน (ใช้ได้จนกว่าจะ clearResults)
                found = true;
                break;
            }
            String nm = dev.haveName() ? dev.getName() : String("");
            bool isXx = false;
            if (looksLikeBms(nm, false, isXx) && isXx)
            {
                xxCount++;
                xxIdx = i;
            }
        }
        if (!found && !hasSavedSuffix && xxCount == 1)
        {
            BLEAdvertisedDevice dev = r->getDevice(xxIdx);
            targetDev = new BLEAdvertisedDevice(dev);
            found = true;
        }
        if (found && targetDev != NULL)
        {
            uint8_t *native = targetDev->getAddress().getNative();
            uint8_t mac[6];
            for (uint8_t k = 0; k < 6; k++)
                mac[5 - k] = native[k];
            memcpy(targetMac, mac, 6);
            targetAddrType = targetDev->getAddress().getType();
            connecting = true;
            connectStartMillis = millis();
            pClient = BLEDevice::createClient();
            pClient->setClientCallbacks(&clientCB);
            // connect แบบเดียวกับที่พิสูจน์ว่าสำเร็จ: ส่ง device object จากผลสแกน + ไม่ตั้ง MTU ก่อนเชื่อม
            // (MTU 517 จะตั้งหลังเชื่อมสำเร็จใน xxDiscoverServices)
            bool ok = false;
            try
            {
                ok = pClient->connect(targetDev);
            }
            catch (...)
            {
                ok = false;
            }
            Serial.println("[BLE] bootstrap connect() -> " + String(ok ? "OK" : "FAILED"));
            bool ready = false;
            if (ok && pClient->isConnected())
                ready = xxDiscoverServices();
            bmsConnected = ready;
            connecting = false;
            if (!ready)
                afterConnectAttempt(false);
            delete targetDev;
        }
        else
        {
            Serial.println("[BLE] no BMS found at bootstrap (จะสแกนหาใหม่ใน loop)");
        }
        pScan->clearResults();
    }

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
    if (!bleQuiet)
    {
        iotWebConf.doLoop();
        server.handleClient();
        iot.handle();
    }

    // สแกนเสร็จ (จาก scanCompleteCB) -> ประมวลผลรายการที่นี่
    if (scanning && scanDone)
    {
        finishScan();
    }

    // คำสั่งขอเชื่อมต่อ: เข้าช่วง bleQuiet — ปิด WiFi แบบสมบูรณ์ (esp_wifi_deinit) + เริ่ม BLE stack ใหม่
    // (พิสูจน์แล้ว: หลัง WiFi driver ถูก init แล้ว การ connect BLE จะล้มเหลว ต้อง deinit WiFi จริงเท่านั้น)
    if (wantConnect && !scanning)
    {
        bleQuiet = true;
        Serial.println("[BLE] pausing WiFi (deinit) for BLE connect ...");
        WiFi.mode(WIFI_OFF);
        esp_wifi_deinit();
        delay(200);

        // ถ้ายังต่อ BLE อยู่ (เช่น เลือก BMS ใหม่จากหน้าเว็บ) ปลดก่อน — BMS รับ connection ได้ครั้งละ 1
        if (pClient && pClient->isConnected())
        {
            pClient->disconnect();
            delay(300);
        }

        // หมายเหตุ: ไม่ deinit BLE stack — ใช้ client/scan เดิม (object ยังใช้ได้)
        // เพราะ BLEDevice::deinit+init ทำให้ pClient เดิม stale (GATTC interface ตายไปกับ stack เก่า
        // ทำให้ connect() FAILED ทันทีทุกครั้ง) — สิ่งที่ต้อง deinit จริงคือ WiFi เท่านั้น

        // สแกนหาเป้าหมายอีกครั้ง (MAC อาจ random/เปลี่ยนชื่อ) แล้ว connect
        bool ok = false;
        BLEScanResults *r = pScan->start(8, false);
        uint8_t mac[6];
        for (int i = 0; i < r->getCount(); i++)
        {
            BLEAdvertisedDevice dev = r->getDevice(i);
            uint8_t *native = dev.getAddress().getNative();
            for (uint8_t k = 0; k < 6; k++)
                mac[k] = native[5 - k];
            if (memcmp(mac, targetMac, 6) == 0)
            {
                if (pClient == NULL)
                    pClient = BLEDevice::createClient();
                pClient->setClientCallbacks(&clientCB);
                // คัดลอก device object จากผลสแกน แล้ว connect ด้วย object
                // (connect แบบ address FAILED ทุกครั้งบนบอร์ดนี้ — bootstrap ใช้ object จึงสำเร็จ)
                BLEAdvertisedDevice *targetDev = new BLEAdvertisedDevice(dev);
                ok = connectBlocking(targetDev);
                delete targetDev;
                break;
            }
        }
        pScan->clearResults();

        WiFi.mode(WIFI_STA); // esp_wifi_init ใหม่
        // esp_wifi_deinit ล้าง config เดิม WiFi.mode อย่างเดียวไม่มีการเรียก esp_wifi_connect
        // จึงต้อง WiFi.begin ใหม่ชัดเจน และรอ associate ให้สำเร็จก่อนปล่อย bleQuiet
        // (IotWebConf ถูก freeze อยู่แล้วช่วงนี้ จะไม่เห็นช่วง WiFi หาย ไม่เด้งไป AP mode)
        WiFi.begin(iotWebConf.getSSID(), iotWebConf.getWifiPasswordParameter()->valueBuffer);
        for (uint8_t i = 0; i < 80 && WiFi.status() != WL_CONNECTED; i++)
            delay(100); // รอได้สูงสุด ~8 วิ
        Serial.println(WiFi.status() == WL_CONNECTED ? "[WiFi] reconnected" : "[WiFi] not yet (iotWebConf will retry)");
        bleQuiet = false;
        wantConnect = false;
        connecting = false;
        Serial.println(ok ? "[BLE] BMS ready, WiFi resuming (heap=" + String(ESP.getFreeHeap()) + ")" : "[BLE] connect failed, WiFi resuming (heap=" + String(ESP.getFreeHeap()) + ")");
        if (!ok)
            afterConnectAttempt(false); // ล้างสถานะ + ให้เริ่มสแกนใหม่ทันที
    }

    // ยังไม่เชื่อมต่อ: สแกนหา BMS ใหม่เป็นระยะ (เพื่อหา BMS ที่บันทึกไว้ และอัปเดต dropdown)
    if (!scanning && !bmsConnected && !connecting && millis() - lastScanMillis >= XX_RESCAN_INTERVAL)
    {
        startScan();
    }

    // เชื่อมต่อแล้ว: ถามข้อมูลจาก BMS เป็นรอบ ๆ (state machine ไม่บล็อก)
    xxPoll();

    // ส่งค่าขึ้นเว็บ / อัปเดตจอทุก 5 วินาที
    unsigned long now = millis();
    if (now - previousMillis >= XX_PUBLISH_INTERVAL)
    {
        previousMillis = now;
        // watchdog: เคยออนไลน์แล้วแต่ MQTT หลุดนานเกิน 10 นาที (ทั้งที่ WiFi ต่ออยู่) -> รีบูตกู้ TLS/stack
        if (iot.status())
        {
            mqttEverConnected = true;
            lastMqttOkMillis = now;
        }
        else if (mqttEverConnected && now - lastMqttOkMillis > XX_MQTT_WATCHDOG)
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
            // ถ้าไม่ได้ข้อมูลใหม่นานเกิน XX_DATA_TIMEOUT ถือว่าข้อมูลค้าง (BMS อาจหลุดแบบเงียบ)
            if (dataValid && now - lastCellMillis <= XX_DATA_TIMEOUT)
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
                Serial.println("[BLE] connected but no data (fail=" + String(replyFailCount) + ")");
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
    s.replace("%SSID%", String(iotWebConf.getSSID()));
            // Replace SSID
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
