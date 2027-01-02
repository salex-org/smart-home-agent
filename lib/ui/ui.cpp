#include "ui.h"

#include <SPIFFS.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {
    const char* const UI_MOUNT_PATH = "/ui";
    const char* const UI_PARTITION_LABEL = "ui";
    const char* const UI_INDEX_FILE = "index.html";
    const size_t UI_PATH_BUFFER_SIZE = 256;
    const size_t UI_FULL_PATH_BUFFER_SIZE = 300;
    const size_t STREAM_BUFFER_SIZE = 4096;
    const uint8_t MAX_OPEN_FILES = 10;
}

UiHttpModule::UiHttpModule() :
        server(nullptr),
        mounted(false) {
}

std::string UiHttpModule::getName() {
    return "ui";
}

bool UiHttpModule::begin(httpd_handle_t webServerValue) {
    this->server = webServerValue;
    this->webServer = &this->server;
    return this->server != nullptr;
}

bool UiHttpModule::registerHandler() {
    if(this->server == nullptr) {
        return false;
    }

    httpd_uri_t root = {};
    root.uri = "/";
    root.method = HTTP_GET;
    root.handler = &UiHttpModule::rootHandler;
    root.user_ctx = this;
    if(httpd_register_uri_handler(this->server, &root) != ESP_OK) {
        return false;
    }

    httpd_uri_t files = {};
    files.uri = "/*";
    files.method = HTTP_GET;
    files.handler = &UiHttpModule::fileHandler;
    files.user_ctx = this;
    return httpd_register_uri_handler(this->server, &files) == ESP_OK;
}

bool UiHttpModule::startUp() {
    if(this->mounted) {
        return true;
    }

    if(!SPIFFS.begin(false, UI_MOUNT_PATH, MAX_OPEN_FILES, UI_PARTITION_LABEL)) {
        Serial.println("UI-Dateisystem konnte nicht gemountet werden");
        return false;
    }

    this->mounted = true;
    Serial.printf("UI-Dateisystem gemountet: %u von %u Bytes belegt\n",
        static_cast<unsigned>(SPIFFS.usedBytes()),
        static_cast<unsigned>(SPIFFS.totalBytes()));
    return true;
}

esp_err_t UiHttpModule::rootHandler(httpd_req_t* request) {
    UiHttpModule* module = static_cast<UiHttpModule*>(request->user_ctx);
    if(module == nullptr) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "UI unavailable");
    }
    httpd_resp_set_hdr(request, "Connection", "close");
    return module->serveFile(request, UI_INDEX_FILE, false);
}

esp_err_t UiHttpModule::fileHandler(httpd_req_t* request) {
    UiHttpModule* module = static_cast<UiHttpModule*>(request->user_ctx);
    if(module == nullptr) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "UI unavailable");
    }
    httpd_resp_set_hdr(request, "Connection", "close");
    if(request->uri == nullptr) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid URI");
    }

    // Strip leading slashes and query string.
    const char* path = request->uri;
    while(*path == '/') {
        path++;
    }
    size_t length = strcspn(path, "?");
    if(length >= UI_PATH_BUFFER_SIZE) {
        return httpd_resp_send_err(request, HTTPD_414_URI_TOO_LONG, "URI too long");
    }

    char pathBuffer[UI_PATH_BUFFER_SIZE];
    memcpy(pathBuffer, path, length);
    pathBuffer[length] = '\0';

    // Reject path traversal attempts.
    if(strstr(pathBuffer, "..") != nullptr || strchr(pathBuffer, '\\') != nullptr) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid path");
    }

    if(pathBuffer[0] == '\0') {
        return module->serveFile(request, UI_INDEX_FILE, false);
    }
    return module->serveFile(request, pathBuffer, true);
}

esp_err_t UiHttpModule::serveFile(httpd_req_t* request, const char* path, bool fallbackToIndex) const {
    char fullPath[UI_FULL_PATH_BUFFER_SIZE];
    const char* servedPath = path;
    snprintf(fullPath, sizeof(fullPath), "%s/%s", UI_MOUNT_PATH, path);

    FILE* file = fopen(fullPath, "rb");
    if(file == nullptr && fallbackToIndex && !hasExtension(path)) {
        // Serve the SPA entry point for client-side routes without a file extension.
        servedPath = UI_INDEX_FILE;
        snprintf(fullPath, sizeof(fullPath), "%s/%s", UI_MOUNT_PATH, UI_INDEX_FILE);
        file = fopen(fullPath, "rb");
    }
    if(file == nullptr) {
        return httpd_resp_send_err(request, HTTPD_404_NOT_FOUND, "File not found");
    }

    httpd_resp_set_type(request, getContentType(servedPath));
    httpd_resp_set_hdr(request, "Cache-Control", "no-cache");

    // The HTTP server processes requests in a single task, so a static buffer
    // avoids heap allocations/fragmentation on every request.
    static char streamBuffer[STREAM_BUFFER_SIZE];

    esp_err_t result = ESP_OK;
    size_t bytesRead;
    while((bytesRead = fread(streamBuffer, 1, STREAM_BUFFER_SIZE, file)) > 0) {
        result = httpd_resp_send_chunk(request, streamBuffer, bytesRead);
        if(result != ESP_OK) {
            break;
        }
    }

    if(result == ESP_OK && ferror(file)) {
        result = ESP_FAIL;
    }

    fclose(file);

    if(result == ESP_OK) {
        result = httpd_resp_send_chunk(request, nullptr, 0);
    }
    if(result != ESP_OK) {
        Serial.printf("UI: Senden von %s fehlgeschlagen (err=%d)\n",
            servedPath, static_cast<int>(result));
    }
    return result;
}

const char* UiHttpModule::getContentType(const char* path) {
    if(endsWith(path, ".html")) return "text/html; charset=utf-8";
    if(endsWith(path, ".css")) return "text/css; charset=utf-8";
    if(endsWith(path, ".js")) return "application/javascript; charset=utf-8";
    if(endsWith(path, ".mjs")) return "application/javascript; charset=utf-8";
    if(endsWith(path, ".json")) return "application/json";
    if(endsWith(path, ".ico")) return "image/x-icon";
    if(endsWith(path, ".png")) return "image/png";
    if(endsWith(path, ".jpg") || endsWith(path, ".jpeg")) return "image/jpeg";
    if(endsWith(path, ".gif")) return "image/gif";
    if(endsWith(path, ".svg")) return "image/svg+xml";
    if(endsWith(path, ".webp")) return "image/webp";
    if(endsWith(path, ".woff")) return "font/woff";
    if(endsWith(path, ".woff2")) return "font/woff2";
    if(endsWith(path, ".ttf")) return "font/ttf";
    if(endsWith(path, ".wasm")) return "application/wasm";
    if(endsWith(path, ".txt")) return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

bool UiHttpModule::endsWith(const char* value, const char* suffix) {
    size_t valueLength = strlen(value);
    size_t suffixLength = strlen(suffix);
    if(suffixLength > valueLength) {
        return false;
    }
    return strcmp(value + valueLength - suffixLength, suffix) == 0;
}

bool UiHttpModule::hasExtension(const char* path) {
    const char* lastSlash = strrchr(path, '/');
    const char* dot = strrchr(lastSlash != nullptr ? lastSlash + 1 : path, '.');
    return dot != nullptr && dot[1] != '\0';
}
