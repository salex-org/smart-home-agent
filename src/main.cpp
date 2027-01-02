#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include <ctime>
#include <memory>
#include <vector>

#include <esp_bt.h>
#include <esp_system.h>

#include "communication.h"
#include "display.h"
#include "hardware.h"
#include "measuring.h"
#include "metrics_http_module.h"
#include "provisioning.h"
#include "setting_http_module.h"
#include "settings.h"
#include "ui.h"

// Workaround for arduino-esp32 2.x: initArduino() releases all BT memory if the weak
// btInUse() (returning false) is linked instead of the strong one from esp32-hal-bt.c.
// Referencing it here forces the linker to pull in esp32-hal-bt.o.
extern "C" bool btInUse();

enum ProgramMode {
    RUN_MODE,
    PROVISIONING_MODE
};

class WelcomePage : public DisplayPage {
public:
    std::string getName() const override {
        return "welcome";
    }

    void render() override {
        display->setTextAlignment(TEXT_ALIGN_CENTER);
        display->setFont(ArialMT_Plain_16);
        display->drawString(64, 24, "Welcome");
    }
};

WelcomePage welcomePage;

SettingsManager settingsManager;
DisplayManager displayManager(DISPLAY_ADDRESS, BUTTON_PIN);
std::unique_ptr<Provisioner> provisioner;
std::unique_ptr<MeasuringController> electricityMeasuringController;
std::unique_ptr<MeasuringController> gasMeasuringController;
std::unique_ptr<SettingsHttpModule> settingsHttpModule;
std::unique_ptr<MetricsHttpModule> metricsHttpModule;
std::unique_ptr<UiHttpModule> uiHttpModule;
std::unique_ptr<HttpServer> httpServer;
bool mdnsStarted = false;
ProgramMode currentProgramMode = RUN_MODE;

static void releaseBluetoothMemory() {
    if(esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE) {
        esp_err_t releaseResult = esp_bt_controller_mem_release(ESP_BT_MODE_BTDM);
        Serial.printf("BT-Speicher freigegeben: %s\n", esp_err_to_name(releaseResult));
    } else {
        Serial.println("BT-Speicher nicht freigegeben: Controller nicht im Idle-Zustand");
    }
}

static bool connectWiFi(unsigned long timeoutMs) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(settingsManager.getDeviceName().c_str());
    WiFi.begin();

    unsigned long start = millis();
    while(WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
        delay(100);
    }

    if(WiFi.status() != WL_CONNECTED) {
        Serial.println("WLAN-Verbindung fehlgeschlagen");
        return false;
    }

    Serial.printf("WLAN verbunden, IP: %s\n", WiFi.localIP().toString().c_str());
    return true;
}

static void startMdns() {
    if(mdnsStarted || WiFi.status() != WL_CONNECTED) {
        return;
    }

    const std::string& deviceName = settingsManager.getDeviceName();
    if(!MDNS.begin(deviceName.c_str())) {
        Serial.println("mDNS konnte nicht gestartet werden");
        return;
    }
    mdnsStarted = true;

    if(settingsManager.hasTlsCredentials()) {
        uint16_t port = settingsManager.getHttpsPort();
        MDNS.addService("https", "tcp", port);
        Serial.printf("mDNS gestartet: https://%s.local:%u\n",
                      deviceName.c_str(), static_cast<unsigned>(port));
    } else {
        uint16_t port = settingsManager.getHttpPort();
        MDNS.addService("http", "tcp", port);
        Serial.printf("mDNS gestartet: http://%s.local:%u\n",
                      deviceName.c_str(), static_cast<unsigned>(port));
    }
}

static void stopMdns() {
    if(!mdnsStarted) {
        return;
    }
    MDNS.end();
    mdnsStarted = false;
}

static bool synchronizeTime(unsigned long timeoutMs) {
    static const time_t MIN_VALID_UNIX_TIME = 1700000000;
    static const unsigned long RETRY_INTERVAL_MS = 250UL;

    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");

    unsigned long start = millis();
    while(millis() - start < timeoutMs) {
        if(time(nullptr) > MIN_VALID_UNIX_TIME) {
            Serial.println("Zeit synchronisiert");
            return true;
        }
        delay(RETRY_INTERVAL_MS);
    }

    Serial.println("Zeitsynchronisierung fehlgeschlagen");
    return false;
}

