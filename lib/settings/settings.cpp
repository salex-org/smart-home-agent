#include "settings.h"

#include <esp_mac.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <sys/time.h>

namespace {
    const char* const NVS_NAMESPACE = "settings";
    const char* const KEY_DEVICE_NAME = "name";
    const char* const KEY_LEGACY_PASSWORD = "password";
    const char* const KEY_UI_PASSWORD = "ui_password";
    const char* const KEY_METRICS_PASSWORD = "metrics_pass";
    const char* const KEY_HTTP_PORT = "http_port";
    const char* const KEY_HTTPS_PORT = "https_port";
    const char* const KEY_CERTIFICATE = "cert";
    const char* const KEY_PRIVATE_KEY = "key";

    const char* const KEY_METER_READING = "reading";
    const char* const KEY_METER_INCREMENT = "increment";
    const char* const KEY_METER_INTERVAL = "interval";
    const char* const KEY_METER_TIMESTAMP_MS = "reading_ts_ms";
    const char* const KEY_METER_TIMESTAMP_LEGACY = "reading_ts";
    const char* const KEY_METER_CONSUMPTION = "consumption";
    const char* const KEY_METER_NAMES = "meter_names";

    const char* const DEVICE_NAME_PREFIX = "smo-";
    const size_t DEVICE_NAME_MAX_LENGTH = 24;

    const char* const DEFAULT_UI_PASSWORD = "admin123";
    const char* const DEFAULT_METRICS_PASSWORD = "metrics123";

    const char* const DEFAULT_METER_ELECTRICITY = "electricity";
    const char* const DEFAULT_METER_GAS = "gas";
    const double DEFAULT_ELECTRICITY_INCREMENT = 13.33;
    const uint32_t DEFAULT_ELECTRICITY_INTERVAL = 500UL;
    const double DEFAULT_GAS_INCREMENT = 0.1;
    const uint32_t DEFAULT_GAS_INTERVAL = 5000UL;

    bool hasMeterKeys(Preferences& preferences) {
        return preferences.isKey(KEY_METER_READING) &&
               preferences.isKey(KEY_METER_INCREMENT) &&
               preferences.isKey(KEY_METER_INTERVAL);
    }

    bool hasAnyMeterKey(Preferences& preferences) {
        return preferences.isKey(KEY_METER_READING) ||
               preferences.isKey(KEY_METER_INCREMENT) ||
               preferences.isKey(KEY_METER_INTERVAL) ||
               preferences.isKey(KEY_METER_TIMESTAMP_MS) ||
               preferences.isKey(KEY_METER_TIMESTAMP_LEGACY) ||
               preferences.isKey(KEY_METER_CONSUMPTION);
    }

    uint64_t currentTimestamp() {
        struct timeval now;
        if(gettimeofday(&now, nullptr) != 0 || now.tv_sec <= 0) {
            return 0;
        }
        return static_cast<uint64_t>(now.tv_sec) * 1000ULL +
               static_cast<uint64_t>(now.tv_usec) / 1000ULL;
    }

    uint64_t loadMeterTimestamp(Preferences& preferences) {
        if(preferences.isKey(KEY_METER_TIMESTAMP_MS)) {
            return preferences.getULong64(KEY_METER_TIMESTAMP_MS, 0);
        }
        if(preferences.isKey(KEY_METER_TIMESTAMP_LEGACY)) {
            uint32_t legacySeconds = preferences.getUInt(KEY_METER_TIMESTAMP_LEGACY, 0);
            return static_cast<uint64_t>(legacySeconds) * 1000ULL;
        }
        return 0;
    }

    void removeMeterKeys(Preferences& preferences) {
        preferences.remove(KEY_METER_READING);
        preferences.remove(KEY_METER_INCREMENT);
        preferences.remove(KEY_METER_INTERVAL);
        preferences.remove(KEY_METER_TIMESTAMP_MS);
        preferences.remove(KEY_METER_TIMESTAMP_LEGACY);
        preferences.remove(KEY_METER_CONSUMPTION);
    }
}

constexpr uint16_t SettingsManager::DEFAULT_HTTP_PORT;
constexpr uint16_t SettingsManager::DEFAULT_HTTPS_PORT;

SettingsManager::SettingsManager() :
    opened(false),
    httpPort(DEFAULT_HTTP_PORT),
    httpsPort(DEFAULT_HTTPS_PORT) {}

bool SettingsManager::begin() {
    if(this->opened) {
        return true;
    }
    if(!this->preferences.begin(NVS_NAMESPACE, false)) {
        return false;
    }
    this->opened = true;
    return this->load();
}

