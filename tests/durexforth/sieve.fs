create flags 8191 allot
variable primes
variable step-size

: strike ( p -- )
  dup step-size !
  dup * 3 - 2/
  begin dup 8191 < while
    dup flags + c@ 0= if
      1 over flags + c!
      -1 primes +!
    then
    step-size @ +
  repeat drop ;

: main
  flags 8191 erase
  8191 primes !
  128 3 do
    i 3 - 2/ flags + c@ 0= if
      i strike
    then
  2 +loop
  primes @ . cr quit ;
