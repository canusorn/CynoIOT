#ifndef cynoiot_h
#define cynoiot_h

#include <Arduino.h>
#include <EEPROM.h>
#include <MQTT.h>

#ifdef ESP8266
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <ESP8266httpUpdate.h>
#include <WiFiClientSecureBearSSL.h>

#elif defined(ESP32)
#include <HTTPUpdate.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#endif

#define IOTVERSION "1.2.0"

#ifndef DEFAULT_SERVER
#define DEFAULT_SERVER "cynoiot.com"
// #define DEFAULT_SERVER "192.168.1.221"
#endif

#define RECONNECT_SERVER_TIME 15000 // in ms

#ifndef MAX_PUBLISH_TIME
#define MAX_PUBLISH_TIME 500 // in ms
#endif

// จำนวนไบต์ของ JSON ต่อ 1 chunk ตอนส่ง dashboard ไป server (ต้องหาร 3 ลงตัว)
// ต้องเว้นที่ใน MQTT buffer ให้พอดำเนินการ topic ~50 ไบต์ + header; ESP8266 ใช้ buffer 512
#ifndef DASHBOARD_CHUNK_SIZE
#define DASHBOARD_CHUNK_SIZE 384 // in bytes
#endif

// จำนวนอุปกรณ์อื่นสูงสุดที่ขออ่านค่าได้ (addDeviceLink) และจำนวนค่าที่เก็บค่าล่าสุดไว้ (readDevice)
#ifndef MAX_DEVICE_LINKS
#ifdef ESP8266
#define MAX_DEVICE_LINKS 4
#define MAX_DEVICE_VALUES 16
#elif defined(ESP32)
#define MAX_DEVICE_LINKS 8
#define MAX_DEVICE_VALUES 32
#endif
#endif

// จำนวนค่าจากอุปกรณ์อื่นที่รอส่งเข้า callback ได้ต่อรอบ handle()
#ifndef LINK_BUFFER_SIZE
#define LINK_BUFFER_SIZE MAX_DEVICE_VALUES
#endif

#define CYNOIOT_DEBUG
#define PORT 7458

// Define callback function type
typedef void (*EventCallbackFunction)(String event, String value);

// Callback ของค่าที่ได้รับจากอุปกรณ์อื่น: (espid ของอุปกรณ์ต้นทาง, ชื่อตัวแปร, ค่า)
typedef void (*DeviceCallbackFunction)(String espid, String key, float value);

class Cynoiot {

private:
  String _email = "";
  const char _secret[14] = {0x63, 0x79, 0x6E, 0x6F, 0x69, 0x6F, 0x74,
                            0x62, 0x75, 0x6E, 0x64, 0x6C, 0x65, 0x00};
  String _var[32];
  uint8_t _numElements = 0;
  bool _connected = false;
  const uint8_t _noSubTime = 5;
  uint32_t _lastReConnect = 0, _lastPublish = 0;
  String _topic;
  bool _Subscribed = false;
  bool _mqttInitialized = false;
  String _template = "";
  String _server = DEFAULT_SERVER;
  uint8_t _templateVersion = 0;
  String _dashboardString = "";
  const char *_dashboard = NULL;
  EventCallbackFunction _eventCallback = NULL; // Store the callback function
  bool _initRequested = false; // Flag to track if init data has been requested
  int _lastMqttErr = 0;        // error code ล่าสุดของการ connect MQTT ที่ล้มเหลว (0 = สำเร็จ)
  uint32_t _lastMqttHeap = 0;  // free heap ตอนที่ connect MQTT ล้มเหลวล่าสุด
  bool _checkWatchdogReport = true;
  bool _mqttEverConnected = false; // เคยเชื่อมต่อ server สำเร็จแล้วตั้งแต่บูต
  uint32_t _lastMqttOk = 0;    // millis() ล่าสุดที่ยังเชื่อมต่อ server อยู่
  uint32_t _mqttRestartTime = 0; // รีสตาร์ทถ้าติดต่อ server ไม่ได้นานเกินนี้ (ms), 0 = ปิด
  struct MqttWdRecord
  {
    uint32_t magic;
    uint32_t count;
    int32_t err;
    uint32_t heap;
    uint32_t reported;
  };
  MqttWdRecord wdRecordRead();
  void wdRecordWrite(MqttWdRecord rec);

  void attemptMqttReconnect();
  void openMqttSession();
  String getPublishTopic();
  bool subscribe();
  void publish(String payload);
  void publish(String payload, String topic);
  void parsePinsString(const String &input);
  bool pinHandle(const String &pins, const String &modes, const String &values);
  void checkSubscription();
  void updateOTA(String otafile);
  void handleAutomation(String varrable, float value);
  void executeAutomationAction(String actionType, String target, String mode, String value);
  void checkAutomationTimeouts();
  void addBufferEntry(const String &payload, const String &topic);
  void removeBufferEntry(const String &prefix);

  // ส่วนของ device link: รับค่าจากอุปกรณ์อื่นใน user เดียวกัน
  int8_t findDeviceLink(const String &espid);
  bool addDeviceLinkKeys(const String &espid, const String &keys);
  void requestDeviceLinks();
  void processDeviceLinks();
  void storeDeviceValue(uint8_t link, const String &key, float value);
  void queueLinkData(const String &payload); // ถูกเรียกจาก messageReceived
  void setLinkStatus(const String &payload);  // ถูกเรียกจาก messageReceived