bool SettingsManager::load() {
    this->deviceName = this->loadString(KEY_DEVICE_NAME);

    this->uiPassword = this->loadString(KEY_UI_PASSWORD);
    if(this->uiPassword.empty() && this->preferences.isKey(KEY_LEGACY_PASSWORD)) {
        std::string legacyPassword = this->loadString(KEY_LEGACY_PASSWORD);
        if(!legacyPassword.empty()) {
            this->uiPassword = legacyPassword;
            if(this->storeString(KEY_UI_PASSWORD, this->uiPassword)) {
                this->preferences.remove(KEY_LEGACY_PASSWORD);
            }
        }
    }
    this->metricsPassword = this->loadString(KEY_METRICS_PASSWORD);

    this->httpPort = this->loadPort(KEY_HTTP_PORT, SettingsManager::DEFAULT_HTTP_PORT);
    this->httpsPort = this->loadPort(KEY_HTTPS_PORT, SettingsManager::DEFAULT_HTTPS_PORT);

    this->certificate = this->loadBlob(KEY_CERTIFICATE);
    this->privateKey = this->loadBlob(KEY_PRIVATE_KEY);

    if(!this->ensureDefaultPasswords()) {
        return false;
    }
    if(!this->ensureDeviceName()) {
        return false;
    }
    return this->ensureDefaultMeters();
}

bool SettingsManager::ensureDefaultPasswords() {
    if(this->uiPassword.empty()) {
        this->uiPassword = DEFAULT_UI_PASSWORD;
        if(!this->storeString(KEY_UI_PASSWORD, this->uiPassword)) {
            return false;
        }
    }
    if(this->metricsPassword.empty()) {
        this->metricsPassword = DEFAULT_METRICS_PASSWORD;
        if(!this->storeString(KEY_METRICS_PASSWORD, this->metricsPassword)) {
            return false;
        }
    }
    return true;
}

bool SettingsManager::ensureDeviceName() {
    if(this->isValidDeviceName(this->deviceName)) {
        return true;
    }

    // Generate and persist the default name once, so a later custom name is
    // not overwritten and the BLE/mDNS hostname stays stable.
    this->deviceName = this->createDefaultDeviceName();
    return this->storeString(KEY_DEVICE_NAME, this->deviceName);
}

bool SettingsManager::ensureDefaultMeters() {
    if(!this->ensureDefaultMeter(DEFAULT_METER_ELECTRICITY,
                                 DEFAULT_ELECTRICITY_INCREMENT,
                                 DEFAULT_ELECTRICITY_INTERVAL)) {
        return false;
    }
    return this->ensureDefaultMeter(DEFAULT_METER_GAS,
                                    DEFAULT_GAS_INCREMENT,
                                    DEFAULT_GAS_INTERVAL);
}

bool SettingsManager::ensureDefaultMeter(const std::string& meterName,
                                         double incrementPerPulse,
                                         uint32_t stabilizationInterval) {
    if(!this->opened) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasAnyMeterKey(meterPreferences)) {
        meterPreferences.end();
        return this->createMeter(meterName, incrementPerPulse, stabilizationInterval, 0.0, 0ULL, 0.0);
    }

    // Preserve existing meter values and only initialize missing fields.
    bool stored = true;
    if(!meterPreferences.isKey(KEY_METER_READING)) {
        stored = meterPreferences.putDouble(KEY_METER_READING, 0.0) == sizeof(double) && stored;
    }
    if(!meterPreferences.isKey(KEY_METER_INCREMENT)) {
        stored = meterPreferences.putDouble(KEY_METER_INCREMENT, incrementPerPulse) == sizeof(double) && stored;
    }
    if(!meterPreferences.isKey(KEY_METER_INTERVAL)) {
        stored = meterPreferences.putUInt(KEY_METER_INTERVAL, stabilizationInterval) == sizeof(uint32_t) && stored;
    }
    if(!meterPreferences.isKey(KEY_METER_TIMESTAMP_MS) &&
       !meterPreferences.isKey(KEY_METER_TIMESTAMP_LEGACY)) {
        stored = meterPreferences.putULong64(KEY_METER_TIMESTAMP_MS, currentTimestamp()) == sizeof(uint64_t) && stored;
    }
    if(!meterPreferences.isKey(KEY_METER_CONSUMPTION)) {
        stored = meterPreferences.putDouble(KEY_METER_CONSUMPTION, 0.0) == sizeof(double) && stored;
    }
    meterPreferences.end();

    if(!stored) {
        return false;
    }
    return this->registerMeterName(meterName);
}

const std::string& SettingsManager::getDeviceName() const {
    return this->deviceName;
}

