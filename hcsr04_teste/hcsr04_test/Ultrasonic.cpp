#include "Ultrasonic.h"

// O ISR so guarda timestamps; a conta da distancia fica fora do interrupt.
static volatile uint32_t isrRiseUs = 0, isrFallUs = 0;
static volatile bool isrRose = false, isrFell = false;
static uint8_t isrEchoPin = 0;

static void echoIsr() {
    const uint32_t now = micros();
    if (digitalRead(isrEchoPin)) {
        isrRiseUs = now;
        isrRose = true;
    } else if (isrRose) {
        isrFallUs = now;
        isrFell = true;
    }
}

void Ultrasonic_init(Ultrasonic* u, uint8_t trigPin, uint8_t echoPin, float temperatureC) {
    u->trigPin = trigPin;
    u->echoPin = echoPin;
    u->temperatureC = temperatureC;
    u->status = US_NO_ECHO;
    u->echoUs = 0;
    u->distanceM = 0.0f;
    u->lastMeasureMs = 0;
    u->lastTriggerMs = 0;
    u->triggerUs = 0;
    u->waiting = false;

    pinMode(trigPin, OUTPUT);
    digitalWrite(trigPin, LOW);
    pinMode(echoPin, INPUT);
    isrEchoPin = echoPin;
    attachInterrupt(digitalPinToInterrupt(echoPin), echoIsr, CHANGE);
}

static void finish(Ultrasonic* u, UsStatus s, uint32_t echoUs) {
    u->waiting = false;
    u->echoUs = echoUs;
    u->status = s;
    u->lastMeasureMs = millis();
    if (s == US_OK || s == US_OUT_OF_RANGE) {
        const float c = 331.3f + 0.606f * u->temperatureC;      // m/s
        u->distanceM = c * (float)echoUs * 1e-6f * 0.5f;
        if (u->distanceM < US_MIN_M || u->distanceM > US_MAX_M) u->status = US_OUT_OF_RANGE;
    } else {
        u->distanceM = 0.0f;
    }
}

bool Ultrasonic_poll(Ultrasonic* u) {
    const uint32_t nowMs = millis();

    if (!u->waiting) {
        if (nowMs - u->lastTriggerMs < US_PERIOD_MS) return false;
        noInterrupts();
        isrRose = false;
        isrFell = false;
        interrupts();
        digitalWrite(u->trigPin, HIGH);
        delayMicroseconds(10);
        digitalWrite(u->trigPin, LOW);
        u->triggerUs = micros();
        u->lastTriggerMs = nowMs;
        u->waiting = true;
        return false;
    }

    noInterrupts();
    const bool rose = isrRose, fell = isrFell;
    const uint32_t rise = isrRiseUs, fall = isrFallUs;
    interrupts();

    if (fell) {
        finish(u, US_OK, fall - rise);
        return true;
    }
    const uint32_t elapsed = micros() - u->triggerUs;
    if (!rose && elapsed > US_RISE_TIMEOUT_US) {
        finish(u, US_NO_ECHO, 0);
        return true;
    }
    if (rose && (micros() - rise) > US_FALL_TIMEOUT_US) {
        finish(u, US_TIMEOUT, 0);
        return true;
    }
    return false;
}
