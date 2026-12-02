#include <Arduino.h>
#include "glove/Pins.h"
#include "glove/Config.h"

namespace {
uint32_t began = 0;
uint8_t mode = 0; // Off, six-second pulse, or two shorts repeated three times.
char command[24];
size_t length = 0;
bool overflow = false, on = false;
void output(bool next) {
  if (next != on) {
    on = next;
    digitalWrite(glove::pins::buzzer, on ? HIGH : LOW);
    Serial.println(on ? "Buzzer: ON" : "Buzzer: OFF");
  }
}
}
void setup() {
  digitalWrite(glove::pins::buzzer, LOW);
  pinMode(glove::pins::buzzer, OUTPUT);
  Serial.begin(115200);
  delay(1000);
  Serial.println("Buzzer only: OFF. Type test (6 s), pattern (two shorts x3), or stop.");
}
void loop() {
  for (uint8_t i = 0; i < 32 && Serial.available(); ++i) {
    char c = char(Serial.read());
    if (c == '\r' || c == '\n') {
      command[length] = 0;
      if (!overflow && !strcmp(command, "stop")) mode = 0;
      else if (!overflow && (!strcmp(command, "test") || !strcmp(command, "pattern"))) {
        mode = !strcmp(command, "test") ? 1 : 2;
        began = millis();
      }
      length = 0; overflow = false;
    } else if (length < sizeof(command) - 1) command[length++] = c;
    else overflow = true;
  }
  uint32_t age = glove::elapsed(millis(), began);
  if ((mode == 1 && age >= 6000) || (mode == 2 && age >= 2400)) mode = 0;
  bool next = mode == 1 || (mode == 2 && (age % 800 < 100 ||
      (age % 800 >= 200 && age % 800 < 300)));
  output(next);
  delay(1);
}
