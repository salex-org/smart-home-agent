#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include <cstdint>
#include <string>
#include <vector>

struct MeterSettings {
    double reading = 0.0;
    double incrementPerPulse = 0.0;
    uint32_t stabilizationInterval = 0;
    uint64_t readingTimestamp = 0;
    double currentConsumption = 0.0;
};

class SettingsManager {
public:
    static constexpr uint16_t DEFAULT_HTTP_PORT = 80;
    static constexpr uint16_t DEFAULT_HTTPS_PORT = 443;

    SettingsManager();

    bool begin();

    const std::string& getDeviceName() const;
    bool setDeviceName(const std::string& deviceName);

    uint16_t getHttpPort() const;
    bool setHttpPort(uint16_t port);
    uint16_t getHttpsPort() const;
    bool setHttpsPort(uint16_t port);

    const std::string& getUiPassword() const;
    bool setUiPassword(const std::string& password);
    const std::string& getMetricsPassword() const;
    bool setMetricsPassword(const std::string& password);

    const std::string& getCertificate() const;
    bool setCertificate(const std::string& certificate);
    bool hasCertificate() const;

    const std::string& getPrivateKey() const;
    bool setPrivateKey(const std::string& privateKey);
    bool hasPrivateKey() const;

    bool hasTlsCredentials() const;

    bool createMeter(const std::string& meterName,
                     double incrementPerPulse,
                     uint32_t stabilizationInterval,
                     double reading = 0.0,
                     uint64_t readingTimestamp = 0,
                     double currentConsumption = 0.0);
    std::vector<std::string> getMeterNames() const;
    bool hasMeter(const std::string& meterName) const;
    bool getMeter(const std::string& meterName, MeterSettings& settings) const;
    bool getMeterReading(const std::string& meterName, double& reading) const;
    bool getMeterReadingTimestamp(const std::string& meterName, uint64_t& readingTimestamp) const;
    bool setMeterReading(const std::string& meterName, double reading);
    bool setMeterReading(const std::string& meterName, double reading, uint64_t readingTimestamp);
    bool setMeterReadingTimestamp(const std::string& meterName, uint64_t readingTimestamp);
    bool getMeterCurrentConsumption(const std::string& meterName, double& consumption) const;
    bool setMeterCurrentConsumption(const std::string& meterName, double consumption);
    bool setMeterIncrementPerPulse(const std::string& meterName, double incrementPerPulse);
    bool setMeterStabilizationInterval(const std::string& meterName, uint32_t stabilizationInterval);
    bool incrementMeterReading(const std::string& meterName);

private:
    mutable Preferences preferences;
    bool opened;

    std::string deviceName;
    uint16_t httpPort;
    uint16_t httpsPort;
    std::string uiPassword;
    std::string metricsPassword;
    std::string certificate;
    std::string privateKey;

    bool load();
    bool ensureDefaultPasswords();
    bool ensureDeviceName();
    bool ensureDefaultMeters();
    bool ensureDefaultMeter(const std::string& meterName,
                            double incrementPerPulse,
                            uint32_t stabilizationInterval);
    bool registerMeterName(const std::string& meterName);
    bool storeString(const char* key, const std::string& value);
    std::string loadString(const char* key);
    bool storePort(const char* key, uint16_t port);
    uint16_t loadPort(const char* key, uint16_t defaultPort);
    bool storeBlob(const char* key, const std::string& value);
    std::string loadBlob(const char* key);

    static bool isValidDeviceName(const std::string& deviceName);
    static std::string createDefaultDeviceName();
    static std::string getMeterNamespace(const std::string& meterName);
};
