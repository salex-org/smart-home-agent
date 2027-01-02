#include "communication.h"

#include <cstdio>
#include <cstring>

#include <esp_heap_caps.h>
#include <esp_https_server.h>
#include <esp_idf_version.h>

namespace {

bool startHttpServerOnPort(httpd_handle_t* server, uint16_t port) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = port;
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.max_open_sockets = 1;
    config.lru_purge_enable = false;
    config.recv_wait_timeout = 2;

    if(httpd_start(server, &config) != ESP_OK) {
        Serial.printf("HTTP-Server konnte nicht auf Port %u gestartet werden\n",
            static_cast<unsigned>(port));
        *server = nullptr;
        return false;
    }

    Serial.printf("HTTP-Server gestartet (Port %u), freier Heap: %u Bytes, groesster Block: %u Bytes\n",
        static_cast<unsigned>(port),
        static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
    return true;
}

bool startHttpsServerOnPort(httpd_handle_t* server, uint16_t port,
        const std::string& certificate, const std::string& privateKey) {
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
    config.port_secure = port;
    config.httpd.uri_match_fn = httpd_uri_match_wildcard;
    // TLS needs a lot of RAM per connection. Serve one connection at a time and
    // close it after each response, so the browser's parallel requests queue up
    // instead of purging just-established TLS sessions.
    config.httpd.max_open_sockets = 1;
    config.httpd.lru_purge_enable = false;
    // Safari opens speculative connections without sending a request. Keep the
    // receive timeout short so such a connection does not block the single socket
    // for the full default of 5 seconds.
    config.httpd.recv_wait_timeout = 2;
    // mbedTLS handshake plus file handling needs more stack than plain HTTP.
    config.httpd.stack_size = 16384;

#if defined(ESP_IDF_VERSION_MAJOR) && ESP_IDF_VERSION_MAJOR >= 5
    config.servercert = reinterpret_cast<const uint8_t*>(certificate.c_str());
    config.servercert_len = certificate.size() + 1;
#else
    // In ESP-IDF 4.x the server certificate is passed via cacert_pem/cacert_len
    config.cacert_pem = reinterpret_cast<const uint8_t*>(certificate.c_str());
    config.cacert_len = certificate.size() + 1;
#endif
    config.prvtkey_pem = reinterpret_cast<const uint8_t*>(privateKey.c_str());
    config.prvtkey_len = privateKey.size() + 1;

    if(httpd_ssl_start(server, &config) != ESP_OK) {
        Serial.printf("HTTPS-Server konnte nicht auf Port %u gestartet werden\n",
            static_cast<unsigned>(port));
        *server = nullptr;
        return false;
    }

    Serial.printf("HTTPS-Server gestartet (Port %u), freier Heap: %u Bytes, groesster Block: %u Bytes\n",
        static_cast<unsigned>(port),
        static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
    return true;
}

}

bool HttpServerModule::begin(httpd_handle_t webServerValue) {
    return webServerValue != nullptr;
}

std::string HttpServerModule::getName() {
    return "";
}

HttpServer::HttpServer(std::vector<HttpServerModule*> modules,
            SettingsManager* settings) :
        settings(settings),
        webServer(nullptr),
        redirectWebServer(nullptr),
        modules(modules) {
    if(settings == nullptr) {
        Serial.println("HTTP-Server nicht gestartet: Einstellungen nicht gesetzt");
        return;
    }

    uint16_t httpPort = settings->getHttpPort();
    uint16_t httpsPort = settings->getHttpsPort();

    if(settings->hasTlsCredentials()) {
        if(!startHttpsServerOnPort(&this->webServer, httpsPort,
                settings->getCertificate(), settings->getPrivateKey())) {
            Serial.println("HTTPS-Server nicht verfuegbar, starte HTTP-Server");
            startHttpServerOnPort(&this->webServer, httpPort);
            return;
        }

        if(!startHttpServerOnPort(&this->redirectWebServer, httpPort)) {
            Serial.println("HTTP-Redirect-Server konnte nicht gestartet werden");
            return;
        }

        httpd_uri_t redirect = {};
        redirect.uri = "/*";
        redirect.method = HTTP_GET;
        redirect.handler = &HttpServer::redirectHandler;
        redirect.user_ctx = this;
        if(httpd_register_uri_handler(this->redirectWebServer, &redirect) != ESP_OK) {
            Serial.println("HTTP-Redirect-Route konnte nicht registriert werden");
            httpd_stop(this->redirectWebServer);
            this->redirectWebServer = nullptr;
        }
    } else {
        startHttpServerOnPort(&this->webServer, httpPort);
    }
}

bool HttpServer::begin() {
    if(this->webServer == nullptr) {
        Serial.println("HTTP-Server nicht gestartet");
        return false;
    }

    for(HttpServerModule* module : this->modules) {
        if(module == nullptr) {
            continue;
        }
        if(!module->begin(this->webServer)) {
            Serial.printf("HTTP-Modul %s konnte nicht initialisiert werden\n",
                module->getName().c_str());
            return false;
        }
        if(!module->startUp()) {
            Serial.printf("HTTP-Modul %s konnte nicht gestartet werden\n",
                module->getName().c_str());
            return false;
        }
        if(!module->registerHandler()) {
            Serial.printf("HTTP-Modul %s konnte keine Handler registrieren\n",
                module->getName().c_str());
            return false;
        }
    }
    return true;
}

void HttpServer::loop() {
}

esp_err_t HttpServer::redirectHandler(httpd_req_t* request) {
    HttpServer* server = static_cast<HttpServer*>(request->user_ctx);
    uint16_t httpsPort = server->settings->getHttpsPort();

    char host[128];
    if(httpd_req_get_hdr_value_str(request, "Host", host, sizeof(host)) != ESP_OK || host[0] == '\0') {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Missing Host header");
    }

    // Strip the HTTP port, but keep IPv6 brackets intact.
    char* portSeparator = strrchr(host, ':');
    if(portSeparator != nullptr) {
        char* closingBracket = strchr(host, ']');
        if(closingBracket == nullptr || closingBracket < portSeparator) {
            *portSeparator = '\0';
        }
    }

    char location[768];
    int length;
    if(httpsPort == SettingsManager::DEFAULT_HTTPS_PORT) {
        length = snprintf(location, sizeof(location), "https://%s%s", host, request->uri);
    } else {
        length = snprintf(location, sizeof(location), "https://%s:%u%s",
            host, static_cast<unsigned>(httpsPort), request->uri);
    }
    if(length < 0 || static_cast<size_t>(length) >= sizeof(location)) {
        return httpd_resp_send_err(request, HTTPD_414_URI_TOO_LONG, "URI too long");
    }

    httpd_resp_set_status(request, "301 Moved Permanently");
    httpd_resp_set_hdr(request, "Location", location);
    httpd_resp_set_hdr(request, "Connection", "close");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, nullptr, 0);
}
