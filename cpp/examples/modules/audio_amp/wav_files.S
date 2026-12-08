@ The WAV files wav_play.cpp plays, built into the program so the player can play them from memory. The
@ files are the Python example's, found through the directory the build adds to the include path.

    .section .rodata
    .balign 4

    .global ahoy_wav
    .global ahoy_wav_end
ahoy_wav:
    .incbin "ahoy.wav"
ahoy_wav_end:

    .balign 4
    .global bye_wav
    .global bye_wav_end
bye_wav:
    .incbin "bye.wav"
bye_wav_end:
