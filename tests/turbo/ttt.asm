; BASIC line 10 SYS 2061
 *=$0801
 .byte $0b,8,10,0,$9e
 .text "2061"
 .byte 0,0,0
 lda #0
 sta count
 sta count+1
 ldx #8
clear sta board,x
 dex
 bpl clear
 lda #0
 jsr opening
 lda #1
 jsr opening
 lda #4
 jsr opening
 lda #13
 jsr $ffd2
 jmp print
opening tay
 pha
 lda #1
 sta board,y
 lda #2
 sta alpha
 lda #9
 sta beta
 ldx #0
 jsr search
 clc
 adc #48
 jsr $ffd2
 pla
 tay
 lda #0
 sta board,y
 rts
; X is depth. Each level keeps its own bounds and current move.
search inc count
 bne check
 inc count+1
check cpx #4
 bcc begin
 jsr winner
 cmp #0
 beq draw
 cmp #1
 beq win
 lda #4
 rts
win lda #6
 rts
draw cpx #8
 bne begin
 lda #5
 rts
begin txa
 and #1
 beq even
 lda #2
 bne init
even lda #9
init sta best,x
 ldy #0
try lda board,y
 bne next
 tya
 sta move,x
 lda alpha,x
 sta alpha+1,x
 lda beta,x
 sta beta+1,x
 txa
 and #1
 tay
 lda piece,y
 ldy move,x
 sta board,y
 inx
 jsr search
 dex
 sta score
 ldy move,x
 lda #0
 sta board,y
 txa
 and #1
 bne odd
 lda score
 cmp #4
 beq done
 cmp best,x
 bcs next
 sta best,x
 cmp beta,x
 bcs next
 sta beta,x
 jmp cutoff
odd lda score
 cmp #6
 beq done
 cmp best,x
 bcc next
 sta best,x
 cmp alpha,x
 bcc next
 sta alpha,x
cutoff lda alpha,x
 cmp beta,x
 bcs finish
next iny
 cpy #9
 bcc try
finish lda best,x
done rts
; A returns 0 for no winner, 1 for X or 2 for O.
winner ldy #0
row lda board,y
 beq rownext
 cmp board+1,y
 bne rownext
 cmp board+2,y
 beq won
rownext iny
 iny
 iny
 cpy #9
 bcc row
 ldy #0
col lda board,y
 beq colnext
 cmp board+3,y
 bne colnext
 cmp board+6,y
 beq won
colnext iny
 cpy #3
 bcc col
 lda board+4
 beq won
 cmp board
 bne other
 cmp board+8
 beq won
other cmp board+2
 bne none
 cmp board+6
 beq won
none lda #0
won rts
count .word 0
score .byte 0
piece .byte 2,1
board .byte 0,0,0,0,0,0,0,0,0
move .byte 0,0,0,0,0,0,0,0,0
alpha .byte 0,0,0,0,0,0,0,0,0
beta .byte 0,0,0,0,0,0,0,0,0
best .byte 0,0,0,0,0,0,0,0,0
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
