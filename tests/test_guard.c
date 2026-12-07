#include "t.h"
#include "../core/guard.h"

static Guard g;
static void fresh(void) {
    guard_init(&g);
}

TEST(names_and_commands) {
    CHECK_STR(atk_name(AtkDeauth), "Deauth");
    CHECK_STR(atk_name(AtkTwin), "Evil twin");
    CHECK_STR(atk_command(AtkTwin), "sniffbeacon");
    CHECK_STR(atk_command(AtkSpam), "sniffbeacon");
    CHECK_STR(atk_command(AtkPine), "sniffpinescan");
    CHECK_STR(atk_command(AtkKarma), "sniffmultissid");
    CHECK_STR(atk_command(AtkSae), "sniffsae");
    CHECK_STR(atk_command(AtkPwn), "sniffpwn");
    CHECK_STR(atk_name(AtkCount), "?");
}

TEST(plan_one_kind_full_time) {
    AtkKind t[16];
    CHECK_INT(guard_plan(1u << AtkPine, t, 16), 1);
    CHECK_INT(t[0], AtkPine);
    CHECK_INT(guard_plan(0, t, 16), 0);
}

TEST(plan_shares_beacon_turn) {
    AtkKind t[16];
    CHECK_INT(guard_plan((1u << AtkTwin) | (1u << AtkSpam), t, 16), 1);
    CHECK_INT(t[0], AtkTwin);
}

TEST(plan_deauth_every_other_turn) {
    AtkKind t[16];
    uint32_t m = (1u << AtkDeauth) | (1u << AtkTwin) | (1u << AtkSpam) | (1u << AtkPine) |
                 (1u << AtkPwn);
    int n = guard_plan(m, t, 16);
    CHECK_INT(n, 6);
    CHECK_INT(t[0], AtkDeauth);
    CHECK_INT(t[1], AtkTwin);
    CHECK_INT(t[2], AtkDeauth);
    CHECK_INT(t[3], AtkPine);
    CHECK_INT(t[4], AtkDeauth);
    CHECK_INT(t[5], AtkPwn);
    CHECK_INT(guard_plan(m, t, 3), 3); /* respects cap */
    CHECK_INT(guard_plan(1u << AtkDeauth, t, 16), 1);
}

TEST(deauth_alarm_at_level_with_cooldown) {
    fresh();
    g.deauth_level = 5;
    Alarm a;
    for(int i = 0; i < 4; i++)
        guard_line(
            &g, AtkDeauth, "-61 Ch: 6 a4:9d:12:f0:1b:6c -> ff:ff:ff:ff:ff:ff", 1000 + i * 10);
    CHECK(!guard_take_alarm(&g, &a));
    guard_line(&g, AtkDeauth, "-58 Ch: 6 a4:9d:12:f0:1b:6c -> da:a1:19:7c:2a:0e", 1050);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkDeauth);
    CHECK_INT(a.ch, 6);
    CHECK_INT(a.rssi, -58);
    CHECK_INT(a.amount, 5);
    CHECK(a.has_mac);
    CHECK_INT(a.mac[0], 0xA4);
    CHECK(!guard_take_alarm(&g, &a)); /* taken */
    guard_line(&g, AtkDeauth, "-58 Ch: 6 a4:9d:12:f0:1b:6c -> da:a1:19:7c:2a:0e", 1060);
    CHECK(!guard_take_alarm(&g, &a)); /* cooldown */
    for(int i = 0; i < 6; i++)
        guard_line(&g, AtkDeauth, "-58 Ch: 6 a4:9d:12:f0:1b:6c -> da:a1:19:7c:2a:0e", 40000 + i);
    CHECK(guard_take_alarm(&g, &a)); /* after cooldown */
    CHECK(g.alarmed[AtkDeauth]);
}

TEST(deauth_lines_ignored_in_other_turns) {
    fresh();
    g.deauth_level = 1;
    Alarm a;
    guard_line(&g, AtkPine, "-61 Ch: 6 a4:9d:12:f0:1b:6c -> ff:ff:ff:ff:ff:ff", 1000);
    CHECK(!guard_take_alarm(&g, &a));
    CHECK_INT(g.events[AtkDeauth], 0);
}

