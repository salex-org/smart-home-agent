#include "setting_http_module.h"

#include <ArduinoJson.h>

#include <cstring>
#include <string>

#include "basic_auth.h"

namespace {
    const char* const SETTINGS_URI = "/api/settings";
    const char* const METERS_URI = "/api/settings/meters";
    const char* const METERS_URI_PREFIX = "/api/settings/meters/";
    const size_t MAX_REQUEST_BODY_SIZE = 16384;
    const char* const ADMIN_AUTH_USERNAME = "admin";
    const char* const ADMIN_AUTH_REALM = "smart-home-agent-admin";

    struct SettingsUpdate {
        bool hasName = false;
        std::string name;
        bool hasHttpPort = false;
        uint16_t httpPort = 0;
        bool hasHttpsPort = false;
        uint16_t httpsPort = 0;
        bool hasUiPassword = false;
        std::string uiPassword;
        bool hasMetricsPassword = false;
        std::string metricsPassword;
        bool hasCertificate = false;
        std::string certificate;
        bool hasPrivateKey = false;
        std::string privateKey;
    };

    struct MeterUpdate {
        bool hasReading = false;
        double reading = 0.0;
        bool hasReadingTimestamp = false;
        uint64_t readingTimestamp = 0;
        bool hasCurrentConsumption = false;
        double currentConsumption = 0.0;
        bool hasIncrementPerPulse = false;
        double incrementPerPulse = 0.0;
        bool hasStabilizationInterval = false;
        uint32_t stabilizationInterval = 0;
    };

    void addMeterToJson(JsonObject object, const std::string& meterName, const MeterSettings& meter) {
        object["name"] = meterName;
        object["reading"] = meter.reading;
        object["readingTimestamp"] = meter.readingTimestamp;
        object["currentConsumption"] = meter.currentConsumption;
        object["incrementPerPulse"] = meter.incrementPerPulse;
        object["stabilizationInterval"] = meter.stabilizationInterval;
    }

    esp_err_t sendJson(httpd_req_t* request, const char* status, const std::string& body) {
        httpd_resp_set_status(request, status);
        httpd_resp_set_type(request, "application/json");
        httpd_resp_set_hdr(request, "Cache-Control", "no-store");
        httpd_resp_set_hdr(request, "Connection", "close");
        return httpd_resp_send(request, body.c_str(), body.size());
    }

    esp_err_t sendError(httpd_req_t* request, const char* status, const char* message) {
        JsonDocument document;
        document["error"] = message;

        char body[256];
        size_t length = serializeJson(document, body, sizeof(body));
        return sendJson(request, status, std::string(body, length));
    }

    esp_err_t authorizeAdmin(httpd_req_t* request, SettingsManager* settings) {
        if(!checkBasicAuth(request, ADMIN_AUTH_USERNAME, settings->getUiPassword())) {
            prepareBasicAuthChallenge(request, ADMIN_AUTH_REALM);
            return sendError(request, "401 Unauthorized", "unauthorized");
        }
        return ESP_OK;
    }

