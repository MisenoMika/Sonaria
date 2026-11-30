#ifndef SONARIA_NOTE_MAPPER_H
#define SONARIA_NOTE_MAPPER_H
#include <stdbool.h>  // 提供布尔类型和真假值。

typedef struct {
    int midi;  // 最近标准音的整数编号。
    const char *name;  // 音级名，如 A 或 C#。
    int octave;  // 八度编号，与音级名组合为 A4 等。
    float reference_hz;  // 最近标准音的参考频率，单位 Hz。
    float cents;  // 相对参考音的偏差，每个半音为 100 音分。
} note_result_t;

bool frequency_to_note(float frequency_hz, note_result_t *note);  // 用十二平均律将 Hz 换成最近的标准音符，同时保留相对标准音的音分偏差。
#endif