TEST(evil_twin) {
    fresh();
    strcpy(g.your_ssid, "MIWIFI_Ab12");
    uint8_t mine[6] = {0x44, 0xaa, 0xbb, 0xcc, 0xdd, 0x64};
    guard_trust(&g, mine);
    guard_trust(&g, mine); /* no duplicate */
    CHECK_INT(g.trusted_count, 1);
    Alarm a;
    guard_line(&g, AtkTwin, "-65 Ch: 1 44:aa:bb:cc:dd:64 ESSID: MIWIFI_Ab12", 100);
    guard_line(&g, AtkTwin, "-80 Ch: 6 02:11:22:33:44:55 ESSID: Other", 110);
    CHECK(!guard_take_alarm(&g, &a));
    guard_line(&g, AtkTwin, "-40 Ch: 6 02:11:22:33:44:55 ESSID: MIWIFI_Ab12", 120);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkTwin);
    CHECK_INT(a.mac[0], 0x02);
    CHECK_INT(a.ch, 6);
    CHECK_STR(a.name, "MIWIFI_Ab12");
    CHECK_INT(g.suspect_count[AtkTwin], 1);
    /* same twin again: suspect updated, not added */
    guard_line(&g, AtkTwin, "-45 Ch: 6 02:11:22:33:44:55 ESSID: MIWIFI_Ab12", 200);
    CHECK_INT(g.suspect_count[AtkTwin], 1);
    CHECK_INT(g.suspects[AtkTwin][0].rssi, -45);
}

TEST(evil_twin_needs_your_wifi) {
    fresh();
    Alarm a;
    guard_line(&g, AtkTwin, "-40 Ch: 6 02:11:22:33:44:55 ESSID: ", 120);
    guard_line(&g, AtkTwin, "-40 Ch: 6 02:11:22:33:44:55 ESSID: x", 120);
    CHECK(!guard_take_alarm(&g, &a));
}

TEST(trusted_list_is_capped) {
    fresh();
    uint8_t m[6] = {2, 0, 0, 0, 0, 0};
    for(int i = 0; i < 10; i++) {
        m[5] = (uint8_t)i;
        guard_trust(&g, m);
    }
    CHECK_INT(g.trusted_count, GUARD_TRUSTED);
    m[5] = 0;
    CHECK(guard_is_trusted(&g, m));
}

static void beacon(int i, uint32_t t) {
    char l[96];
    snprintf(l, sizeof(l), "-70 Ch: 1 02:00:00:00:%02x:%02x ESSID: spam-%d", i / 256, i % 256, i);
    guard_line(&g, AtkSpam, l, t);
}

TEST(beacon_spam_after_learning) {
    fresh();
    g.spam_level = 20;
    Alarm a;
    /* while learning, many names are fine (a busy street) */
    for(int i = 0; i < 40; i++)
        beacon(i, 1000 + i);
    guard_tick(&g, AtkSpam, 5000, 6000);
    CHECK(!guard_take_alarm(&g, &a));
    guard_tick(&g, AtkSpam, 5000, 11000); /* learning over */
    for(int i = 0; i < 40; i++)
        beacon(i, 11000 + i); /* known names: quiet */
    CHECK(!guard_take_alarm(&g, &a));
    for(int i = 100; i < 119; i++)
        beacon(i, 12000 + i);
    CHECK(!guard_take_alarm(&g, &a));
    beacon(119, 12500);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkSpam);
    CHECK_INT(a.amount, 20);
}

TEST(beacon_spam_window_slides) {
    fresh();
    g.spam_level = 20;
    Alarm a;
    guard_tick(&g, AtkSpam, SPAM_LEARN_MS, 1000);
    /* one new name a second never reaches 20 in 10 s */
    for(int s = 0; s < 40; s++)
        beacon(1000 + s, 2000 + s * 1000);
    CHECK(!guard_take_alarm(&g, &a));
}

TEST(beacon_names_table_full_relearns) {
    fresh();
    g.spam_level = 1000;
    guard_tick(&g, AtkSpam, SPAM_LEARN_MS, 1000);
    for(int i = 0; i < GUARD_NAMES + 5; i++)
        beacon(i, 2000);
    CHECK(g.name_count <= GUARD_NAMES);
}

