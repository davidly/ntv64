; ACME. Keep the game's entry point at $0810 and replace its BASIC SYS.
*=$0801
!byte $0d,$08,10,0,$9e
!text "16384"
!byte 0,0,0
*=$0810
!binary "scroll.prg",,17
*=$4000
    sei
    lda #$0b
    sta $d011
    lda #0
    sta $d020
    sta $d021
    sta $d015
    lda $dd02
    ora #3
    sta $dd02
    ; The VIC sees the RAM underneath BASIC even with BASIC mapped in.
    ldx #0
copy
    !for page,0,31 {
        lda $8000+256*page,x
        sta $a000+256*page,x
    }
    inx
    beq copied
    jmp copy
copied
    ; The temporary source buffer can now hold the hi-res color matrix.
    !for page,0,3 {
        lda $4800+256*page,x
        sta $8000+256*page,x
        lda $4c00+256*page,x
        sta $d800+256*page,x
    }
    inx
    bne copied
    lda $dd00
    and #$fc
    ora #2
    sta $dd00
    lda #$18
    sta $d018
    sta $d016
    lda #$3b
    sta $d011
    jsr space
    lda $dd00
    eor #3
    sta $dd00
    lda #8
    sta $d018
    sta $d016
    jsr space
    lda $dd00
    ora #3
    sta $dd00
    lda #$1b
    sta $d011
    lda #$15
    sta $d018
    jmp $0810
space
    lda #$7f
    sta $dc00
    lda #16
press
    bit $dc01
    bne press
release
    bit $dc01
    beq release
    rts
*=$4400
!binary "colors.bin"
*=$6000
!binary "sunset.bin"
*=$8000
!binary "terrain.bin"
