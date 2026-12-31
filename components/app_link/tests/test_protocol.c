// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <limits.h>
#include <string.h>
#include "link_internal.h"
#include "app_link.h"

static void expect(const char *text, int action, unsigned clip)
{
    unsigned result = 999;
    assert(link_parse_reply(text, strlen(text), &result) == action);
    assert(result == clip);
}

int main(void)
{
    expect("2 15\r\n", 2, 15);
    expect("2 0", 2, 0);
    expect("2 2147483647", 2, INT_MAX);
    expect("3 9", 3, 9);
    expect("4 12", 4, 12);
    expect("3", 3, 0);
    expect("12 0\n", 12, 0);
    expect("20", 20, 0);
    expect("21 0", 21, 0);
    const char *bad[] = {"", "2", "2 ", " 2 1", "1", "22", "19", "13", "0", "5 1", "-2 0",
        "2 -1", "2 2147483648", "2 4444444444444444444", "2 1x", "2 1 0", "2\n3", "20\n3"};
    for (unsigned i = 0; i < sizeof(bad)/sizeof(*bad); i++) expect(bad[i], 0, 0);
    unsigned result = 1;
    assert(!link_parse_reply("2 1\0x", 5, &result) && !result);
    return 0;
}
