#include "decim16.h"

/* 48k -> 16k (M=3)용 아주 가벼운 LPF (Hamming 5-tap, 데모용)
   실제 적용 시엔 원하는 stopband를 만족하는 계수로 교체 권장 */
#define NTAPS 5
static const float h[NTAPS] = {0.066f, 0.134f, 0.200f, 0.134f, 0.066f};
static float z[NTAPS];
static int phase;

void Decim16_Init(void)
{
    for (int i=0;i<NTAPS;i++) z[i]=0.0f;
    phase = 0;
}

int Decim16_Pushf(float x, float *y_out)
{
    // shift
    for (int k=NTAPS-1; k>0; --k) z[k] = z[k-1];
    z[0] = x;

    // 3배 decimation
    if (++phase == 3) {
        phase = 0;
        float y = 0.0f;
        for (int k=0;k<NTAPS;k++) y += h[k]*z[k];
        *y_out = y;
        return 1;
    }
    return 0;
}
