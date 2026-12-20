#include "calculator.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
static Calculator c;

static void check(const char *keys, const char *value, int error) {
    Calc_Reset(&c);
    for (; *keys; keys++)
        Calc_Input(&c, *keys);
    if (c.error != error || (value && strcmp(c.value, value)))
        fprintf(stderr, "Expected %s, got %s (err=%d)\n", value ? value : "error", c.value, c.error);
    assert(c.error == error && (!value || !strcmp(c.value, value)));
}

int main(void) {
    check("12.5*7=", "87.5", 0);
    check("0.1+0.2=", "0.3", 0);
    check(".4.5+.55=", "1", 0);
    check("2+3*4=", "20", 0);
    check("2+*4=", "8", 0);
    check("1/3=", "0.333333", 0);
    check("1/6=", "0.166667", 0);
    check("1/0=", NULL, CALC_ZERO);
    check("4/0=3+8=", "11", 0);
    check("9-20=", "-11", 0);
    check("~3*~2=", "6", 0);
    check("18/3=+1=", "7", 0);
    check("999999999.999999+.000001=", NULL, CALC_RANGE);
    check(".000001*.5=", "0.000001", 0);
    check("999999999.999999/1=", "999999999.999999", 0);
    check("999999999*999999999=", NULL, CALC_RANGE);
    check("999999999.999999*0=", "0", 0);
    check("000013B.00=", "1", 0);
    check("1+2=4=", "4", 0);
    check("1+2=~*3=", "-9", 0);
    check("12+BB3=", "13", 0);
    puts("PASS: calculator arithmetic, sign, recovery, backspace, range and rounding");
}