bool SettingsManager::setDeviceName(const std::string& deviceName) {
    if(!this->isValidDeviceName(deviceName)) {
        return false;
    }
    if(!this->storeString(KEY_DEVICE_NAME, deviceName)) {
        return false;
    }
    this->deviceName = deviceName;
    return true;
}

uint16_t SettingsManager::getHttpPort() const {
    return this->httpPort;
}

bool SettingsManager::setHttpPort(uint16_t port) {
    if(!this->storePort(KEY_HTTP_PORT, port)) {
        return false;
    }
    this->httpPort = port;
    return true;
}

uint16_t SettingsManager::getHttpsPort() const {
    return this->httpsPort;
}

bool SettingsManager::setHttpsPort(uint16_t port) {
    if(!this->storePort(KEY_HTTPS_PORT, port)) {
        return false;
    }
    this->httpsPort = port;
    return true;
}

const std::string& SettingsManager::getUiPassword() const {
    return this->uiPassword;
}

bool SettingsManager::setUiPassword(const std::string& password) {
    if(!this->storeString(KEY_UI_PASSWORD, password)) {
        return false;
    }
    if(this->preferences.isKey(KEY_LEGACY_PASSWORD)) {
        this->preferences.remove(KEY_LEGACY_PASSWORD);
    }
    this->uiPassword = password;
    return true;
}

const std::string& SettingsManager::getMetricsPassword() const {
    return this->metricsPassword;
}

bool SettingsManager::setMetricsPassword(const std::string& password) {
    if(!this->storeString(KEY_METRICS_PASSWORD, password)) {
        return false;
    }
    this->metricsPassword = password;
    return true;
}

const std::string& SettingsManager::getCertificate() const {
    return this->certificate;
}

bool SettingsManager::setCertificate(const std::string& certificate) {
    if(!this->storeBlob(KEY_CERTIFICATE, certificate)) {
        return false;
    }
    this->certificate = certificate;
    return true;
}

bool SettingsManager::hasCertificate() const {
    return !this->certificate.empty();
}

const std::string& SettingsManager::getPrivateKey() const {
    return this->privateKey;
}

bool SettingsManager::setPrivateKey(const std::string& privateKey) {
    if(!this->storeBlob(KEY_PRIVATE_KEY, privateKey)) {
        return false;
    }
    this->privateKey = privateKey;
    return true;
}

bool SettingsManager::hasPrivateKey() const {
    return !this->privateKey.empty();
}

bool SettingsManager::hasTlsCredentials() const {
    return this->hasCertificate() && this->hasPrivateKey();
}

bool SettingsManager::createMeter(const std::string& meterName,
                                  double incrementPerPulse,
                                  uint32_t stabilizationInterval,
                                  double reading,
                                  uint64_t readingTimestamp,
                                  double currentConsumption) {
    if(!this->opened || meterName.empty() || meterName.find('\n') != std::string::npos) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(meterPreferences.isKey(KEY_METER_READING) ||
       meterPreferences.isKey(KEY_METER_INCREMENT) ||
       meterPreferences.isKey(KEY_METER_INTERVAL)) {
        meterPreferences.end();
        return false;
    }

    uint64_t timestamp = readingTimestamp != 0 ? readingTimestamp : currentTimestamp();
    bool stored = meterPreferences.putDouble(KEY_METER_READING, reading) == sizeof(double) &&
                  meterPreferences.putDouble(KEY_METER_INCREMENT, incrementPerPulse) == sizeof(double) &&
                  meterPreferences.putUInt(KEY_METER_INTERVAL, stabilizationInterval) == sizeof(uint32_t) &&
                  meterPreferences.putULong64(KEY_METER_TIMESTAMP_MS, timestamp) == sizeof(uint64_t) &&
                  meterPreferences.putDouble(KEY_METER_CONSUMPTION, currentConsumption) == sizeof(double);
    if(stored) {
        meterPreferences.remove(KEY_METER_TIMESTAMP_LEGACY);
    }
    if(!stored) {
        removeMeterKeys(meterPreferences);
        meterPreferences.end();
        return false;
    }
    meterPreferences.end();

    // Keep a name registry in the settings namespace so meters can be listed.
    if(!this->registerMeterName(meterName)) {
        Preferences cleanupPreferences;
        if(cleanupPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
            removeMeterKeys(cleanupPreferences);
            cleanupPreferences.end();
        }
        return false;
    }
    return true;
}

