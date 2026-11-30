#include "audio_capture.h"
#include "experiment_capture.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include <stdio.h>

#define CAPTURE_SAMPLES (3 * SAMPLE_RATE_HZ)
static int32_t pcm[CAPTURE_SAMPLES];
static int32_t words[BLOCK_FRAMES][2];

void app_main(void)
{
    esp_log_level_set("*", ESP_LOG_ERROR);
    if (!uart_is_driver_installed(UART_NUM_0))
        ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 512, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_set_baudrate(UART_NUM_0, 460800));
    i2s_chan_handle_t rx = init_microphone();
    unsigned warmup = WARMUP_FRAMES;
    while (warmup)
    {
        size_t bytes = 0;
        ESP_ERROR_CHECK(i2s_channel_read(rx, words, sizeof words, &bytes, 1000));
        unsigned frames = bytes / sizeof words[0];
        warmup -= frames < warmup ? frames : warmup;
    }
    puts("CAPTURE READY");
    for (;;)
    {
        // Drain I2S while awaiting a trigger.
        uint8_t command;
        int got = uart_read_bytes(UART_NUM_0, &command, 1, 0);
        size_t bytes = 0;
        ESP_ERROR_CHECK(i2s_channel_read(rx, words, sizeof words, &bytes, 1000));
        if (got != 1 || command != 'c')
            continue;
        puts("CAPTURE BEGIN");
        fflush(stdout);
        size_t filled = 0;
        while (filled < CAPTURE_SAMPLES)
        {
            ESP_ERROR_CHECK(i2s_channel_read(rx, words, sizeof words, &bytes, 1000));
            for (size_t i = 0; i < bytes / sizeof words[0] && filled < CAPTURE_SAMPLES; ++i)
                pcm[filled++] = pcm24(words[i][0]);
        }
        puts("CAPTURE DATA");
        experiment_capture_analyze(pcm, filled);
        puts("CAPTURE END");
        fflush(stdout);
    }
}
