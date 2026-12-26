#ifndef SETTINGS_H
#define SETTINGS_H

// Everything else is set on the watch. Options for the sync button are in options.h.

#define NTP_SERVER "pool.ntp.org"
// Used until the first sync, or until you set the time by hand.
#define GMT_OFFSET_SEC 3600 * -8

// The weather settings of the Watchy library are not used: weather comes from
// open-meteo.com, which needs no key.
watchySettings settings{
    .cityID = "",
    .lat = "",
    .lon = "",
    .weatherAPIKey = "",
    .weatherURL = "",
    .weatherUnit = "metric",
    .weatherLang = "en",
    .weatherUpdateInterval = 30,
    .ntpServer = NTP_SERVER,
    .gmtOffset = GMT_OFFSET_SEC,
    .vibrateOClock = false,
};

#endif
