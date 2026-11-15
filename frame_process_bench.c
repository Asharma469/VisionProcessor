#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

#define FRAME_WIDTH   128
#define FRAME_HEIGHT  128
#define FRAME_SIZE    (FRAME_WIDTH * FRAME_HEIGHT) // 16,384 bytes (fits within 256 KiB Scratchpad)
#define NUM_FRAMES    5
#define TONE_GAIN     1.2f
#define DIFF_THRESHOLD 15

typedef struct {
    uint8_t pixels[FRAME_SIZE];
} FrameBuffer;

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


int main() {
    printf("=====================================================\n");
    printf("   IFPU Frame Processing Benchmark Initialized      \n");
    printf("=====================================================\n");
    printf("Resolution: %dx%d (%d Bytes per frame)\n", FRAME_WIDTH, FRAME_HEIGHT, FRAME_SIZE);
    printf("Evaluating %d sequential video frames...\n\n", NUM_FRAMES);

    static FrameBuffer raw_frame;
    static FrameBuffer conditioned_frame;

    for (int f = 0; f < NUM_FRAMES; f++) {
        // Step A: Synthetic Frame Ingest (simulating sensor array intake)
        for (int i = 0; i < FRAME_SIZE; i++) {
            raw_frame.pixels[i] = (uint8_t)((i + f * 42) % 256);
        }

        // Step B: In-Line Tone Mapping Conditioning
        apply_tone_mapping(raw_frame.pixels, conditioned_frame.pixels, FRAME_SIZE);

        // Step C: Save the frame for test
        printf("Frame %d processed.\n", 
                    f + 1);
    }

    printf("\n=====================================================\n");
    printf("   IFPU Benchmark Processing Complete                \n");
    printf("   Total Frames processed: %d |     \n", 
           NUM_FRAMES);
    printf("=====================================================\n");

    return 0;
}