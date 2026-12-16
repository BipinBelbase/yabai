#ifndef PATTERN_SEARCH_H
#define PATTERN_SEARCH_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PATTERN_MAX_LENGTH 512

// Pattern syntax as in the *_payload.m tables: two-character hex bytes separated
// by single spaces. A token that starts with '?' matches any byte.
// Returns the number of bytes, or 0 if the pattern is empty or too long.
static inline int pattern_parse(const char *pattern, uint8_t *bytes, uint8_t *mask)
{
    if (!pattern || (strlen(pattern) + 1) / 3 > PATTERN_MAX_LENGTH) return 0;

    int n = 0;
    const char *p = pattern;
    while (p[0] && p[1]) {
        if (p[0] == '?') {
            bytes[n] = 0;
            mask[n] = 0;
        } else {
            char token[3] = { p[0], p[1], 0 };
            bytes[n] = (uint8_t) strtoul(token, NULL, 16);
            mask[n] = 1;
        }
        ++n;
        if (p[2] != ' ') break;
        p += 3;
    }

    return n;
}

// Searches [start, start + size) for the pattern. Returns the offset of the match
// only if there is exactly one; otherwise -1. *count is 0 (no match), 1, or 2
// (meaning two or more; the search stops at the second match).
static inline int64_t pattern_find_unique(const uint8_t *start, uint64_t size, const char *pattern, int *count)
{
    *count = 0;
    if (!start) return -1;

    uint8_t bytes[PATTERN_MAX_LENGTH];
    uint8_t mask[PATTERN_MAX_LENGTH];
    int length = pattern_parse(pattern, bytes, mask);
    if (length == 0 || (uint64_t) length > size) return -1;

    // The first fixed byte is a cheap filter before comparing the whole pattern.
    int anchor = -1;
    for (int i = 0; i < length; ++i) {
        if (mask[i]) { anchor = i; break; }
    }
    if (anchor < 0) return -1;

    int64_t found = -1;
    for (uint64_t i = 0; i + length <= size; ++i) {
        if (start[i + anchor] != bytes[anchor]) continue;

        int j = 0;
        while (j < length && (!mask[j] || start[i + j] == bytes[j])) ++j;
        if (j < length) continue;

        if (++*count > 1) return -1;
        found = (int64_t) i;
    }

    return found;
}

#endif
