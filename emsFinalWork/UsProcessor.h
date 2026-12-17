#ifndef USPROCESSOR_H
#define USPROCESSOR_H

#include <stdint.h>
#include <stdbool.h>

// Processamento da distancia do HC-SR04 (pensado para correr no MCU, sem alocacao):
//   1) mediana causal das ultimas US_MEDIAN_N medicoes validas  -> distancia filtrada
//   2) velocidade = declive do ajuste linear da distancia filtrada nos ultimos US_FIT_WINDOW_MS
//   3) se nao houver medicao valida ha mais de US_STALE_MS, a saida passa a invalida
// Sinal da velocidade: positivo = a afastar-se (como no enunciado).
#define US_MEDIAN_N       5       // 3 = menos atraso (~60 ms), 5 = mais robusto (~120 ms)
#define US_FIT_WINDOW_MS  400     // enunciado: 0.3-0.5 s
#define US_FIT_MIN_POINTS 4
#define US_STALE_MS       300
#define US_HIST_MAX       16

typedef struct {
    float med_buf[US_MEDIAN_N];
    uint8_t med_count, med_head;
    float hist_d[US_HIST_MAX];
    uint32_t hist_t[US_HIST_MAX];
    uint8_t hist_count, hist_head;
    uint32_t last_valid_ms;
    bool any_valid;
    float dist_filt_m;
    float speed_m_s;
    bool dist_valid;
    bool speed_valid;
} UsProcessor;

void UsProcessor_init(UsProcessor* p);

// Chamar quando ha uma medicao NOVA (valida ou nao), com o millis() da medicao.
void UsProcessor_push(UsProcessor* p, uint32_t t_ms, bool valid, float dist_m);

// Chamar periodicamente (ex.: a cada linha de saida) para aplicar o prazo de validade.
void UsProcessor_tick(UsProcessor* p, uint32_t now_ms);

#endif
