#include "t.h"
#include "../core/found.h"

static Net mknet(int index, const char* essid, int last, int ch, int rssi) {
    Net n;
    memset(&n, 0, sizeof(n));
    n.index = index;
    n.ch = ch;
    n.rssi = rssi;
    strcpy(n.essid, essid);
    if(last >= 0) {
        uint8_t b[6] = {0x02, 0xaa, 0xbb, 0xcc, 0xdd, (uint8_t)last};
        memcpy(n.bssid, b, 6);
        n.has_bssid = true;
    }
    return n;
}
static const uint8_t PHONE[6] = {0xda, 0x11, 0x22, 0x33, 0x44, 0x55};
static const uint8_t LAPTOP[6] = {0x00, 0x15, 0x5d, 0x11, 0x22, 0x33};

static Found f;

TEST(first_scan_adds_everything) {
    found_init(&f);
    found_begin(&f);
    Net a = mknet(0, "Casa", 1, 6, -50), b = mknet(1, "Other", 2, 11, -80);
    CHECK(found_net(&f, &a, 1000));
    CHECK(found_net(&f, &b, 1000));
    CHECK(found_dev(&f, PHONE, 0, 0, 1000));
    found_end(&f, 1000);
    CHECK_INT(f.net_count, 2);
    CHECK_INT(f.dev_count, 1);
    CHECK_STR(f.nets[0].essid, "Casa"); /* strongest first */
    CHECK_INT(f.nets[0].devices, 1);
    CHECK_INT(f.nets[1].devices, 0);
    CHECK(found_fresh_net(&f.nets[0]));
    CHECK(found_net_of(&f, &f.devs[0]) == &f.nets[0]);
}

TEST(second_scan_keeps_and_refreshes) {
    found_begin(&f);
    CHECK(!found_fresh_net(&f.nets[0])); /* indexes are from the old scan */
    CHECK_INT(f.devs[0].ap, -1);
    CHECK_INT(f.devs[0].index, -1);
    /* Marauder numbers its list again: Other is now 0 and stronger, Casa missing */
    Net b = mknet(0, "Other", 2, 1, -60);
    found_net(&f, &b, 20000);
    found_dev(&f, LAPTOP, 0, 0, 20000);
    found_end(&f, 20000);
    CHECK_INT(f.net_count, 2); /* Casa kept */
    CHECK_INT(f.dev_count, 2); /* phone kept */
    CHECK_STR(f.nets[0].essid, "Other"); /* heard this scan: first */
    CHECK_INT(f.nets[0].rssi, -60);      /* signal refreshed */
    CHECK_INT(f.nets[0].ch, 1);
    CHECK_INT(f.nets[0].index, 0);
    CHECK_INT(f.nets[0].devices, 1);
    CHECK_STR(f.nets[1].essid, "Casa");
    CHECK_INT(f.nets[1].index, -1);
    CHECK_INT(f.nets[1].seen, 1000);
    CHECK_INT(f.nets[1].devices, 1); /* the phone, remembered */
    CHECK(memcmp(f.devs[0].mac, LAPTOP, 6) == 0); /* heard this scan: first */
    CHECK(found_net_of(&f, &f.devs[0]) == &f.nets[0]);
    CHECK(found_net_of(&f, &f.devs[1]) == &f.nets[1]); /* stale device still knows its network */
}

TEST(same_device_moves_network) {
    found_begin(&f);
    Net a = mknet(0, "Casa", 1, 6, -52), b = mknet(1, "Other", 2, 1, -61);
    found_net(&f, &a, 30000);
    found_net(&f, &b, 30000);
    found_dev(&f, PHONE, 1, 3, 30000); /* phone now on Other */
    found_end(&f, 30000);
    CHECK_INT(f.dev_count, 2);
    const Dev* d = &f.devs[0];
    CHECK(memcmp(d->mac, PHONE, 6) == 0);
    CHECK_INT(d->ap, 1);
    CHECK_INT(d->index, 3);
    CHECK_STR(found_net_of(&f, d)->essid, "Other");
}

