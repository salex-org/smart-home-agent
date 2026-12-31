#pragma once

#include <string>

#include <esp_http_server.h>

#include "communication.h"
#include "settings.h"

class MetricsHttpModule : public HttpServerModule {
private:
    SettingsManager* settings;
    httpd_handle_t server;

    static esp_err_t metricsHandler(httpd_req_t* request);

    esp_err_t getMetrics(httpd_req_t* request) const;
    bool isAuthorized(httpd_req_t* request) const;
    std::string buildMetrics() const;
public:
    explicit MetricsHttpModule(SettingsManager* settings);
    std::string getName() override;
    bool begin(httpd_handle_t webServerValue) override;
    bool registerHandler() override;
    bool startUp() override;
};
