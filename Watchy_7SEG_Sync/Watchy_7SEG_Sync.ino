#include "Watchy_7_SEG.h"
#include "settings.h"

Watchy7SEG watchy(settings);
Watchy7SEG *theWatch = &watchy;

void setup() { watchy.run(); }

void loop() {}
