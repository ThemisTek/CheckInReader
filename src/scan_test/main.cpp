// Scan test: shows what the camera sees and whether it can read a QR code off a phone screen.
// It does not use WiFi, the NFC unit or the check-in site, and leaves the reader's saved settings
// alone. Flash the normal firmware again afterwards (see README).
#include <M5Unified.h>
#include "../qr_camera.h"

// Decoding needs about 9 KB of stack, more than loop() gets by default.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

struct Mode {
    const char* name;
    bool fine;
    uint8_t exposureTarget;
};

const Mode MODES[] = {
    {"1 normal", false, 0},
    {"2 dark", false, 0x28},
    {"3 fine", true, 0},
    {"4 fine+dark", true, 0x28},
};
const int MODE_COUNT = sizeof(MODES) / sizeof(MODES[0]);
const int BAR_HEIGHT = 44;

int mode = 0;
bool cameraReady = false;
unsigned long reads = 0;
unsigned long lastReadAt = 0;
unsigned long frames = 0;
unsigned long framesSince = 0;
float framesPerSecond = 0;
String lastText;

void showProblem(const char* title, const char* detail) {
    M5.Display.fillScreen(TFT_RED);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(3);
    M5.Display.setCursor(10, 40);
    M5.Display.println(title);
    M5.Display.setTextSize(2);
    M5.Display.setCursor(10, 110);
    M5.Display.println(detail);
}

void drawPreview(const uint8_t* rgb565, int width, int height) {
    const int step = width / M5.Display.width();
    const int rows = M5.Display.height() - BAR_HEIGHT;
    static uint16_t line[320];
    const auto* source = reinterpret_cast<const lgfx::swap565_t*>(rgb565);
    M5.Display.startWrite();
    for (int y = 0; y < rows && y * step < height; ++y) {
        for (int x = 0; x < 320; ++x) {
            line[x] = source[(y * step) * width + x * step].raw;
        }
        M5.Display.pushImage(0, y, 320, 1, reinterpret_cast<const lgfx::swap565_t*>(line));
    }
    M5.Display.endWrite();
}

void drawBar(const QrFrameStats& stats) {
    const bool fresh = reads > 0 && millis() - lastReadAt < 1000;
    const int top = M5.Display.height() - BAR_HEIGHT;
    M5.Display.fillRect(0, top, M5.Display.width(), BAR_HEIGHT, fresh ? TFT_DARKGREEN : TFT_BLACK);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.setCursor(6, top + 4);
    M5.Display.printf("%s  READ %lu", MODES[mode].name, reads);
    M5.Display.setTextSize(1);
    M5.Display.setCursor(6, top + 28);
    M5.Display.printf("%.1f fps  %lu ms  seen %d  %s", framesPerSecond, stats.decodeMs, stats.codesSeen,
                      fresh ? lastText.substring(0, 20).c_str() : "tap to change mode");
}

void startMode() {
    reads = 0;
    lastText = "";
    frames = 0;
    framesSince = millis();
    QrCameraSettings settings;
    settings.fine = MODES[mode].fine;
    settings.exposureTarget = MODES[mode].exposureTarget;
    cameraReady = qrCameraBegin(settings);
    if (!cameraReady) {
        showProblem("CAMERA FAILED", "Tap to try the next mode");
    }
    Serial.printf("[scan_test] mode %s: %s, free heap %u\n", MODES[mode].name,
                  cameraReady ? "ok" : "failed", ESP.getFreeHeap());
}

}  // namespace

void setup() {
    M5.begin(M5.config());
    Serial.begin(115200);
    M5.Speaker.setVolume(80);

    if (!qrCameraPresent()) {
        showProblem("NO CAMERA", "This is a CoreS3 SE.");
        return;
    }
    startMode();
}

void loop() {
    M5.update();
    if (!qrCameraPresent()) {
        delay(100);
        return;
    }
    if (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) {
        mode = (mode + 1) % MODE_COUNT;
        startMode();
    }
    if (!cameraReady) {
        delay(20);
        return;
    }

    QrFrameStats stats;
    String text = qrCameraRead(&stats, drawPreview);
    ++frames;
    if (millis() - framesSince >= 1000) {
        framesPerSecond = frames * 1000.0f / (millis() - framesSince);
        frames = 0;
        framesSince = millis();
    }
    if (!text.isEmpty()) {
        ++reads;
        if (text != lastText || millis() - lastReadAt > 1500) {
            M5.Speaker.tone(2400, 80);
        }
        lastText = text;
        lastReadAt = millis();
        Serial.printf("[scan_test] %s read '%s' in %lu ms\n", MODES[mode].name, text.c_str(), stats.decodeMs);
    }
    drawBar(stats);
}
