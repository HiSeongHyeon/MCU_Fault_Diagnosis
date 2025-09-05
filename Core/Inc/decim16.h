#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void Decim16_Init(void);

/* x: 48 kHz 영역의 float(g) 샘플 1개를 밀어넣음.
   출력이 하나 생성되면(3개 입력마다) *y_out에 16 kHz 샘플을 채우고 1 리턴. 아니면 0 리턴 */
int  Decim16_Pushf(float x, float *y_out);

#ifdef __cplusplus
}
#endif
