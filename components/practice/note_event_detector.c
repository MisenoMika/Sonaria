#include "note_event_detector.h"  // 使用响度包络和重复按键判定接口。
#include <math.h>  // 使用平方根、对数及其他浮点数学函数。
void note_event_reset(note_event_detector_t *d) { *d = (note_event_detector_t){.last_midi = -1}; }  // 把起音历史清零，上一音设为无效，下一次有效音可作为新音。
static void attack(note_event_detector_t *d)  // 记下可能重新起音的采样时刻，等待音高支路确认。
{
    d->attack_sample = d->samples;  // 以累计样本号记录起音时刻，后面用差值计算起音过去了多久。
    d->attack_pending = true;  // 标记为待确认，仍需音高帧验证。
    d->dipping = false;  // 这次反弹已经被识别，结束等待反弹状态。
    d->dip_samples = 0;  // 低谷时长清零，准备下一次检测。
    d->peak = d->rms;  // 把当前响度设为新峰值的起点。
}
void note_event_sample(note_event_detector_t *d, float sample)  // 每到一个新样本累加一次能量，每满 64 点更新响度并寻找新起音。
{
    ++d->samples;  // 每收到一个新振幅才推进一次采样时钟。
    d->sum_sq += sample * sample;  // 将当前样本平方加入这一小块的能量。
    if (++d->block_samples < PRACTICE_ENVELOPE_SAMPLES)  // 累计点数少于 64 时仍在收集这组响度数据。
        return;  // 此时没有新的包络值可判断。
    d->rms = sqrtf(d->sum_sq / PRACTICE_ENVELOPE_SAMPLES);  // 64 点平方取平均再开方；16 kHz 下每 4 ms 得到一个响度值。
    d->sum_sq = 0;  // 这组的平方和用完，下一组重新累加。
    d->block_samples = 0;  // 小块计数也从零开始。
    if (d->attack_pending && d->samples - d->attack_sample > PRACTICE_ATTACK_EXPIRY_SAMPLES)  // 候选起音等了超过 500 ms 仍未采用，就让它过期。
        d->attack_pending = false;  // 清除超时的候选标记。
    if (d->rms < PITCH_RMS_THRESHOLD)  // 本小块的响度低于静音线时，进入安静时长统计。
    {
        if (d->quiet_samples < PRACTICE_SILENCE_SAMPLES)  // 尚未累计够所需静音时长时才继续加。
            d->quiet_samples += PRACTICE_ENVELOPE_SAMPLES;  // 一次增加一整个包络块的样本数。
    }
    else  // 本块响度已回到门限以上。
    {
        if (d->quiet_samples >= PRACTICE_SILENCE_SAMPLES)  // 先安静至少 32 ms，随后响度重新越过门限，记作一次候选起音。
        {
            attack(d);  // 符合由静到响的条件，记下候选起音。
            d->quiet_samples = 0;  // 起音以后重新统计下一段安静时间。
            return;  // 本块已经触发起音，无需再走低谷分支。
        }
        d->quiet_samples = 0;  // 出现声音时，中断此前不足 32 ms 的静音累计。
    }
    // Compare a local low valley to the pre-valley peak, not a fixed absolute gain. 用局部峰谷的相对比例，适应不同的演奏音量。
    if (d->dipping)  // 已确认进入低谷时，开始等响度回升。
    {
        if (d->rms < d->trough)  // 当前包络比已知谷底更低时更新谷底。
            d->trough = d->rms;  // 保存新的最低响度，供反弹倍率判断使用。
        if (d->rms >= PITCH_RMS_THRESHOLD &&  // 反弹时首先要重新超过最低响度门限。
            (d->rms >= .60f * d->reference || d->rms >= 2 * d->trough))  // 有余音时，回升到谷前参考的 60% 或达到谷底两倍，就满足反弹幅度条件。
        {
            attack(d);  // 回升也满足比例要求，登记一个候选起音。
            return;  // 本块起音已登记，不再继续更新旧峰值。
        }
    }
    else if (d->peak > PITCH_RMS_THRESHOLD && d->rms <= .5f * d->peak)  // 响度降到此前峰值一半以下，开始累计低谷时长。
    {
        if (!d->dip_samples)  // 第一次跌到半峰值以下时保存本次低谷的起点。
        {
            d->reference = d->peak;  // 记下谷前峰值，后面用它的 60% 判断是否反弹。
            d->trough = d->rms;  // 初次以当前响度作为谷底。
        }
        if (d->rms < d->trough)  // 在继续下跌时跟踪更低的读数。
            d->trough = d->rms;  // 把本次响度记为新的谷底。
        d->dip_samples += PRACTICE_ENVELOPE_SAMPLES;  // 每个满足条件的小块给低谷时长增加 64 点。
        if (d->dip_samples >= PRACTICE_DIP_SAMPLES)  // 低谷持续至少 8 ms 才进入等待反弹的状态。
            d->dipping = true;  // 谷持续够久，正式进入等待回升状态。
    }
    else  // 本块未持续满足低谷条件。
    {
        d->dip_samples = 0;  // 放弃这段不足时长的低谷。
    }
    if (!d->dipping)  // 尚未进入正式低谷时更新局部峰值。
        d->peak = fmaxf(d->rms, d->peak * .999f);  // 在当前响度与稍微衰减的旧峰值之间取较大者。
}
bool note_event_update(note_event_detector_t *d, const tuner_result_t *r,  // 在音高帧到齐时合并响度与音高，区分换音、同音重弹和持续按住。
                       practice_note_event_t *event)  // event 是成功确认按键后写回的结果。
{
    note_result_t raw;  // 暂存原始帧对应的音符，供稳定音名核对。
    if (r->tracking != TRACK_CONFIRMED || r->pitch.status != PITCH_VALID ||  // 跟踪须已确认，且当前原始帧也要足够可靠并与确认音同名。
        r->raw.status != PITCH_VALID || r->raw.confidence < PITCH_MAINTAIN_CONFIDENCE ||  // 原始帧自身必须有效，且达到维持音高所需的置信门限。
        !frequency_to_note(r->raw.frequency_hz, &raw) || raw.midi != r->note.midi)  // 还要确认原始频率所映射的音号等于跟踪器的稳定音号。
        return false;  // 任何一项不符，都不产生演奏事件。
    bool repeat = r->note.midi == d->last_midi;  // 与上次已发事件的音号相同时，按同音重弹规则检查。
    if (repeat && (!d->attack_pending || d->attack_sample <= d->last_event_sample ||  // 同音重弹要有上次事件之后的新起音；换成不同的音符可跳过这组时间检查。
                   d->samples - d->attack_sample < PRACTICE_ATTACK_WAIT_SAMPLES ||  // 起音刚出现不足 64 ms，先继续等音高稳定。
                   d->samples - d->attack_sample > PRACTICE_ATTACK_EXPIRY_SAMPLES ||  // 起音距当前已超过 500 ms，就不能再用来认定重弹。
                   d->samples - d->last_event_sample < PRACTICE_REPEAT_MIN_SAMPLES))  // 重弹离候选起音须为 64～500 ms，离上次已发事件至少 100 ms。
        return false;  // 时间条件或起音标记不符，跳过本次重复音。
    *event =  // 各项条件通过，开始向调用方填写演奏事件。
        (practice_note_event_t){.midi = r->note.midi,  // 保存已确认的 MIDI 音符编号。
                                .frequency = r->pitch.frequency_hz,  // 保存稳定频率，单位为 Hz。
                                .cents = r->note.cents,  // 保存相对标准音的音分偏差。
                                .sample = d->samples,  // 保存事件确认时的采样位置。
                                .articulation = repeat ? PRACTICE_REATTACK : PRACTICE_NEW_NOTE};  // 根据与上一音是否相同标记为重弹或新音。
    d->last_midi = event->midi;  // 记下新发事件的音号，用于判断下次是否重复。
    d->last_event_sample = d->samples;  // 保存发出时间，为下一次同音事件限速。
    d->attack_pending = false;  // 一次起音标记只消费一次，防止同一按键被连续多帧重复计数。
    return true;  // 返回真，跟谱模块可以拿这次事件与乐谱比较。
}