TEST(forgets_after_ten_minutes) {
    found_begin(&f);
    Net a = mknet(0, "Casa", 1, 6, -52);
    found_net(&f, &a, 30000 + FOUND_KEEP_MS);
    found_end(&f, 30000 + FOUND_KEEP_MS + 1);
    CHECK_INT(f.net_count, 1); /* Other last seen at 30000: gone */
    CHECK_STR(f.nets[0].essid, "Casa");
    CHECK_INT(f.dev_count, 0); /* phone and laptop gone too */
}

TEST(hidden_and_nameless_merge) {
    found_init(&f);
    found_begin(&f);
    Net h = mknet(0, "", 7, 3, -70);  /* hidden: known by address only */
    Net n = mknet(1, "NoAddr", -1, 4, -75); /* address unknown: known by name */
    found_net(&f, &h, 0);
    found_net(&f, &n, 0);
    found_end(&f, 0);
    found_begin(&f);
    h = mknet(1, "", 7, 3, -65);
    n = mknet(0, "NoAddr", -1, 4, -72);
    found_net(&f, &h, 5000);
    found_net(&f, &n, 5000);
    found_end(&f, 5000);
    CHECK_INT(f.net_count, 2);
    /* a name learned later fills in the address */
    found_begin(&f);
    n = mknet(0, "NoAddr", 9, 4, -71);
    found_net(&f, &n, 6000);
    found_end(&f, 6000);
    CHECK_INT(f.net_count, 2);
    CHECK(f.nets[0].has_bssid);
    CHECK_INT(f.nets[0].bssid[5], 9);
}

TEST(full_list_replaces_oldest_unheard) {
    found_init(&f);
    found_begin(&f);
    for(int i = 0; i < FOUND_NETS; i++) {
        Net n = mknet(i, "x", i, 1, -50 - i);
        found_net(&f, &n, (uint32_t)i * 10);
    }
    found_end(&f, 1000);
    CHECK_INT(f.net_count, FOUND_NETS);
    found_begin(&f);
    Net n = mknet(0, "new", 200, 1, -40);
    CHECK(found_net(&f, &n, 2000));
    CHECK_INT(f.net_count, FOUND_NETS);
    bool has0 = false;
    for(int i = 0; i < f.net_count; i++)
        if(f.nets[i].bssid[5] == 0) has0 = true;
    CHECK(!has0); /* seen at tick 0: the oldest, replaced */
    /* all heard this scan: nothing to replace */
    found_begin(&f);
    for(int i = 0; i < FOUND_NETS; i++) {
        Net m = mknet(i, "y", 100 + i, 1, -60);
        found_net(&f, &m, 3000);
    }
    Net extra = mknet(0, "extra", 250, 1, -30);
    CHECK(!found_net(&f, &extra, 3000));
    found_end(&f, 3000);
    CHECK_INT(f.net_count, FOUND_NETS);
}

TEST(device_on_unknown_network) {
    found_init(&f);
    found_begin(&f);
    CHECK(found_dev(&f, PHONE, 5, 0, 0)); /* list -c names a network we never listed */
    found_end(&f, 0);
    CHECK(found_net_of(&f, &f.devs[0]) == NULL);
    CHECK(found_fresh_dev(&f.devs[0]));
    found_begin(&f);
    CHECK(!found_fresh_dev(&f.devs[0]));
    found_end(&f, 0);
}

TEST(tick_wrap) {
    found_init(&f);
    found_begin(&f);
    Net a = mknet(0, "Casa", 1, 6, -52);
    found_net(&f, &a, 0xFFFFFF00u);
    found_end(&f, 0xFFFFFF00u);
    found_begin(&f);
    found_end(&f, 0x00000100u); /* 512 ms later, across the wrap */
    CHECK_INT(f.net_count, 1);
}

int main(void) {
    RUN(first_scan_adds_everything);
    RUN(second_scan_keeps_and_refreshes);
    RUN(same_device_moves_network);
    RUN(forgets_after_ten_minutes);
    RUN(hidden_and_nameless_merge);
    RUN(full_list_replaces_oldest_unheard);
    RUN(device_on_unknown_network);
    RUN(tick_wrap);
    DONE();
}
