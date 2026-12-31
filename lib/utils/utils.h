#pragma once

#include <Arduino.h>

#include <functional>

class SignalStabilizer {
private:
    unsigned long lastChange;
    int  lastStatus;
    bool triggered;
    unsigned long stabilizationInterval;
    int inputPin;
    int triggerStatus;
    std::function<void(void)> callback;
public:
    SignalStabilizer(int inputPin, int triggerStatus, unsigned long stabilizationInterval, std::function<void(void)> callback);
    void loop();
    void reset();
};