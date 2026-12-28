; BASIC line 10 SYS 2061
 *=$0801
 .byte $0b,8,10,0,$9e
 .text "2061"
 .byte 0,0,0
 ldx #0
loop lda msg,x
 beq fin
 jsr $ffd2
 inx
 bne loop
fin rts
msg .text "hello, world!"
 .byte 13,0
