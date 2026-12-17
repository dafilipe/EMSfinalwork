/*
 * Teste do HC-SR04 no Pico 2 W (arduino-pico) - sem pulseIn(), sem delay().
 *
 * Ligacoes (numeros GP, NAO pinos fisicos; mudar abaixo se for preciso):
 *   HC-SR04 VCC  -> 5 V (VBUS no teste; na versao final, rail de 5 V regulada)
 *   HC-SR04 GND  -> GND do Pico (massa comum!)
 *   HC-SR04 TRIG -> GP14 (saida a 3,3 V; o modulo aceita)
 *   HC-SR04 ECHO -> divisor -> GP15
 *        ECHO ---[1 kohm]---+--- GP15
 *                           |
 *                        [2 kohm]   (2 x 1 kohm em serie serve)
 *                           |
 *                          GND            => 5 V * 2/3 = 3,33 V
 *
 * Saida CSV a 115200: time_ms,status,echo_us,distance_cm
 *   status: 0 OK, 1 sem eco, 2 timeout, 3 fora de alcance (0.2-2.5 m)
 */
#include <Arduino.h>
#include "Ultrasonic.h"

#define TRIG_PIN 14
#define ECHO_PIN 15
#define TEMPERATURE_C 20.0f   // ajustar a temperatura da sala

Ultrasonic us;

void setup() {
    Serial.begin(115200);
    const uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 1500) delay(10);
    Ultrasonic_init(&us, TRIG_PIN, ECHO_PIN, TEMPERATURE_C);
    Serial.println("# HC-SR04 test");
    Serial.println("# CSV: time_ms,status,echo_us,distance_cm");
}

void loop() {
    if (Ultrasonic_poll(&us)) {
        Serial.print(us.lastMeasureMs);
        Serial.print(',');
        Serial.print((int)us.status);
        Serial.print(',');
        Serial.print(us.echoUs);
        Serial.print(',');
        Serial.println(us.distanceM * 100.0f, 2);
    }
    // aqui o resto do firmware pode correr livremente (ADC, filtros, ...)
}