static void loopWiFiWatchdog() {
    static const unsigned long CHECK_INTERVAL_MS = 30000UL;
    static unsigned long lastCheck = 0UL;

    unsigned long now = millis();
    if(now - lastCheck < CHECK_INTERVAL_MS) {
        return;
    }
    lastCheck = now;

    if(WiFi.status() == WL_CONNECTED) {
        startMdns();
        return;
    }

    Serial.println("WLAN-Verbindung unterbrochen, verbinde neu...");
    stopMdns();
    WiFi.disconnect();
    WiFi.begin();
}

static void setupMeasuringControllers() {
    MeterSettings electricityMeter;
    if(settingsManager.getMeter("electricity", electricityMeter)) {
        electricityMeasuringController.reset(new MeasuringController(
            settingsManager,
            "electricity",
            IR_SENSOR,
            HIGH,
            electricityMeter.stabilizationInterval,
            IR_STATUS_LED));
        electricityMeasuringController->setup();
    } else {
        Serial.println("Messkonfiguration fuer electricity nicht gefunden");
    }

    MeterSettings gasMeter;
    if(settingsManager.getMeter("gas", gasMeter)) {
        gasMeasuringController.reset(new MeasuringController(
            settingsManager,
            "gas",
            REED_CONTACT,
            HIGH,
            gasMeter.stabilizationInterval,
            REED_STATUS_LED));
        gasMeasuringController->setup();
    } else {
        Serial.println("Messkonfiguration fuer gas nicht gefunden");
    }
}

static void setupHttpServer() {
    settingsHttpModule.reset(new SettingsHttpModule(&settingsManager));
    metricsHttpModule.reset(new MetricsHttpModule(&settingsManager));
    uiHttpModule.reset(new UiHttpModule());

    // Register API and metrics before the UI wildcard route so GET requests
    // to /api/settings and /metrics are not captured by the UI file handler.
    std::vector<HttpServerModule*> modules;
    modules.push_back(settingsHttpModule.get());
    modules.push_back(metricsHttpModule.get());
    modules.push_back(uiHttpModule.get());

    httpServer.reset(new HttpServer(modules, &settingsManager));
    if(!httpServer->begin()) {
        Serial.println("HTTP-Server konnte nicht initialisiert werden");
    }
}

void setup() {
    // wait 5 seconds before running the bootstrap to ensure hardware is ready
    delay(3000);

    // Initialize pin modes
    pinMode(REED_STATUS_LED, OUTPUT);
    pinMode(IR_STATUS_LED, OUTPUT);
    pinMode(REED_CONTACT, INPUT);
    pinMode(IR_SENSOR, INPUT);
    pinMode(BUTTON_PIN, INPUT);

    // Start logging
    Serial.begin(115200);
    Serial.println("Los geht die wilde Fahrt ;-)");
    Serial.printf("BT in use: %d\n", btInUse());

    if(!settingsManager.begin()) {
        Serial.println("Einstellungen konnten nicht geladen werden");
    } else {
        Serial.printf("Device name: %s\n", settingsManager.getDeviceName().c_str());
    }

    // Check which mode to start
    bool buttonPressed = digitalRead(BUTTON_PIN) == HIGH;
    bool hasCredentials = Provisioner::hasWiFiCredentials();
    Serial.printf("Button: %d, WiFi-Credentials vorhanden: %d\n", buttonPressed, hasCredentials);
    if(buttonPressed || !hasCredentials) {
        provisioner.reset(new Provisioner(&displayManager, settingsManager.getDeviceName()));
        provisioner->begin(buttonPressed);
        currentProgramMode = PROVISIONING_MODE;
    } else {
        releaseBluetoothMemory();
        currentProgramMode = RUN_MODE;

        if(connectWiFi(10000UL)) {
            synchronizeTime(15000UL);
            startMdns();
        }

        displayManager.addPage(&welcomePage);

        setupMeasuringControllers();
        setupHttpServer();
    }

    // Start display manager before provisioning uses it
    displayManager.begin();
}

void loop() {
    displayManager.loop();
    if(currentProgramMode == PROVISIONING_MODE && provisioner) {
        provisioner->loop();
    } else if(currentProgramMode == RUN_MODE) {
        loopWiFiWatchdog();
        if(electricityMeasuringController) {
            electricityMeasuringController->loop();
        }
        if(gasMeasuringController) {
            gasMeasuringController->loop();
        }
        if(httpServer) {
            httpServer->loop();
        }
    }
}