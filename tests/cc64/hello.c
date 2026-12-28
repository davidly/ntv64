#include "rt-c64-08-9f.h"
extern _fastcall putchar() *= 0xffd2;

main()
{
    char *s;
    s = "hello, world!";
    while (*s) putchar(*s++);
    putchar(13);
}
