#pragma once

#include <memory>
#include <string>

#include "display.h"

class Provisioner {
public:
    explicit Provisioner(DisplayManager* displayManager, const std::string& deviceName);
    ~Provisioner();

    static bool hasWiFiCredentials();
    void loop();
    void begin(bool resetProvisioning = false);

    const std::string& getDeviceName() const;
    const std::string& getPop() const;
private:
    class ProvisioningPage;

    DisplayManager* displayManager;
    std::string deviceName;
    std::string pop;
    std::unique_ptr<ProvisioningPage> page;

    void generatePop();
};
