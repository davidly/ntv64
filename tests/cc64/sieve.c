#include "rt-c64-08-9f.h"
extern _fastcall putchar() *= 0xffd2;

char flags[8191];

main()
{
    int p, k, count, place;
    count = 8191;
    for (k = 0; k < 8191; ++k)
        flags[k] = 0;
    for (p = 3; p <= 127; p += 2)
        if (!flags[(p-3)/2])
            for (k = (p*p-3)/2; k < 8191; k += p)
                if (!flags[k]) {
                    flags[k] = 1;
                    --count;
                }
    for (place = 1000; place; place /= 10)
        putchar(48 + count / place % 10);
    putchar(13);
}
