#include "qr_camera.h"
#include <M5Unified.h>
#include <driver/i2c.h>
#include <esp_camera.h>
#include <esp_heap_caps.h>
#include <quirc.h>

namespace {

// The camera is configured over the CoreS3's internal I2C bus, which also carries the touch panel,
// the power chip and the speaker amplifier.
const i2c_port_t INTERNAL_I2C_PORT = I2C_NUM_1;
const int INTERNAL_I2C_SDA = 12;
const int INTERNAL_I2C_SCL = 11;

quirc* decoder = nullptr;
quirc_code* code = nullptr;  // these two are several KB each: too big for a task stack
quirc_data* data = nullptr;
bool running = false;

// Pins and clock as in M5Stack's M5CoreS3 library. No XCLK pin: the board clocks the camera itself,
// which leaves G1/G2 (Port A) to the NFC unit.
camera_config_t cameraConfig(bool fine) {
    camera_config_t config = {};
    config.pin_pwdn = -1;
    config.pin_reset = -1;
    config.pin_xclk = -1;
    config.pin_sccb_sda = INTERNAL_I2C_SDA;
    config.pin_sccb_scl = INTERNAL_I2C_SCL;
    config.pin_d7 = 47;
    config.pin_d6 = 48;
    config.pin_d5 = 16;
    config.pin_d4 = 15;
    config.pin_d3 = 42;
    config.pin_d2 = 41;
    config.pin_d1 = 40;
    config.pin_d0 = 39;
    config.pin_vsync = 46;
    config.pin_href = 38;
    config.pin_pclk = 45;
    config.xclk_freq_hz = 20000000;
    config.ledc_timer = LEDC_TIMER_0;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.pixel_format = PIXFORMAT_RGB565;
    config.frame_size = fine ? FRAMESIZE_VGA : FRAMESIZE_QVGA;
    config.fb_count = 2;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_LATEST;
    config.sccb_i2c_port = -1;
    return config;
}

// The camera driver installs its own I2C driver on the internal bus. It only needs it while the
// sensor is being configured, so the bus goes straight back to M5Unified afterwards; otherwise
// touch, battery and sound would share a bus with a second driver.
void returnInternalBus() {
    i2c_driver_delete(INTERNAL_I2C_PORT);
    M5.In_I2C.begin(INTERNAL_I2C_PORT, INTERNAL_I2C_SDA, INTERNAL_I2C_SCL);
}

bool allocateDecoder(int width, int height) {
    if (!code) {
        code = static_cast<quirc_code*>(heap_caps_malloc(sizeof(quirc_code), MALLOC_CAP_SPIRAM));
    }
    if (!data) {
        data = static_cast<quirc_data*>(heap_caps_malloc(sizeof(quirc_data), MALLOC_CAP_SPIRAM));
    }
    if (!decoder) {
        decoder = quirc_new();
    }
    return code && data && decoder && quirc_resize(decoder, width, height) == 0;
}

}  // namespace

bool qrCameraPresent() {
    return M5.getBoard() != m5::board_t::board_M5StackCoreS3SE;
}

bool qrCameraBegin(const QrCameraSettings& settings) {
    if (!qrCameraPresent()) {
        return false;
    }
    qrCameraEnd();

    camera_config_t config = cameraConfig(settings.fine);
    M5.In_I2C.release();
    esp_err_t error = esp_camera_init(&config);
    if (error == ESP_OK && settings.exposureTarget > 0) {
        sensor_t* sensor = esp_camera_sensor_get();
        sensor->set_reg(sensor, 0xfe, 0xff, 0x00);  // register page 0
        sensor->set_reg(sensor, 0xd3, 0xff, settings.exposureTarget);
    }
    returnInternalBus();

    if (error != ESP_OK) {
        Serial.printf("[qr_camera] camera failed to start (0x%x)\n", error);
        return false;
    }
    if (!allocateDecoder(settings.fine ? 640 : 320, settings.fine ? 480 : 240)) {
        Serial.println("[qr_camera] not enough memory for the QR decoder");
        esp_camera_deinit();
        return false;
    }
    running = true;
    return true;
}

void qrCameraEnd() {
    if (!running) {
        return;
    }
    running = false;
    M5.In_I2C.release();
    esp_camera_deinit();
    returnInternalBus();
}

String qrCameraRead(QrFrameStats* stats, QrPreview preview) {
    if (!running) {
        return "";
    }
    camera_fb_t* frame = esp_camera_fb_get();
    if (!frame) {
        return "";
    }
    if (preview) {
        preview(frame->buf, frame->width, frame->height);
    }

    unsigned long startedAt = millis();
    int width = 0;
    int height = 0;
    uint8_t* grey = quirc_begin(decoder, &width, &height);
    const size_t pixels = static_cast<size_t>(width) * height;
    const bool complete = frame->len >= pixels * 2;
    if (complete) {
        // Green alone is a good enough grey for black on white: 6 bits, split across the two bytes.
        const uint8_t* source = frame->buf;
        for (size_t i = 0; i < pixels; ++i, source += 2) {
            grey[i] = static_cast<uint8_t>(((source[0] & 0x07) << 5) | ((source[1] & 0xE0) >> 3));
        }
    }
    esp_camera_fb_return(frame);
    if (!complete) {
        return "";
    }
    quirc_end(decoder);

    String text;
    const int count = quirc_count(decoder);
    for (int i = 0; i < count && text.isEmpty(); ++i) {
        quirc_extract(decoder, i, code);
        quirc_decode_error_t result = quirc_decode(code, data);
        if (result == QUIRC_ERROR_DATA_ECC) {
            quirc_flip(code);  // the picture may be mirrored
            result = quirc_decode(code, data);
        }
        if (result == QUIRC_SUCCESS) {
            text = reinterpret_cast<const char*>(data->payload);
        }
    }
    if (stats) {
        stats->codesSeen = count;
        stats->decodeMs = millis() - startedAt;
    }
    return text;
}
