#include "metrics_http_module.h"

#include <cstdio>
#include <vector>

#include "basic_auth.h"

namespace {
    const char* const METRICS_URI = "/metrics";
    const char* const METRICS_CONTENT_TYPE = "text/plain; version=0.0.4; charset=utf-8";
    const char* const METRICS_AUTH_USERNAME = "metrics";
    const char* const METRICS_AUTH_REALM = "metrics";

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
    return checkBasicAuth(request, METRICS_AUTH_USERNAME, this->settings->getMetricsPassword());
}

esp_err_t MetricsHttpModule::getMetrics(httpd_req_t* request) const {
    if(!this->isAuthorized(request)) {
        prepareBasicAuthChallenge(request, METRICS_AUTH_REALM);
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        return httpd_resp_send(request, "unauthorized\n", HTTPD_RESP_USE_STRLEN);
    }

    return sendText(request, "200 OK", this->buildMetrics());
}

std::string MetricsHttpModule::buildMetrics() const {
    struct MeterMetric {
        std::string name;
        MeterSettings settings;
    };

    std::vector<MeterMetric> meters;
    for(const std::string& meterName : this->settings->getMeterNames()) {
        MeterSettings meter;
        if(this->settings->getMeter(meterName, meter)) {
            meters.push_back({meterName, meter});
        }
    }

    const std::string& deviceName = this->settings->getDeviceName();
    std::string output;
    output.reserve(256 + meters.size() * 192);

    output += "# HELP smart_home_agent_meter_reading Current meter reading.\n";
    output += "# TYPE smart_home_agent_meter_reading gauge\n";
    for(const MeterMetric& meter : meters) {
        appendMetric(output, "smart_home_agent_meter_reading", deviceName, meter.name, meter.settings.reading);
    }

    output += "# HELP smart_home_agent_meter_consumption Current meter consumption.\n";
    output += "# TYPE smart_home_agent_meter_consumption gauge\n";
    for(const MeterMetric& meter : meters) {
        appendMetric(output, "smart_home_agent_meter_consumption", deviceName, meter.name, meter.settings.currentConsumption);
    }

    output += "# HELP smart_home_agent_meter_reading_timestamp_seconds Unix timestamp of the last meter reading.\n";
    output += "# TYPE smart_home_agent_meter_reading_timestamp_seconds gauge\n";
    for(const MeterMetric& meter : meters) {
        appendMetric(output, "smart_home_agent_meter_reading_timestamp_seconds", deviceName, meter.name,
                     static_cast<double>(meter.settings.readingTimestamp) / 1000.0);
    }

    return output;
}
