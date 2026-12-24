# ECE484-Project
Project files for the ECE 484 project, along with the hardware design files for the RPi Pico DSP Hat

## Pico2 Audio

`Pico_dev/Pico2_Audio` targets the RP2350 RISC-V cores (`PICO_PLATFORM=rp2350-riscv`).
Its audio processing and clock setup use integer arithmetic; floating-point
printf formatting is disabled.

The audio input is selected at build time with `AUDIO_INPUT_SOURCE`: `0` is
the PCM1860 ADC, `1` is the sine wave (the default), and `2` is the WAV
playlist. Set the value with CMake, for example:

```sh
cmake -S Pico_dev/Pico2_Audio -B Pico_dev/Pico2_Audio/build \
  -DAUDIO_INPUT_SOURCE=2 \
  -DAUDIO_FILES_DIR=/run/media/biarki/OOPS/Pico2
cmake --build Pico_dev/Pico2_Audio/build
```

The build embeds `drum1.wav`, `guitar1.wav`, and `Toms_diner.wav` unchanged
in the firmware, in that playback order, even when another input is selected.
The directory can be changed with `AUDIO_FILES_DIR`; all three files must be
16-bit PCM WAVs at 44.1 kHz, with one or two channels. Mono is duplicated to
both output channels. The playlist repeats after its last file. Updating the
files requires rebuilding and reflashing the firmware. The ADC and DAC clocks
are synchronized to approximately 44,087.3 Hz (nominally 44.1 kHz).

To run the host-side regression tests:

```sh
cd Pico_dev/Pico2_Audio
c++ -std=c++17 tests/sine_q15_test.cpp -o /tmp/sine_q15_test
/tmp/sine_q15_test
c++ -std=c++17 tests/wav_playlist_test.cpp -o /tmp/wav_playlist_test
/tmp/wav_playlist_test /run/media/biarki/OOPS/Pico2/drum1.wav \
  /run/media/biarki/OOPS/Pico2/guitar1.wav \
  /run/media/biarki/OOPS/Pico2/Toms_diner.wav
```