bool SettingsManager::registerMeterName(const std::string& meterName) {
    std::vector<std::string> names = this->getMeterNames();
    if(std::find(names.begin(), names.end(), meterName) != names.end()) {
        return true;
    }

    names.push_back(meterName);
    std::string serialized;
    for(size_t index = 0; index < names.size(); index++) {
        if(index > 0) {
            serialized += '\n';
        }
        serialized += names[index];
    }
    return this->storeString(KEY_METER_NAMES, serialized);
}

std::vector<std::string> SettingsManager::getMeterNames() const {
    std::vector<std::string> names;
    if(!this->opened) {
        return names;
    }

    std::string serialized = this->preferences.getString(KEY_METER_NAMES, "").c_str();
    size_t start = 0;
    while(start < serialized.size()) {
        size_t end = serialized.find('\n', start);
        if(end == std::string::npos) {
            end = serialized.size();
        }
        if(end > start) {
            names.push_back(serialized.substr(start, end - start));
        }
        start = end + 1;
    }
    return names;
}

bool SettingsManager::hasMeter(const std::string& meterName) const {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), true)) {
        return false;
    }
    bool exists = hasMeterKeys(meterPreferences);
    meterPreferences.end();
    return exists;
}

bool SettingsManager::getMeter(const std::string& meterName, MeterSettings& settings) const {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), true)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }

    settings.reading = meterPreferences.getDouble(KEY_METER_READING, 0.0);
    settings.incrementPerPulse = meterPreferences.getDouble(KEY_METER_INCREMENT, 0.0);
    settings.stabilizationInterval = meterPreferences.getUInt(KEY_METER_INTERVAL, 0);
    settings.readingTimestamp = loadMeterTimestamp(meterPreferences);
    settings.currentConsumption = meterPreferences.getDouble(KEY_METER_CONSUMPTION, 0.0);
    meterPreferences.end();
    return true;
}

bool SettingsManager::getMeterReading(const std::string& meterName, double& reading) const {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), true)) {
        return false;
    }
    if(!meterPreferences.isKey(KEY_METER_READING)) {
        meterPreferences.end();
        return false;
    }
    reading = meterPreferences.getDouble(KEY_METER_READING, 0.0);
    meterPreferences.end();
    return true;
}

bool SettingsManager::getMeterReadingTimestamp(const std::string& meterName, uint64_t& readingTimestamp) const {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), true)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    readingTimestamp = loadMeterTimestamp(meterPreferences);
    meterPreferences.end();
    return true;
}

bool SettingsManager::setMeterReading(const std::string& meterName, double reading) {
    return this->setMeterReading(meterName, reading, currentTimestamp());
}

bool SettingsManager::setMeterReading(const std::string& meterName, double reading, uint64_t readingTimestamp) {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    bool stored = meterPreferences.putDouble(KEY_METER_READING, reading) == sizeof(double) &&
                  meterPreferences.putULong64(KEY_METER_TIMESTAMP_MS, readingTimestamp) == sizeof(uint64_t);
    if(stored) {
        meterPreferences.remove(KEY_METER_TIMESTAMP_LEGACY);
    }
    meterPreferences.end();
    return stored;
}

bool SettingsManager::setMeterReadingTimestamp(const std::string& meterName, uint64_t readingTimestamp) {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    bool stored = meterPreferences.putULong64(KEY_METER_TIMESTAMP_MS, readingTimestamp) == sizeof(uint64_t);
    if(stored) {
        meterPreferences.remove(KEY_METER_TIMESTAMP_LEGACY);
    }
    meterPreferences.end();
    return stored;
}

bool SettingsManager::getMeterCurrentConsumption(const std::string& meterName, double& consumption) const {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), true)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    consumption = meterPreferences.getDouble(KEY_METER_CONSUMPTION, 0.0);
    meterPreferences.end();
    return true;
}

bool SettingsManager::setMeterCurrentConsumption(const std::string& meterName, double consumption) {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    bool stored = meterPreferences.putDouble(KEY_METER_CONSUMPTION, consumption) == sizeof(double);
    meterPreferences.end();
    return stored;
}

bool SettingsManager::setMeterIncrementPerPulse(const std::string& meterName, double incrementPerPulse) {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    bool stored = meterPreferences.putDouble(KEY_METER_INCREMENT, incrementPerPulse) == sizeof(double);
    meterPreferences.end();
    return stored;
}

bool SettingsManager::setMeterStabilizationInterval(const std::string& meterName, uint32_t stabilizationInterval) {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }
    bool stored = meterPreferences.putUInt(KEY_METER_INTERVAL, stabilizationInterval) == sizeof(uint32_t);
    meterPreferences.end();
    return stored;
}

