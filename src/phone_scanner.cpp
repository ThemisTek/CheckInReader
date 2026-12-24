#include "phone_scanner.h"
#include "qr_camera.h"

namespace {

// Must match PhoneCheckInCode in the API: "Q-" and 16 characters.
const char CODE_PREFIX[] = "Q-";
const size_t CODE_LENGTH = 18;

const uint32_t TASK_STACK_BYTES = 16 * 1024;
const TickType_t BETWEEN_FRAMES = pdMS_TO_TICKS(30);  // lets the idle task and WiFi run

struct Code {
    char text[CODE_LENGTH + 1];
};

QueueHandle_t latest = nullptr;  // holds one code; a newer one replaces it
volatile bool paused = false;
bool running = false;

void scannerTask(void*) {
    while (true) {
        if (!paused) {
            String text = qrCameraRead();
            if (!paused && text.length() == CODE_LENGTH && text.startsWith(CODE_PREFIX)) {
                Code code;
                strlcpy(code.text, text.c_str(), sizeof(code.text));
                xQueueOverwrite(latest, &code);
            }
        }
        vTaskDelay(BETWEEN_FRAMES);
    }
}

}  // namespace

bool startPhoneScanner() {
    if (running) {
        return true;
    }
    if (!qrCameraBegin()) {
        return false;
    }
    latest = xQueueCreate(1, sizeof(Code));
    // Core 0: loop() (touch, cards, screen) has core 1 to itself.
    running = latest != nullptr &&
              xTaskCreatePinnedToCore(scannerTask, "phone_scanner", TASK_STACK_BYTES, nullptr, 1, nullptr, 0) == pdPASS;
    if (!running) {
        qrCameraEnd();
    }
    return running;
}

bool phoneScannerRunning() {
    return running;
}

void pausePhoneScanner(bool pause) {
    paused = pause;
    if (running && pause) {
        xQueueReset(latest);
    }
}

String takePhoneCode() {
    Code code;
    if (!running || xQueueReceive(latest, &code, 0) != pdTRUE) {
        return "";
    }
    return code.text;
}
