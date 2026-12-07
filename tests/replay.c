/* Feeds a raw capture from the board through every parser and counts what each
 * one accepts: a quick check after a Marauder update. Usage: replay <file>... */
#include <stdio.h>
#include <string.h>
#include "../core/marauder.h"

static int n[8], total;
static void line(const char* l, void* ctx) {
    (void)ctx;
    MrFoxhunt f;
    MrBeacon b;
    MrDeauth d;
    MrAp a;
    MrSuspect s;
    uint8_t m1[6], m2[6];
    int i;
    bool sel;
    total++;
    if(mr_parse_scan_ap(l, &b))
        n[0]++;
    else if(mr_parse_beacon(l, &b))
        n[1]++;
    else if(mr_parse_scan_sta(l, m1, m2))
        n[2]++;
    else if(mr_parse_deauth(l, &d))
        n[3]++;
    else if(mr_parse_ap(l, &a) || mr_parse_sta_header(l, &i) || mr_parse_sta(l, &i, m1, &sel))
        n[4]++;
    else if(mr_parse_foxhunt(l, &f))
        n[5]++;
    else if(mr_parse_suspect(l, &s))
        n[6]++;
    else
        n[7]++;
}

int main(int argc, char** argv) {
    for(int k = 1; k < argc; k++) {
        FILE* fp = fopen(argv[k], "rb");
        if(!fp) continue;
        MrLineBuf lb;
        mr_linebuf_reset(&lb);
        uint8_t buf[512];
        size_t r;
        while((r = fread(buf, 1, sizeof(buf), fp)) > 0)
            mr_linebuf_feed(&lb, buf, r, line, NULL);
        fclose(fp);
    }
    printf(
        "lines %d: scan_ap %d beacon %d scan_sta %d deauth %d list %d foxhunt %d suspect %d other %d\n",
        total,
        n[0],
        n[1],
        n[2],
        n[3],
        n[4],
        n[5],
        n[6],
        n[7]);
    return 0;
}
