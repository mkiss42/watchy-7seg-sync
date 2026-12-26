#include "hal.h"
#include <Arduino.h>
#include <Watchy.h>
#include <driver/gpio.h>
#include <esp_random.h>
#include <esp_sleep.h>
#include <soc/rtc.h>

extern "C" uint64_t esp_rtc_get_time_us(void);

void nap(uint32_t ms) {
  // The display driver leaves its "screen is idle" pin armed as a wake-up
  // source, which would end every nap at once.
  gpio_wakeup_disable((gpio_num_t)DISPLAY_BUSY);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  esp_sleep_enable_timer_wakeup(ms * 1000ULL);
  esp_light_sleep_start();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
}

int64_t monoMs() { return esp_rtc_get_time_us() / 1000; }

uint32_t randomNumber(uint32_t below) { return esp_random() % below; }
