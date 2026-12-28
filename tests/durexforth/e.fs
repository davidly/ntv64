create digits 402 allot
: elem ( i -- addr ) 2* digits + ;
: digit ( n -- ) 48 + emit ;

: main
  0 1 elem !
  2 2 elem !
  201 3 do 1 i elem ! loop
  0
  191 0 do
    199 i -
    begin
      >r r@ /mod
      swap r@ 1+ elem !
      r@ elem @ 10 * +
      r> 1- dup 0=
    until drop
    i 0= if 10 /mod digit 46 emit then
    dup digit
  loop drop cr quit ;
