#include "calculator.h"
#include <string.h>

/* Immediate-execution desktop calculator. Nine integer and six fractional
 * digits. Multiplication/division round to nearest, ties away from zero.
 * No floating-point printf, dynamic memory or overflowing wide products. */
#define SCALE INT64_C(1000000)
#define TOP INT64_C(999999999999999)

void Calc_Reset(Calculator *c) {
    *c = (Calculator){.value = "0"};
}

static int64_t parse(const char *s) {
    bool neg = *s == '-';
    if (neg)
        ++s;
    int64_t v = 0, scale = SCALE;
    while (*s && *s != '.')
        v = v * 10 + (*s++ - '0');
    if (*s)
        while (*++s) {
            v = v * 10 + (*s - '0');
            scale /= 10;
        }
    return (neg ? -v : v) * scale;
}

static void format(char *out, int64_t v) {
    if (v < 0) {
        *out++ = '-';
        v = -v;
    }
    int64_t p = SCALE * 100000000;
    while (p > SCALE && v < p)
        p /= 10;
    for (; p; p /= 10) {
        if (p < SCALE && !v)
            break;
        if (p == SCALE / 10)
            *out++ = '.';
        *out++ = (char)('0' + v / p);
        v %= p;
    }
    *out = 0;
}

static int64_t calculate(Calculator *c, int64_t b) {
    int64_t a = c->lhs;
    if (c->op == '+')
        return a + b;
    if (c->op == '-')
        return a - b;
    bool neg = (a < 0) != (b < 0);
    if (a < 0)
        a = -a;
    if (b < 0)
        b = -b;
    int64_t v = 0;
    if (c->op == '*') {
        if (b && a / SCALE > TOP / b)
            return TOP + 1;
        v = (a / SCALE) * b + (a % SCALE) * (b / SCALE) + ((a % SCALE) * (b % SCALE) + SCALE / 2) / SCALE;
    } else {
        if (!b) {
            c->error = CALC_ZERO;
            return 0;
        }
        v = a / b;
        if (v > TOP / SCALE)
            return TOP + 1;
        int64_t r = a % b;
        for (int i = 0; i < 6; ++i) {
            r *= 10;
            v = v * 10 + r / b;
            r %= b;
        }
        if (2 * r >= b)
            ++v;
    }
    return neg ? -v : v;
}

void Calc_Input(Calculator *c, char key) {
    bool digit = key >= '0' && key <= '9';
    if (key == 'C') {
        Calc_Reset(c);
        return;
    }
    if (c->error) {
        if (!digit && key != '.' && key != 'B')
            return;
        Calc_Reset(c);
    }
    if (key == 'B') {
        if (c->result) {
            Calc_Reset(c);
            return;
        }
        if (c->waiting) {
            c->op = 0;
            c->waiting = false;
            return;
        }
        c->value[strlen(c->value) - 1] = 0;
        if (!*c->value || !strcmp(c->value, "-"))
            strcpy(c->value, "0");
        return;
    }
    if (digit || key == '.' || key == '~') {
        if (c->result && key != '~')
            Calc_Reset(c);
        if (c->waiting) {
            strcpy(c->value, "0");
            c->waiting = false;
        }
        char *s = c->value;
        size_t n = strlen(s);
        if (key == '~') {
            if (*s == '-')
                memmove(s, s + 1, n);
            else {
                memmove(s + 1, s, n + 1);
                *s = '-';
            }
            c->result = false;
            c->applied = 0;
            return;
        }
        char *num = s + (*s == '-'), *dot = strchr(num, '.');
        if (key == '.') {
            if (dot)
                return;
        } else if (!strcmp(num, "0")) {
            *num = key;
            return;
        } else if ((dot && strlen(dot + 1) >= 6) || (!dot && strlen(num) >= 9))
            return;
        s[n] = key;
        s[n + 1] = 0;
        return;
    }
    if (!key || !strchr("+-*/=", key))
        return;
    if (c->waiting) {
        if (key != '=')
            c->op = key;
        return;
    }
    int64_t n = parse(c->value);
    if (c->op) {
        format(c->first, c->lhs);
        format(c->second, n);
        c->applied = c->op;
        n = calculate(c, n);
        if (n > TOP || n < -TOP)
            c->error = CALC_RANGE;
        if (c->error)
            return;
    } else if (key == '=' && c->result)
        return;
    format(c->value, n);
    c->lhs = n;
    c->result = key == '=';
    c->waiting = !c->result;
    c->op = c->waiting ? key : 0;
    if (c->waiting) {
        format(c->first, n);
        c->applied = 0;
    }
}
