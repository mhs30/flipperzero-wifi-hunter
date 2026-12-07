#include "t.h"
#include "../core/watch.h"

static MrDeauth frame(int ch, const char* src, const char* dst) {
    MrDeauth d = {.rssi = -60, .ch = ch};
    mr_parse_mac(src, d.src);
    mr_parse_mac(dst, d.dst);
    return d;
}

TEST(counts_per_channel) {
    Watch w;
    watch_reset(&w);
    MrDeauth a = frame(6, "A4:9D:12:F0:1B:6C", "FF:FF:FF:FF:FF:FF");
    MrDeauth b = frame(1, "7C:2A:31:9E:04:D1", "DA:A1:19:7C:2A:0E");
    watch_add(&w, &a, 0);
    watch_add(&w, &a, 10);
    watch_add(&w, &b, 20);
    CHECK_INT(w.per_channel[6], 2);
    CHECK_INT(w.per_channel[1], 1);
    CHECK_INT(w.total, 3);
    CHECK_INT(w.last_ch, 1);
}

TEST(ignores_bad_channels) {
    Watch w;
    watch_reset(&w);
    MrDeauth d = frame(0, "A4:9D:12:F0:1B:6C", "FF:FF:FF:FF:FF:FF");
    watch_add(&w, &d, 0);
    d.ch = 15;
    watch_add(&w, &d, 0);
    CHECK_INT(w.total, 0);
}

TEST(rate_is_last_second_only) {
    Watch w;
    watch_reset(&w);
    MrDeauth d = frame(6, "A4:9D:12:F0:1B:6C", "FF:FF:FF:FF:FF:FF");
    for(int i = 0; i < 20; i++)
        watch_add(&w, &d, 1000 + i * 40); /* 20 frames in 0.8 s */
    CHECK_INT(watch_rate(&w, 1800), 20);
    CHECK(watch_alarm(&w, 1800, 10));
    CHECK(!watch_alarm(&w, 1800, 21));
    CHECK_INT(watch_rate(&w, 3000), 0); /* a second of silence later */
    CHECK(!watch_alarm(&w, 3000, 10));
}

TEST(victims_are_distinct_and_skip_broadcast) {
    Watch w;
    watch_reset(&w);
    MrDeauth a = frame(6, "A4:9D:12:F0:1B:6C", "DA:A1:19:7C:2A:0E");
    MrDeauth b = frame(6, "A4:9D:12:F0:1B:6C", "B8:27:EB:41:0C:93");
    MrDeauth c = frame(6, "A4:9D:12:F0:1B:6C", "FF:FF:FF:FF:FF:FF");
    watch_add(&w, &a, 0);
    watch_add(&w, &a, 1);
    watch_add(&w, &b, 2);
    watch_add(&w, &c, 3);
    CHECK_INT(w.victim_count, 2);
    CHECK_INT(w.target[0], 0xA4);
}

TEST(victims_cap_at_limit) {
    Watch w;
    watch_reset(&w);
    char mac[18];
    for(int i = 0; i < 40; i++) {
        snprintf(mac, sizeof(mac), "02:00:00:00:00:%02X", i);
        MrDeauth d = frame(6, "A4:9D:12:F0:1B:6C", mac);
        watch_add(&w, &d, i);
    }
    CHECK_INT(w.victim_count, WATCH_VICTIMS);
}

int main(void) {
    RUN(counts_per_channel);
    RUN(ignores_bad_channels);
    RUN(rate_is_last_second_only);
    RUN(victims_are_distinct_and_skip_broadcast);
    RUN(victims_cap_at_limit);
    DONE();
}
