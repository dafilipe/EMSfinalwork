/*
 * EMS - HB100 Doppler Radar + ST7789 TFT dashboard
 * Board: Raspberry Pi Pico 2 W (Earle Philhower Arduino-Pico core)
 *
 * Display assumed: 1.9" ST7789, 170x320 pixels, used in landscape (320x170).
 * Libraries required:
 *   - ADCInput (included with Arduino-Pico core)
 *   - Adafruit GFX Library
 *   - Adafruit ST7735 and ST7789 Library
 *
 * Example SPI0 wiring (change these pins to match your wiring):
 *   ST7789 SCK  -> GP18
 *   ST7789 MOSI -> GP19
 *   ST7789 CS   -> GP17
 *   ST7789 DC   -> GP16
 *   ST7789 RST  -> GP20
 *   ST7789 BL   -> GP21 (or connect BL to 3V3 and set TFT_BL_PIN to -1)
 *   ST7789 GND  -> GND
 *   ST7789 VCC  -> 3V3 (check your module's voltage requirements)
 *
 * HB100 analogue output -> conditioned analogue signal -> A0 / GP26.
 * Do not connect the raw HB100 IF output directly unless it has been
 * amplified, biased and limited to the Pico ADC input range.
 */

#include <Arduino.h>
#include <SPI.h>
#include <ADCInput.h>
#include <hardware/adc.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#include "SampleFilter.h"
#include "IIRFilter.h"
#include "MotionIndicator.h"
#include "DopplerSensor.h"
#include "Ultrasonic.h"
#include "UsProcessor.h"

// ---------------- Radar / DSP configuration ----------------

#define RADAR_ADC_PIN 26      // GP26 / ADC0 (pino FISICO 31)
#define RADAR_SAMPLE_RATE      2000
#define ADC_MIDPOINT           2048.0f   // Calibrate from the actual analogue bias
#define USE_FIR_FILTER         1        // qual alimenta a detecao: 1 = FIR, 0 = IIR
#define RAW_CAPTURE            0        // 1 = enviar raw,fir,iir a 2000 amostras/s (sem TFT)
#define NOTCH_HZ               50.0f    // 0 = desligado; 50.0f ou 100.0f se houver ruido da rede
#define SERIAL_DECIMATION      50       // 40 CSV rows/s

// Provisional values. Calibrate using stationary and moving recordings.
#define MOTION_THRESHOLD_ON    100.0f   // em repouso o RMS filtrado ronda 35; em movimento ~1000
#define MOTION_THRESHOLD_OFF   60.0f
#define MOTION_RMS_WINDOW      100      // 50 ms at 2 kHz

// ---------------- HC-SR04 ----------------
// ECHO tem de passar por um divisor (1 kohm em serie + 2 kohm para a massa) antes do GP.
#define US_TRIG_PIN       14        // GP14
#define US_ECHO_PIN       15        // GP15
#define US_TEMPERATURE_C  20.0f     // temperatura da sala (afeta a velocidade do som)

// ---------------- ST7789 wiring / panel configuration ----------------

// Example SPI0 pin assignment for Pico 2 W. Adapt to your wiring.
#define TFT_SCLK_PIN  18
#define TFT_MOSI_PIN  19
#define TFT_CS_PIN    17
#define TFT_DC_PIN    16
#define TFT_RST_PIN   20
#define TFT_BL_PIN    21

// Common 1.9-inch ST7789 panel size. Some modules are 240x320 instead.
// For a 240x320 module, change init(170, 320) below to init(240, 320)
// and adjust the dashboard layout accordingly.
#define TFT_NATIVE_WIDTH   170
#define TFT_NATIVE_HEIGHT  320
#define TFT_ROTATION       1        // Landscape: logical 320 x 170

// Dashboard refresh rate. DSP acquisition continues between refreshes.
#define DISPLAY_UPDATE_MS  200      // 5 updates/s
#define WAVEFORM_POINTS    64

// ---------------- Colours (RGB565) ----------------

#define C_BG       0x0841
#define C_PANEL    0x10A2
#define C_GRID     0x2945
#define C_WHITE    0xFFFF
#define C_MUTED    0x9CF3
#define C_GREEN    0x07E0
#define C_RED      0xF800
#define C_CYAN     0x07FF
#define C_YELLOW   0xFFE0
#define C_ORANGE   0xFD20

// ---------------- Objects ----------------

ADCInput radarADC(RADAR_ADC_PIN);

SampleFilter firFilter;
IIRFilter iirFilter;
IIRBiquad notchFilter;
MotionIndicator motionIndicator;
DopplerSensor dopplerSensor;
Ultrasonic usSensor;
UsProcessor usProc;

Adafruit_ST7789 tft(TFT_CS_PIN, TFT_DC_PIN, TFT_RST_PIN);

