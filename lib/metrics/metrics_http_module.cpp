#include "metrics_http_module.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {
    const char* const METRICS_URI = "/metrics";
    const char* const METRICS_CONTENT_TYPE = "text/plain; version=0.0.4; charset=utf-8";

    int base64Value(char character) {
        if(character >= 'A' && character <= 'Z') {
            return character - 'A';
        }
        if(character >= 'a' && character <= 'z') {
            return character - 'a' + 26;
        }
        if(character >= '0' && character <= '9') {
            return character - '0' + 52;
        }
        if(character == '+') {
            return 62;
        }
        if(character == '/') {
            return 63;
        }
        return -1;
    }

    bool decodeBase64(const char* input, std::string& output) {
        output.clear();
        int value = 0;
        int bits = 0;
        for(const char* pointer = input; *pointer != '\0'; pointer++) {
            if(*pointer == '=') {
                break;
            }
            int decoded = base64Value(*pointer);
            if(decoded < 0) {
                if(*pointer == '\r' || *pointer == '\n') {
                    continue;
                }
                return false;
            }
            value = (value << 6) | decoded;
            bits += 6;
            if(bits >= 8) {
                bits -= 8;
                output.push_back(static_cast<char>((value >> bits) & 0xFF));
                value &= (1 << bits) - 1;
            }
        }
        return true;
    }

    std::string escapeLabelValue(const std::string& value) {
        std::string escaped;
        escaped.reserve(value.size());
        for(char character : value) {
            switch(character) {
                case '\\':
                    escaped += "\\\\";
                    break;
                case '"':
                    escaped += "\\\"";
                    break;
                case '\n':
                    escaped += "\\n";
                    break;
                default:
                    escaped.push_back(character);
                    break;
            }
        }
        return escaped;
    }

    void appendMetric(std::string& output, const char* metricName,
                      const std::string& deviceName, const std::string& meterName,
                      double value) {
        char number[64];
        snprintf(number, sizeof(number), "%.10g", value);

        output += metricName;
        output += "{device=\"";
        output += escapeLabelValue(deviceName);
        output += "\",meter=\"";
        output += escapeLabelValue(meterName);
        output += "\"} ";
        output += number;
        output += '\n';
    }

    esp_err_t sendText(httpd_req_t* request, const char* status, const std::string& body) {
        httpd_resp_set_status(request, status);
        httpd_resp_set_type(request, METRICS_CONTENT_TYPE);
        httpd_resp_set_hdr(request, "Cache-Control", "no-store");
        httpd_resp_set_hdr(request, "Connection", "close");
        return httpd_resp_send(request, body.c_str(), body.size());
    }
}

MetricsHttpModule::MetricsHttpModule(SettingsManager* settings) :
        settings(settings),
        server(nullptr) {
}

std::string MetricsHttpModule::getName() {
    return "metrics";
}

bool MetricsHttpModule::begin(httpd_handle_t webServerValue) {
    this->server = webServerValue;
    this->webServer = &this->server;
    return this->server != nullptr && this->settings != nullptr;
}

bool MetricsHttpModule::registerHandler() {
    if(this->server == nullptr) {
        return false;
    }

    httpd_uri_t metrics = {};
    metrics.uri = METRICS_URI;
    metrics.method = HTTP_GET;
    metrics.handler = &MetricsHttpModule::metricsHandler;
    metrics.user_ctx = this;
    return httpd_register_uri_handler(this->server, &metrics) == ESP_OK;
}

bool MetricsHttpModule::startUp() {
    return true;
}

esp_err_t MetricsHttpModule::metricsHandler(httpd_req_t* request) {
    MetricsHttpModule* module = static_cast<MetricsHttpModule*>(request->user_ctx);
    if(module == nullptr || module->settings == nullptr) {
        httpd_resp_set_status(request, "500 Internal Server Error");
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        httpd_resp_set_hdr(request, "Connection", "close");
        return httpd_resp_send(request, "metrics unavailable\n", HTTPD_RESP_USE_STRLEN);
    }
    return module->getMetrics(request);
}

bool MetricsHttpModule::isAuthorized(httpd_req_t* request) const {
    const std::string& password = this->settings->getMetricsPassword();
    if(password.empty()) {
        return true;
    }

    char header[256];
    if(httpd_req_get_hdr_value_str(request, "Authorization", header, sizeof(header)) != ESP_OK) {
        return false;
    }
    if(strncmp(header, "Basic ", 6) != 0) {
        return false;
    }

    std::string decoded;
    if(!decodeBase64(header + 6, decoded)) {
        return false;
    }
    size_t separator = decoded.find(':');
    if(separator == std::string::npos) {
        return false;
    }
    return decoded.substr(separator + 1) == password;
}

esp_err_t MetricsHttpModule::getMetrics(httpd_req_t* request) const {
    if(!this->isAuthorized(request)) {
        httpd_resp_set_status(request, "401 Unauthorized");
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        httpd_resp_set_hdr(request, "WWW-Authenticate", "Basic realm=\"metrics\"");
        httpd_resp_set_hdr(request, "Cache-Control", "no-store");
        httpd_resp_set_hdr(request, "Connection", "close");
        return httpd_resp_send(request, "unauthorized\n", HTTPD_RESP_USE_STRLEN);
    }

    return sendText(request, "200 OK", this->buildMetrics());
}

std::string MetricsHttpModule::buildMetrics() const {
    std::string output;
    output.reserve(256);

    output += "# HELP smart_home_agent_meter_reading Current meter reading.\n";
    output += "# TYPE smart_home_agent_meter_reading gauge\n";
    output += "# HELP smart_home_agent_meter_consumption Current meter consumption.\n";
    output += "# TYPE smart_home_agent_meter_consumption gauge\n";
    output += "# HELP smart_home_agent_meter_reading_timestamp_seconds Unix timestamp of the last meter reading.\n";
    output += "# TYPE smart_home_agent_meter_reading_timestamp_seconds gauge\n";

    const std::string& deviceName = this->settings->getDeviceName();
    std::vector<std::string> meterNames = this->settings->getMeterNames();
    for(const std::string& meterName : meterNames) {
        MeterSettings meter;
        if(!this->settings->getMeter(meterName, meter)) {
            continue;
        }
        appendMetric(output, "smart_home_agent_meter_reading", deviceName, meterName, meter.reading);
        appendMetric(output, "smart_home_agent_meter_consumption", deviceName, meterName, meter.currentConsumption);
        appendMetric(output, "smart_home_agent_meter_reading_timestamp_seconds", deviceName, meterName,
                     static_cast<double>(meter.readingTimestamp) / 1000.0);
    }

    return output;
}
