/*
 * Relay 8 channels kit with IotWebConf — ESP32 / WEMOS LOLIN ESP32-S2 Mini
 *
 * WiFi SSID/password and CynoIOT email are saved by IotWebConf.
 * When no configuration exists, connect to the AP named "Relay8CH"
 * with the initial AP password below and open the captive portal.
 *
 * Relay IN1..IN8:
 *   ESP32-S2 Mini: GPIO3, GPIO6, GPIO8, GPIO10, GPIO13, GPIO14, GPIO17, GPIO21
 *   ESP32:         GPIO4, GPIO5, GPIO13, GPIO14, GPIO16, GPIO17, GPIO18, GPIO19
 *
 * The S2 pins have At Reset = blank in the ESP32-S2 datasheet (no IE/WPU/WPD),
 * so they are high-impedance at reset. They remain INPUT until first command.
 * GPIO18 is not used because the S2 Mini board has a 10k pull-up on it.
 *
 * CynoIOT events: relay1 ... relay8 with 0/1 or off/on.
 * The local web page also provides ON/OFF links for each relay.
 */

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <EEPROM.h>
#include <IotWebConf.h>
#include <IotWebConfUsing.h>
#include <cynoiot.h>

#define RELAY_COUNT 8
#define STRING_LEN 128
// false = active high (ON = HIGH), true = active low (ON = LOW)
#ifndef RELAY_ACTIVE_LOW
#define RELAY_ACTIVE_LOW false
#endif

const char thingName[] = "Relay8CH";
const char wifiInitialApPassword[] = "iotbundle";

#if defined(CONFIG_IDF_TARGET_ESP32S2) || defined(ESP32S2)
const uint8_t relayPins[RELAY_COUNT] = {3, 6, 8, 10, 13, 14, 17, 21};
#elif defined(ESP32)
const uint8_t relayPins[RELAY_COUNT] = {4, 5, 13, 14, 16, 17, 18, 19};
#else
#error "This example supports ESP32 and ESP32-S2 only"
#endif

const char *relayEvents[RELAY_COUNT] = {
  "relay1", "relay2", "relay3", "relay4",
  "relay5", "relay6", "relay7", "relay8"
};

bool relayState[RELAY_COUNT] = {false};
const uint8_t relayOffLevel = RELAY_ACTIVE_LOW ? HIGH : LOW;
const uint8_t relayOnLevel = RELAY_ACTIVE_LOW ? LOW : HIGH;
unsigned long previousMillis = 0;

Cynoiot iot;
DNSServer dnsServer;
WebServer server(80);
IotWebConf iotWebConf(thingName, &dnsServer, &server, wifiInitialApPassword, "r8k1");

char emailParamValue[STRING_LEN];
IotWebConfParameterGroup login = IotWebConfParameterGroup("login", "CynoIOT account");
IotWebConfTextParameter emailParam = IotWebConfTextParameter(
  "CynoIOT email", "emailParam", emailParamValue, STRING_LEN);

void handleRoot();
void handleRelay();
void wifiConnected();
void configSaved();
void clearEEPROM();
void reboot();

void writeRelay(uint8_t index, bool on)
{
  if (index >= RELAY_COUNT) return;

  pinMode(relayPins[index], OUTPUT);
  digitalWrite(relayPins[index], on ? relayOnLevel : relayOffLevel);
  relayState[index] = on;

  Serial.print("Relay ");
  Serial.print(index + 1);
  Serial.print(on ? " ON" : " OFF");
  Serial.println();
}

void relaysSetup()
{
  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    relayState[i] = false;

    // Keep high-impedance until the first command. Preload OFF level only.
    pinMode(relayPins[i], INPUT);
    digitalWrite(relayPins[i], relayOffLevel);
  }
}

bool parseRelayValue(const String &value, bool &on)
{
  if (value == "1" || value == "on" || value == "ON" ||
      value == "true" || value == "TRUE")
  {
    on = true;
    return true;
  }

  if (value == "0" || value == "off" || value == "OFF" ||
      value == "false" || value == "FALSE")
  {
    on = false;
    return true;
  }

  return false;
}

void handleEvent(String event, String value)
{
  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    if (event == relayEvents[i])
    {
      bool on;
      if (parseRelayValue(value, on))
      {
        writeRelay(i, on);
      }
      else
      {
        Serial.println("Invalid relay value; expected 0/1 or off/on");
      }
      return;
    }
  }
}

