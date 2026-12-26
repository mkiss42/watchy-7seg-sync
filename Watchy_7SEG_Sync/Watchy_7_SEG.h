#ifndef WATCHY_7_SEG_H
#define WATCHY_7_SEG_H

#include <Watchy.h>
#include "Seven_Segment10pt7b.h"
#include "DSEG7_Classic_Regular_15.h"
#include "DSEG7_Classic_Bold_25.h"
#include "DSEG7_Classic_Regular_39.h"
#include "icons.h"
#include "ui.h"

class Watchy7SEG : public Watchy{
    using Watchy::Watchy;
    public:
        // The stock 7_SEG face
        void drawWatchFace() override;
        void draw7Seg();
        void drawTime();
        void drawDate();
        void drawSteps();
        void drawWeather();
        void drawBattery();

        // More faces (faces.cpp)
        void drawBig();
        void drawAnalog();
        void drawWords();
        void drawStatus(int y);

        // Waking, ticking and buttons (actions.cpp)
        void run();              // call this instead of init()
        bool service();          // true if it took over the screen
        void handleButton(Btn b);
        void invert();
        void syncNow();
        void pairPhone();
        void setClock(int64_t utc, uint32_t at, bool trusted);
        void setOffset(long seconds);
        int64_t clockUtc();
        int64_t localMinute();
        uint32_t stepsToday();

        // Apps (apps.cpp)
        void mainMenu();
        void codesApp();
        void timerApp();
        void stopwatchApp();
        void alarmsApp();
        void stepsApp();
        void booksApp();
        void readBook(Btn first);
        void drawPage();
        void settingsApp();
        void setTimeApp();
        void portalApp();        // portal.cpp
    private:
        void tick();
        void showFace(bool partial = false);
        void updateWeather();
        void waitOutTimer();
        void ring(const char *what, bool canSnooze);
        void guessClock();
};

extern Watchy7SEG *theWatch;

#endif
