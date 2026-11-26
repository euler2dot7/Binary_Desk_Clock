#include "ButtonHandler.h"

ButtonHandler::ButtonHandler(uint8_t pin) 
    : _pin(pin), _currentState(HIGH), _lastState(HIGH),
      _pressStartTime(0), _lastDebounceTime(0), _lastReleaseTime(0),
      _longPressDetected(false), _waitingForDoubleClick(false),
      _clickCount(0), _pendingEvent(BUTTON_NONE) {
}

void ButtonHandler::begin() {
    pinMode(_pin, INPUT_PULLUP);
    _currentState = digitalRead(_pin);
    _lastState = _currentState;
}

void ButtonHandler::update() {
    bool rawReading = digitalRead(_pin);
    
    // Debounce
    if (rawReading != _lastState) {
        _lastDebounceTime = millis();
        _lastState = rawReading;
    }
    
    if ((millis() - _lastDebounceTime) > BUTTON_DEBOUNCE_MS) {
        if (rawReading != _currentState) {
            bool oldState = _currentState;
            _currentState = rawReading;
            
            if (_currentState == LOW && oldState == HIGH) {
                // Button pressed
                _pressStartTime = millis();
                _longPressDetected = false;
            } else if (_currentState == HIGH && oldState == LOW) {
                // Button released
                unsigned long dur = millis() - _pressStartTime;
                if (!_longPressDetected && dur >= BUTTON_DEBOUNCE_MS && dur < BUTTON_LONG_PRESS_MS) {
                    // Short press detected - check for double click
                    unsigned long timeSinceLastRelease = millis() - _lastReleaseTime;
                    if (_waitingForDoubleClick && timeSinceLastRelease < BUTTON_DOUBLE_CLICK_MS) {
                        // Double click!
                        _pendingEvent = BUTTON_DOUBLE_CLICK;
                        _waitingForDoubleClick = false;
                        _clickCount = 0;
                    } else {
                        // First click - wait for potential second click
                        _waitingForDoubleClick = true;
                        _clickCount = 1;
                    }
                    _lastReleaseTime = millis();
                }
            }
        }
    }
    
    // Check if double-click window expired - emit single click
    if (_waitingForDoubleClick && (millis() - _lastReleaseTime) >= BUTTON_DOUBLE_CLICK_MS) {
        _pendingEvent = BUTTON_SHORT_PRESS;
        _waitingForDoubleClick = false;
        _clickCount = 0;
    }
    
    // Long press detection while held
    if (_currentState == LOW && !_longPressDetected) {
        unsigned long dur = millis() - _pressStartTime;
        if (dur >= BUTTON_LONG_PRESS_MS) {
            _longPressDetected = true;
            _waitingForDoubleClick = false;  // Cancel double-click detection
            _clickCount = 0;
            _pendingEvent = BUTTON_LONG_PRESS;
        }
    }
}

ButtonEvent ButtonHandler::getEvent() {
    ButtonEvent event = _pendingEvent;
    _pendingEvent = BUTTON_NONE;
    return event;
}

bool ButtonHandler::isPressed() {
    return _currentState == LOW;
}

bool ButtonHandler::readDebounced() {
    return _currentState;
}
