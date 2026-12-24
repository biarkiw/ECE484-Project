# ECE484-Project
Project files for the ECE 484 project, along with the hardware design files for the RPi Pico DSP Hat

## Pico2 Audio

`Pico_dev/Pico2_Audio` targets the RP2350 Arm cores and uses single-precision
FFTs, magnitudes, and overlap-normalization estimates for spectral effects;
other processing remains fixed-point. The normalization estimate is corrected
to match integer division exactly. Mutation, denoising, robotization, and
whisperization use packed real FFTs (128-point complex transforms).
Floating-point printf formatting is disabled.

Build from the repository root:

```sh
cmake -S Pico_dev/Pico2_Audio -B Pico_dev/Pico2_Audio/build-main -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Pico_dev/Pico2_Audio/build-main
```

The commands use Ninja, matching the VS Code configuration. Existing RISC-V or
non-Ninja build directories cannot be reused for this build; use the directory
above or another newly configured directory.

The floating-point path is not bit-exact. Its host comparison currently fails
the 20 dB fixed-versus-float difference-SNR threshold for robotization at hop
235 and window 127; neither audio quality nor target performance has been
validated on hardware.

The audio input is selected at build time with `AUDIO_INPUT_SOURCE`: `0` is
the PCM1860 ADC, `1` is the sine wave (the default), and `2` is the WAV
playlist. Set the value with CMake, for example:

```sh
cmake -S Pico_dev/Pico2_Audio -B Pico_dev/Pico2_Audio/build-main -G Ninja \
  -DAUDIO_INPUT_SOURCE=2 \
  -DAUDIO_FILES_DIR=/home/biarki/Documents/UVic/ECE484/audio-32000
cmake --build Pico_dev/Pico2_Audio/build-main
```

The build embeds `drum1.wav`, `guitar1.wav`, and `Toms_diner.wav` unchanged
in the firmware, in that playback order, even when another input is selected.
The directory can be changed with `AUDIO_FILES_DIR`; all three files must be
16-bit PCM WAVs at 32 kHz, with one or two channels. Mono is duplicated to
both output channels. The playlist repeats after its last file. Updating the
files requires rebuilding and reflashing the firmware. The ADC and DAC clocks
are synchronized to approximately 31,991.1 Hz (nominally 32 kHz). Existing
build directories retain their cached `AUDIO_FILES_DIR` and must be
reconfigured to point to the 32 kHz copies.

To create those copies without overwriting the originals:

```sh
mkdir -p /home/biarki/Documents/UVic/ECE484/audio-32000
for file in drum1.wav guitar1.wav Toms_diner.wav; do
  ffmpeg -n -i "/home/biarki/Documents/UVic/ECE484/audio/$file" \
    -c:a pcm_s16le -ar 32000 "/home/biarki/Documents/UVic/ECE484/audio-32000/$file"
done
```

Effect implementations and control ranges are unchanged. Sample-based delays
and FFT windows therefore span more time at the lower sample rate.

Core 0 processes both audio channels. Core 1 handles the UI and prepares
64-frame stereo input blocks in an eight-block queue. A core-1 timer services
input while LCD writes or diagnostic output are in progress. PCM1860 input is
captured by PIO and DMA; if the input ring falls behind, old frames are
discarded to restore headroom. Sine and WAV generation pause when the queue
is full.

The once-per-second `AUDIO_DIAG` line includes cumulative `input_waits` (times
core 0 had to wait for an input block) and `capture_dropped_frames` (PCM1860
frames discarded from the input ring). Input waits can be normal pacing for a
live source and are included in buffer timing. `input_service_max_us` is the
longest observed input-timer callback, which runs every 500 microseconds.
Output `underruns` are counted separately. The input queue absorbs short
scheduling delays; it cannot compensate for sustained processing overload.

To run the host-side regression tests:

```sh
cd Pico_dev/Pico2_Audio
c++ -std=c++17 -pthread tests/audio_input_buffer_test.cpp -o /tmp/audio_input_buffer_test
/tmp/audio_input_buffer_test
c++ -std=c++17 tests/sine_q15_test.cpp -o /tmp/sine_q15_test
/tmp/sine_q15_test
c++ -std=c++17 -O2 tests/spectral_float_test.cpp -o /tmp/spectral_float_test
/tmp/spectral_float_test --real-fft-effects
c++ -std=c++17 -O3 tests/spectral_benchmark.cpp -o /tmp/spectral_benchmark
/tmp/spectral_benchmark
c++ -std=c++17 tests/wav_playlist_test.cpp -o /tmp/wav_playlist_test
/tmp/wav_playlist_test /home/biarki/Documents/UVic/ECE484/audio-32000/drum1.wav \
  /home/biarki/Documents/UVic/ECE484/audio-32000/guitar1.wav \
  /home/biarki/Documents/UVic/ECE484/audio-32000/Toms_diner.wav
```
