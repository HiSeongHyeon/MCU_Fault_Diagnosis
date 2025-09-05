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

// ---- 전역 태스크 핸들: 여기서는 'extern'만 ----
extern TaskHandle_t g_inferTaskHandle;
extern TaskHandle_t g_ctrlTaskHandle;

// ---- 링버퍼 & 작업버퍼 (동적할당) ----
#define RING16K_CAP  4096u
#define BLOCK_SAMPLES 2048u

static float *g_ring16k_store = NULL;   // 16k 결과 링버퍼 저장소
static float *g_blk           = NULL;   // 2048 샘플 작업버퍼
static ringf32_t g_ring16k;

// 외부에서 사용
ringf32_t* bench_get_ring16k(void) { return &g_ring16k; }

// 간단한 UART printf
static void uart_logf(const char *fmt, ...)
{
    char buf[128];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) HAL_UART_Transmit(&huart2, (uint8_t*)buf, (uint16_t)n, 50);
}

// ---- 초기화: 동적 버퍼 + 링버퍼 준비 (스케줄러 시작 '전'에 main.c에서 호출) ----
void Bench_InitBuffersAndRB(void)
{
    // 이미 할당됐으면 스킵
    if (!g_ring16k_store) {
        g_ring16k_store = (float*)pvPortMalloc(RING16K_CAP * sizeof(float));
        configASSERT(g_ring16k_store != NULL);
    }
    if (!g_blk) {
        g_blk = (float*)pvPortMalloc(BLOCK_SAMPLES * sizeof(float));
        configASSERT(g_blk != NULL);
    }

    ringf32_init(&g_ring16k, g_ring16k_store, RING16K_CAP);
    DWT_Init();
}

// ---- 2048 샘플 수집 시간 측정 태스크 ----
void Start2048CollectTask(void *arg)
{
    (void)arg;

    const uint32_t fcpu = SystemCoreClock;
    uint32_t wcet = 0;

    // 1) One-sample latency test (N=100)
    {
        const int N = 100;
        uint32_t tmin = 0xFFFFFFFF, tmax = 0, tsum = 0;

        for (int i=0;i<N;i++){
            uint32_t t0 = DWT_Cyccnt();
            // '한 샘플'이 링에 들어올 때까지 기다리는 가장 단순한 길
            ringf32_pop_block(&g_ring16k, g_blk, 1);  // 1개 블록
            uint32_t dt = DWT_Cyccnt() - t0;

            if (dt < tmin) tmin = dt;
            if (dt > tmax) tmax = dt;
            tsum += dt;
        }
        float avg_us = (float)tsum / 100.0f * 1e6f / (float)fcpu;
        float min_us = (float)tmin * 1e6f / (float)fcpu;
        float max_us = (float)tmax * 1e6f / (float)fcpu;
        uart_logf("[MEAS] One-sample latency (N=100) : avg %.1f us, min %.1f, max %.1f\r\n",
             avg_us, min_us, max_us);
    }

    // 2) 2048-block collect (N=100)
    {
        const int N = 100;
        uint32_t tmin = 0xFFFFFFFF, tmax = 0, tsum = 0;

        for (int i=0;i<N;i++){
            uint32_t t0 = DWT_Cyccnt();
            ringf32_pop_block(&g_ring16k, g_blk, BLOCK_SAMPLES);
            uint32_t dt = DWT_Cyccnt() - t0;

            if (dt < tmin) tmin = dt;
            if (dt > tmax) tmax = dt;
            tsum += dt;
            if (dt > wcet) wcet = dt;
        }
        float avg_ms = (float)tsum / 100.0f * 1e3f / (float)fcpu;
        float min_ms = (float)tmin * 1e3f / (float)fcpu;
        float max_ms = (float)tmax * 1e3f / (float)fcpu;
        uart_logf("[MEAS] 2048-block collect (N=100) : avg %.1f ms, min %.1f, max %.1f\r\n",
             avg_ms, min_ms, max_ms);
    }

    // 이후에는 벤치 정지(원하면 주기 측정만 하고 끝)
    vTaskSuspend(NULL);
}

// ---- 더미 추론 태스크 ----
void StartInferTask(void *arg)
{
    (void)arg;
    for(;;){
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        volatile float s = 0;
        for (int i = 0; i < 35000; i++) s += 0.0001f * i;
        (void)s;
    }
}

// ---- 더미 제어 태스크 ----
void StartControlTask(void *arg)
{
    (void)arg;
    for(;;){
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        volatile int s = 0;
        for (int i = 0; i < 12000; i++) s += i;
        (void)s;
    }
}
