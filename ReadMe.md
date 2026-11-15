# Vision Processor for MSCS-531

Computer architecture final project for MSCS-531. The C benchmark generates
synthetic 128x128 grayscale frames, applies tone mapping, measures differences
between frames, and writes raw and conditioned BMP images for inspection.

## Run the C benchmark

From the project directory, compile both C source files. `bmp_writer.c` provides
the BMP-writing function used by the benchmark, and `-lm` links the math library
used by `sqrtf`:

```sh
gcc `frame_process_bench.c` `bmp_writer.c` -o frame_process -lm
```

The program creates `screenshots/` if needed and writes `frame_raw_1.bmp` through
`frame_raw_5.bmp` and `frame_conditioned_1.bmp` through
`frame_conditioned_5.bmp` there. Open the BMP files with any image viewer to
compare each synthetic input frame with its tone-mapped version.

call the frame_processor with this command:
```sh
/gem5Folder/build/X86/gem5.opt ifpu\_system.py --cmd='frame_process'
```