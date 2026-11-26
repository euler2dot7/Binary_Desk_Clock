#ifndef TIME_PROVIDER_H
#define TIME_PROVIDER_H

#include <Arduino.h>
#include "BinaryClockCore.h"

/**
 * ITimeProvider - Interface for time synchronization providers
 * 
 * All time providers must implement this interface to be pluggable
 */
class ITimeProvider {
public:
    virtual ~ITimeProvider() {}
    
    // Initialize the provider
    virtual bool begin() = 0;
    
    // Attempt to synchronize time with the source
    // Returns true if successful, false otherwise
    virtual bool synchronize(BinaryClockCore& clock) = 0;
    
    // Check if provider is available/ready
    virtual bool isAvailable() = 0;
    
    // Get provider name
    virtual String getName() const = 0;
    
    // Update/poll provider (called in main loop)
    virtual void update() {}

    // True when the user just entered a time (serial/web): the controller
    // applies it in the same loop pass instead of waiting for its poll.
    virtual bool hasPendingTime() const { return false; }
};

#endif // TIME_PROVIDER_H
