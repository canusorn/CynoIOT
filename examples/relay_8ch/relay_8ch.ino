/*
 * Relay 8 channels for ESP32 / WEMOS LOLIN ESP32-S2 Mini
 *
 * Relay module IN1..IN8:
 *   ESP32-S2 Mini: GPIO3, GPIO6, GPIO8, GPIO10, GPIO13, GPIO14, GPIO17, GPIO21
 *   ESP32:         GPIO4, GPIO5, GPIO13, GPIO14, GPIO16, GPIO17, GPIO18, GPIO19
 *
 * Boot note:
 * The S2 pins below have At Reset = blank in the ESP32-S2 datasheet
 * (no IE/WPU/WPD), so they are high-impedance at reset. GPIO18 has a
 * 10k pull-up and is not used. The pins remain INPUT until first command.
 *
 * CynoIOT control: send event relay1 ... relay8 with value 0/1 or off/on.
 * The current logical state (ON=1, OFF=0) is also sent as variables.
 */

#include <WiFi.h>
#include <cynoiot.h>

#define RELAY_COUNT 8
// false = active high (ON = HIGH), true = active low (ON = LOW)
#ifndef RELAY_ACTIVE_LOW
#define RELAY_ACTIVE_LOW false
#endif

const char ssid[] = "your-ssid";
const char pass[] = "your-password";
const char email[] = "you@example.com";

#if defined(CONFIG_IDF_TARGET_ESP32S2) || defined(ESP32S2)
// WEMOS/LOLIN S2 Mini: At Reset = blank (high impedance).
// Avoid GPIO0/18, USB 19/20, flash 26-32, SPI 7/9/11/12,
// LED 15, I2C 33/35 and UART0/JTAG pins.
const uint8_t relayPins[RELAY_COUNT] = {3, 6, 8, 10, 13, 14, 17, 21};
#elif defined(ESP32)
// Common ESP32 DevKit pins; avoid strapping pins 0, 2, 12 and 15.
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

    // Remain high-impedance until the first relay command.
    // Preload the OFF level without enabling the output driver.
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
  iot.connect(email);
}

void setup()
{
  Serial.begin(115200);
  Serial.println();

  // Leave every relay high-impedance before starting WiFi or waiting for the server.
  relaysSetup();

  Serial.print("Relay mode: ");
  Serial.println(RELAY_ACTIVE_LOW ? "active low" : "active high");
  Serial.print("WiFi connecting to ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
  }

  Serial.print("WiFi connected, IP address: ");
  Serial.println(WiFi.localIP());
  Serial.println("Connecting to CynoIOT server");
  iotSetup();
}

void loop()
{
  iot.handle();

  unsigned long currentMillis = millis();
  if (currentMillis - previousMillis >= 5000)
  {
    previousMillis = currentMillis;

    float values[RELAY_COUNT];
    for (uint8_t i = 0; i < RELAY_COUNT; ++i)
    {
      values[i] = relayState[i] ? 1.0f : 0.0f;
    }
    iot.update(values);
  }
}
