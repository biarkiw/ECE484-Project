# ECE484-Project
Project files for the ECE 484 project, along with the hardware design files for the RPi Pico DSP Hat

## Pico2 Audio

`Pico_dev/Pico2_Audio` targets the RP2350 RISC-V cores (`PICO_PLATFORM=rp2350-riscv`).
Its audio processing and clock setup use integer arithmetic; floating-point
printf formatting is disabled. To run the host-side sine regression test:

```sh
cd Pico_dev/Pico2_Audio
c++ -std=c++17 tests/sine_q15_test.cpp -o /tmp/sine_q15_test
/tmp/sine_q15_test
```
