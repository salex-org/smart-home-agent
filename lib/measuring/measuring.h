#pragma once

#include <Arduino.h>

#include <cstdint>
#include <string>

#include "settings.h"
#include "utils.h"

class MeasuringController {
private:
    SettingsManager& settings;
    std::string meterName;
    int inputPin;
    int triggerStatus;
    int outputLED;
    uint64_t lastMeasured;
    double currentConsumption;
    SignalStabilizer sensorStabilizer;

    void consumptionMeasured();
public:
    MeasuringController(SettingsManager& settings,
                        const std::string& meterName,
                        int inputPin,
                        int triggerStatus,
                        unsigned long sensorStabilizerInterval,
                        int outputLED);
    void setup();
    void loop();
    double getCurrentConsumption() const;
};