// ---------------- Runtime data ----------------

uint32_t sampleCounter = 0;
uint32_t lastSerialSample = 0;
uint32_t lastDisplayUpdate = 0;

int lastAdcRaw = 0;
float lastFiltered = 0.0f;
float lastRMS = 0.0f;
float lastDopplerHz = 0.0f;
float lastSpeedMps = 0.0f;
bool lastMotionState = false;
bool dopplerValid = false;

float waveform[WAVEFORM_POINTS] = {0};
uint8_t waveformWriteIndex = 0;
uint8_t waveformDecimator = 0;

// ---------------- Display helpers ----------------

void displayDrawStaticLayout() {
    const int16_t w = tft.width();
    const int16_t h = tft.height();

    tft.fillScreen(C_BG);

    // Header
    tft.fillRect(0, 0, w, 25, C_PANEL);
    tft.setTextColor(C_CYAN);
    tft.setTextSize(2);
    tft.setCursor(8, 6);
    tft.print("EMS / HB100");

#if USE_FIR_FILTER
    tft.setTextColor(C_GREEN);
    tft.setTextSize(1);
    tft.setCursor(145, 9);
    tft.print("FIR");
#else
    tft.setTextColor(C_YELLOW);
    tft.setTextSize(1);
    tft.setCursor(145, 9);
    tft.print("IIR");
#endif

    tft.drawFastHLine(0, 26, w, C_GRID);

    // Left panel: speed
    tft.setTextColor(C_MUTED);
    tft.setTextSize(1);
    tft.setCursor(10, 34);
    tft.print("RADIAL SPEED");

    // Frequency and signal level labels
    tft.setCursor(10, 91);
    tft.print("DOPPLER");

    tft.setCursor(10, 105);
    tft.print("DISTANCE");

    tft.setCursor(10, 119);
    tft.print("SIGNAL RMS");

    // Radar display frame
    tft.drawRoundRect(188, 32, 124, 108, C_GRID, 7);
    tft.setTextColor(C_MUTED);
    tft.setCursor(198, 36);
    tft.print("MOTION RADAR");

    // Radar rings and crosshair
    const int16_t cx = 250;
    const int16_t cy = 94;
    tft.drawCircle(cx, cy, 39, C_GRID);
    tft.drawCircle(cx, cy, 25, C_GRID);
    tft.drawCircle(cx, cy, 11, C_GRID);
    tft.drawFastHLine(cx - 40, cy, 80, C_GRID);
    tft.drawFastVLine(cx, cy - 40, 80, C_GRID);
    tft.fillCircle(cx, cy, 2, C_GREEN);

    // Waveform panel
    tft.drawFastHLine(8, 145, w - 16, C_GRID);
    tft.setTextColor(C_MUTED);
    tft.setCursor(9, 150);
    tft.print("FILTERED SIGNAL");

    tft.drawFastHLine(8, 166, w - 16, C_GRID);
}

void displayDrawMotionBadge(bool motion) {
    const uint16_t colour = motion ? C_GREEN : C_RED;
    tft.fillRoundRect(204, 7, 105, 15, colour, 5);
    tft.setTextSize(1);
    tft.setTextColor(C_BG);
    tft.setCursor(216, 11);
    tft.print(motion ? "MOTION" : "NO MOTION");
}

void displayDrawRadarSweep(uint32_t nowMs, bool motion) {
    const int16_t cx = 250;
    const int16_t cy = 94;
    const int16_t radius = 37;

    // Clear only the radar plotting area, then redraw its rings.
    tft.fillRect(210, 52, 81, 84, C_BG);
    tft.drawCircle(cx, cy, 39, C_GRID);
    tft.drawCircle(cx, cy, 25, C_GRID);
    tft.drawCircle(cx, cy, 11, C_GRID);
    tft.drawFastHLine(cx - 40, cy, 80, C_GRID);
    tft.drawFastVLine(cx, cy - 40, 80, C_GRID);

    const float angle = (float)(nowMs % 2400) * 0.0026179939f; // one turn / 2.4 s
    const int16_t x2 = cx + (int16_t)(cosf(angle) * radius);
    const int16_t y2 = cy + (int16_t)(sinf(angle) * radius);

    tft.drawLine(cx, cy, x2, y2, C_GREEN);
    tft.drawLine(cx, cy, cx + (int16_t)(cosf(angle - 0.18f) * radius),
                 cy + (int16_t)(sinf(angle - 0.18f) * radius), C_CYAN);
    tft.fillCircle(cx, cy, 3, motion ? C_GREEN : C_MUTED);
}

