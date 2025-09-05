// ringf32.c
#include "ringf32.h"
#include <string.h>

static inline size_t _min(size_t a, size_t b){ return a<b?a:b; }

void ringf32_init(ringf32_t *rb, float *storage, size_t capacity)
{
    rb->buf = storage; rb->cap = capacity; rb->w = rb->r = 0;
    rb->sem_items = xSemaphoreCreateCounting((UBaseType_t)capacity, 0);
    rb->mtx       = xSemaphoreCreateMutex();
    configASSERT(rb->sem_items && rb->mtx);
}

size_t ringf32_count(const ringf32_t *rb)
{
    size_t w=rb->w, r=rb->r;
    return (w>=r)?(w-r):(rb->cap-(r-w));
}

size_t ringf32_push_many(ringf32_t *rb, const float *src, size_t n)
{
    if (!n) return 0;
    xSemaphoreTake(rb->mtx, portMAX_DELAY);

    size_t used = ringf32_count(rb);
    size_t free_space = rb->cap - used;
    size_t wcnt = (n<free_space)? n : free_space;

    size_t w = rb->w;
    size_t first = _min(wcnt, rb->cap - w);
    memcpy(&rb->buf[w], src, first * sizeof(float));
    if (wcnt > first) memcpy(&rb->buf[0], src+first, (wcnt-first)*sizeof(float));
    rb->w = (w + wcnt) % rb->cap;

    xSemaphoreGive(rb->mtx);
    for (size_t i=0;i<wcnt;i++) xSemaphoreGive(rb->sem_items);
    return wcnt;
}

void ringf32_pop_block(ringf32_t *rb, float *dst, size_t n)
{
    for (size_t i=0;i<n;i++) {
        xSemaphoreTake(rb->sem_items, portMAX_DELAY);
        size_t r = rb->r;
        dst[i] = rb->buf[r];
        rb->r = (r+1) % rb->cap;
    }
}

// ★ 추가: 비블로킹 pop (있는 만큼만, 최대 max개)
size_t ringf32_pop_many_try(ringf32_t *rb, float *dst, size_t max)
{
    if (!dst || max == 0) return 0;

    // 1) 세마포어를 0대기(즉시반환)로 가능한 만큼 확보해서 아이템을 “예약”
    size_t n = 0;
    for (; n < max; ++n) {
        if (xSemaphoreTake(rb->sem_items, 0) != pdTRUE) break;
    }
    if (n == 0) return 0;

    // 2) 예약한 개수만큼 한 번에 복사 & r 갱신 (뮤텍스 보호)
    xSemaphoreTake(rb->mtx, portMAX_DELAY);
    size_t r = rb->r;
    size_t first = _min(n, rb->cap - r);
    memcpy(dst, &rb->buf[r], first * sizeof(float));
    if (n > first) memcpy(dst + first, &rb->buf[0], (n - first) * sizeof(float));
    rb->r = (r + n) % rb->cap;
    xSemaphoreGive(rb->mtx);

    return n;
}
