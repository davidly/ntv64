; BASIC line 10 SYS 2061
 *=$0801
 .byte $0b,8,10,0,$9e
 .text "2061"
 .byte 0,0,0
; Odd number 2*k+3 has its flag at $2000+k.
 lda #$ff
 sta count
 lda #$1f
 sta count+1
 lda #3
 sta step
 sta start
 lda #$20
 sta start+1
 lda #0
 sta $fb
 tay
 lda #$20
 sta $fc
clear lda #0
 sta ($fb),y
 iny
 bne clear
 inc $fc
 lda $fc
 cmp #$40
 bne clear
 lda #1
; Sentinel beyond 16383, excluded from the count.
 sta $3fff
 ldx #0
prime lda $2000,x
 bne next
 lda start
 sta $fb
 lda start+1
 sta $fc
mark lda ($fb),y
 bne skip
 lda #1
 sta ($fb),y
 lda count
 bne dec1
 dec count+1
dec1 dec count
skip clc
 lda $fb
 adc step
 sta $fb
 bcc mark
 inc $fc
 lda $fc
 cmp #$40
 bcc mark
; The next square advances the starting index by 2*p+2.
next lda step
 asl
 adc #2
 adc start
 sta start
 bcc noinc
 inc start+1
noinc inc step
 inc step
 inx
 cpx #63
 bne prime
 jmp print
count .word 8191
step .byte 3
start .word $2003
; Convert the 16-bit count to four decimal digits.
print ldx #0
nextdig ldy #48
again sec
 lda count
 sbc lo,x
 pha
 lda count+1
 sbc hi,x
 bcc digit
 sta count+1
 pla
 sta count
 iny
 bne again
digit pla
 tya
 jsr $ffd2
 inx
 cpx #4
 bne nextdig
 lda #13
 jmp $ffd2
lo .byte 232,100,10,1
hi .byte 3,0,0,0
