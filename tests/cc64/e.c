#include "rt-c64-08-9f.h"
extern _fastcall putchar() *= 0xffd2;

int a[201];

main()
{
    int i, h, x, q;
    a[1] = 0;
    a[2] = 2;
    for (i = 3; i <= 200; ++i)
        a[i] = 1;
    x = 0;
    for (h = 199; h >= 9; --h) {
        for (i = h; i >= 1; --i) {
            q = x / i;
            a[i+1] = x - q*i;
            x = 10*a[i] + q;
        }
        if (h == 199) {
            putchar(48 + x/10);
            putchar(46);
            x %= 10;
        }
        putchar(48 + x);
    }
    putchar(13);
}
