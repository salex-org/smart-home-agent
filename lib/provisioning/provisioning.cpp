#include "provisioning.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiProv.h>
#include <esp_system.h>
#include <esp_wifi.h>

#include <cstdio>

namespace {
    const int PROV_POP_LENGTH = 6;
    const unsigned long PROV_RESTART_DELAY_MS = 10000UL;

    volatile bool provisioningSucceeded = false;
    volatile bool provisioningEnded = false;
    volatile unsigned long provisioningSucceededAt = 0UL;
    bool stopProvisioningRequested = false;

    void onProvisioningEvent(arduino_event_t* event) {
        switch(event->event_id) {
            case ARDUINO_EVENT_PROV_START:
                Serial.println("BLE Provisioning gestartet");
                break;
            case ARDUINO_EVENT_PROV_CRED_RECV:
                Serial.println("WLAN-Daten empfangen");
                break;
            case ARDUINO_EVENT_PROV_CRED_FAIL:
                Serial.println("Provisioning fehlgeschlagen");
                break;
            case ARDUINO_EVENT_PROV_CRED_SUCCESS:
                Serial.println("Provisioning erfolgreich");
                provisioningSucceeded = true;
                provisioningSucceededAt = millis();
                break;
            case ARDUINO_EVENT_PROV_END:
                Serial.println("BLE Provisioning beendet");
                provisioningEnded = true;
                break;
            default:
                break;
        }
    }
}

class Provisioner::ProvisioningPage : public DisplayPage {
public:
    explicit ProvisioningPage(Provisioner* provisioner) :
        provisioner(provisioner) {}

    std::string getName() const override {
        return "provisioning";
    }

    void render() override {
        display->setTextAlignment(TEXT_ALIGN_LEFT);
        display->setFont(ArialMT_Plain_10);
        display->drawString(0, 0, "Konfigurations-Modus");
        display->drawLine(0, 12, 127, 12);

        if(provisioner == nullptr) {
            display->drawString(0, 15, "Provisioning");
            return;
        }

        char serviceLine[40];
        char popLine[24];
        snprintf(serviceLine, sizeof(serviceLine), "Name: %s", provisioner->getDeviceName().c_str());
        snprintf(popLine, sizeof(popLine), "POP: %s", provisioner->getPop().c_str());

        display->drawString(0, 15, "ESP BLE Provisioning App");
        display->drawString(0, 27, "verwenden:");
        display->drawString(0, 39, serviceLine);
        display->drawString(0, 51, popLine);
    }
private:
    Provisioner* provisioner;
};

Provisioner::Provisioner(DisplayManager* displayManager, const std::string& deviceName) :
    displayManager(displayManager),
    deviceName(deviceName),
    page(new ProvisioningPage(this)) {
    if(this->displayManager != nullptr) {
        this->displayManager->addPage(this->page.get());
    }
}

Provisioner::~Provisioner() = default;

bool Provisioner::hasWiFiCredentials() {
    if(!WiFi.mode(WIFI_STA)) {
        Serial.println("Provisioning: WiFi konnte nicht initialisiert werden");
        return false;
    }

    wifi_config_t config = {};
    if(esp_wifi_get_config(WIFI_IF_STA, &config) != ESP_OK) {
        Serial.println("Provisioning: WiFi-Konfiguration konnte nicht gelesen werden");
        return false;
    }

    return config.sta.ssid[0] != '\0';
}

const std::string& Provisioner::getDeviceName() const {
    return this->deviceName;
}

const std::string& Provisioner::getPop() const {
    return this->pop;
}

void Provisioner::generatePop() {
    static const char digits[] = "0123456789";
    this->pop.clear();
    for(int i = 0; i < PROV_POP_LENGTH; i++) {
        this->pop.push_back(digits[esp_random() % (sizeof(digits) - 1)]);
    }
}

void Provisioner::begin(bool resetProvisioning) {
    provisioningSucceeded = false;
    provisioningEnded = false;
    provisioningSucceededAt = 0UL;
    stopProvisioningRequested = false;

    this->generatePop();
    Serial.printf("Starte Konfigurations-Modus, Service: %s, PoP: %s, reset: %d\n",
                  this->deviceName.c_str(), this->pop.c_str(), resetProvisioning);

    // BLE provisioning starts WiFi itself, so release the stack that was only
    // initialized to check for stored credentials.
    WiFi.mode(WIFI_OFF);

    WiFi.onEvent(onProvisioningEvent);
    WiFiProv.beginProvision(
        WIFI_PROV_SCHEME_BLE,
        WIFI_PROV_SCHEME_HANDLER_FREE_BTDM,
        WIFI_PROV_SECURITY_1,
        this->pop.c_str(),
        this->deviceName.c_str(),
        NULL,
        NULL,
        resetProvisioning
    );
}

void Provisioner::loop() {
    // Keep the BLE provisioning service alive for a while after the device got
    // an IP, so the phone app can poll the final "connected" status before we
    // restart.
    if(provisioningSucceeded && !stopProvisioningRequested &&
       millis() - provisioningSucceededAt >= PROV_RESTART_DELAY_MS) {
        stopProvisioningRequested = true;
        wifi_prov_mgr_stop_provisioning();
    }
    if(provisioningEnded) {
        delay(100);
        ESP.restart();
    }
}
