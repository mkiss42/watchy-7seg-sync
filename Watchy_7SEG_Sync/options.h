// Options for syncing.
#pragma once

// May the sync button join open Wi-Fi networks (ones without a password) to
// get online? It never clicks through login pages. 1 = yes, 0 = saved Wi-Fi only.
#define SYNC_USE_OPEN_WIFI 1

// 0 = Celsius, 1 = Fahrenheit
#define WEATHER_FAHRENHEIT 0

// Minutes between automatic weather and time updates over your saved Wi-Fi.
// Nothing happens if no Wi-Fi was set up. 0 = never.
#define UPDATE_EVERY_MIN 30
