#include "note_mapper.h"  // 使用频率、音名与音分的换算接口。
#include <math.h>  // 使用平方根、对数及其他浮点数学函数。

bool frequency_to_note(float frequency_hz, note_result_t *note)  // 用十二平均律将 Hz 换成最近的标准音符，同时保留相对标准音的音分偏差。
{
    if (!note || !isfinite(frequency_hz) || frequency_hz <= 0.0f) return false;  // 输出地址必须有效，输入频率必须有限且大于零。
    float midi = 69.0f + 12.0f * log2f(frequency_hz / 440.0f);  // 以 A4＝440 Hz、MIDI 69 为基准；频率翻倍时编号增加 12。
    if (!isfinite(midi) || midi < -0.5f || midi >= 127.5f) return false;  // 在取整前先检查结果能否落在合法的 MIDI 编号范围。
    int n = (int)floorf(midi + 0.5f);  // 四舍五入取得距离实测频率最近的整数音号。
    static const char *const names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};  // 下标 0～11 对应一个八度内的十二个音名。
    float reference = 440.0f * exp2f((n - 69) / 12.0f);  // 把整数音号反算成该音的标准频率。
    *note = (note_result_t){.midi = n, .name = names[n % 12], .octave = n / 12 - 1,  // 除以 12 的余数选音名，整除后减一得到八度编号。
                            .reference_hz = reference, .cents = 1200.0f * log2f(frequency_hz / reference)};  // 音分为 1200 乘以频率比的二进制对数；正值表示偏高。
    return true;  // 音名、参考频率和偏差已写入输出结构。
}
