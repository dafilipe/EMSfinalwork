#ifndef ULTRASONIC_H
#define ULTRASONIC_H

#include <Arduino.h>

// Estado da ultima medicao
enum UsStatus : uint8_t {
    US_OK = 0,            // distancia valida
    US_NO_ECHO = 1,       // o modulo nunca levantou o ECHO (fios, alimentacao, TRIG)
    US_TIMEOUT = 2,       // ECHO subiu mas nao desceu (sem obstaculo / fora de alcance)
    US_OUT_OF_RANGE = 3   // distancia fora de [US_MIN_M, US_MAX_M]
};

#define US_PERIOD_MS      60      // intervalo minimo entre disparos (spec: >= ~60 ms)
#define US_RISE_TIMEOUT_US 5000   // o ECHO tem de subir ate 5 ms depois do TRIG
#define US_FALL_TIMEOUT_US 30000  // 30 ms = ~5 m de ida e volta
#define US_MIN_M          0.20f
#define US_MAX_M          2.50f

typedef struct {
    uint8_t trigPin, echoPin;
    float temperatureC;           // para a velocidade do som: c = 331.3 + 0.606*T
    // resultado
    UsStatus status;
    uint32_t echoUs;              // largura do pulso (0 se nao houve)
    float distanceM;              // so significativa se status == US_OK
    uint32_t lastMeasureMs;       // millis() da ultima medicao concluida
    // interno
    uint32_t lastTriggerMs;
    uint32_t triggerUs;
    bool waiting;
} Ultrasonic;

void Ultrasonic_init(Ultrasonic* u, uint8_t trigPin, uint8_t echoPin, float temperatureC = 20.0f);

// Chamar em cada loop(). Devolve true quando ha uma NOVA medicao (valida ou nao) em u->status.
// Nunca bloqueia (so o pulso de 10 us do TRIG).
bool Ultrasonic_poll(Ultrasonic* u);

#endif
