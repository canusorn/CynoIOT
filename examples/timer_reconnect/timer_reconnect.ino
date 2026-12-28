// Run on an isolated test board. Set GPIO5 timers on the dashboard.
// Keep Wi-Fi up, block MQTT, then restore it. Observe GPIO5 and the clock
// before and after reconnect. No relay or mains load is required.
#include <cynoiot.h>

Cynoiot iot;

void setup() {
  Serial.begin(115200);
  WiFi.begin("YOUR_SSID", "YOUR_PASSWORD");
  iot.connect("YOUR_EMAIL");
}

void loop() {
  iot.handle();
  static uint32_t previous = 0;
  if (millis() - previous >= 1000) {
    previous = millis();
    Serial.printf("ms=%lu wifi=%d mqtt=%d week=%lu gpio5=%d\n",
                  (unsigned long)previous, WiFi.status() == WL_CONNECTED,
                  iot.status(), (unsigned long)iot.getTime(), digitalRead(5));
  }
}
