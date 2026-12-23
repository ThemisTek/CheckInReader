#pragma once

#include <Arduino.h>

// The CoreS3's built-in camera (GC0308) plus the quirc QR decoder. The CoreS3 SE has no camera:
// everything here then reports "not available" and the reader carries on with cards only.

struct QrCameraSettings {
    // false = 320x240 (M5Stack's own setting, fastest); true = 640x480 (reads from further away, slower)
    bool fine = false;
    // Auto-exposure brightness target; 0 keeps the driver's own. Lower stops a bright phone screen
    // from washing out in a dim room.
    uint8_t exposureTarget = 0;
};

struct QrFrameStats {
    int codesSeen = 0;            // QR-shaped things found in the frame, readable or not
    unsigned long decodeMs = 0;
};

// Whether this board has a camera at all (false on a CoreS3 SE). Valid after M5.begin().
bool qrCameraPresent();

bool qrCameraBegin(const QrCameraSettings& settings = QrCameraSettings{});
void qrCameraEnd();

// Called with each frame (RGB565, high byte first) before it is decoded.
using QrPreview = void (*)(const uint8_t* rgb565, int width, int height);

// Takes one frame and looks for a QR code in it. Returns its text, or "" when there is none.
// Blocks for one frame plus the decode. Call it from one task only.
String qrCameraRead(QrFrameStats* stats = nullptr, QrPreview preview = nullptr);
