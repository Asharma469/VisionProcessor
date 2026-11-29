#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <errno.h>
#include <pthread.h>
#include <string.h>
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

typedef struct {
    int start;
    int end;
    const uint8_t *src;
    uint8_t *dst;
} ToneMapTask;

typedef struct {
    int start;
    int end;
    const uint8_t *prev;
    const uint8_t *curr;
    long accum_diff;
} DifferenceTask;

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
static void *tone_mapping_worker(void *argument) {
    ToneMapTask *task = (ToneMapTask *)argument;
    for (int i = task->start; i < task->end; i++) {
        float val = task->src[i] / 255.0f;
        // Non-linear sqrt curve balancing dark/bright pixel distribution
        float mapped = sqrtf(val) * TONE_GAIN;
        if (mapped > 1.0f) mapped = 1.0f;
        task->dst[i] = (uint8_t)(mapped * 255.0f);
    }
    return NULL;
}

void apply_tone_mapping(const uint8_t *src, uint8_t *dst,
                        int size, int thread_count) {
    ToneMapTask tasks[4];
    pthread_t threads[4];

    for (int worker = 0; worker < thread_count; worker++) {
        tasks[worker].start = worker * size / thread_count;
        tasks[worker].end = (worker + 1) * size / thread_count;
        tasks[worker].src = src;
        tasks[worker].dst = dst;
    }

    if (thread_count == 1) {
        tone_mapping_worker(&tasks[0]);
        return;
    }

    for (int worker = 0; worker < thread_count; worker++) {
        if (pthread_create(&threads[worker], NULL,
                           tone_mapping_worker, &tasks[worker]) != 0) {
            perror("pthread_create");
            exit(EXIT_FAILURE);
        }
    }
    for (int worker = 0; worker < thread_count; worker++) {
        pthread_join(threads[worker], NULL);
    }
}

// 2. Selective Egress Evaluation: Structural Frame Difference Checking
static void *difference_worker(void *argument) {
    DifferenceTask *task = (DifferenceTask *)argument;
    task->accum_diff = 0;
    for (int i = task->start; i < task->end; i++) {
        task->accum_diff += abs((int)task->curr[i] - (int)task->prev[i]);
    }
    return NULL;
}

int evaluate_frame_difference(const uint8_t *prev, const uint8_t *curr,
                              int size, int thread_count) {
    DifferenceTask tasks[4];
    pthread_t threads[4];
    long total_diff = 0;

    for (int worker = 0; worker < thread_count; worker++) {
        tasks[worker].start = worker * size / thread_count;
        tasks[worker].end = (worker + 1) * size / thread_count;
        tasks[worker].prev = prev;
        tasks[worker].curr = curr;
    }

    if (thread_count == 1) {
        difference_worker(&tasks[0]);
        return (int)(tasks[0].accum_diff / size);
    }

    for (int worker = 0; worker < thread_count; worker++) {
        if (pthread_create(&threads[worker], NULL,
                           difference_worker, &tasks[worker]) != 0) {
            perror("pthread_create");
            exit(EXIT_FAILURE);
        }
    }
    for (int worker = 0; worker < thread_count; worker++) {
        pthread_join(threads[worker], NULL);
        total_diff += tasks[worker].accum_diff;
    }
    return (int)(total_diff / size);
}

static int parse_thread_count(const char *text) {
    char *end;
    long value;
    errno = 0;
    value = strtol(text, &end, 10);
    if (errno != 0 || *text == '\0' || *end != '\0' ||
        (value != 1 && value != 2 && value != 4)) {
        return -1;
    }
    return (int)value;
}

int main(int argc, char **argv) {
    int thread_count = 1;
    if (argc > 1) {
        if (strcmp(argv[1], "--threads") == 0 && argc == 3) {
            thread_count = parse_thread_count(argv[2]);
        } else {
            thread_count = -1;
        }
    }
    if (thread_count < 0) {
        fprintf(stderr,
                "Usage: %s [--threads 1|2|4]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    printf("=====================================================\n");
    printf("   IFPU Frame Processing Benchmark Initialized      \n");
    printf("=====================================================\n");
    printf("Resolution: %dx%d (%d Bytes per frame)\n", FRAME_WIDTH, FRAME_HEIGHT, FRAME_SIZE);
    printf("Worker threads: %d\n", thread_count);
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
        apply_tone_mapping(raw_frame.pixels, conditioned_frame.pixels,
                           FRAME_SIZE, thread_count);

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
            int diff = evaluate_frame_difference(prev_frame.pixels,
                                                 conditioned_frame.pixels,
                                                 FRAME_SIZE, thread_count);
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