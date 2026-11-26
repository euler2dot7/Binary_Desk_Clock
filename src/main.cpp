/**
 * ESP8266 Binary Clock with MAX7219 LED Matrix
 * 
 * Hardware:
 * - ESP8266 ESP-12E Devkit (NodeMCU style)
 * - MAX7219 8x8 LED Matrix
 * - BOOT button (GPIO0) for user input
 * 
 * Features:
 * - Binary clock display (6 columns for HH:MM:SS)
 * - Short press: Show scrolling time (rotated 180°)
 * - Double-click: Show IP address
 * - Long press: Enter setup mode (time + brightness)
 * - WiFi AP always running for configuration (acts as a captive portal itself)
 * - Multiple WiFi networks configurable via web interface, each optionally
 *   behind a captive portal that the clock logs in to automatically
 * - Internet reachability probe; NTP only runs once the portal is passed,
 *   with the HTTP Date header as a fallback time source
 * - Timezone configurable via web interface
 * - Brightness configurable via web interface and button
 * - WiFi power saving (turns off after 3 min inactivity)
 * - Hourly NTP sync
 * - Countdown timer (web / serial) with a 30 s animation when it ends
 * - Time providers: NTP, HTTP date, Web, Serial, Button
 */

#include <Arduino.h>
#include "Config.h"
#include "WiFiManager.h"
#include "SettingsManager.h"
#include "ClockController.h"
#include "NtpTimeProvider.h"
#include "HttpTimeProvider.h"
#include "ConnectivityManager.h"
#include "WebTimeProvider.h"
#include "SerialTimeProvider.h"
#include "ButtonTimeProvider.h"

// Global instances
WiFiManager* wifiManager = nullptr;
SettingsManager* settingsManager = nullptr;
ClockController* controller = nullptr;
ConnectivityManager* connectivity = nullptr;

// Time providers
NtpTimeProvider* ntpProvider = nullptr;
HttpTimeProvider* httpProvider = nullptr;
WebTimeProvider* webProvider = nullptr;
SerialTimeProvider* serialProvider = nullptr;
ButtonTimeProvider* buttonProvider = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(100);
    
    Serial.println(F("\n\n"));
    Serial.println(F("========================================"));
    Serial.println(F("  ESP8266 Binary Clock"));
    Serial.println(F("  MAX7219 LED Matrix Display"));
    Serial.println(F("========================================"));
    Serial.print(F("Reset reason: "));
    Serial.println(ESP.getResetInfo());
    Serial.println();
    
    // Initialize EEPROM (needed for both WiFiManager and SettingsManager)
    EEPROM.begin(EEPROM_SIZE);
    
    // Initialize Settings Manager
    settingsManager = new SettingsManager();
    settingsManager->begin();
    
    // Initialize WiFi Manager (starts AP + tries saved networks)
    wifiManager = new WiFiManager();
    wifiManager->begin();
    
    // Internet reachability + captive portal login (runs off the WiFi manager)
    connectivity = new ConnectivityManager(wifiManager);
    connectivity->begin();
    
    // Create controller
    controller = new ClockController();
    controller->setWiFiManager(wifiManager);
    controller->setSettingsManager(settingsManager);
    controller->setConnectivityManager(connectivity);
    
    // Create time providers with WiFi manager
    serialProvider = new SerialTimeProvider();
    controller->addProvider(serialProvider);
    
    ntpProvider = new NtpTimeProvider(wifiManager);
    ntpProvider->setSettingsManager(settingsManager);
    ntpProvider->setConnectivityManager(connectivity);
    controller->addProvider(ntpProvider);
    controller->setNtpProvider(ntpProvider);
    
    // Fallback when NTP (UDP) is filtered on the guest network
    httpProvider = new HttpTimeProvider(connectivity, ntpProvider, wifiManager);
    httpProvider->setSettingsManager(settingsManager);
    controller->addProvider(httpProvider);
    
    webProvider = new WebTimeProvider(wifiManager);
    webProvider->setSettingsManager(settingsManager);
    webProvider->setNtpProvider(ntpProvider);
    webProvider->setConnectivityManager(connectivity);
    controller->addProvider(webProvider);
    
    // Initialize controller
    if (!controller->begin()) {
        Serial.println(F("ERROR: Controller initialization failed"));
        while (1) delay(1000);
    }
    
    // Create button provider after controller init
    buttonProvider = new ButtonTimeProvider(controller->getButton(), controller->getDisplay());
    buttonProvider->setSettingsManager(settingsManager);
    controller->addProvider(buttonProvider);
    
    // Set clock references
    serialProvider->setClockReference(controller->getClock());
    webProvider->setClockReference(controller->getClock());
    webProvider->setDisplay(controller->getDisplay());
    serialProvider->setTimer(controller->getTimer());
    webProvider->setTimer(controller->getTimer());
    
    Serial.println(F("\n========================================"));
    Serial.println(F("Binary Clock ready!"));
    Serial.println(F("========================================"));
    Serial.println(F("Controls:"));
    Serial.println(F("  - Short press: Show scrolling time"));
    Serial.println(F("  - Double-click: Show IP address"));
    Serial.println(F("  - Long press: Setup mode (H/M/S/Brightness)"));
    Serial.println(F("  - Serial: SET HH:MM:SS, GET, TIMER <dur> / TIMER CANCEL"));
    Serial.println(F("  - Any button press stops the timer alarm"));
    Serial.println();
    Serial.println(F("WiFi Access Point:"));
    Serial.print(F("  SSID: ")); Serial.println(AP_SSID);
    Serial.print(F("  IP: http://")); Serial.println(wifiManager->getAPIP());
    Serial.print(F("Saved networks: ")); Serial.println(wifiManager->getNetworkCount());
    Serial.println(F("  (station connects in the background; watch for [CONN] lines)"));
    Serial.println();
    Serial.print(F("Timezone: ")); Serial.println(settingsManager->getTimezoneName());
    Serial.print(F("Brightness: ")); Serial.println(settingsManager->getBrightness());
    Serial.println(F("========================================\n"));
}

void loop() {
    controller->update();
    delay(1);
}
