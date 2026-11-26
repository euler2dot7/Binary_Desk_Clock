#include "MatrixDisplay.h"

// Simple 3x5 font for digits 0-9
// Each byte represents one column, bit 0 = bottom row, bit 4 = top row
static const uint8_t FONT_3X5[][3] = {
    {0x1F, 0x11, 0x1F},  // 0
    {0x00, 0x1F, 0x00},  // 1  
    {0x17, 0x15, 0x1D},  // 2
    {0x15, 0x15, 0x1F},  // 3
    {0x1C, 0x04, 0x1F},  // 4
    {0x1D, 0x15, 0x17},  // 5
    {0x1F, 0x15, 0x17},  // 6
    {0x10, 0x10, 0x1F},  // 7
    {0x1F, 0x15, 0x1F},  // 8
    {0x1D, 0x15, 0x1F},  // 9
};

// Rotated 180° font (for scrolling display)
static const uint8_t FONT_3X5_ROT[][3] = {
    {0xF8, 0x88, 0xF8},  // 0
    {0x00, 0xF8, 0x00},  // 1
    {0xE8, 0xA8, 0xB8},  // 2
    {0xA8, 0xA8, 0xF8},  // 3
    {0xE0, 0x20, 0xF8},  // 4
    {0xB8, 0xA8, 0xE8},  // 5
    {0xB8, 0xA8, 0xF8},  // 6
    {0x80, 0x80, 0xF8},  // 7
    {0xF8, 0xA8, 0xF8},  // 8
    {0xF8, 0xA8, 0xE8},  // 9
};

MatrixDisplay::MatrixDisplay() {
    _brightness = DEFAULT_BRIGHTNESS;
    _matrix = new MD_MAX72XX(MD_MAX72XX::GENERIC_HW, 
                             MAX7219_DIN_PIN,
                             MAX7219_CLK_PIN,
                             MAX7219_CS_PIN,
                             MAX7219_DEVICES);
    _parola = new MD_Parola(MD_MAX72XX::GENERIC_HW,
                            MAX7219_DIN_PIN,
                            MAX7219_CLK_PIN,
                            MAX7219_CS_PIN,
                            MAX7219_DEVICES);
}

bool MatrixDisplay::begin() {
    if (_matrix == nullptr || _parola == nullptr) {
        Serial.println("ERROR: Display objects are null");
        return false;
    }
    
    // Initialize both libraries
    bool matrixOk = _matrix->begin();
    _parola->begin();
    
    Serial.print("Matrix init result: ");
    Serial.println(matrixOk ? "OK" : "FAILED");
    
    _matrix->control(MD_MAX72XX::INTENSITY, 4);
    _matrix->clear();
    
    // Test pattern
    Serial.println("Showing test pattern...");
    _matrix->setPoint(0, 0, true);
    _matrix->setPoint(0, 7, true);
    _matrix->setPoint(7, 0, true);
    _matrix->setPoint(7, 7, true);
    delay(500);
    _matrix->clear();
    
    return matrixOk;
}

void MatrixDisplay::renderBinaryTime(const BinaryTime& binaryTime) {
    _matrix->clear();
    
    // Draw hours
    drawBinaryColumn(0, binaryTime.h1Bits);
    drawBinaryColumn(1, binaryTime.h2Bits);
    
    // Draw minutes  
    drawBinaryColumn(3, binaryTime.m1Bits);
    drawBinaryColumn(4, binaryTime.m2Bits);
    
    // Draw seconds
    #if SHOW_SECONDS
    drawBinaryColumn(6, binaryTime.s1Bits);
    drawBinaryColumn(7, binaryTime.s2Bits);
    #endif
}

void MatrixDisplay::showLinkStatus(bool linked, bool online) {
    // Row 0 and columns 2/5 are unused by the binary digits (rows 2-5)
    _matrix->setPoint(0, 2, linked);
    _matrix->setPoint(0, 5, online);
}

void MatrixDisplay::showTimerProgress(uint8_t cols) {
    for (uint8_t c = 0; c < 8; c++) {
        _matrix->setPoint(7, c, c < cols);
    }
}

void MatrixDisplay::showAlarmFrame(uint32_t frame) {
    // 4 ring sizes per cycle; every 4th cycle flashes the whole matrix instead
    uint8_t step = frame % 4;
    bool flashCycle = (frame / 4) % 4 == 3;
    _matrix->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
    _matrix->clear();
    for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < 8; c++) {
            bool on;
            if (flashCycle) {
                on = (step % 2) == 0;
            } else {
                // Ring index: 0 = centre 2x2, 3 = outer border
                uint8_t dr = r < 4 ? 3 - r : r - 4;
                uint8_t dc = c < 4 ? 3 - c : c - 4;
                uint8_t ring = dr > dc ? dr : dc;
                on = ring == step;
            }
            if (on) _matrix->setPoint(r, c, true);
        }
    }
    _matrix->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}