TEST(pineapple_and_karma) {
    fresh();
    Alarm a;
    guard_line(
        &g, AtkPine, "MAC: 00:13:37:A1:B2:C3 CH: 6 RSSI: -50 DET: SUSP_OUI SSID: FreeWiFi", 500);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkPine);
    CHECK_INT(a.mac[2], 0x37);
    CHECK_STR(a.name, "FreeWiFi");
    CHECK_INT(a.ch, 6);
    guard_line(
        &g, AtkKarma, "MAC: 02:AA:BB:CC:DD:EE CH: 1 RSSI: -62 SSIDs: 7 SSID: Airport WiFi", 600);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkKarma);
    CHECK_INT(a.amount, 7);
    CHECK_INT(g.suspect_count[AtkKarma], 1);
    CHECK_INT(g.suspects[AtkKarma][0].ssids, 7);
    /* a suspect line in the wrong turn is ignored */
    guard_line(&g, AtkSpam, "MAC: 02:AA:BB:CC:DD:EF CH: 1 RSSI: -62 SSIDs: 7 SSID: x", 700);
    CHECK_INT(g.suspect_count[AtkKarma], 1);
}

TEST(suspects_capped) {
    fresh();
    char l[128];
    for(int i = 0; i < 20; i++) {
        snprintf(l, sizeof(l), "MAC: 02:AA:BB:CC:DD:%02X CH: 1 RSSI: -62 SSIDs: 7 SSID: x", i);
        guard_line(&g, AtkKarma, l, 100 + i);
    }
    CHECK_INT(g.suspect_count[AtkKarma], GUARD_SUSPECTS);
}

TEST(sae_flood) {
    fresh();
    g.sae_level = 10;
    Alarm a;
    for(int i = 0; i < 9; i++)
        guard_line(&g, AtkSae, "02:11:22:33:44:55 -> 44:aa:bb:cc:dd:64 Frame Len: 120", 1000 + i);
    CHECK(!guard_take_alarm(&g, &a));
    CHECK_INT(guard_sae_rate(&g, 1010), 9);
    guard_line(&g, AtkSae, "02:11:22:33:44:56 -> 44:aa:bb:cc:dd:64", 1020);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkSae);
    CHECK_INT(a.mac[0], 0x44);
    CHECK_INT(a.amount, 10);
    CHECK_INT(guard_sae_rate(&g, 5000), 0);
}

TEST(pwnagotchi) {
    fresh();
    Alarm a;
    guard_line(&g, AtkPwn, "Name: pwnagotchi", 100);
    CHECK(guard_take_alarm(&g, &a));
    CHECK_INT(a.kind, AtkPwn);
    CHECK_STR(a.name, "pwnagotchi");
    CHECK(!a.has_mac);
    guard_line(&g, AtkPwn, "Pwnd #: 12", 110);
    CHECK_INT(g.suspects[AtkPwn][0].ssids, 12);
    /* "Name:" outside a pwn turn is the settings listing */
    fresh();
    guard_line(&g, AtkTwin, "Name: ChanHop", 100);
    CHECK(!guard_take_alarm(&g, &a));
}

TEST(clear_keeps_settings) {
    fresh();
    strcpy(g.your_ssid, "x");
    g.deauth_level = 7;
    g.events[AtkPine] = 3;
    guard_clear_state(&g);
    CHECK_STR(g.your_ssid, "x");
    CHECK_INT(g.deauth_level, 7);
    CHECK_INT(g.events[AtkPine], 0);
}

int main(void) {
    RUN(names_and_commands);
    RUN(plan_one_kind_full_time);
    RUN(plan_shares_beacon_turn);
    RUN(plan_deauth_every_other_turn);
    RUN(deauth_alarm_at_level_with_cooldown);
    RUN(deauth_lines_ignored_in_other_turns);
    RUN(evil_twin);
    RUN(evil_twin_needs_your_wifi);
    RUN(trusted_list_is_capped);
    RUN(beacon_spam_after_learning);
    RUN(beacon_spam_window_slides);
    RUN(beacon_names_table_full_relearns);
    RUN(pineapple_and_karma);
    RUN(suspects_capped);
    RUN(sae_flood);
    RUN(pwnagotchi);
    RUN(clear_keeps_settings);
    DONE();
}
