; BASIC line 10 SYS 2061
 *=$0801
 .byte $0b,8,10,0,$9e
 .text "2061"
 .byte 0,0,0
 lda #199
 sta limit
 ldx #200
 lda #1
init sta $2000,x
 dex
 cpx #2
 bne init
 lda #2
 sta $2002
 lda #0
 sta $2001
 sta low
 sta high
outer ldx limit
; Divide the 16-bit accumulator by X. Y holds the quotient.
inner stx divisor
 ldy #0
div lda high
 bne sub
 lda low
 cmp divisor
 bcc rem
sub sec
 lda low
 sbc divisor
 sta low
 bcs more
 dec high
more iny
 bne div
; Store the remainder, then compute 10*a[x]+Y as 8*a+2*a+Y.
rem sta $2001,x
 lda $2000,x
 asl
 sta low
 lda #0
 rol
 sta high
 lda low
 sta dbl
 lda high
 sta dbl+1
 asl low
 rol high
 asl low
 rol high
 clc
 lda low
 adc dbl
 sta low
 lda high
 adc dbl+1
 sta high
 tya
 clc
 adc low
 sta low
 bcc same
 inc high
same dex
 bne inner
 lda limit
 cmp #199
 bne emit
 ldy #48
 lda low
tens cmp #10
 bcc dot
 sbc #10
 iny
 bne tens
dot sta low
 tya
 jsr $ffd2
 lda #46
 jsr $ffd2
emit lda low
 clc
 adc #48
 jsr $ffd2
 dec limit
 lda limit
 cmp #9
 bcc end
 jmp outer
end lda #13
 jmp $ffd2
limit .byte 199
low .byte 0
high .byte 0
divisor .byte 0
dbl .word 0
