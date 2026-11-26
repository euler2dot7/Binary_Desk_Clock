#ifndef BUTTON_HANDLER_H
#define BUTTON_HANDLER_H

#include <Arduino.h>
#include "Config.h"

/**
 * ButtonHandler - Handle button input with debouncing
 * 
 * Detects short press, long press, and double-click events on BOOT button
 */

enum ButtonEvent {
    BUTTON_NONE,
    BUTTON_SHORT_PRESS,
    BUTTON_LONG_PRESS,
    BUTTON_DOUBLE_CLICK
};

class ButtonHandler {
public:
    ButtonHandler(uint8_t pin);
    
    void begin();
    void update();
    
    ButtonEvent getEvent();
    bool isPressed();
    
private:
    uint8_t _pin;
    bool _currentState;
    bool _lastState;
    unsigned long _pressStartTime;
    unsigned long _lastDebounceTime;
    unsigned long _lastReleaseTime;
    bool _longPressDetected;
    bool _waitingForDoubleClick;
    int _clickCount;
    ButtonEvent _pendingEvent;
    
    bool readDebounced();
};

#endif // BUTTON_HANDLER_H
