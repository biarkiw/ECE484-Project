/* Embed WAV bytes in read-only storage; start/end symbols give each size. */
.section .rodata.audio_files, "a", %progbits
.balign 4
.global drum_wav_start
.global drum_wav_end
drum_wav_start:
.incbin "/home/biarki/Documents/UVic/ECE484/audio-32000/drum1.wav"
drum_wav_end:

.balign 4
.global guitar_wav_start
.global guitar_wav_end
guitar_wav_start:
.incbin "/home/biarki/Documents/UVic/ECE484/audio-32000/guitar1.wav"
guitar_wav_end:

.balign 4
.global toms_wav_start
.global toms_wav_end
toms_wav_start:
.incbin "/home/biarki/Documents/UVic/ECE484/audio-32000/Toms_diner.wav"
toms_wav_end:
