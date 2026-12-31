#pragma once

#include <Arduino.h>

#include <string>
#include <vector>

#include <esp_http_server.h>

#include "settings.h"

class HttpServer;
class HttpServerModule;
class NetworkManager;

class HttpServer {
private:
    SettingsManager* settings;
    httpd_handle_t webServer;
    httpd_handle_t redirectWebServer;
    std::vector<HttpServerModule*> modules;

    static esp_err_t redirectHandler(httpd_req_t* request);
public:
    explicit HttpServer(
            std::vector<HttpServerModule*> modules,
            SettingsManager* settings);
    bool begin();
    void loop();
};

class HttpServerModule {
protected:
    httpd_handle_t* webServer = nullptr;
public:
    virtual bool begin(httpd_handle_t webServerValue);
    virtual std::string getName();
    virtual bool registerHandler() = 0;
    virtual bool startUp() = 0;
};

struct NetworkRadio {
    std::string ssid;
    int32_t rssi;
    int32_t channel;
    bool encrypted;
};

struct NetworkAddresses {
    std::string ip;
    std::string subnet;
    std::string broadcsat;
    std::string gateway;
    std::string dns;
};

struct Network {
    NetworkRadio radio;
    NetworkAddresses addresses;
};

class NetworkManager {
public:
    virtual bool begin(const std::string& hostname, const std::string& password) = 0;
    virtual std::vector<NetworkRadio> findNetworks() = 0;
    virtual bool isInternal(const IPAddress& address) = 0;
    virtual bool isConnected() = 0;
    virtual bool connect(const std::string& ssid, const std::string& password) = 0;
    virtual bool disconnect() = 0;
    virtual NetworkAddresses internalAddresses() = 0;
    virtual Network externalNetwork() = 0;
};