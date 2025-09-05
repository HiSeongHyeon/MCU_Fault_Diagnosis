// ringf32.h
#pragma once
#include <stddef.h>
#include "FreeRTOS.h"
#include "semphr.h"

typedef struct {
    float *buf; size_t cap; volatile size_t w, r;
    SemaphoreHandle_t sem_items;   // item 개수 카운팅
    SemaphoreHandle_t mtx;         // ring 인덱스 보호
} ringf32_t;

void   ringf32_init(ringf32_t *rb, float *storage, size_t capacity);
size_t ringf32_push_many(ringf32_t *rb, const float *src, size_t n);
void   ringf32_pop_block(ringf32_t *rb, float *dst, size_t n);
size_t ringf32_count(const ringf32_t *rb);

// ★ 추가: 비블로킹으로 최대 max개까지 가져오기(있는 만큼만)
size_t ringf32_pop_many_try(ringf32_t *rb, float *dst, size_t max);
