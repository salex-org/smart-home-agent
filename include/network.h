#pragma once

#include "communication.h"

class WiFiNetworkManager : public NetworkManager {
private:
    void log(WiFiEvent_t event);
public:
    explicit WiFiNetworkManager();
    bool begin(const std::string& hostname, const std::string& password) override;
    std::vector<NetworkRadio> findNetworks() override;
    bool isInternal(const IPAddress& address) override;
    bool isConnected() override;
    bool connect(const std::string& ssid, const std::string& password) override;
    bool disconnect() override;
    NetworkAddresses internalAddresses() override;
    Network externalNetwork() override;
};