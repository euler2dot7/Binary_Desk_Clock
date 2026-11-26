#include "ButtonTimeProvider.h"
#include "SettingsManager.h"

ButtonTimeProvider::ButtonTimeProvider(ButtonHandler* buttonHandler, 
                                       MatrixDisplay* display)
    : _button(buttonHandler), _display(display), _settings(nullptr),
      _inSetupMode(false), _setupComplete(false), _brightnessChanged(false),
      _currentField(SETUP_HOURS), _setupHour(12), _setupMinute(0), 
      _setupSecond(0), _setupBrightness(DEFAULT_BRIGHTNESS),
      _lastBlinkTime(0), _blinkState(false) {
}

bool ButtonTimeProvider::begin() {
    return true;
}

void ButtonTimeProvider::startSetup(const TimeData& currentTime) {
    _inSetupMode = true;
    _setupComplete = false;
    _brightnessChanged = false;
    _currentField = SETUP_HOURS;
    _setupHour = currentTime.hour;
    _setupMinute = currentTime.minute;
    _setupSecond = currentTime.second;
    _setupBrightness = _display->getBrightness();
    _blinkState = true;
    _lastBlinkTime = millis();
    _lastSetupActivity = millis();
    
    Serial.println("Setup mode started");
    Serial.print("Starting time: ");
    Serial.print(_setupHour);
    Serial.print(":");
    Serial.print(_setupMinute);
    Serial.print(":");
    Serial.println(_setupSecond);
    
    // Flash display to indicate setup mode
    _display->showSetupMode(true);
    delay(300);
    _display->clear();
    delay(200);
    
    updateSetupDisplay();
}

bool ButtonTimeProvider::synchronize(BinaryClockCore& clock) {
    if (_setupComplete) {
        clock.setTime(_setupHour, _setupMinute, _setupSecond);
        _setupComplete = false;
        _inSetupMode = false;
        Serial.print("Time set to: ");
        Serial.print(_setupHour);
        Serial.print(":");
        Serial.print(_setupMinute);
        Serial.print(":");
        Serial.println(_setupSecond);
        return true;
    }
    return false;
}

bool ButtonTimeProvider::isAvailable() {
    return _inSetupMode;
}

void ButtonTimeProvider::update() {
    if (!_inSetupMode) {
        return;
    }
    
    // Check for setup timeout (1 minute of inactivity)
    if (millis() - _lastSetupActivity >= SETUP_TIMEOUT_MS) {
        Serial.println("Setup timeout - exiting without saving");
        _inSetupMode = false;
        _setupComplete = false;
        _display->clear();
        return;
    }
    
    // Handle button events in setup mode
    ButtonEvent event = _button->getEvent();
    
    if (event == BUTTON_SHORT_PRESS) {
        _lastSetupActivity = millis();  // Reset timeout
        incrementField();
        _blinkState = true;  // Show immediately after increment
        updateSetupDisplay();
        Serial.print("Incremented to: ");
        switch (_currentField) {
            case SETUP_HOURS: Serial.println(_setupHour); break;
            case SETUP_MINUTES: Serial.println(_setupMinute); break;
            case SETUP_SECONDS: Serial.println(_setupSecond); break;
            default: break;
        }
    } else if (event == BUTTON_LONG_PRESS) {
        _lastSetupActivity = millis();  // Reset timeout
        nextField();
        if (_currentField == SETUP_DONE) {
            _setupComplete = true;
            Serial.println("Setup complete!");
            return;
        }
        _blinkState = true;
        updateSetupDisplay();
    }
    
    // Handle blinking
    if (millis() - _lastBlinkTime >= 400) {
        _blinkState = !_blinkState;
        _lastBlinkTime = millis();
        updateSetupDisplay();
    }
}

void ButtonTimeProvider::exitSetupMode() {
    _inSetupMode = false;
    _display->clear();
    Serial.println("Exited setup mode");
}

void ButtonTimeProvider::incrementField() {
    switch (_currentField) {
        case SETUP_HOURS:
            _setupHour = (_setupHour + 1) % 24;
            break;
        case SETUP_MINUTES:
            _setupMinute = (_setupMinute + 1) % 60;
            break;
        case SETUP_SECONDS:
            _setupSecond = (_setupSecond + 1) % 60;
            break;
        case SETUP_BRIGHTNESS:
            _setupBrightness = (_setupBrightness + 1) % 16;
            _display->setBrightness(_setupBrightness);  // Update live
            _brightnessChanged = true;
            break;
        default:
            break;
    }
}

void ButtonTimeProvider::nextField() {
    switch (_currentField) {
        case SETUP_HOURS:
            _currentField = SETUP_MINUTES;
            Serial.println("Now setting: Minutes");
            break;
        case SETUP_MINUTES:
            _currentField = SETUP_SECONDS;
            Serial.println("Now setting: Seconds");
            break;
        case SETUP_SECONDS:
            _currentField = SETUP_BRIGHTNESS;
            Serial.println("Now setting: Brightness");
            break;
        case SETUP_BRIGHTNESS:
            _currentField = SETUP_DONE;
            Serial.println("Setup done");
            break;
        default:
            break;
    }
}

void ButtonTimeProvider::updateSetupDisplay() {
    _display->clear();
    
    if (_currentField == SETUP_BRIGHTNESS) {
        // Show brightness level
        if (_blinkState) {
            _display->showBrightnessLevel(_setupBrightness);
        }
        return;
    }
    
    uint8_t value = 0;
    char field = 'H';
    
    switch (_currentField) {
        case SETUP_HOURS:
            value = _setupHour;
            field = 'H';
            break;
        case SETUP_MINUTES:
            value = _setupMinute;
            field = 'M';
            break;
        case SETUP_SECONDS:
            value = _setupSecond;
            field = 'S';
            break;
        default:
            return;
    }
    
    // Show field indicator and value
    _display->showSetupField(field, value, _blinkState);
}
