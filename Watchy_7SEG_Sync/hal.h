// The few hardware calls that the simulator has to replace.
#pragma once
#include <stdint.h>
void nap(uint32_t ms);  // light sleep; not for use while a radio is on
int64_t monoMs();       // keeps counting in deep sleep, ignores clock changes
uint32_t randomNumber(uint32_t below);
