#include "SerialTimeProvider.h"

SerialTimeProvider::SerialTimeProvider() 
    : _clockRef(nullptr), _timer(nullptr), _newTimeAvailable(false),
      _newHour(0), _newMinute(0), _newSecond(0) {
}

bool SerialTimeProvider::begin() {
    Serial.begin(SERIAL_BAUD);
    Serial.println("\n\n=== Binary Clock Serial Interface ===");
    Serial.println("Commands:");
    Serial.println("  SET HH:MM:SS  - Set time (e.g., SET 14:30:00)");
    Serial.println("  GET           - Get current time");
    Serial.println("  TIMER <dur>   - Start countdown (90, 5m, 1h30m, MM:SS, HH:MM:SS)");
    Serial.println("  TIMER AT HH:MM - Alarm at a clock time (HH:MM or HH:MM:SS)");
    Serial.println("  TIMER         - Show countdown state");
    Serial.println("  TIMER CANCEL  - Cancel countdown / stop alarm");
    Serial.println("=====================================\n");
    return true;
}

bool SerialTimeProvider::synchronize(BinaryClockCore& clock) {
    if (_newTimeAvailable) {
        clock.setTime(_newHour, _newMinute, _newSecond);
        _newTimeAvailable = false;
        Serial.print("Time set to: ");
        Serial.println(clock.getTimeString());
        return true;
    }
    return false;
}

bool SerialTimeProvider::isAvailable() {
    return true;  // Serial is always available
}

void SerialTimeProvider::update() {
    // Read serial input
    while (Serial.available() > 0) {
        char c = Serial.read();
        
        if (c == '\n' || c == '\r') {
            if (_inputBuffer.length() > 0) {
                processCommand(_inputBuffer);
                _inputBuffer = "";
            }
        } else {
            _inputBuffer += c;
        }
    }
}

void SerialTimeProvider::processCommand(const String& command) {
    String cmd = command;
    cmd.trim();
    cmd.toUpperCase();
    
    if (cmd.startsWith("SET ")) {
        // Extract time string after "SET "
        String timeStr = command.substring(4);
        timeStr.trim();
        
        if (parseTimeString(timeStr, _newHour, _newMinute, _newSecond)) {
            _newTimeAvailable = true;
            Serial.println("OK - Time will be updated");
        } else {
            Serial.println("ERROR - Invalid time format. Use HH:MM:SS");
        }
        
    } else if (cmd == "GET") {
        if (_clockRef != nullptr) {
            Serial.print("Current time: ");
            Serial.println(_clockRef->getTimeString());
        } else {
            Serial.println("ERROR - Clock not available");
        }
        
    } else if (cmd == "TIMER" || cmd.startsWith("TIMER ")) {
        processTimerCommand(cmd.substring(5));
        
    } else {
        Serial.println("ERROR - Unknown command");
    }
}

void SerialTimeProvider::processTimerCommand(const String& argIn) {
    // Replies all start with "TIMER " (or "ERROR") so scripts can match them
    if (_timer == nullptr) {
        Serial.println("ERROR - Timer not available");
        return;
    }
    String arg = argIn;
    arg.trim();
    unsigned long now = millis();
    
    if (arg.length() == 0) {
        if (_timer->isRunning()) {
            Serial.print("TIMER RUNNING ");
            Serial.print(_timer->remainingSeconds(now));
            Serial.print(" of ");
            Serial.println(_timer->durationSeconds());
        } else if (_timer->isRinging(now)) {
            Serial.println("TIMER RINGING");
        } else {
            Serial.println("TIMER OFF");
        }
    } else if (arg == "CANCEL" || arg == "STOP" || arg == "OFF") {
        _timer->cancel();
        Serial.println("TIMER CANCELLED");
    } else if (arg.startsWith("AT ")) {
        // Alarm at a clock time: count down to its next occurrence
        uint32_t target, seconds;
        if (_clockRef == nullptr || !CountdownTimer::parseClockTime(arg.substring(3).c_str(), target)) {
            Serial.println("ERROR - Invalid time. Use TIMER AT HH:MM or HH:MM:SS");
            return;
        }
        TimeData t = _clockRef->getTime();
        seconds = CountdownTimer::secondsUntil((uint32_t)t.hour * 3600 + t.minute * 60 + t.second, target);
        if (!_timer->start(seconds, now)) {
            Serial.println("ERROR - That time is now");
            return;
        }
        Serial.print("TIMER STARTED ");
        Serial.println(seconds);
    } else {
        uint32_t seconds;
        if (CountdownTimer::parseDuration(arg.c_str(), seconds) && _timer->start(seconds, now)) {
            Serial.print("TIMER STARTED ");
            Serial.println(seconds);
        } else {
            Serial.println("ERROR - Invalid duration. Use 90, 5m, 1h30m, MM:SS or HH:MM:SS (max 23:59:59)");
        }
    }
}

bool SerialTimeProvider::parseTimeString(const String& timeStr, 
                                         uint8_t& h, uint8_t& m, uint8_t& s) {
    // Expected format: HH:MM:SS
    if (timeStr.length() != 8) {
        return false;
    }
    
    if (timeStr[2] != ':' || timeStr[5] != ':') {
        return false;
    }
    
    // Parse components
    String hourStr = timeStr.substring(0, 2);
    String minStr = timeStr.substring(3, 5);
    String secStr = timeStr.substring(6, 8);
    
    h = hourStr.toInt();
    m = minStr.toInt();
    s = secStr.toInt();
    
    // Validate ranges
    if (h >= 24 || m >= 60 || s >= 60) {
        return false;
    }
    
    return true;
}
