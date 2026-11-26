#ifndef MATRIX_DISPLAY_H
#define MATRIX_DISPLAY_H

#include <Arduino.h>
#include <MD_MAX72xx.h>
#include <MD_Parola.h>
#include "BinaryClockCore.h"
#include "Config.h"

/**
 * MatrixDisplay - Display layer for MAX7219 LED matrix
 * 
 * Uses MD_Parola for smooth scrolling text
 * Uses MD_MAX72XX for binary clock rendering
 */

class MatrixDisplay {
public:
    MatrixDisplay();
    
    // Initialize hardware
    bool begin();
    
    // Render binary time to matrix
    void renderBinaryTime(const BinaryTime& binaryTime);
    
    // Show scrolling text (blocking) - scrolls across display
    void showScrollingText(const String& text);
    
    // Clear display
    void clear();
    
    // Set brightness (0-15)
    void setBrightness(uint8_t intensity);
    uint8_t getBrightness() const { return _brightness; }
    
    // Show setup mode indicator
    void showSetupMode(bool blink);
    
    // Show a digit in setup mode (large, centered)
    void showSetupDigit(uint8_t value, bool blink);
    
    // Show setup field indicator (H/M/S)
    void showSetupField(char field, uint8_t value, bool blink);
    
    // Show brightness level (for setup)
    void showBrightnessLevel(uint8_t level);
    
    // Connectivity indicator on the top row (call after renderBinaryTime):
    // col 2 = station link up, col 5 = internet reachable (portal passed)
    void showLinkStatus(bool linked, bool online);

    // Countdown progress on the bottom row (call after renderBinaryTime):
    // `cols` lit LEDs (0-8), shrinking as the timer runs down
    void showTimerProgress(uint8_t cols);

    // One frame of the timer-finished animation (rings expanding from the
    // centre, with a full-screen flash every few cycles)
    void showAlarmFrame(uint32_t frame);
    
private:
    MD_MAX72XX* _matrix;
    MD_Parola* _parola;
    uint8_t _brightness;
    
    // Draw a 4-bit binary column at specified x position
    void drawBinaryColumn(uint8_t x, const uint8_t bits[4]);
};

#endif // MATRIX_DISPLAY_H
