#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <omp.h>
#include "bmp_writer.h"

#define FRAME_WIDTH   128
#define FRAME_HEIGHT  128
#define FRAME_SIZE    (FRAME_WIDTH * FRAME_HEIGHT) // 16,384 bytes (fits within 256 KiB Scratchpad)
#define NUM_FRAMES    5
#define DEFAULT_FRAMES 5
#define DEFAULT_REPEATS 2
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
void apply_tone_mapping(const uint8_t *src, uint8_t *dst,
                        int size, int thread_count, int repeats) {
    omp_set_num_threads(thread_count);
    for (int repeat = 0; repeat < repeats; repeat++) {
        #pragma omp parallel for schedule(static)
        for (int i = 0; i < size; i++) {
            float val = src[i] / 255.0f;
            float mapped = sqrtf(val) * TONE_GAIN;
            if (mapped > 1.0f) mapped = 1.0f;
            dst[i] = (uint8_t)(mapped * 255.0f);
        }
    }
}

// 2. Selective Egress Evaluation: Structural Frame Difference Checking
int evaluate_frame_difference(const uint8_t *prev, const uint8_t *curr,
                              int size, int thread_count, int repeats) {
    omp_set_num_threads(thread_count);
    long total_diff = 0;
    #pragma omp parallel for schedule(static) reduction(+:total_diff)
    for (int i = 0; i < size; i++) {
        for (int repeat = 0; repeat < repeats; repeat++) {
            total_diff += abs((int)curr[i] - (int)prev[i]);
        }
    }
    return (int)(total_diff / (size * repeats));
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
    int frame_count = DEFAULT_FRAMES;
    int repeats = DEFAULT_REPEATS;
    const char *profile = "mixed";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
            thread_count = parse_thread_count(argv[++i]);
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            char *end;
            long value = strtol(argv[++i], &end, 10);
            if (errno != 0 || *argv[i] == '\0' || *end != '\0' ||
                value < 1 || value > 100000) {
                fprintf(stderr, "Invalid --frames value\n");
                return EXIT_FAILURE;
            }
            frame_count = (int)value;
        } else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
            profile = argv[++i];
            if (strcmp(profile, "egress") != 0 &&
                strcmp(profile, "static") != 0 &&
                strcmp(profile, "mixed") != 0) {
                fprintf(stderr,
                        "Invalid profile: %s (use egress, static, or mixed)\n",
                        profile);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--repeats") == 0 && i + 1 < argc) {
            char *end;
            errno = 0;
            long value = strtol(argv[++i], &end, 10);
            if (errno != 0 || *argv[i] == '\0' || *end != '\0' ||
                value < 1 || value > 100000) {
                fprintf(stderr, "Invalid --repeats value\n");
                return EXIT_FAILURE;
            }
            repeats = (int)value;
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [--threads 1|2|4] [--frames N] "
                   "[--repeats N] [--profile egress|static|mixed]\n", argv[0]);
            return EXIT_SUCCESS;
        } else {
            thread_count = -1;
        }
    }
    if (thread_count < 0) {
        fprintf(stderr,
                "Usage: %s [--threads 1|2|4] [--frames N] "
                "[--repeats N] [--profile egress|static|mixed]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    printf("=====================================================\n");
    printf("   IFPU Frame Processing Benchmark Initialized      \n");
    printf("=====================================================\n");
    printf("Resolution: %dx%d (%d Bytes per frame)\n", FRAME_WIDTH, FRAME_HEIGHT, FRAME_SIZE);
    printf("Worker threads: %d | Repeats: %d | Profile: %s\n",
           thread_count, repeats, profile);
    printf("Evaluating %d sequential video frames...\n\n", frame_count);

    static FrameBuffer raw_frame;
    static FrameBuffer conditioned_frame;
    static FrameBuffer prev_frame;

    int saved_count = 0;
    int discarded_count = 0;

    for (int f = 0; f < frame_count; f++) {
        // Step A: Synthetic Frame Ingest (simulating sensor array intake)
        if (strcmp(profile, "static") == 0) {
            memset(raw_frame.pixels, 128, FRAME_SIZE);
        } else if (strcmp(profile, "mixed") == 0) {
            if (f == 0 || f % 5 == 0) {
                for (int i = 0; i < FRAME_SIZE; i++) {
                    raw_frame.pixels[i] = (uint8_t)((i + f * 42) % 256);
                }
            } else {
                memset(raw_frame.pixels, 128, FRAME_SIZE);
            }
        } else {
            for (int i = 0; i < FRAME_SIZE; i++) {
                raw_frame.pixels[i] = (uint8_t)((i + f * 42) % 256);
            }
        }

        // Step B: In-Line Tone Mapping Conditioning
        apply_tone_mapping(raw_frame.pixels, conditioned_frame.pixels,
                           FRAME_SIZE, thread_count, repeats);

        // Keep screenshot I/O out of the multi-frame benchmark hot path.
        if (f == 0) {
            if (write_frame_screenshots(&raw_frame, &conditioned_frame, f + 1) != 0) {
                perror("writing frame screenshots");
                return EXIT_FAILURE;
            }
        }

        // Step C: Frame Evaluation & Egress Logic
        if (f == 0) {
            if (strcmp(profile, "static") == 0) {
                discarded_count++;
            } else {
                saved_count++;
            }
        } else {
            int diff = evaluate_frame_difference(prev_frame.pixels,
                                                 conditioned_frame.pixels,
                                                 FRAME_SIZE, thread_count, repeats);
            if (diff > DIFF_THRESHOLD) {
                saved_count++;
            } else {
                discarded_count++;
            }
        }

        // Update previous frame state buffer
        memcpy(prev_frame.pixels, conditioned_frame.pixels, FRAME_SIZE);
    }

    printf("\n=====================================================\n");
    printf("   IFPU Benchmark Processing Complete                \n");
    printf("   Total Frames: %d | Saved: %d | Discarded: %d     \n",
           frame_count, saved_count, discarded_count);
    printf("=====================================================\n");

    return 0;
}