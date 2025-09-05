
// bench.h
#pragma once
#include <stddef.h>
#include "ringf32.h"

void Bench_InitBuffersAndRB(void);
ringf32_t* bench_get_ring16k(void);

/* 링버퍼에서 최대 max개를 꺼내어 dst에 저장, 실제 꺼낸 개수 반환 */
size_t bench_pop_from_ring(float *dst, size_t max);