    bool readRequestBody(httpd_req_t* request, std::string& body) {
        if(request->content_len > MAX_REQUEST_BODY_SIZE) {
            return false;
        }
        body.assign(static_cast<size_t>(request->content_len), '\0');
        size_t received = 0;
        while(received < body.size()) {
            int bytesRead = httpd_req_recv(request, &body[received], body.size() - received);
            if(bytesRead == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            if(bytesRead <= 0) {
                return false;
            }
            received += static_cast<size_t>(bytesRead);
        }
        return true;
    }

    bool readString(JsonObjectConst object, const char* key, bool& present, std::string& value) {
        present = object.containsKey(key);
        if(!present) {
            return true;
        }
        JsonVariantConst variant = object[key];
        if(!variant.is<const char*>()) {
            return false;
        }
        value = variant.as<const char*>();
        return true;
    }

    bool readPort(JsonObjectConst object, const char* key, bool& present, uint16_t& value) {
        present = object.containsKey(key);
        if(!present) {
            return true;
        }
        JsonVariantConst variant = object[key];
        if(!variant.is<uint32_t>()) {
            return false;
        }
        uint32_t port = variant.as<uint32_t>();
        if(port == 0 || port > 65535UL) {
            return false;
        }
        value = static_cast<uint16_t>(port);
        return true;
    }

    bool readDouble(JsonObjectConst object, const char* key, bool& present, double& value) {
        present = object.containsKey(key);
        if(!present) {
            return true;
        }
        JsonVariantConst variant = object[key];
        if(!variant.is<double>()) {
            return false;
        }
        value = variant.as<double>();
        return true;
    }

    bool readUnsigned(JsonObjectConst object, const char* key, bool& present, uint32_t& value) {
        present = object.containsKey(key);
        if(!present) {
            return true;
        }
        JsonVariantConst variant = object[key];
        if(!variant.is<uint32_t>()) {
            return false;
        }
        value = variant.as<uint32_t>();
        return true;
    }

    bool readUInt64(JsonObjectConst object, const char* key, bool& present, uint64_t& value) {
        present = object.containsKey(key);
        if(!present) {
            return true;
        }
        JsonVariantConst variant = object[key];
        if(!variant.is<uint64_t>()) {
            return false;
        }
        value = variant.as<uint64_t>();
        return true;
    }

    int hexValue(char character) {
        if(character >= '0' && character <= '9') {
            return character - '0';
        }
        if(character >= 'a' && character <= 'f') {
            return character - 'a' + 10;
        }
        if(character >= 'A' && character <= 'F') {
            return character - 'A' + 10;
        }
        return -1;
    }

    bool extractMeterName(const char* uri, std::string& meterName) {
        size_t prefixLength = strlen(METERS_URI_PREFIX);
        if(strncmp(uri, METERS_URI_PREFIX, prefixLength) != 0) {
            return false;
        }

        const char* value = uri + prefixLength;
        size_t length = strcspn(value, "?");
        if(length == 0) {
            return false;
        }

        meterName.clear();
        meterName.reserve(length);
        for(size_t index = 0; index < length; index++) {
            if(value[index] == '%' && index + 2 < length) {
                int high = hexValue(value[index + 1]);
                int low = hexValue(value[index + 2]);
                if(high >= 0 && low >= 0) {
                    meterName.push_back(static_cast<char>((high << 4) | low));
                    index += 2;
                    continue;
                }
            }
            meterName.push_back(value[index]);
        }
        return !meterName.empty();
    }
}

SettingsHttpModule::SettingsHttpModule(SettingsManager* settings) :
        settings(settings),
        server(nullptr) {
}

std::string SettingsHttpModule::getName() {
    return "settings";
}

bool SettingsHttpModule::begin(httpd_handle_t webServerValue) {
    this->server = webServerValue;
    this->webServer = &this->server;
    return this->server != nullptr && this->settings != nullptr;
}

bool SettingsHttpModule::registerHandler() {
    if(this->server == nullptr) {
        return false;
    }

    httpd_uri_t getSettings = {};
    getSettings.uri = SETTINGS_URI;
    getSettings.method = HTTP_GET;
    getSettings.handler = &SettingsHttpModule::getSettingsHandler;
    getSettings.user_ctx = this;
    if(httpd_register_uri_handler(this->server, &getSettings) != ESP_OK) {
        return false;
    }

    httpd_uri_t patchSettings = {};
    patchSettings.uri = SETTINGS_URI;
    patchSettings.method = HTTP_PATCH;
    patchSettings.handler = &SettingsHttpModule::patchSettingsHandler;
    patchSettings.user_ctx = this;
    if(httpd_register_uri_handler(this->server, &patchSettings) != ESP_OK) {
        return false;
    }

    httpd_uri_t getMeters = {};
    getMeters.uri = METERS_URI;
    getMeters.method = HTTP_GET;
    getMeters.handler = &SettingsHttpModule::getMetersHandler;
    getMeters.user_ctx = this;
    if(httpd_register_uri_handler(this->server, &getMeters) != ESP_OK) {
        return false;
    }

    httpd_uri_t getMeter = {};
    getMeter.uri = "/api/settings/meters/*";
    getMeter.method = HTTP_GET;
    getMeter.handler = &SettingsHttpModule::getMeterHandler;
    getMeter.user_ctx = this;
    if(httpd_register_uri_handler(this->server, &getMeter) != ESP_OK) {
        return false;
    }

    httpd_uri_t patchMeter = {};
    patchMeter.uri = "/api/settings/meters/*";
    patchMeter.method = HTTP_PATCH;
    patchMeter.handler = &SettingsHttpModule::patchMeterHandler;
    patchMeter.user_ctx = this;
    return httpd_register_uri_handler(this->server, &patchMeter) == ESP_OK;
}

bool SettingsHttpModule::startUp() {
    return true;
}

esp_err_t SettingsHttpModule::getSettingsHandler(httpd_req_t* request) {
    SettingsHttpModule* module = static_cast<SettingsHttpModule*>(request->user_ctx);
    if(module == nullptr || module->settings == nullptr) {
        return sendError(request, "500 Internal Server Error", "settings unavailable");
    }
    esp_err_t authorization = authorizeAdmin(request, module->settings);
    if(authorization != ESP_OK) {
        return authorization;
    }
    return module->getSettings(request);
}

esp_err_t SettingsHttpModule::patchSettingsHandler(httpd_req_t* request) {
    SettingsHttpModule* module = static_cast<SettingsHttpModule*>(request->user_ctx);
    if(module == nullptr || module->settings == nullptr) {
        return sendError(request, "500 Internal Server Error", "settings unavailable");
    }
    esp_err_t authorization = authorizeAdmin(request, module->settings);
    if(authorization != ESP_OK) {
        return authorization;
    }
    return module->patchSettings(request);
}

esp_err_t SettingsHttpModule::getMetersHandler(httpd_req_t* request) {
    SettingsHttpModule* module = static_cast<SettingsHttpModule*>(request->user_ctx);
    if(module == nullptr || module->settings == nullptr) {
        return sendError(request, "500 Internal Server Error", "settings unavailable");
    }
    esp_err_t authorization = authorizeAdmin(request, module->settings);
    if(authorization != ESP_OK) {
        return authorization;
    }
    return module->getMeters(request);
}

esp_err_t SettingsHttpModule::getMeterHandler(httpd_req_t* request) {
    SettingsHttpModule* module = static_cast<SettingsHttpModule*>(request->user_ctx);
    if(module == nullptr || module->settings == nullptr) {
        return sendError(request, "500 Internal Server Error", "settings unavailable");
    }
    esp_err_t authorization = authorizeAdmin(request, module->settings);
    if(authorization != ESP_OK) {
        return authorization;
    }
    return module->getMeter(request);
}

esp_err_t SettingsHttpModule::patchMeterHandler(httpd_req_t* request) {
    SettingsHttpModule* module = static_cast<SettingsHttpModule*>(request->user_ctx);
    if(module == nullptr || module->settings == nullptr) {
        return sendError(request, "500 Internal Server Error", "settings unavailable");
    }
    esp_err_t authorization = authorizeAdmin(request, module->settings);
    if(authorization != ESP_OK) {
        return authorization;
    }
    return module->patchMeter(request);
}

esp_err_t SettingsHttpModule::getSettings(httpd_req_t* request) {
    return sendJson(request, "200 OK", this->toJson());
}

esp_err_t SettingsHttpModule::patchSettings(httpd_req_t* request) {
    if(request->content_len > MAX_REQUEST_BODY_SIZE) {
        return sendError(request, "413 Payload Too Large", "request body too large");
    }

    std::string body;
    if(!readRequestBody(request, body)) {
        return sendError(request, "400 Bad Request", "failed to read request body");
    }

    JsonDocument document;
    DeserializationError error = deserializeJson(document, body.c_str(), body.size());
    if(error) {
        return sendError(request, "400 Bad Request", "invalid JSON");
    }
    if(!document.is<JsonObject>()) {
        return sendError(request, "400 Bad Request", "JSON object expected");
    }

    JsonObjectConst object = document.as<JsonObjectConst>();
    SettingsUpdate update;
    if(!readString(object, "name", update.hasName, update.name) ||
       !readPort(object, "httpPort", update.hasHttpPort, update.httpPort) ||
       !readPort(object, "httpsPort", update.hasHttpsPort, update.httpsPort) ||
       !readString(object, "uiPassword", update.hasUiPassword, update.uiPassword) ||
       !readString(object, "metricsPassword", update.hasMetricsPassword, update.metricsPassword) ||
       !readString(object, "certificate", update.hasCertificate, update.certificate) ||
       !readString(object, "privateKey", update.hasPrivateKey, update.privateKey)) {
        return sendError(request, "400 Bad Request", "invalid parameter value");
    }

    if(update.hasName && !this->settings->setDeviceName(update.name)) {
        return sendError(request, "400 Bad Request", "invalid device name");
    }
    if(update.hasHttpPort && !this->settings->setHttpPort(update.httpPort)) {
        return sendError(request, "500 Internal Server Error", "failed to save http port");
    }
    if(update.hasHttpsPort && !this->settings->setHttpsPort(update.httpsPort)) {
        return sendError(request, "500 Internal Server Error", "failed to save https port");
    }
    if(update.hasUiPassword && !this->settings->setUiPassword(update.uiPassword)) {
        return sendError(request, "500 Internal Server Error", "failed to save ui password");
    }
    if(update.hasMetricsPassword && !this->settings->setMetricsPassword(update.metricsPassword)) {
        return sendError(request, "500 Internal Server Error", "failed to save metrics password");
    }
    if(update.hasCertificate && !this->settings->setCertificate(update.certificate)) {
        return sendError(request, "500 Internal Server Error", "failed to save certificate");
    }
    if(update.hasPrivateKey && !this->settings->setPrivateKey(update.privateKey)) {
        return sendError(request, "500 Internal Server Error", "failed to save private key");
    }

    return sendJson(request, "200 OK", this->toJson());
}

esp_err_t SettingsHttpModule::getMeters(httpd_req_t* request) {
    return sendJson(request, "200 OK", this->metersToJson());
}

esp_err_t SettingsHttpModule::getMeter(httpd_req_t* request) {
    std::string meterName;
    if(!extractMeterName(request->uri, meterName)) {
        return sendError(request, "400 Bad Request", "invalid meter name");
    }

    MeterSettings meter;
    if(!this->settings->getMeter(meterName, meter)) {
        return sendError(request, "404 Not Found", "meter not found");
    }

    return sendJson(request, "200 OK", this->meterToJson(meterName, meter));
}

esp_err_t SettingsHttpModule::patchMeter(httpd_req_t* request) {
    std::string meterName;
    if(!extractMeterName(request->uri, meterName)) {
        return sendError(request, "400 Bad Request", "invalid meter name");
    }

    if(request->content_len > MAX_REQUEST_BODY_SIZE) {
        return sendError(request, "413 Payload Too Large", "request body too large");
    }

    std::string body;
    if(!readRequestBody(request, body)) {
        return sendError(request, "400 Bad Request", "failed to read request body");
    }

    JsonDocument document;
    DeserializationError error = deserializeJson(document, body.c_str(), body.size());
    if(error) {
        return sendError(request, "400 Bad Request", "invalid JSON");
    }
    if(!document.is<JsonObject>()) {
        return sendError(request, "400 Bad Request", "JSON object expected");
    }

    JsonObjectConst object = document.as<JsonObjectConst>();
    MeterUpdate update;
    if(!readDouble(object, "reading", update.hasReading, update.reading) ||
       !readUInt64(object, "readingTimestamp", update.hasReadingTimestamp, update.readingTimestamp) ||
       !readDouble(object, "currentConsumption", update.hasCurrentConsumption, update.currentConsumption) ||
       !readDouble(object, "incrementPerPulse", update.hasIncrementPerPulse, update.incrementPerPulse) ||
       !readUnsigned(object, "stabilizationInterval", update.hasStabilizationInterval, update.stabilizationInterval)) {
        return sendError(request, "400 Bad Request", "invalid meter parameter");
    }

    bool created = false;
    if(!this->settings->hasMeter(meterName)) {
        double reading = update.hasReading ? update.reading : 0.0;
        uint64_t readingTimestamp = update.hasReadingTimestamp ? update.readingTimestamp : 0;
        double currentConsumption = update.hasCurrentConsumption ? update.currentConsumption : 0.0;
        double increment = update.hasIncrementPerPulse ? update.incrementPerPulse : 0.0;
        uint32_t interval = update.hasStabilizationInterval ? update.stabilizationInterval : 0;
        if(!this->settings->createMeter(meterName, increment, interval, reading,
                readingTimestamp, currentConsumption)) {
            return sendError(request, "500 Internal Server Error", "failed to create meter");
        }
        created = true;
    } else {
        if(update.hasReading) {
            bool stored = update.hasReadingTimestamp
                ? this->settings->setMeterReading(meterName, update.reading, update.readingTimestamp)
                : this->settings->setMeterReading(meterName, update.reading);
            if(!stored) {
                return sendError(request, "500 Internal Server Error", "failed to save meter reading");
            }
        } else if(update.hasReadingTimestamp &&
                  !this->settings->setMeterReadingTimestamp(meterName, update.readingTimestamp)) {
            return sendError(request, "500 Internal Server Error", "failed to save meter timestamp");
        }
        if(update.hasCurrentConsumption &&
           !this->settings->setMeterCurrentConsumption(meterName, update.currentConsumption)) {
            return sendError(request, "500 Internal Server Error", "failed to save meter consumption");
        }
        if(update.hasIncrementPerPulse &&
           !this->settings->setMeterIncrementPerPulse(meterName, update.incrementPerPulse)) {
            return sendError(request, "500 Internal Server Error", "failed to save meter increment");
        }
        if(update.hasStabilizationInterval &&
           !this->settings->setMeterStabilizationInterval(meterName, update.stabilizationInterval)) {
            return sendError(request, "500 Internal Server Error", "failed to save meter interval");
        }
    }

    MeterSettings meter;
    if(!this->settings->getMeter(meterName, meter)) {
        return sendError(request, "500 Internal Server Error", "failed to read meter");
    }

    const char* status = created ? "201 Created" : "200 OK";
    return sendJson(request, status, this->meterToJson(meterName, meter));
}

std::string SettingsHttpModule::toJson() const {
    JsonDocument document;
    document["name"] = this->settings->getDeviceName();
    document["httpPort"] = this->settings->getHttpPort();
    document["httpsPort"] = this->settings->getHttpsPort();
    document["uiPasswordSet"] = !this->settings->getUiPassword().empty();
    document["metricsPasswordSet"] = !this->settings->getMetricsPassword().empty();
    document["certificateSet"] = this->settings->hasCertificate();
    document["privateKeySet"] = this->settings->hasPrivateKey();

    JsonArray meters = document["meters"].to<JsonArray>();
    for(const std::string& meterName : this->settings->getMeterNames()) {
        MeterSettings meter;
        if(this->settings->getMeter(meterName, meter)) {
            JsonObject object = meters.add<JsonObject>();
            addMeterToJson(object, meterName, meter);
        }
    }

    String output;
    serializeJson(document, output);
    return std::string(output.c_str(), output.length());
}

std::string SettingsHttpModule::metersToJson() const {
    JsonDocument document;
    JsonArray meters = document.to<JsonArray>();
    for(const std::string& meterName : this->settings->getMeterNames()) {
        MeterSettings meter;
        if(this->settings->getMeter(meterName, meter)) {
            JsonObject object = meters.add<JsonObject>();
            addMeterToJson(object, meterName, meter);
        }
    }

    String output;
    serializeJson(document, output);
    return std::string(output.c_str(), output.length());
}

std::string SettingsHttpModule::meterToJson(const std::string& meterName,
                                           const MeterSettings& meter) const {
    JsonDocument document;
    JsonObject object = document.to<JsonObject>();
    addMeterToJson(object, meterName, meter);

    String output;
    serializeJson(document, output);
    return std::string(output.c_str(), output.length());
}
