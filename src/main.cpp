#include <Arduino.h>
#include "LeafEdge.h"

static LeafEdge runtime;

void setup() {
    runtime.initialize();
}

void loop() {
    runtime.update();
}
