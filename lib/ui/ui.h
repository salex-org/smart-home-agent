#pragma once

#include <string>

#include <esp_http_server.h>

#include "communication.h"

class UiHttpModule : public HttpServerModule {
private:
    httpd_handle_t server;
    bool mounted;

    static esp_err_t rootHandler(httpd_req_t* request);
    static esp_err_t fileHandler(httpd_req_t* request);

    esp_err_t serveFile(httpd_req_t* request, const char* path, bool fallbackToIndex) const;
    static const char* getContentType(const char* path);
    static bool endsWith(const char* value, const char* suffix);
    static bool hasExtension(const char* path);

public:
    UiHttpModule();
    std::string getName() override;
    bool begin(httpd_handle_t webServerValue) override;
    bool registerHandler() override;
    bool startUp() override;
};
