#include "experiment_capture.h"
#include <stdio.h>
static int32_t pcm[3*16000];
int main(void)
{
    int16_t sample;
    size_t count = 0;
    while (count < sizeof pcm / sizeof pcm[0] && fread(&sample, sizeof sample, 1, stdin) == 1)
        pcm[count++] = (int32_t)sample * 256;
    experiment_capture_analyze(pcm, count);
    return ferror(stdin) ? 1 : 0;
}
