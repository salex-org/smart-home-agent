#include "display.h"

DisplayManager::DisplayManager(int displayAddress, int buttonPin,
                               unsigned long screensaverTimeout, unsigned long displayRefreshInterval,
                               unsigned long buttonStabilizerInterval) :
    display(displayAddress, SDA, SCL),
    buttonStabilizer(buttonPin, HIGH, buttonStabilizerInterval, std::bind(&DisplayManager::buttonPressed, this)),
    currentPageIndex(0),
    displayOn(true),
    begun(false),
    screensaverTimeout(screensaverTimeout),
    displayRefreshInterval(displayRefreshInterval),
    buttonPressedTime(0UL),
    lastRenderingTime(0UL) {}

void DisplayManager::addPage(DisplayPage* page) {
    if (page == nullptr) {
        return;
    }
    this->pages.push_back(page);
    if (this->begun) {
        page->begin(&this->display);
    }
}

void DisplayManager::buttonPressed() {
    this->buttonPressedTime = millis();

    if (this->displayOn) {
        if(!this->pages.empty()) {
            this->currentPageIndex = (this->currentPageIndex + 1) % this->pages.size();
            this->lastRenderingTime = 0UL; // Render immediately after switching the page
        }
    } else {
        this->displayOn = true;
    }
}

void DisplayManager::begin() {
    this->display.init();
    this->display.flipScreenVertically();
    this->buttonPressedTime = millis();
    this->buttonStabilizer.reset();
    this->begun = true;
    for(DisplayPage* page : this->pages) {
        if (page != nullptr) {
            Serial.print("loading page ");
            Serial.print(page->getName().c_str());
            Serial.print("...");
            page->begin(&this->display);
            Serial.println("done");
        }
    }
}

void DisplayPage::begin(SH1106Wire* newDisplay) {
    this->display = newDisplay;
}

void DisplayManager::loop() {
    this->buttonStabilizer.loop();
    unsigned long now = millis();

    // Switch display off, if screensaver should be activated
    if(now - this->buttonPressedTime > this->screensaverTimeout) {
        if (this->displayOn) {
            this->display.clear();
            this->display.display();
            this->displayOn = false;
        }
    }

    // Update display only when refresh interval is reached
    if (this->displayOn) {
        if(now - this->lastRenderingTime > this->displayRefreshInterval) {
            this->display.clear();
            if(this->displayOn && this->currentPageIndex < this->pages.size()) {
                this->pages[this->currentPageIndex]->render();
                this->lastRenderingTime = now;
            }
            this->display.display();
        }
    }
}
