#pragma once

#include <string>

#include <esp_http_server.h>

#include "communication.h"
#include "settings.h"

class SettingsHttpModule : public HttpServerModule {
private:
    SettingsManager* settings;
    httpd_handle_t server;

    static esp_err_t getSettingsHandler(httpd_req_t* request);
    static esp_err_t patchSettingsHandler(httpd_req_t* request);
    static esp_err_t getMetersHandler(httpd_req_t* request);
    static esp_err_t getMeterHandler(httpd_req_t* request);
    static esp_err_t patchMeterHandler(httpd_req_t* request);

    esp_err_t getSettings(httpd_req_t* request);
    esp_err_t patchSettings(httpd_req_t* request);
    esp_err_t getMeters(httpd_req_t* request);
    esp_err_t getMeter(httpd_req_t* request);
    esp_err_t patchMeter(httpd_req_t* request);
    std::string toJson() const;
    std::string metersToJson() const;
    std::string meterToJson(const std::string& meterName, const MeterSettings& meter) const;
public:
    explicit SettingsHttpModule(SettingsManager* settings);
    std::string getName() override;
    bool begin(httpd_handle_t webServerValue) override;
    bool registerHandler() override;
    bool startUp() override;
};
