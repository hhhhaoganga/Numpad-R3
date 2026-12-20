#include "panel/private.h"
#if R3_APP_MASK & 1
#include "calculator.h"
Calculator calc;

static void reset(void) {
    Calc_Reset(&calc);
}

void calc_key(char ch) {
    bool digits = (ch >= '0' && ch <= '9') || ch == '.';
    bool entry = digits && !calc.result && !calc.error;
    Calc_Input(&calc, ch);
    dirty(entry ? 129 : 52, 184);
}

static void tap(Point p) {
    if (p.y >= 205 && p.y < 253) {
        if (p.x >= 8 && p.x < 114)
            calc_key('C');
        if (p.x >= 124 && p.x < 232)
            calc_key('B');
    } else if (p.y >= 262 && p.y < 313) {
        if (p.x >= 8 && p.x < 83)
            calc_key('~');
        if (p.x >= 92 && p.x < 232)
            calc_key('=');
    }
}

static void input(uint32_t presses) {
    static const char physical[] = R3_CALC_KEYS;
    for (unsigned k = 1; k < R3_KEY_COUNT; ++k)
        if (presses & (1u << k))
            calc_key(physical[k]);
}

static unsigned capture(uint8_t *q) {
    memcpy(q, calc.first, 19);
    memcpy(q + 19, calc.second, 19);
    memcpy(q + 38, calc.value, 19);
    q[57] = calc.op;
    q[58] = calc.applied;
    q[59] = calc.result;
    q[60] = calc.error;
    return 61;
}

static int calc_glyph(char ch, bool big) {
    if (ch == '.')
        return big ? L_BIGDOT : L_DOT;
    if (ch == '-')
        return big ? L_BIGSIGN : L_MINUS;
    return (big ? L_BIG0 : L_0) + ch - '0';
}

static void calc_number(const char *text, int right, int cy, bool large, uint16_t color) {
    int n = (int)strlen(text);
    int w = 0;
    for (int j = 0; j < n; j++)
        w += font[calc_glyph(text[j], large)].w + 2;
    if (w > 199)
        large = false;
    int gap = 2;
    if (!large) {
        int used = 0;
        for (int j = 0; j < n; ++j)
            used += font[calc_glyph(text[j], false)].w;
        if (used + 2 * n > right - 15)
            gap = 0;
        if (used > right - 15) {
            /* Long signed operands still fit on the history line. */
            right = 190;
            for (int j = n - 1; j >= 0; --j) {
                char ch = text[j];
                int id = ch == '.' ? L_TINYDOT : ch == '-' ? L_TINYSIGN : L_TINY0 + ch - '0';
                int width = font[id].w;
                label(id, right - width + width / 2, cy + (ch == '.' ? 5 : 0), color);
                right -= width + 1;
            }
            return;
        }
    }
    for (int j = n - 1; j >= 0; --j) {
        int id = calc_glyph(text[j], large), width = font[id].w;
        label(id, right - width + width / 2, cy + (text[j] == '.' ? (large ? 14 : 6) : 0), color);
        right -= width + gap;
    }
}

static int op_glyph(char op) {
    return op == '+' ? L_PLUS : op == '-' ? L_MINUS : op == '*' ? L_TIMES : L_DIVIDE;
}

static void calculator_page(void) {
    header(L_CALCULATOR);
    box(8, 47, 222, 145, BLUE);
    if (!calc.op && !calc.applied) {
        rect(19, 59, 73, 24, GOLD);
        label(L_LOCAL, 55, 71, NAVY);
    } else {
        calc_number(calc.first, 184, 70, false, WHITE);
        label(op_glyph(calc.op ? calc.op : calc.applied), 207, 70, GOLD);
        if (calc.result || calc.error) {
            calc_number(calc.second, 184, 101, false, WHITE);
            label(L_EQ, 207, 101, GOLD);
        }
    }
    rect(20, 119, 198, 2, NAVY);
    if (calc.error)
        label(calc.error == CALC_ZERO ? L_ZERO_ERR : L_RANGE_ERR, 119, 155, GOLD);
    else
        calc_number(calc.value, 216, 155, true, WHITE);
    button(8, 205, 105, 45, L_CLEAR, WHITE);
    button(124, 205, 106, 45, L_DEL, WHITE);
    button(8, 262, 74, 47, L_PM, WHITE);
    button(92, 262, 138, 47, L_EQUAL, GOLD);
}

const PanelApp calculatorApp = {.id = CALCULATOR,
                                .title = L_CALCULATOR,
                                .render = calculator_page,
                                .init = reset,
                                .tap = tap,
                                .keys = input,
                                .snapshot = capture};
#endif