void displayDrawWaveform() {
    const int16_t x0 = 112;
    const int16_t yMid = 158;
    const int16_t width = 198;
    const int16_t amplitude = 7;

    // Clear waveform trace area.
    tft.fillRect(x0, 148, width, 19, C_BG);
    tft.drawFastHLine(x0, yMid, width, C_GRID);

    float peak = 1.0f;
    for (uint8_t i = 0; i < WAVEFORM_POINTS; ++i) {
        const float a = fabsf(waveform[i]);
        if (a > peak) peak = a;
    }

    int16_t prevX = x0;
    int16_t prevY = yMid;
    for (uint8_t i = 0; i < WAVEFORM_POINTS; ++i) {
        const uint8_t idx = (uint8_t)((waveformWriteIndex + i) % WAVEFORM_POINTS);
        const float normalized = waveform[idx] / peak;
        const int16_t x = x0 + (int16_t)((uint16_t)i * (width - 1) /
                                         (WAVEFORM_POINTS - 1));
        int16_t y = yMid - (int16_t)(normalized * amplitude);
        if (y < 149) y = 149;
        if (y > 165) y = 165;

        if (i > 0) tft.drawLine(prevX, prevY, x, y, C_CYAN);
        prevX = x;
        prevY = y;
    }
}

void displayUpdate(uint32_t nowMs) {
    // Update only dynamic fields to reduce SPI traffic.
    tft.fillRect(8, 48, 166, 39, C_BG);
    tft.setTextColor(C_WHITE);
    tft.setTextSize(3);
    tft.setCursor(10, 52);

    if (dopplerValid && lastMotionState) {
        tft.print(lastSpeedMps, 2);
    } else {
        tft.print("--.--");
    }

    tft.setTextSize(1);
    tft.setTextColor(C_CYAN);
    tft.setCursor(143, 70);
    tft.print("m/s");

    tft.fillRect(66, 91, 108, 13, C_BG);
    tft.setTextColor(C_YELLOW);
    tft.setTextSize(1);
    tft.setCursor(67, 93);
    if (dopplerValid) {
        tft.print(lastDopplerHz, 1);
        tft.print(" Hz");
    } else {
        tft.print("--.- Hz");
    }

    tft.fillRect(66, 105, 108, 13, C_BG);
    tft.setTextColor(C_ORANGE);
    tft.setCursor(67, 107);
    if (usProc.dist_valid) {
        tft.print(usProc.dist_filt_m * 100.0f, 1);
        tft.print(" cm");
    } else {
        tft.print("--.- cm");
    }

    tft.fillRect(66, 119, 108, 13, C_BG);
    tft.setTextColor(C_GREEN);
    tft.setCursor(67, 121);
    tft.print(lastRMS, 1);

    displayDrawMotionBadge(lastMotionState);
    displayDrawRadarSweep(nowMs, lastMotionState);
    displayDrawWaveform();
}

// ---------------- Setup ----------------

void setup() {
    Serial.begin(115200);

    // Allow USB serial to connect briefly, but never wait forever.
    const uint32_t serialStart = millis();
    while (!Serial && (millis() - serialStart < 1500)) {
        delay(10);
    }

    // Configure SPI0 pins before starting the ST7789.
    SPI.setRX(4);               // o RX por omissao e o GP16, usado aqui como DC
    SPI.setSCK(TFT_SCLK_PIN);
    SPI.setTX(TFT_MOSI_PIN);
    SPI.begin();

    if (TFT_BL_PIN >= 0) {
        pinMode(TFT_BL_PIN, OUTPUT);
        digitalWrite(TFT_BL_PIN, HIGH);
    }

    // Initialise the common 170x320 1.9-inch ST7789 panel.
    tft.init(TFT_NATIVE_WIDTH, TFT_NATIVE_HEIGHT);
    tft.setRotation(TFT_ROTATION);
    tft.setSPISpeed(40000000);
    displayDrawStaticLayout();

    tft.setTextColor(C_YELLOW);
    tft.setTextSize(1);
    tft.setCursor(10, 76);
    tft.print("Starting radar...");

    Serial.println("# EMS HB100 + ST7789");
    Serial.println("time_ms,adc_raw,fir,iir,motion,rms,doppler_hz,radar_speed,radar_ok,us_status,us_dist_cm,us_filt_cm,us_speed,us_dist_ok,us_speed_ok");

    // Initialise DSP modules.
    SampleFilter_init(&firFilter);
    IIRFilter_init(&iirFilter);
    if (NOTCH_HZ > 0.0f) IIRNotch_init(&notchFilter, NOTCH_HZ, RADAR_SAMPLE_RATE, 30.0f);

    MotionIndicator_init(
        &motionIndicator,
        MOTION_THRESHOLD_ON,
        MOTION_THRESHOLD_OFF,
        MOTION_RMS_WINDOW
    );

    DopplerSensor_init(&dopplerSensor);
    Ultrasonic_init(&usSensor, US_TRIG_PIN, US_ECHO_PIN, US_TEMPERATURE_C);
    UsProcessor_init(&usProc);

    // Start ADC acquisition at a fixed 2 kHz rate.
    radarADC.setBuffers(8, 128);
    if (!radarADC.begin(RADAR_SAMPLE_RATE)) {
        Serial.println("# ERROR: ADCInput failed to start");
        tft.fillScreen(C_BG);
        tft.setTextColor(C_RED);
        tft.setTextSize(2);
        tft.setCursor(10, 50);
        tft.print("ADC ERROR");
        while (true) delay(1000);
    }

    // Desliga o pull-down do GP26 (algumas versoes do core nao o fazem no RP2350A)
    adc_gpio_init(RADAR_ADC_PIN);

    displayDrawStaticLayout();
    Serial.println("# ADC acquisition started");
}

