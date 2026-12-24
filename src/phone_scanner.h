#pragma once

#include <Arduino.h>

// Watches the camera for the check-in code a student's phone shows, on a task of its own: decoding a
// frame takes long enough that doing it in loop() would make touch and card taps feel dead.

// Starts the camera and the task. False on a reader without a camera (CoreS3 SE) or if it failed.
bool startPhoneScanner();
bool phoneScannerRunning();

// While paused the camera is not read, and a code seen earlier is dropped.
void pausePhoneScanner(bool paused);

// The latest code seen, once, or "". Anything that is not a check-in code (a poster, a WiFi QR) is
// never reported.
String takePhoneCode();