bool SettingsManager::incrementMeterReading(const std::string& meterName) {
    if(!this->opened || meterName.empty()) {
        return false;
    }

    Preferences meterPreferences;
    if(!meterPreferences.begin(this->getMeterNamespace(meterName).c_str(), false)) {
        return false;
    }
    if(!hasMeterKeys(meterPreferences)) {
        meterPreferences.end();
        return false;
    }

    double reading = meterPreferences.getDouble(KEY_METER_READING, 0.0);
    double increment = meterPreferences.getDouble(KEY_METER_INCREMENT, 0.0);
    // Only reading and its timestamp are written; increment and interval stay untouched.
    bool stored = meterPreferences.putDouble(KEY_METER_READING, reading + increment) == sizeof(double) &&
                  meterPreferences.putULong64(KEY_METER_TIMESTAMP_MS, currentTimestamp()) == sizeof(uint64_t);
    if(stored) {
        meterPreferences.remove(KEY_METER_TIMESTAMP_LEGACY);
    }
    meterPreferences.end();
    return stored;
}

bool SettingsManager::storeString(const char* key, const std::string& value) {
    if(!this->opened) {
        return false;
    }
    if(value.empty()) {
        if(!this->preferences.isKey(key)) {
            return true;
        }
        return this->preferences.remove(key);
    }
    return this->preferences.putString(key, value.c_str()) == value.length();
}

std::string SettingsManager::loadString(const char* key) {
    if(!this->opened || !this->preferences.isKey(key)) {
        return "";
    }
    return this->preferences.getString(key, "").c_str();
}

bool SettingsManager::storePort(const char* key, uint16_t port) {
    if(!this->opened || port == 0) {
        return false;
    }
    return this->preferences.putUInt(key, static_cast<uint32_t>(port)) == sizeof(uint32_t);
}

uint16_t SettingsManager::loadPort(const char* key, uint16_t defaultPort) {
    if(!this->opened) {
        return defaultPort;
    }

    if(this->preferences.isKey(key)) {
        uint32_t value = this->preferences.getUInt(key, defaultPort);
        if(value > 0 && value <= 65535UL) {
            return static_cast<uint16_t>(value);
        }
    }

    // Persist defaults on first use so unset or invalid values are initialized once.
    this->preferences.putUInt(key, static_cast<uint32_t>(defaultPort));
    return defaultPort;
}

bool SettingsManager::storeBlob(const char* key, const std::string& value) {
    if(!this->opened) {
        return false;
    }
    if(value.empty()) {
        if(!this->preferences.isKey(key)) {
            return true;
        }
        return this->preferences.remove(key);
    }
    return this->preferences.putBytes(key, value.data(), value.size()) == value.size();
}

std::string SettingsManager::loadBlob(const char* key) {
    if(!this->opened || !this->preferences.isKey(key)) {
        return "";
    }
    size_t length = this->preferences.getBytesLength(key);
    if(length == 0) {
        return "";
    }
    std::string value(length, '\0');
    if(this->preferences.getBytes(key, &value[0], length) != length) {
        return "";
    }
    return value;
}

bool SettingsManager::isValidDeviceName(const std::string& deviceName) {
    const std::string prefix = DEVICE_NAME_PREFIX;
    if(deviceName.length() < prefix.length() + 1 || deviceName.length() > DEVICE_NAME_MAX_LENGTH) {
        return false;
    }
    if(deviceName.compare(0, prefix.length(), prefix) != 0 || deviceName.back() == '-') {
        return false;
    }
    for(char character : deviceName) {
        if(!((character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') || character == '-')) {
            return false;
        }
    }
    return true;
}

std::string SettingsManager::createDefaultDeviceName() {
    uint8_t mac[6];
    char name[DEVICE_NAME_MAX_LENGTH + 1];

    if(esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
        snprintf(name, sizeof(name), "%s000000000000", DEVICE_NAME_PREFIX);
        return std::string(name);
    }

    snprintf(name, sizeof(name), "%s%02x%02x%02x%02x%02x%02x", DEVICE_NAME_PREFIX,
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return std::string(name);
}

std::string SettingsManager::getMeterNamespace(const std::string& meterName) {
    // NVS namespace names are limited to 15 characters. Build a stable
    // per-meter namespace from a 56-bit FNV-1a hash so meter names are not
    // restricted by that limit.
    uint64_t hash = 14695981039346656037ULL;
    for(unsigned char character : meterName) {
        hash ^= character;
        hash *= 1099511628211ULL;
    }

    char name[16];
    const uint64_t mask = 0x00FFFFFFFFFFFFFFULL;
    snprintf(name, sizeof(name), "m%014llx", static_cast<unsigned long long>(hash & mask));
    return std::string(name);
}
