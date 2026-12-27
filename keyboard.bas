10 print chr$(147);"        C64 KEYBOARD MATRIX"
20 print:print "F12 OR CMD+K FOR DIRECT INPUT"
30 print "HOLD KEYS TO LIGHT UP THE GRID."
40 print "PRESS RUN/STOP (ESC) TO FINISH."
50 print:print "          PORT B":print "          01234567"
60 poke 56333,1:a=56320:b=a+1:poke a+2,255:poke b+2,0
70 for i=0 to 7:print "PA";i:next
80 for i=0 to 7:poke a,255-2^i:v=255-peek(b)
90 for j=0 to 7:poke 1354+40*i+j,46-4*sgn(v and 2^j):next
100 if i=7 and v>=128 then 120
110 next:goto 80
120 poke a,127:print:print "F12 AGAIN TO RESTORE TEXT INPUT."
130 poke 56333,129
