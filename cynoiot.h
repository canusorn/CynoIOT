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

#define IOTVERSION "1.1.1"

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

#define CYNOIOT_DEBUG
#define PORT 7458

// Define callback function type
typedef void (*EventCallbackFunction)(String event, String value);

class Cynoiot {

private:
  String _email = "";
  const char _secret[14] = {0x63, 0x79, 0x6E, 0x6F, 0x69, 0x6F, 0x74,
                            0x62, 0x75, 0x6E, 0x64, 0x6C, 0x65, 0x00};
  String _var[32];
  uint8_t _numElements = 0;
  bool _connected = false;
  const uint8_t _noSubTime = 5;
  uint32_t _lastReConnect, _lastPublish;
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
  String getPublishTopic();
  bool subscribe();
  void publish(String payload);
  void publish(String payload, String topic);
  void parsePinsString(const String &input);
  void pinHandle(const String &pins, const String &modes, const String &values);
  void checkSubscription();
  void updateOTA(String otafile);
  void handleTimestamp();
  void handleAutomation(String varrable, float value);
  void executeAutomationAction(String actionType, String target, String mode, String value);
  void checkAutomationTimeouts();
  void addBufferEntry(const String &payload, const String &topic);
  void removeBufferEntry(const String &prefix);

#ifdef ESP8266
  int getPinNumber(String pinId);
  String getDpin(int pin);
#elif defined(ESP32)
#endif

  static void messageReceived(String &topic, String &payload);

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

  bool connect(const char server[], const char email[]);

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