  String _linkEspid[MAX_DEVICE_LINKS]; // espid ของอุปกรณ์ต้นทาง
  String _linkKeys[MAX_DEVICE_LINKS];  // ตัวแปรที่ขออ่าน คั่นด้วย ,
  char _linkStatus[MAX_DEVICE_LINKS];  // สถานะการอนุญาติ: 0 = ยังไม่ตอบ, p = pending, a = approved, d = denied
  uint8_t _numLinks = 0;
  bool _linksDirty = false;
  DeviceCallbackFunction _deviceCallback = NULL;
  uint8_t _dvLink[MAX_DEVICE_VALUES]; // ค่าล่าสุดจากอุปกรณ์อื่น: index ของ link + ชื่อตัวแปร + ค่า
  String _dvKey[MAX_DEVICE_VALUES];
  float _dvValue[MAX_DEVICE_VALUES];

#ifdef ESP8266
  int getPinNumber(String pinId);
  String getDpin(int pin);
#elif defined(ESP32)
#endif

  void messageReceived(String &topic, String &payload);

  void templatePublish();
  void dashboardPublish();
  void checkUpdateTimestamps();
  void requestInitData();

public:
  Cynoiot();

  // masage from server
  String noti;

  String getClientId();

  void debug(String msg);
  bool connect(String email);

  bool connect(const char email[]);

  bool connect(const char email[], const char server[]);

  void handle();

  void setkeyname(String keyname[], uint8_t numElements);

  void update(float val[]);

  bool status();

  void setTemplate(String templateName);
  void setTemplate(String templateName, uint8_t version);

  // ตั้งค่า dashboard เริ่มต้นเป็น JSON ส่งไปให้ server ตอนเชื่อมต่อ (ทับการใช้ setTemplate)
  // JSON ต้องอยู่ในรูป {"vars": [...], "dashboard": [[...]]} ดูตัวอย่างใน examples/dashboard
  // setDashboard(const char*) จะเก็บ pointer ไม่ copy สตริงต้องคงอยู่ตลอด (เช่น string literal)
  void setDashboard(const char *dashboardJson);
  // setDashboard(String) copy สตริงเก็บไว้ใน RAM
  void setDashboard(String dashboardJson);

  void sendDeviceInfo();

  // Set the event callback function
  void setEventCallback(EventCallbackFunction callback);

  // Call the event callback function
  void triggerEvent(String event, String value);

  void eventUpdate(String event, String value);
  void eventUpdate(String event, int value);

  void gpioUpdate(int pin, String value);
  void gpioUpdate(int pin, int value);
  void gpioUpdate(String pin, int value);

  uint32_t getTime();
  uint32_t getDaytimestamps();
  uint8_t getDayofWeek();
  uint8_t getHour();
  uint8_t getMinute();
  uint8_t getSecond();

  void printTimeDetails();

  void setRestartTime(uint32_t ms); // รีสตาร์ทอัตโนมัติถ้าติดต่อ server ไม่ได้นานเกิน ms (0 = ปิด)
  int lastMqttError();              // error code ของการ connect MQTT ที่ล้มเหลวล่าสุด (0 = สำเร็จ)
  uint32_t lastMqttHeap();          // free heap ตอน connect ล้มเหลวล่าสุด
  uint32_t mqttWatchdogCount();     // จำนวนครั้งที่ watchdog รีสตาร์ท (เก็บใน EEPROM, อยู่รอดข้ามการรีสตาร์ท)
  void debugPublish(String payload); // ส่งข้อความ debug ไปที่ topic /{clientId}/iot.debug

  // ---------- Device link: รับค่าจากอุปกรณ์อื่นใน user เดียวกัน ----------
  // ขออ่านค่าตัวแปร keyname ของอุปกรณ์ espid อื่น (ต้องเป็นอุปกรณ์ใน user เดียวกัน)
  // เจ้าของอุปกรณ์ต้นทางต้องกดอนุญาติในแท็บ "การอนุญาติ" บนหน้าเว็บก่อน ค่าจึงจะส่งมา
  // เรียกได้ทั้งก่อนและหลัง connect() ดูตัวอย่างใน examples/device_link_receive
  bool addDeviceLink(String espid, String key);
  bool addDeviceLink(String espid, String key[], uint8_t numKeys);

  // ตั้งฟังก์ชันที่จะถูกเรียกเมื่อได้รับค่าใหม่จากอุปกรณ์อื่น: void callback(String espid, String key, float value)
  void setDeviceCallback(DeviceCallbackFunction callback);

  // อ่านค่าล่าสุดที่ได้รับจากอุปกรณ์อื่น (คืน NAN ถ้ายังไม่เคยได้รับค่า ตรวจด้วย isnan())
  float readDevice(String espid, String key);

  // สถานะการอนุญาติของ link: "" = ยังไม่ตอบ, "pending" = รอเจ้าของตัดสินใจ, "approved" = อนุญาตแล้ว, "denied" = ปฏิเสธ
  String getDeviceLinkStatus(String espid);
};

// for set debug mode
#ifdef CYNOIOT_DEBUG

#ifndef CYNOIOT_DEBUG_SERIAL
#define CYNOIOT_DEBUG_SERIAL Serial
#endif

#define DEBUG(...) CYNOIOT_DEBUG_SERIAL.print(__VA_ARGS__)
#define DEBUGLN(...) CYNOIOT_DEBUG_SERIAL.println(__VA_ARGS__)

#else
// Debugging mode off, disable the macros
#define DEBUG(...)
#define DEBUGLN(...)

#endif

#endif