void iotSetup()
{
  iot.setEventCallback(handleEvent);

  String keyname[RELAY_COUNT] = {
    "relay1", "relay2", "relay3", "relay4",
    "relay5", "relay6", "relay7", "relay8"
  };
  iot.setkeyname(keyname, RELAY_COUNT);
}

void handleRoot()
{
  if (iotWebConf.handleCaptivePortal()) return;

  String s = "<!DOCTYPE html><html><head><meta charset='utf-8'>"
             "<meta name='viewport' content='width=device-width,initial-scale=1'>"
             "<title>Relay8CH</title></head><body>";
  s += "<h1>Relay 8 channels</h1>";
  s += "<p>Device: " + String(iotWebConf.getThingName()) + "</p>";
  s += "<p>WiFi: " + String(iotWebConf.getSSID()) +
       " | RSSI: " + String(WiFi.RSSI()) + " dBm</p>";
  s += "<p>CynoIOT email: " + String(emailParamValue) + "</p>";
  s += "<p>Client ID: " + String(iot.getClientId()) + "</p>";

  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    s += "<p>Relay " + String(i + 1) + ": " +
         (relayState[i] ? "ON" : "OFF") + " ";
    s += "<a href='/relay?id=" + String(i + 1) + "&state=1'>ON</a> ";
    s += "<a href='/relay?id=" + String(i + 1) + "&state=0'>OFF</a></p>";
  }

  s += "<p><a href='/config'>Configure WiFi / email</a> | ";
  s += "<a href='/reboot'>Reboot</a></p></body></html>";
  server.send(200, "text/html", s);
}

void handleRelay()
{
  int index = server.arg("id").toInt();
  bool on;

  if (index < 1 || index > RELAY_COUNT ||
      !parseRelayValue(server.arg("state"), on))
  {
    server.send(400, "text/plain", "Invalid relay id or state");
    return;
  }

  writeRelay(index - 1, on);
  server.sendHeader("Location", "/", true);
  server.send(303, "text/plain", "");
}

void clearEEPROM()
{
  EEPROM.begin(512);
  for (int i = 0; i < 512; ++i)
  {
    EEPROM.write(i, 0);
  }
  EEPROM.commit();
  EEPROM.end();

  server.send(200, "text/plain", "Clear all data, rebooting");
  delay(1000);
  ESP.restart();
}

void reboot()
{
  server.send(200, "text/plain", "Rebooting");
  delay(1000);
  ESP.restart();
}

void configSaved()
{
  Serial.println("Configuration saved");

  // Reconnect if only the CynoIOT email was changed while WiFi is online.
  if (WiFi.status() == WL_CONNECTED && emailParamValue[0] != '\0')
  {
    iot.connect((String)emailParamValue);
  }
}

void wifiConnected()
{
  Serial.println("WiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  MDNS.begin(iotWebConf.getThingName());
  MDNS.addService("http", "tcp", 80);
  Serial.printf("Open http://%s.local\n", iotWebConf.getThingName());

  if (emailParamValue[0] != '\0')
  {
    Serial.println("Connecting to CynoIOT");
    iot.connect((String)emailParamValue);
  }
  else
  {
    Serial.println("Set CynoIOT email in the configuration page");
  }
}

void setup()
{
  Serial.begin(115200);
  Serial.println();

  relaysSetup();
  iotSetup();

  login.addItem(&emailParam);
  iotWebConf.addParameterGroup(&login);
  iotWebConf.setConfigSavedCallback(&configSaved);
  iotWebConf.setWifiConnectionCallback(&wifiConnected);
  iotWebConf.getApTimeoutParameter()->visible = false;
  iotWebConf.init();

  server.on("/", handleRoot);
  server.on("/config", []() { iotWebConf.handleConfig(); });
  server.on("/relay", handleRelay);
  server.on("/cleareeprom", clearEEPROM);
  server.on("/reboot", reboot);
  server.onNotFound([]() { iotWebConf.handleNotFound(); });

  Serial.println("IotWebConf ready");
}

void loop()
{
  iotWebConf.doLoop();
  server.handleClient();
  iot.handle();

  unsigned long currentMillis = millis();
  if (currentMillis - previousMillis >= 5000)
  {
    previousMillis = currentMillis;

    if (iot.status())
    {
      float values[RELAY_COUNT];
      for (uint8_t i = 0; i < RELAY_COUNT; ++i)
      {
        values[i] = relayState[i] ? 1.0f : 0.0f;
      }
      iot.update(values);
    }
  }
}
