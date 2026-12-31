// SPDX-License-Identifier: Apache-2.0
#include <limits.h>
#include "link_internal.h"

static int decimal(const char **p, const char *end)
{
    const char *start = *p;
    int value = 0;
    while (*p < end && **p >= '0' && **p <= '9') {
        int digit = **p - '0';
        if (value > (INT_MAX - digit) / 10) return -1;
        value = value * 10 + digit;
        (*p)++;
    }
    return *p == start ? -1 : value;
}

int link_parse_reply(const char *data, size_t len, unsigned *clip)
{
    *clip = 0;
    const char *end = data + len;
    int action = decimal(&data, end);
    if (!((action >= 2 && action <= 12) || action == 20 || action == 21)) return 0;
    int value = 0;
    if (data < end && *data == ' ') {
        data++;
        value = decimal(&data, end);
        if (value < 0 || (action > 4 && value != 0)) return 0;
    } else if (action == 2) {
        return 0;
    }
    if (data < end && *data == '\r') data++;
    if (data < end && *data == '\n') data++;
    if (data != end) return 0;
    *clip = (unsigned)value;
    return action;
}
