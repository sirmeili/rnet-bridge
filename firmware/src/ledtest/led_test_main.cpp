// Status light bring-up test (WS2812 in the enclosure lit button, KB003). Not part of the device firmware.
// Flash with: pio run -e esp32-ledtest -t upload, then: pio device monitor -b 115200
//
// Cycles red, green, blue, white, off once a second. Each press of the user button (GPIO34) stops the
// cycling and steps to the next colour. Serial keys:
//   r g b w  hold that colour     o  off     c  resume cycling
//   1..9     brightness (1 = dim, 9 = full; default 3)
#include <Arduino.h>

#include "config.h"

namespace {

constexpr uint32_t kStepMs = 1000;
// User button: input-only, external pull-up on the board, low when pressed (docs/hardware.md).
constexpr uint8_t kButtonPin = 34;
constexpr uint32_t kDebounceMs = 30;

struct Colour {
    char key;
    const char* name;
    uint8_t r, g, b;
};

constexpr Colour kColours[] = {
    {'r', "red", 255, 0, 0},
    {'g', "green", 0, 255, 0},
    {'b', "blue", 0, 0, 255},
    {'w', "white", 255, 255, 255},
    {'o', "off", 0, 0, 0},
};
constexpr size_t kNumColours = sizeof(kColours) / sizeof(kColours[0]);

size_t current = 0;
bool cycling = true;
uint8_t brightness = 3;  // 1..9
uint32_t last_step = 0;

bool button_down = false;   // debounced state
bool button_raw = false;
uint32_t button_changed = 0;

// True once per press, after the level has been stable for kDebounceMs.
bool button_pressed() {
    const bool raw = digitalRead(kButtonPin) == LOW;
    const uint32_t now = millis();
    if (raw != button_raw) {
        button_raw = raw;
        button_changed = now;
    }
    if (button_raw != button_down && now - button_changed >= kDebounceMs) {
        button_down = button_raw;
        return button_down;
    }
    return false;
}

uint8_t scale(uint8_t v) { return static_cast<uint8_t>((v * brightness) / 9); }

void show(size_t i) {
    const Colour& c = kColours[i];
    // neopixelWrite takes R, G, B and sends GRB on the wire.
    neopixelWrite(config::kStatusLightPin, scale(c.r), scale(c.g), scale(c.b));
    Serial.printf("LED: %s (brightness %u/9)%s\n", c.name, brightness, cycling ? "" : " [held]");
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(200);
    pinMode(kButtonPin, INPUT);
    Serial.printf("\nWS2812 test on GPIO%u, button on GPIO%u. Keys: r g b w o c, 1-9 brightness\n",
                  config::kStatusLightPin, kButtonPin);
    show(current);
    last_step = millis();
}

void loop() {
    while (Serial.available() > 0) {
        const int ch = Serial.read();
        if (ch >= '1' && ch <= '9') {
            brightness = static_cast<uint8_t>(ch - '0');
            show(current);
        } else if (ch == 'c') {
            cycling = true;
            show(current);
        } else {
            for (size_t i = 0; i < kNumColours; ++i) {
                if (kColours[i].key == ch) {
                    cycling = false;
                    current = i;
                    show(current);
                }
            }
        }
    }
    if (button_pressed()) {
        cycling = false;
        current = (current + 1) % kNumColours;
        Serial.print("button: ");
        show(current);
    }
    if (cycling && millis() - last_step >= kStepMs) {
        last_step = millis();
        current = (current + 1) % kNumColours;
        show(current);
    }
}
