    .section .rodata
    .balign 16
    .global bloodedvr_pack
    .hidden bloodedvr_pack
    .global bloodedvr_pack_end
    .hidden bloodedvr_pack_end
bloodedvr_pack:
    .incbin "ui.pack"
bloodedvr_pack_end:
    .byte 0
    .balign 16
    .global bloodedvr_emotes
    .hidden bloodedvr_emotes
    .global bloodedvr_emotes_end
    .hidden bloodedvr_emotes_end
bloodedvr_emotes:
    .incbin "emotes.pack"
bloodedvr_emotes_end:
    .byte 0
    .balign 16
    .global bloodedvr_voice
    .hidden bloodedvr_voice
    .global bloodedvr_voice_end
    .hidden bloodedvr_voice_end
bloodedvr_voice:
    .incbin "voice.pack"
bloodedvr_voice_end:
    .byte 0