void MatrixDisplay::drawBinaryColumn(uint8_t x, const uint8_t bits[4]) {
    const uint8_t startRow = 2;
    for (uint8_t i = 0; i < 4; i++) {
        _matrix->setPoint(startRow + i, x, bits[i] == 1);
    }
}

void MatrixDisplay::showScrollingText(const String& text) {
    // Use MD_Parola for smooth scrolling with 180° rotation
    _parola->begin();
    _parola->setIntensity(4);
    
    // Set 180° rotation for scrolling text
    _parola->setZoneEffect(0, true, PA_FLIP_UD);  // Flip upside down
    _parola->setZoneEffect(0, true, PA_FLIP_LR);  // Flip left-right
    
    // Convert String to char array
    char buf[32];
    text.toCharArray(buf, sizeof(buf));
    
    // Scroll from right to left (appears left to right when rotated 180°)
    _parola->displayScroll(buf, PA_LEFT, PA_SCROLL_RIGHT, SCROLL_SPEED_MS);
    
    // Run the scroll animation until complete
    while (!_parola->displayAnimate()) {
        delay(1);
    }
    
    // Small pause at the end
    delay(200);
    
    // Re-initialize matrix for binary display (no rotation)
    _matrix->begin();
    _matrix->control(MD_MAX72XX::INTENSITY, 4);
    _matrix->clear();
}

void MatrixDisplay::clear() {
    if (_matrix != nullptr) {
        _matrix->clear();
    }
}

void MatrixDisplay::setBrightness(uint8_t intensity) {
    _brightness = intensity & 0x0F;
    if (_matrix != nullptr) {
        _matrix->control(MD_MAX72XX::INTENSITY, _brightness);
    }
    if (_parola != nullptr) {
        _parola->setIntensity(_brightness);
    }
}

void MatrixDisplay::showSetupMode(bool blink) {
    _matrix->clear();
    if (blink) {
        // Flash all LEDs briefly
        for (int r = 0; r < 8; r++) {
            for (int c = 0; c < 8; c++) {
                _matrix->setPoint(r, c, true);
            }
        }
    }
}

void MatrixDisplay::showSetupDigit(uint8_t value, bool blink) {
    _matrix->clear();
    
    if (!blink) return;
    
    // Show two-digit value using simple font (no rotation for setup mode)
    // Binary clock is viewed from correct orientation in setup
    uint8_t tens = value / 10;
    uint8_t units = value % 10;
    
    // Draw tens digit at columns 1-3
    if (tens < 10) {
        for (int col = 0; col < 3; col++) {
            uint8_t pattern = FONT_3X5[tens][col];
            for (int row = 0; row < 5; row++) {
                _matrix->setPoint(row + 1, col + 1, (pattern >> row) & 1);
            }
        }
    }
    
    // Draw units digit at columns 5-7
    if (units < 10) {
        for (int col = 0; col < 3; col++) {
            uint8_t pattern = FONT_3X5[units][col];
            for (int row = 0; row < 5; row++) {
                _matrix->setPoint(row + 1, col + 5, (pattern >> row) & 1);
            }
        }
    }
}

void MatrixDisplay::showSetupField(char field, uint8_t value, bool blink) {
    _matrix->clear();
    
    // Show field indicator in top row (row 0)
    switch (field) {
        case 'H':  // Two dots for Hours
            _matrix->setPoint(0, 1, true);
            _matrix->setPoint(0, 3, true);
            break;
        case 'M':  // Three dots for Minutes
            _matrix->setPoint(0, 1, true);
            _matrix->setPoint(0, 2, true);
            _matrix->setPoint(0, 3, true);
            break;
        case 'S':  // One dot for Seconds
            _matrix->setPoint(0, 2, true);
            break;
        case 'B':  // Bar for Brightness
            _matrix->setPoint(0, 0, true);
            _matrix->setPoint(0, 1, true);
            _matrix->setPoint(0, 2, true);
            _matrix->setPoint(0, 3, true);
            break;
    }
    
    // Show value (blinks)
    if (blink) {
        showSetupDigit(value, true);
    }
}

void MatrixDisplay::showBrightnessLevel(uint8_t level) {
    _matrix->clear();
    
    // Show "B" indicator at top row
    _matrix->setPoint(0, 0, true);
    _matrix->setPoint(0, 1, true);
    _matrix->setPoint(0, 2, true);
    _matrix->setPoint(0, 3, true);
    
    // Show brightness as a bar graph (0-15)
    // Fill columns from left based on level
    uint8_t bars = (level + 1);  // 0 = 1 bar, 15 = 16 bars (but we have 8 cols)
    uint8_t cols = (bars + 1) / 2;  // Scale to 8 columns
    if (cols > 8) cols = 8;
    if (cols < 1) cols = 1;
    
    for (uint8_t c = 0; c < cols; c++) {
        for (uint8_t r = 2; r < 7; r++) {
            _matrix->setPoint(r, c, true);
        }
    }
}
