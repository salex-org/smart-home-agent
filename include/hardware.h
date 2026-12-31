#pragma once

#define REED_STATUS_LED 25
#define REED_CONTACT 27
#define IR_STATUS_LED 18
#define IR_SENSOR 17
#define BUTTON_PIN 26
#define DISPLAY_ADDRESS 0x3c

/*
class ESPHardwareInfoManager : public HardwareInfoManager {
private:
    std::string getModelName(esp_chip_model_t model);
public:
    HardwareInfo getInfo() override;
};
*/