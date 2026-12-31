#pragma once

#include <Arduino.h>
#include <SH1106Wire.h>

#include <string>
#include <vector>
#include <utility>

#include "utils.h"

class DisplayPage {
protected:
    SH1106Wire* display = nullptr;
public:
    virtual std::string getName() const = 0;
    void begin(SH1106Wire* display);
    virtual void render() = 0;
};


class DisplayManager {
public:
    explicit DisplayManager(int displayAddress, int buttonPin, unsigned long screensaverTimeout = 60000UL, unsigned long displayRefreshInterval = 100UL, unsigned long buttonStabilizerInterval= 100UL);
    void addPage(DisplayPage* page);
    void loop();
    void begin();
private:
    SH1106Wire display;
    SignalStabilizer buttonStabilizer;
    std::vector<DisplayPage*> pages;
    size_t currentPageIndex;
    bool displayOn;
    bool begun;
    const unsigned long screensaverTimeout;
    const unsigned long displayRefreshInterval;
    unsigned long buttonPressedTime;
    unsigned long lastRenderingTime;
    void buttonPressed();
};
