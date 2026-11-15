#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <errno.h>
#include "bmp_writer.h"

#define FRAME_WIDTH   128
#define FRAME_HEIGHT  128
#define FRAME_SIZE    (FRAME_WIDTH * FRAME_HEIGHT) // 16,384 bytes (fits within 256 KiB Scratchpad)
#define NUM_FRAMES    5
#define TONE_GAIN     1.2f
#define DIFF_THRESHOLD 15

typedef struct {
    uint8_t pixels[FRAME_SIZE];
} FrameBuffer;

int write_frame_screenshots(const FrameBuffer *raw_frame,
                            const FrameBuffer *conditioned_frame,
                            int frame_number) {
    if (raw_frame == NULL || conditioned_frame == NULL || frame_number < 1) {
        errno = EINVAL;
        return -1;
    }

    char raw_filename[64];
    char conditioned_filename[64];
    int raw_name_length = snprintf(raw_filename, sizeof(raw_filename),
                                   "screenshots/frame_raw_%d.bmp", frame_number);
    int conditioned_name_length = snprintf(conditioned_filename, sizeof(conditioned_filename),
                                           "screenshots/frame_conditioned_%d.bmp", frame_number);
    if (raw_name_length < 0 || (size_t)raw_name_length >= sizeof(raw_filename) ||
        conditioned_name_length < 0 ||
        (size_t)conditioned_name_length >= sizeof(conditioned_filename)) {
        errno = ENAMETOOLONG;
        return -1;
    }

    if (write_bmp(raw_filename, raw_frame->pixels, FRAME_WIDTH, FRAME_HEIGHT) != 0) {
        return -1;
    }
    if (write_bmp(conditioned_filename, conditioned_frame->pixels,
                  FRAME_WIDTH, FRAME_HEIGHT) != 0) {
        return -1;
    }

    printf("Wrote %s and %s for visual comparison.\n",
           raw_filename, conditioned_filename);
    return 0;
}

// 1. In-Line Image Conditioning: Lightweight Tone Mapping (Hansen et al., 2019)
void apply_tone_mapping(const uint8_t *src, uint8_t *dst, int size) {
    for (int i = 0; i < size; i++) {
        float val = src[i] / 255.0f;
        // Non-linear sqrt curve balancing dark/bright pixel distribution
        float mapped = sqrtf(val) * TONE_GAIN;
        if (mapped > 1.0f) mapped = 1.0f;
        dst[i] = (uint8_t)(mapped * 255.0f);
    }
}

// 2. Selective Egress Evaluation: Structural Frame Difference Checking
int evaluate_frame_difference(const uint8_t *prev, const uint8_t *curr, int size) {
    long accum_diff = 0;
    for (int i = 0; i < size; i++) {
        accum_diff += abs((int)curr[i] - (int)prev[i]);
    }
    return (int)(accum_diff / size);
}

int main() {
    printf("=====================================================\n");
    printf("   IFPU Frame Processing Benchmark Initialized      \n");
    printf("=====================================================\n");
    printf("Resolution: %dx%d (%d Bytes per frame)\n", FRAME_WIDTH, FRAME_HEIGHT, FRAME_SIZE);
    printf("Evaluating %d sequential video frames...\n\n", NUM_FRAMES);

    static FrameBuffer raw_frame;
    static FrameBuffer conditioned_frame;
    static FrameBuffer prev_frame;

    int saved_count = 0;
    int discarded_count = 0;

    for (int f = 0; f < NUM_FRAMES; f++) {
        // Step A: Synthetic Frame Ingest (simulating sensor array intake)
        for (int i = 0; i < FRAME_SIZE; i++) {
            raw_frame.pixels[i] = (uint8_t)((i + f * 42) % 256);
        }

        // Step B: In-Line Tone Mapping Conditioning
        apply_tone_mapping(raw_frame.pixels, conditioned_frame.pixels, FRAME_SIZE);

        // Extra Step B.5: Save the raw and conditioned frames for visual inspection
        if (write_frame_screenshots(&raw_frame, &conditioned_frame, f + 1) != 0) {
            perror("writing frame screenshots");
            return EXIT_FAILURE;
        }

        // Step C: Frame Evaluation & Egress Logic
        if (f == 0) {
            printf("Frame %d: Initial Keyframe -> STORED in Frame Buffer.\n", f + 1);
            saved_count++;
        } else {
            int diff = evaluate_frame_difference(prev_frame.pixels, conditioned_frame.pixels, FRAME_SIZE);
            if (diff > DIFF_THRESHOLD) {
                printf("Frame %d: Mean Delta = %d (> Threshold %d) -> SAVED (Screenshot/Egress).\n",
                       f + 1, diff, DIFF_THRESHOLD);
                saved_count++;
            } else {
                printf("Frame %d: Mean Delta = %d (<= Threshold %d) -> DISCARDED.\n",
                       f + 1, diff, DIFF_THRESHOLD);
                discarded_count++;
            }
        }

        // Update previous frame state buffer
        for (int i = 0; i < FRAME_SIZE; i++) {
            prev_frame.pixels[i] = conditioned_frame.pixels[i];
        }
    }

    printf("\n=====================================================\n");
    printf("   IFPU Benchmark Processing Complete                \n");
    printf("   Total Frames: %d | Saved: %d | Discarded: %d     \n",
           NUM_FRAMES, saved_count, discarded_count);
    printf("=====================================================\n");

    return 0;
}