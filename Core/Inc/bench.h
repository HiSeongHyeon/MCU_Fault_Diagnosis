#pragma once
#include "FreeRTOS.h"
#include "task.h"
#include "ringf32.h"      // ← 반드시 포함 (타입 일치)

#ifdef __cplusplus
extern "C" {
#endif

void Bench_InitBuffersAndRB(void);
void Start2048CollectTask(void *arg);
void StartInferTask(void *arg);
void StartControlTask(void *arg);

ringf32_t* bench_get_ring16k(void);   // ← struct 붙이지 말고 이걸로

extern TaskHandle_t g_inferTaskHandle;
extern TaskHandle_t g_ctrlTaskHandle;

#ifdef __cplusplus
}
#endif
