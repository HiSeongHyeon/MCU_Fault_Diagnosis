// bench.c
#include "bench.h"
#include "ringf32.h"
#include "dwt.h"
#include "main.h"
#include "stm32f4xx_hal_uart.h"

#include "FreeRTOS.h"
#include "task.h"
#include <stdarg.h>
#include <stdio.h>

// ---- 전역 UART (main.c에서 정의) ----
extern UART_HandleTypeDef huart2;

// ---- 링버퍼 저장소 (동적할당) ----
// 16 kHz(모노/float)에서 4096 = 약 256 ms 완충. 여유 더 주려면 8192 추천.
#ifndef RING16K_CAP
#define RING16K_CAP  4096u
#endif

static float *g_ring16k_store = NULL;
static ringf32_t g_ring16k;

// 외부에서 사용
ringf32_t* bench_get_ring16k(void) { return &g_ring16k; }

// (옵션) 간단한 UART printf
static void uart_logf(const char *fmt, ...)
{
    char buf[128];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) HAL_UART_Transmit(&huart2, (uint8_t*)buf, (uint16_t)n, 50);
}

// ---- 초기화: 링버퍼 준비 (스케줄러 시작 '전'에 main.c에서 호출) ----
void Bench_InitBuffersAndRB(void)
{
    if (!g_ring16k_store) {
        g_ring16k_store = (float*)pvPortMalloc(RING16K_CAP * sizeof(float));
        configASSERT(g_ring16k_store != NULL);
    }

    ringf32_init(&g_ring16k, g_ring16k_store, RING16K_CAP);
    DWT_Init();

    // (디버그) uart_logf("[BENCH] ring16k cap=%u\r\n", (unsigned)RING16K_CAP);
}

// bench.c
size_t bench_pop_from_ring(float *dst, size_t max)
{
    if (!dst || max == 0) return 0;
    return ringf32_pop_many_try(bench_get_ring16k(), dst, max);
}

