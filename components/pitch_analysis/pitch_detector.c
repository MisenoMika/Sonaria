#include "pitch_detector.h"  // 使用单帧基频检测结果、窗口长度及采样率。
#include <math.h>  // 使用平方根、对数及其他浮点数学函数。

#define YIN_WINDOW 512  // 每种延迟都比较同样长的两段，各取 512 对样本。
#define YIN_THRESHOLD 0.15f  // 归一化差分低于 0.15 才把这个低谷作为周期候选。
#define MIN_LAG 8  // 周期至少为 8 点，按 16 kHz 换算，对应 2000 Hz 的高音边界。
#define YIN_START (PITCH_FRAME_SIZE-YIN_WINDOW-PITCH_MAX_LAG)  // 比较从第 311 点开始，给最大的 201 点位移留出空间。
_Static_assert(YIN_START>=0, "YIN window must fit in one frame");  // 编译时检查：最长位移所需的数据必须在同一帧内。

pitch_result_t pitch_detect(pitch_detector_t *detector, const float samples[PITCH_FRAME_SIZE])  // 输入 1024 个波形样本，用 YIN 差分寻找重复周期，返回本帧的基频、响度与置信指标。
{
    pitch_result_t result = {.status = PITCH_UNCERTAIN};  // 先把结果设为不确定；只有通过检查才改为有效或静音。
    float mean = 0.0f;  // 用浮点数累计整帧的振幅。
    for (int i = 0; i < PITCH_FRAME_SIZE; ++i) mean += samples[i];  // 将 1024 个采样振幅相加。
    mean /= PITCH_FRAME_SIZE;  // 除以点数得到平均值，用于去掉直流偏置。
    float energy = 0.0f;  // 累加每个中心化样本的平方。
    for (int i = 0; i < PITCH_FRAME_SIZE; ++i) {  // 遍历整帧，逐点计算偏离平均值的幅度。
        float centered = samples[i] - mean;  // 当前样本减去整帧均值，得到交流分量。
        energy += centered * centered;  // 平方后正负振幅都贡献能量。
    }
    result.rms = sqrtf(energy / PITCH_FRAME_SIZE);  // 平方和除以点数再开方，得到去直流后的 RMS。
    if (!isfinite(result.rms)) return result;  // 若得到无穷大或非数，直接返回不确定。
    if (result.rms < PITCH_RMS_THRESHOLD) {  // 小于响度门限时无需继续找周期。
        result.status = PITCH_SILENCE;  // 把这帧明确标记为静音。
        return result;  // 直接把静音结果交给跟踪器。
    }

    // A fixed window keeps the cost and comparison length identical for every lag. 固定比较长度，使各个延迟的差分可以互相比较。
    // Align the comparison to the newest samples rather than leaving 19.4 ms unused. 窗口靠近新收到的样本，以便及时反映换音。
    // Subtraction also cancels DC, so no separate centered buffer is needed. 两点相减时相同的直流偏置会抵消，无需另存一帧。
    detector->difference[0] = 0.0f;  // 零延迟与自身完全相同，原始差分为零。
    detector->normalized[0] = 1.0f;  // 零延迟的归一化值按算法约定设为 1。
    float running_sum = 0.0f;  // 累计从延迟 1 到当前位置的平方差和。
    for (int next = 1; next <= PITCH_MAX_LAG; ++next) {  // 按延迟从小到大逐个尝试。
        int lag = next;  // 先计算 next 点延迟的差分，下面再检查它左边的谷底。
        float sum = 0.0f;  // 清零本次延迟的差分累加值。
        for (int i = YIN_START; i < YIN_START + YIN_WINDOW; ++i) {  // 固定比较 512 对相隔 lag 个采样点的数据。
            float delta = samples[i] - samples[i + lag];  // 用原波形减去向后错开 lag 点的波形。
            sum += delta * delta;  // 差值平方后累加，两段越相似，和越小。
        }
        detector->difference[lag] = sum;  // 保留原始差分，后面用其做三点插值。
        running_sum += sum;  // 把本次差分加入历次延迟的总和。
        detector->normalized[lag] = running_sum > 0.0f ? sum * lag / running_sum : 1.0f;  // 本次差分除以此前（含本次）差分的均值，衡量这个延迟有多像周期。

        // Once the right neighbor exists, evaluate the first convincing trough. 有左右两个邻居才能判断中间是不是低谷。
        // Later lags cannot alter this decision. 找到首个合格低谷后便可给出结果。
        if (next < 3) continue;  // 先攒够相邻差分值再比较。
        lag = next - 1;  // 评估刚算出的延迟左边那个位置，它现在有了右邻居。
        const float *cmnd = detector->normalized;  // 用归一化差分曲线选低谷。
        if (cmnd[lag] >= YIN_THRESHOLD || cmnd[lag] > cmnd[lag - 1] || cmnd[lag] > cmnd[lag + 1]) continue;  // 高于任一邻居或未低于门限都跳过，继续试更长的周期。
        if (lag < MIN_LAG) return result;  // 过短周期超出本项目高音端，返回不确定。

        // Interpolate the raw difference trough to avoid the high-frequency 选中低谷后改用原始差分曲线来细化位置。
        // bias introduced by the lag-dependent normalization factor. 这样可减小归一化因子对高频端插值的影响。
        const float *diff = detector->difference;  // 取出刚才保留的原始差分。
        float denominator = diff[lag - 1] - 2.0f * diff[lag] + diff[lag + 1];  // 由左、中、右三个差分值得到抛物线的曲率项。
        float offset = denominator > 0.0f ? 0.5f * (diff[lag - 1] - diff[lag + 1]) / denominator : 0.0f;  // 估计谷底偏离整数 lag 多少点；曲率不合适时取零偏移。
        offset = fmaxf(-0.5f, fminf(0.5f, offset));  // 把修正限制在左右各半个采样点内。
        float frequency = PITCH_SAMPLE_RATE / (lag + offset);  // 频率等于采样率除以每周期的点数；约 36.36 点对应 440 Hz。
        // Allow only a small interpolation error at the exact range endpoints. 上下边界给插值留下很小的容差。
        if (frequency < PITCH_MIN_HZ * 0.997f || frequency > PITCH_MAX_HZ * 1.003f) return result;  // 超出 80～2000 Hz 边界容差的结果放弃。
        result.frequency_hz = fmaxf(PITCH_MIN_HZ, fminf(PITCH_MAX_HZ, frequency));  // 容差内的越界值夹回标称范围。
        result.confidence = 1.0f - cmnd[lag];  // 归一化谷底越低，1 减谷值就越接近 1。
        result.status = PITCH_VALID;  // 频率通过所有检查，标记为有效。
        return result;  // 把第一个可靠周期的测量结果交回上层。
    }
    return result;  // 试完所有延迟仍无合格谷底，保留不确定状态。
}
