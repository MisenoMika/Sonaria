#include "experiment_capture.h"
#include "practice_engine.h"
#include <math.h>
#include <stdio.h>
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

void experiment_capture_analyze(const int32_t *pcm, size_t count)
{
    static practice_engine_t engine;
    static float frame[PITCH_FRAME_SIZE];
    static pitch_detector_t detector;
    practice_session_select(&engine.session, practice_score_find("twinkle"));
    practice_session_start(&engine.session, true);
    practice_engine_reset_audio(&engine);
    float best_rms = 0;
    size_t best_start = 0;
    pitch_result_t best = {0};
    static pitch_detector_t best_detector;
    for (size_t i = 0; i < count; ++i)
    {
#ifdef ESP_PLATFORM
        // UART printing is intentionally after capture. Let idle and the
        // watchdog run during the long export.
        if (i % 128 == 0)
            vTaskDelay(1);
#endif
        float x = pcm[i] / 8388608.0f;
        printf("PCM,%zu,%ld,%.9g\n", i, (long)pcm[i], x);
        frame[i % PITCH_FRAME_SIZE] = x;
        if ((i + 1) % PITCH_FRAME_SIZE == 0)
        {
            // Mark entries never reached by the detector's early exit.
            for (size_t lag = 0; lag <= PITCH_MAX_LAG; ++lag)
                detector.difference[lag] = detector.normalized[lag] = NAN;
            pitch_result_t p = pitch_detect(&detector, frame);
            if (p.status == PITCH_VALID && p.confidence >= .90f && p.rms > best_rms)
            {
                best = p;
                best_rms = p.rms;
                best_start = i+1-PITCH_FRAME_SIZE;
                best_detector = detector;
            }
        }
        bool event;
        practice_result_t result;
        bool processed = practice_engine_sample(&engine, x, &event, &result);
        if ((i+1) % PRACTICE_ENVELOPE_SAMPLES == 0)
            printf("ENV,%zu,%.9g,%llu,%d\n", i+1, engine.events.rms,
                   (unsigned long long)engine.events.attack_sample, engine.events.attack_pending);
        if (processed)
            printf("FRAME,%zu,%.9g,%.9g,%d,%d,%.9g\n", i+1, engine.pitch.raw.frequency_hz,
                   engine.pitch.pitch.frequency_hz, engine.pitch.tracking,
                   engine.pitch.pitch.status == PITCH_VALID ? engine.pitch.note.midi : -1,
                   engine.pitch.raw.rms);
        if (event)
            printf("EVENT,%zu,%d,%d\n", i+1, result.actual.midi, result.feedback);
    }
    if (best_rms > 0)
    {
        printf("YIN_FRAME,%zu,%.9g,%.9g,%.9g\n", best_start,
               best.frequency_hz, PITCH_SAMPLE_RATE / best.frequency_hz, best.confidence);
        for (size_t lag = 0; lag <= PITCH_MAX_LAG && isfinite(best_detector.normalized[lag]); ++lag)
            printf("YIN,%zu,%.9g,%.9g\n", lag, best_detector.difference[lag], best_detector.normalized[lag]);
    }
}
