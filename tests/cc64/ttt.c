#include "rt-c64-08-9f.h"
extern _fastcall putchar() *= 0xffd2;

char b[10];
int nodes;

int winner()
{
    int i, w;
    for (i = 1; i <= 7; i += 3) {
        w = b[i];
        if (w && w == b[i+1] && w == b[i+2])
            return w;
    }
    for (i = 1; i <= 3; ++i) {
        w = b[i];
        if (w && w == b[i+3] && w == b[i+6])
            return w;
    }
    w = b[5];
    if (w == b[1] && w == b[9]) return w;
    if (w == b[3] && w == b[7]) return w;
    return 0;
}

int search(int d, int lo, int hi)
{
    int p, v, r, odd;
    ++nodes;
    if (d >= 4) {
        r = winner();
        if (r == 1) return 6;
        if (r == 2) return 4;
        if (d == 8) return 5;
    }
    odd = d & 1;
    v = 9;
    if (odd) v = 2;
    for (p = 1; p <= 9; ++p) {
        if (!b[p]) {
            b[p] = 2 - odd;
            r = search(d+1, lo, hi);
            b[p] = 0;
            if (odd) {
                if (r == 6) return r;
                if (r > v) v = r;
                if (v > lo) lo = v;
            } else {
                if (r == 4) return r;
                if (r < v) v = r;
                if (v < hi) hi = v;
            }
            if (lo >= hi) return v;
        }
    }
    return v;
}

main()
{
    int i, p, place;
    nodes = 0;
    for (i = 1; i <= 9; ++i) b[i] = 0;
    for (i = 1; i <= 3; ++i) {
        p = i;
        if (i == 3) p = 5;
        b[p] = 1;
        putchar(48 + search(0, 2, 9));
        b[p] = 0;
    }
    putchar(13);
    for (place = 1000; place; place /= 10)
        putchar(48 + nodes / place % 10);
    putchar(13);
}
