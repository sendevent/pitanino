// MIDI event plumbing between the USB host task and the audio task.
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef struct {
    uint8_t status;   // full status byte (type | channel)
    uint8_t data1;
    uint8_t data2;
} midi_msg_t;

// Queue of midi_msg_t consumed by the synth (created in main.c)
extern QueueHandle_t g_midi_queue;

// Inject a message (from USB or from local controls such as the BOOT button)
static inline void midi_post(uint8_t status, uint8_t d1, uint8_t d2)
{
    midi_msg_t m = {status, d1, d2};
    xQueueSend(g_midi_queue, &m, 0);
}