// ---------------- Main processing loop ----------------

void loop() {
    // HC-SR04: nao bloqueante; o ISR guarda os instantes do ECHO.
    if (Ultrasonic_poll(&usSensor)) {
        UsProcessor_push(&usProc, usSensor.lastMeasureMs, usSensor.status == US_OK, usSensor.distanceM);
    }

    // Drain every sample available from the ADC DMA buffers.
    while (radarADC.available() > 0) {
        const int adcRaw = radarADC.read();
        lastAdcRaw = adcRaw;

        // Remove the analogue front-end DC bias.
        float radarInput = (float)adcRaw - ADC_MIDPOINT;
        if (NOTCH_HZ > 0.0f) radarInput = IIRBiquad_process(&notchFilter, radarInput);

        // Os dois filtros correm sempre, para poderem ser comparados.
        SampleFilter_put(&firFilter, radarInput);
        const float yFir = SampleFilter_get(&firFilter);
        const float yIir = IIRFilter_process(&iirFilter, radarInput);

#if RAW_CAPTURE
        Serial.printf("%d,%.2f,%.2f\n", adcRaw, yFir, yIir);
        continue;
#endif
        const float filtered = USE_FIR_FILTER ? yFir : yIir;

        lastFiltered = filtered;

        // Motion detection from filtered-signal RMS.
        lastMotionState = MotionIndicator_update(&motionIndicator, filtered);
        lastRMS = MotionIndicator_getRMS(&motionIndicator);

        // Update the Doppler analysis window continuously.
        if (DopplerSensor_update(&dopplerSensor, filtered)) {
            dopplerValid = DopplerSensor_isValid(&dopplerSensor);
            if (dopplerValid) {
                lastDopplerHz = DopplerSensor_getFrequency(&dopplerSensor);
                lastSpeedMps = DopplerSensor_getSpeed(&dopplerSensor);
            }
        }

        // Save a decimated sample for the small display waveform.
        if (++waveformDecimator >= 10) {
            waveformDecimator = 0;
            waveform[waveformWriteIndex] = filtered;
            waveformWriteIndex = (uint8_t)((waveformWriteIndex + 1) % WAVEFORM_POINTS);
        }

        ++sampleCounter;

        // Serial logging at 40 rows/s, not at the full 2 kHz sample rate.
        if (sampleCounter - lastSerialSample >= SERIAL_DECIMATION) {
            lastSerialSample = sampleCounter;
            const uint32_t nowMs = millis();
            UsProcessor_tick(&usProc, nowMs);
            const bool radarOk = dopplerValid && lastMotionState;
            char line[200];
            const int n = snprintf(line, sizeof(line),
                "%lu,%d,%.2f,%.2f,%d,%.2f,%.2f,%.3f,%d,%d,%.2f,%.2f,%.3f,%d,%d\n",
                (unsigned long)nowMs, adcRaw, yFir, yIir, lastMotionState ? 1 : 0, lastRMS,
                lastDopplerHz, radarOk ? lastSpeedMps : 0.0f, radarOk ? 1 : 0,
                (int)usSensor.status,
                usSensor.status == US_OK ? usSensor.distanceM * 100.0f : 0.0f,
                usProc.dist_valid ? usProc.dist_filt_m * 100.0f : 0.0f,
                usProc.speed_valid ? usProc.speed_m_s : 0.0f,
                usProc.dist_valid ? 1 : 0, usProc.speed_valid ? 1 : 0);
            // Nunca bloquear o ADC se o PC nao estiver a ler.
            if (n > 0 && Serial.availableForWrite() >= n) Serial.write((const uint8_t*)line, n);
        }
    }

    // TFT refresh is deliberately slow and independent of ADC sample timing.
    const uint32_t now = millis();
    if (!RAW_CAPTURE && now - lastDisplayUpdate >= DISPLAY_UPDATE_MS) {
        lastDisplayUpdate = now;
        displayUpdate(now);
    }
}