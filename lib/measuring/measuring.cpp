#include "measuring.h"

#include <functional>
#include <sys/time.h>

namespace {
    uint64_t currentTimestampMs() {
        struct timeval now;
        if(gettimeofday(&now, nullptr) != 0 || now.tv_sec <= 0) {
            return 0;
        }
        return static_cast<uint64_t>(now.tv_sec) * 1000ULL +
               static_cast<uint64_t>(now.tv_usec) / 1000ULL;
    }
}

MeasuringController::MeasuringController(SettingsManager& settings,
                                         const std::string& meterName,
                                         const int inputPin,
                                         const int triggerStatus,
                                         const unsigned long sensorStabilizerInterval,
                                         const int outputLED) :
    settings(settings),
    meterName(meterName),
    inputPin(inputPin),
    triggerStatus(triggerStatus),
    outputLED(outputLED),
    lastMeasured(0ULL),
    currentConsumption(0.0),
    sensorStabilizer(inputPin, triggerStatus, sensorStabilizerInterval,
                     std::bind(&MeasuringController::consumptionMeasured, this)) {
}

void MeasuringController::setup() {
    this->lastMeasured = 0ULL;
    this->currentConsumption = 0.0;

    MeterSettings meter;
    if(this->settings.getMeter(this->meterName, meter)) {
        this->currentConsumption = meter.currentConsumption;
        this->lastMeasured = meter.readingTimestamp;
    }
}

void MeasuringController::loop() {
    // Update the status LED
    digitalWrite(this->outputLED, digitalRead(this->inputPin) == this->triggerStatus);

    // Loop the sensor stabilizer
    this->sensorStabilizer.loop();
}

void MeasuringController::consumptionMeasured() {
    uint64_t now = currentTimestampMs();

    // Each pulse increases the persisted meter reading by its configured increment.
    this->settings.incrementMeterReading(this->meterName);

    if(now == 0) {
        return;
    }

    if(this->lastMeasured > 0ULL && now > this->lastMeasured) {
        uint64_t period = now - this->lastMeasured;
        if(period > 0ULL) {
            MeterSettings meter;
            if(this->settings.getMeter(this->meterName, meter)) {
                this->currentConsumption = 3600000.0 / static_cast<double>(period) * meter.incrementPerPulse;
                this->settings.setMeterCurrentConsumption(this->meterName, this->currentConsumption);
            }
        }
    }
    this->lastMeasured = now;
}

double MeasuringController::getCurrentConsumption() const {
    return this->currentConsumption;
}
