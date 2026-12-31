#include "utils.h"

SignalStabilizer::SignalStabilizer(int inputPin, int triggerStatus, unsigned long stabilizationInterval, std::function<void(void)> callback) :
    inputPin(inputPin), triggerStatus(triggerStatus), stabilizationInterval(stabilizationInterval), callback(callback) {
    pinMode(this->inputPin, INPUT);
    this->lastStatus = digitalRead(inputPin);
    this->lastChange = millis();
    this->triggered = false;
}

void SignalStabilizer::reset() {
    this->lastStatus = digitalRead(this->inputPin);
    this->lastChange = millis();
    // If the button is already held (e.g. while booting into config mode),
    // require a release before the next trigger.
    this->triggered = this->lastStatus == this->triggerStatus;
}

void SignalStabilizer::loop() {
    unsigned long now = millis();
    int currentStatus = digitalRead(this->inputPin);
    if(currentStatus != this->lastStatus) {
        this->lastStatus = currentStatus;
        this->lastChange = now;
        this->triggered = false;
    } else {
        bool shouldTrigger = currentStatus == this->triggerStatus && now - this->stabilizationInterval > this->lastChange;
        if(!triggered && shouldTrigger) {
            if(this->callback != 0) {
                this->callback();
            }
            this->triggered = true;
        }
    }
}