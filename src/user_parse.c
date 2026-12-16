#include "shell_parse.h"

int u_parse_unsigned(const char *s, unsigned long limit, unsigned long *result)
{
    if (!s || !*s || !result) return -1;
    unsigned long value = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return -1;
        unsigned long digit = (unsigned long)(*s - '0');
        if (digit > limit || value > (limit - digit) / 10) return -1;
        value = value * 10 + digit;
    }
    *result = value;
    return 0;
}
int u_parse_args(char *cmd, char *argv[], int capacity)
{
    int count = 0;
    if (!cmd || !argv || capacity <= 0) return -1;
    while (*cmd) {
        while (*cmd == ' ' || *cmd == '\t') cmd++;
        if (!*cmd) break;
        if (count == capacity) return -1;
        argv[count++] = cmd;
        while (*cmd && *cmd != ' ' && *cmd != '\t') cmd++;
        if (*cmd) *cmd++ = 0;
    }
    return count;
}
