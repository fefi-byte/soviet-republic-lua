// calendar_test.c - daily work and sky with longer days (calendar.c)
#include <stdio.h>
#define CAL_TEST
#include "../src/calendar.c"
int main(void)
{
    int bad = 0; double S[] = { 1.5, 2, 3.6, 7.25, 13, 40 };
    for (int f = 0; f < 3; ++f) for (int i = 0; i < 6; ++i) {
        double s = S[i], dt = f == 0 ? 0.016 : f == 1 ? 0.05 : 0.28, acc = 0, t = 0, clock = 0; int day = 700000, last = day, runs = 0, days = 0, fd, sl = -1, phases = 0, p = -1, rolls = 0, jump = 0; float fc;
        while (days < 200) {
            runs += CalDue(&acc, &last, day, dt); t += dt; clock += dt / s; if (clock > 60) { clock = 0; ++day; ++days; ++runs; }
            CalSkyDay(day / 365, day % 365, (float)clock, s, &sl, &fd, &fc);
            if (fd < 0 || fd > 364) ++jump; int ab = fd - day % 365; if (ab > 13 || ab < -13) ++jump;
            if (fd % 13 != p) { if (p >= 0 && fd % 13 != (p + 1) % 13) ++jump; p = fd % 13; ++phases; } if (fc == 0) ++rolls;
        }
        double want = t / 60; int ok = runs > want * 0.98 - 2 && runs < want * 1.02 + 2 && phases > want * 0.98 - 2 && phases < want * 1.02 + 2 && rolls >= phases - 2 && rolls <= phases + 1 && !jump; bad += !ok;
        printf("%s x%-5.2f step %.3f: %d runs of the daily work and %d days of the sky in %.0f old days, %d rolls, %d jumps\n", ok ? "ok    " : "WRONG", s, dt, runs, phases, want, rolls, jump);
    }
    puts(bad ? "FAILED" : "all passed"); return bad;
}
