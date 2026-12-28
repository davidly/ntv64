create board 10 allot
variable ply
variable nodes
: square ( n -- piece ) board + c@ ;
: crosses ( -- flag ) ply @ 1 and ;

: line3 ( first stride -- piece )
  over square dup 0= if
    drop 2drop 0 exit
  then >r
  tuck + dup square r@ =
  -rot + square r@ = and
  r> and ;

: winner
  8 1 do
    i 1 line3 ?dup if unloop exit then
  3 +loop
  4 1 do
    i 3 line3 ?dup if unloop exit then
  loop
  1 4 line3 ?dup if exit then
  3 2 line3 ;

: search ( low high -- score )
  1 nodes +!
  ply @ 4 < 0= if
    winner ?dup if
      1 = if 6 else 4 then
      nip nip exit
    then
    ply @ 8 = if 2drop 5 exit then
  then
  crosses if 2 else 9 then
  10 1 do
    i square 0= if
      2 crosses - i board + c!
      1 ply +!
      >r 2dup recurse r>
      -1 ply +!
      0 i board + c!
      crosses if
        max dup 6 = if leave then
        rot over max -rot
      else
        min dup 4 = if leave then
        tuck min swap
      then
      >r 2dup < 0= r> swap if leave then
    then
  loop nip nip ;

: opening ( n -- )
  board + dup 1 swap c!
  2 9 search 48 + emit
  0 swap c! ;

: main
  board 10 erase
  0 ply ! 0 nodes !
  1 opening 2 opening 5 opening cr
  nodes @ . cr quit ;
