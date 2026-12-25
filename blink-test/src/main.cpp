#include <Arduino.h>

// The built-in LED has one fixed color, so the two "colors" are told apart
// by speed: two short blinks for red, two long blinks for blue.
constexpr int LED_PIN = 2;

void blinkTwice(const char *name, int ms) {
  Serial.printf("%s x2\n", name);
  for (int i = 0; i < 2; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(ms);
    digitalWrite(LED_PIN, LOW);
    delay(ms);
  }
  delay(700);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
}

void loop() {
  blinkTwice("red (short)", 150);
  blinkTwice("blue (long)", 600);
}
