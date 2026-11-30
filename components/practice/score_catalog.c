#include "practice_score.h"  // 使用乐谱、MIDI 音符和曲库查找接口。
#include <stdio.h>  // 使用标准文本输出或格式化函数。
#include <string.h>  // 使用 C 字符串和内存块操作。
const practice_score_t *practice_score_find(const char *id)  // 用曲目编号查板上的乐谱表，找到就返回该谱的地址。
{
    for (size_t i = 0; i < practice_score_count; ++i)  // 从曲库第一条开始依次比较。
        if (strcmp(practice_scores[i].id, id) == 0)  // 字符串完全相同表示找到指定曲目。
            return &practice_scores[i];  // 返回曲库里原有的乐谱对象。
    return NULL;  // 遍历完仍未匹配则返回空指针。
}
void practice_note_name(int midi, char *out, size_t size)  // 把 MIDI 编号格式化成 C4、A4 等可读音名；超出范围时写入两个短横线。
{
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};  // 十二个名字依次对应音号除以 12 的余数。
    if (midi < 0 || midi > 127)  // 检查音号能否作为合法的 MIDI 编号使用。
        snprintf(out, size, "--");  // 无效音号写成两个短横线，供显示占位。
    else  // 有效音符才继续计算音级和八度。
        snprintf(out, size, "%s%d", names[midi % 12], midi / 12 - 1);  // 余数决定十二个音名中的哪一个，整数商减一得到八度编号。
}
