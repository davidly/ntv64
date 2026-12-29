#include "rt-c64-08-9f.h"
extern _fastcall putchar() *= 0xffd2;

char b[10];
int nodes;

/* Only lines through the last move can win. */
int check[10];

int win1()
{
    int w;
    w = b[1];
    if (w == b[2] && w == b[3]) return w;
    if (w == b[4] && w == b[7]) return w;
    if (w == b[5] && w == b[9]) return w;
    return 0;
}

int win2()
{
    int w;
    w = b[2];
    if (w == b[1] && w == b[3]) return w;
    if (w == b[5] && w == b[8]) return w;
    return 0;
}

int win3()
{
    int w;
    w = b[3];
    if (w == b[1] && w == b[2]) return w;
    if (w == b[6] && w == b[9]) return w;
    if (w == b[5] && w == b[7]) return w;
    return 0;
}

int win4()
{
    int w;
    w = b[4];
    if (w == b[5] && w == b[6]) return w;
    if (w == b[1] && w == b[7]) return w;
    return 0;
}

int win5()
{
    int w;
    w = b[5];
    if (w == b[4] && w == b[6]) return w;
    if (w == b[2] && w == b[8]) return w;
    if (w == b[1] && w == b[9]) return w;
    if (w == b[3] && w == b[7]) return w;
    return 0;
}

int win6()
{
    int w;
    w = b[6];
    if (w == b[4] && w == b[5]) return w;
    if (w == b[3] && w == b[9]) return w;
    return 0;
}

int win7()
{
    int w;
    w = b[7];
    if (w == b[8] && w == b[9]) return w;
    if (w == b[1] && w == b[4]) return w;
    if (w == b[3] && w == b[5]) return w;
    return 0;
}

int win8()
{
    int w;
    w = b[8];
    if (w == b[7] && w == b[9]) return w;
    if (w == b[2] && w == b[5]) return w;
    return 0;
}

int win9()
{
    int w;
    w = b[9];
    if (w == b[7] && w == b[8]) return w;
    if (w == b[3] && w == b[6]) return w;
    if (w == b[1] && w == b[5]) return w;
    return 0;
}

int search(int d, int lo, int hi, int last)
{
    int p, v, r, odd;
    int (*winner)();
    ++nodes;
    if (d >= 4) {
        winner = check[last];
        r = (*winner)();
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
            r = search(d+1, lo, hi, p);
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
    check[1] = win1;
    check[2] = win2;
    check[3] = win3;
    check[4] = win4;
    check[5] = win5;
    check[6] = win6;
    check[7] = win7;
    check[8] = win8;
    check[9] = win9;
    nodes = 0;
    for (i = 1; i <= 9; ++i) b[i] = 0;
    for (i = 1; i <= 3; ++i) {
        p = i;
        if (i == 3) p = 5;
        b[p] = 1;
        putchar(48 + search(0, 2, 9, p));
        b[p] = 0;
    }
    putchar(13);
    for (place = 1000; place; place /= 10)
        putchar(48 + nodes / place % 10);
    putchar(13);
}
