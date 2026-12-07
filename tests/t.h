/* Tiny test helpers: no dependencies, runs on the host with gcc. */
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>

static int t_fail = 0, t_run = 0;
#define CHECK(c)                                                  \
    do {                                                          \
        t_run++;                                                  \
        if(!(c)) {                                                \
            t_fail++;                                             \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); \
        }                                                         \
    } while(0)
#define CHECK_INT(a, b)                                                                    \
    do {                                                                                   \
        long _a = (long)(a), _b = (long)(b);                                               \
        t_run++;                                                                           \
        if(_a != _b) {                                                                     \
            t_fail++;                                                                      \
            printf("  FAIL %s:%d  %s == %ld, want %ld\n", __FILE__, __LINE__, #a, _a, _b); \
        }                                                                                  \
    } while(0)
#define CHECK_STR(a, b)                                                                         \
    do {                                                                                        \
        t_run++;                                                                                \
        if(strcmp((a), (b)) != 0) {                                                             \
            t_fail++;                                                                           \
            printf(                                                                             \
                "  FAIL %s:%d  %s == \"%s\", want \"%s\"\n", __FILE__, __LINE__, #a, (a), (b)); \
        }                                                                                       \
    } while(0)
#define CHECK_NEAR(a, b, e)                                                              \
    do {                                                                                 \
        double _a = (a), _b = (b);                                                       \
        t_run++;                                                                         \
        if(fabs(_a - _b) > (e)) {                                                        \
            t_fail++;                                                                    \
            printf("  FAIL %s:%d  %s == %f, want %f\n", __FILE__, __LINE__, #a, _a, _b); \
        }                                                                                \
    } while(0)
#define TEST(name) static void name(void)
#define RUN(name) \
    do {          \
        name();   \
    } while(0)
#define DONE()                                                         \
    do {                                                               \
        printf("%s: %d checks, %d failed\n", __FILE__, t_run, t_fail); \
        return t_fail ? 1 : 0;                                         \
    } while(0)
