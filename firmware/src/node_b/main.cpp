#include <Arduino.h>

#include "fw_config.h"

void setup() {
    Serial.begin(115200);
}

void loop() {
    Serial.printf("node-b fw %s\n", FW_VERSION);
    delay(2000);
}
