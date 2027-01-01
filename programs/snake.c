/* змейка: WASD, q выходит */
#include "zov.h"

#define W 40
#define H 20
#define MAX (W * H)

static int sx[MAX], sy[MAX], len = 3, fx, fy;
static unsigned seed;

static void put(int x, int y, char c) {
    char s[2] = {c, 0};
    zov_goto(x + 1, y + 2);
    zov_print(s);
}

static void number(int v) {
    char s[12];
    int i = 11;
    s[i] = 0;
    do { s[--i] = '0' + v % 10; v /= 10; } while (v);
    zov_print(s + i);
}

static int on_snake(int x, int y, int n) {
    for (int i = 0; i < n; i++)
        if (sx[i] == x && sy[i] == y) return 1;
    return 0;
}

static void new_food(void) {
    do {
        seed = seed * 1103515245u + 12345u;
        fx = (seed >> 16) % W;
        seed = seed * 1103515245u + 12345u;
        fy = (seed >> 16) % H;
    } while (on_snake(fx, fy, len));
    put(fx, fy, '*');
}

int main(void) {
    int best = 0;
    if (zov_read("snake.best", &best, sizeof(best)) != sizeof(best)) best = 0;

    zov_clear();
    zov_print("zovSnake   WASD move, q quit   score: 0   best: ");
    number(best);
    for (int x = -1; x <= W; x++) { put(x, -1, '#'); put(x, H, '#'); }
    for (int y = 0; y < H; y++) { put(-1, y, '#'); put(W, y, '#'); }

    for (int i = 0; i < len; i++) { sx[i] = 10 - i; sy[i] = H / 2; put(sx[i], sy[i], 'o'); }
    seed = (unsigned)zov_ticks();
    new_food();

    int dx = 1, dy = 0, score = 0;
    for (;;) {
        long next = zov_ticks() + 12;
        int ndx = dx, ndy = dy;
        while (zov_ticks() < next) {
            char k = zov_getkey();
            if (k == 'w' && !dy) { ndx = 0; ndy = -1; }
            if (k == 's' && !dy) { ndx = 0; ndy = 1; }
            if (k == 'a' && !dx) { ndx = -1; ndy = 0; }
            if (k == 'd' && !dx) { ndx = 1; ndy = 0; }
            if (k == 'q') goto over;
        }
        dx = ndx;
        dy = ndy;

        int x = sx[0] + dx, y = sy[0] + dy;
        int eat = x == fx && y == fy;
        /* хвост уедет, если не едим, поэтому в него можно */
        if (x < 0 || x >= W || y < 0 || y >= H || on_snake(x, y, eat ? len : len - 1))
            break;
        if (eat) len++;
        else put(sx[len - 1], sy[len - 1], ' ');
        for (int i = len - 1; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
        put(sx[1], sy[1], 'o');
        sx[0] = x;
        sy[0] = y;
        put(x, y, '@');
        if (eat) {
            score++;
            zov_goto(38, 0);
            number(score);
            if (len >= MAX) break;
            new_food();
        }
        zov_goto(0, H + 3);
    }
over:
    zov_goto(0, H + 3);
    zov_print("game over, score: ");
    number(score);
    if (score > best) {
        zov_write("snake.best", &score, sizeof(score));
        zov_print("   NEW RECORD!");
    }
    zov_print("\n");
    return 0;
}
