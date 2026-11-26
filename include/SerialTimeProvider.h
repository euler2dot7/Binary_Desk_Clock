#ifndef SERIAL_TIME_PROVIDER_H
#define SERIAL_TIME_PROVIDER_H

#include "TimeProvider.h"
#include "Config.h"
#include "CountdownTimer.h"

/**
 * SerialTimeProvider - Set time via serial commands
 * 
 * Commands:
 * - SET HH:MM:SS  - Set time
 * - GET           - Get current time
 * - TIMER <dur>   - Start a countdown (90, 5m, 1h30m, MM:SS, HH:MM:SS)
 * - TIMER AT HH:MM - Alarm at a clock time
 * - TIMER         - Show the countdown state
 * - TIMER CANCEL  - Cancel the countdown / stop the alarm
 */
class SerialTimeProvider : public ITimeProvider {
public:
    SerialTimeProvider();
    
    bool begin() override;
    bool synchronize(BinaryClockCore& clock) override;
    bool isAvailable() override;
    bool hasPendingTime() const override { return _newTimeAvailable; }
    String getName() const override { return "Serial"; }
    void update() override;
    
    // Set clock reference for GET command
    void setClockReference(BinaryClockCore* clock) { _clockRef = clock; }
    void setTimer(CountdownTimer* timer) { _timer = timer; }
    
private:
    BinaryClockCore* _clockRef;
    CountdownTimer* _timer;
    String _inputBuffer;
    
    // New time values received from serial
    bool _newTimeAvailable;
    uint8_t _newHour;
    uint8_t _newMinute;
    uint8_t _newSecond;
    
    void processCommand(const String& command);
    void processTimerCommand(const String& arg);
    bool parseTimeString(const String& timeStr, uint8_t& h, uint8_t& m, uint8_t& s);
};

#endif // SERIAL_TIME_PROVIDER_H
