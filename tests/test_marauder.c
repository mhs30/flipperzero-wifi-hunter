#include "t.h"
#include "../core/marauder.h"

typedef struct {
    char lines[8][MR_LINE_MAX];
    int n;
} Got;
static void collect(const char* line, void* ctx) {
    Got* g = ctx;
    if(g->n < 8) strcpy(g->lines[g->n++], line);
}

TEST(linebuf_splits_and_strips_cr) {
    MrLineBuf lb;
    Got g = {0};
    mr_linebuf_reset(&lb);
    const char* in = "first\r\nsec";
    mr_linebuf_feed(&lb, (const uint8_t*)in, strlen(in), collect, &g);
    CHECK_INT(g.n, 1);
    CHECK_STR(g.lines[0], "first");
    const char* more = "ond\n\n\r\nthird\n";
    mr_linebuf_feed(&lb, (const uint8_t*)more, strlen(more), collect, &g);
    CHECK_INT(g.n, 3);
    CHECK_STR(g.lines[1], "second");
    CHECK_STR(g.lines[2], "third");
}

TEST(linebuf_cuts_overlong_lines_safely) {
    MrLineBuf lb;
    Got g = {0};
    mr_linebuf_reset(&lb);
    char big[400];
    memset(big, 'x', sizeof(big));
    big[399] = '\n';
    mr_linebuf_feed(&lb, (const uint8_t*)big, sizeof(big), collect, &g);
    CHECK_INT(g.n, 1);
    CHECK_INT(strlen(g.lines[0]), MR_LINE_MAX - 1);
    const char* next = "ok\n";
    mr_linebuf_feed(&lb, (const uint8_t*)next, 3, collect, &g);
    CHECK_INT(g.n, 2);
    CHECK_STR(g.lines[1], "ok");
}

TEST(linebuf_ignores_nul_bytes) {
    MrLineBuf lb;
    Got g = {0};
    mr_linebuf_reset(&lb);
    const uint8_t in[] = {'a', 0, 'b', '\n'};
    mr_linebuf_feed(&lb, in, sizeof(in), collect, &g);
    CHECK_INT(g.n, 1);
    CHECK_STR(g.lines[0], "ab");
}

TEST(linebuf_drops_prompt_prefix) {
    MrLineBuf lb;
    Got g = {0};
    mr_linebuf_reset(&lb);
    const char* in = "> -78 Ch: 9 x\n> \n>x\n";
    mr_linebuf_feed(&lb, (const uint8_t*)in, strlen(in), collect, &g);
    CHECK_INT(g.n, 2);
    CHECK_STR(g.lines[0], "-78 Ch: 9 x");
    CHECK_STR(g.lines[1], ">x");
}

TEST(foxhunt_line) {
    MrFoxhunt f;
    CHECK(mr_parse_foxhunt("MOVISTAR_0A1B RSSI: -44", &f));
    CHECK_STR(f.name, "MOVISTAR_0A1B");
    CHECK_INT(f.rssi, -44);
    CHECK(mr_parse_foxhunt(
        "My RSSI: home RSSI: -71", &f)); /* name containing the marker: split on the last one */
    CHECK_STR(f.name, "My RSSI: home");
    CHECK_INT(f.rssi, -71);
    CHECK(mr_parse_foxhunt("a4:9d:12:f0:1b:6c RSSI: -90", &f));
    CHECK_INT(f.rssi, -90);
    CHECK(!mr_parse_foxhunt("RSSI: abc", &f));
    CHECK(!mr_parse_foxhunt("Fox Hunt started", &f));
    CHECK(!mr_parse_foxhunt("x RSSI: 5", &f)); /* positive dBm is not a reading */
    CHECK(!mr_parse_foxhunt("x RSSI: -500", &f)); /* out of range */
    CHECK(!mr_parse_foxhunt("    RSSI: -57", &f)); /* the RSSI line of "info -a" */
}

TEST(deauth_line) {
    MrDeauth d;
    CHECK(mr_parse_deauth("-61 Ch: 6 a4:9d:12:f0:1b:6c -> ff:ff:ff:ff:ff:ff ", &d));
    CHECK_INT(d.rssi, -61);
    CHECK_INT(d.ch, 6);
    CHECK_INT(d.src[0], 0xA4);
    CHECK_INT(d.src[5], 0x6C);
    CHECK(mr_mac_is_broadcast(d.dst));
    CHECK(mr_parse_deauth("-80 Ch: 13 A4:9D:12:F0:1B:6C -> DA:A1:19:7C:2A:0E", &d));
    CHECK_INT(d.ch, 13);
    CHECK(!mr_mac_is_broadcast(d.dst));
    CHECK(!mr_parse_deauth("-61 Ch: 99 a4:9d:12:f0:1b:6c -> ff:ff:ff:ff:ff:ff", &d));
    CHECK(!mr_parse_deauth("Starting Deauth sniff", &d));
    CHECK(!mr_parse_deauth("-61 Ch: 6 a4:9d:12:f0:1b -> ff:ff:ff:ff:ff:ff", &d));
}

TEST(ap_line) {
    MrAp a;
    CHECK(mr_parse_ap("[0][CH:6] MOVISTAR_0A1B -48", &a));
    CHECK_INT(a.index, 0);
    CHECK_INT(a.ch, 6);
    CHECK_STR(a.essid, "MOVISTAR_0A1B");
    CHECK_INT(a.rssi, -48);
    CHECK(!a.selected);
    CHECK(mr_parse_ap("[12][CH:11] DIRECT-HP Laser -63 (selected)", &a));
    CHECK_INT(a.index, 12);
    CHECK_STR(a.essid, "DIRECT-HP Laser");
    CHECK_INT(a.rssi, -63);
    CHECK(a.selected);
    CHECK(mr_parse_ap("[3][CH:1]  -70", &a)); /* hidden network: empty name */
    CHECK_STR(a.essid, "");
    CHECK_INT(a.rssi, -70);
    CHECK(!mr_parse_ap("[x][CH:1] a -70", &a));
    CHECK(!mr_parse_ap("Scanning...", &a));
}

TEST(ap_name_is_truncated_not_overflowed) {
    MrAp a;
    char line[200];
    snprintf(line, sizeof(line), "[1][CH:1] %s -50", "0123456789012345678901234567890123456789");
    CHECK(mr_parse_ap(line, &a));
    CHECK_INT(strlen(a.essid), MR_ESSID_MAX - 1);
    CHECK_INT(a.rssi, -50);
}

TEST(station_lines) {
    int ap = -1, sta = -1;
    uint8_t mac[6];
    bool sel = true;
    CHECK(mr_parse_sta_header("[3] Casa -55:", &ap));
    CHECK_INT(ap, 3);
    CHECK(mr_parse_sta_header("[4]  -70:", &ap));
    CHECK_INT(ap, 4);
    CHECK(!mr_parse_sta_header("  [7] da:a1:19:7c:2a:0e", &ap));
    CHECK(mr_parse_sta("  [7] da:a1:19:7c:2a:0e", &sta, mac, &sel));
    CHECK_INT(sta, 7);
    CHECK_INT(mac[0], 0xDA);
    CHECK(!sel);
    CHECK(mr_mac_is_random(mac));
    CHECK(mr_parse_sta("  [8] b8:27:eb:41:0c:93 (selected)", &sta, mac, &sel));
    CHECK(sel);
    CHECK(!mr_mac_is_random(mac));
    CHECK(!mr_parse_sta("[3] Casa -55:", &sta, mac, &sel));
}

/* Lines below are copied from the real board (Marauder v1.21.1), addresses replaced. */
TEST(beacon_line) {
    MrBeacon b;
    CHECK(mr_parse_beacon("-65 Ch: 1 44:aa:bb:cc:dd:64 ESSID: MIWIFI_Ab12", &b));
    CHECK_INT(b.rssi, -65);
    CHECK_INT(b.ch, 1);
    CHECK_INT(b.bssid[0], 0x44);
    CHECK_INT(b.bssid[5], 0x64);
    CHECK_STR(b.essid, "MIWIFI_Ab12");
    CHECK(mr_parse_beacon("-87 Ch: 11 44:aa:bb:cc:dd:64 ESSID: Ann\xe2\x80\x99s ", &b));
    CHECK_STR(b.essid, "Ann\xe2\x80\x99s"); /* trailing space dropped */
    CHECK(mr_parse_beacon("-70 Ch: 6 44:aa:bb:cc:dd:64 ESSID: ", &b));
    CHECK_STR(b.essid, "");
    CHECK(!mr_parse_beacon("-61 Ch: 6 a4:9d:12:f0:1b:6c -> ff:ff:ff:ff:ff:ff", &b));
    CHECK(!mr_parse_beacon("StartingBeacon sniff. Stop with stopscan", &b));
    CHECK(!mr_parse_beacon("-70 Ch: 99 44:aa:bb:cc:dd:64 ESSID: x", &b));
}

TEST(scan_ap_line) {
    MrBeacon b;
    CHECK(mr_parse_scan_ap(
        "-78 Ch: 9 44:aa:bb:cc:dd:64 ESSID: Abcdefghijklmnopqrstuvwxyz012345 11 05 ", &b));
    CHECK_INT(b.ch, 9);
    CHECK_STR(b.essid, "Abcdefghijklmnopqrstuvwxyz012345");
    CHECK(mr_parse_scan_ap("-83 Ch: 11 44:aa:bb:cc:dd:64 ESSID: Ann\xe2\x80\x99s 31 14 ", &b));
    CHECK_STR(b.essid, "Ann\xe2\x80\x99s");
    CHECK(mr_parse_scan_ap("-90 Ch: 11 44:aa:bb:cc:dd:64 ESSID: MOVISTAR-WIFI6-0A1B 31 1C ", &b));
    CHECK_STR(b.essid, "MOVISTAR-WIFI6-0A1B");
    /* hidden network: Marauder prints the BSSID as the name; we keep it empty */
    CHECK(mr_parse_scan_ap("-70 Ch: 6 44:aa:bb:cc:dd:64 ESSID:  44:aa:bb:cc:dd:64 31 14 ", &b));
    CHECK_STR(b.essid, "");
    CHECK(!mr_parse_scan_ap("2: sta: 70:77:81:00:00:01 -> ap: 44:aa:bb:cc:dd:64", &b));
}

TEST(scan_station_line) {
    uint8_t sta[6], ap[6];
    CHECK(mr_parse_scan_sta("2: sta: 70:77:81:00:00:01 -> ap: 44:aa:bb:cc:dd:64", sta, ap));
    CHECK_INT(sta[0], 0x70);
    CHECK_INT(ap[0], 0x44);
    CHECK(mr_parse_scan_sta("13: ap: 44:aa:bb:cc:dd:64 -> sta: 70:77:81:00:00:01", sta, ap));
    CHECK_INT(sta[5], 0x01);
    CHECK_INT(ap[5], 0x64);
    CHECK(!mr_parse_scan_sta("2: sta: 70:77:81:00:00 -> ap: 44:aa:bb:cc:dd:64", sta, ap));
    CHECK(!mr_parse_scan_sta("sta: 70:77:81:00:00:01 -> ap: 44:aa:bb:cc:dd:64", sta, ap));
}

TEST(info_block) {
    MrApInfo i;
    memset(&i, 0, sizeof(i));
    CHECK(mr_parse_info_line("   ESSID: MIWIFI_Ab12", &i));
    CHECK(i.first_field);
    CHECK_STR(i.essid, "MIWIFI_Ab12");
    CHECK(mr_parse_info_line("   BSSID: 44:aa:bb:cc:dd:64", &i));
    CHECK(!i.first_field);
    CHECK(i.has_bssid);
    CHECK_INT(i.bssid[0], 0x44);
    CHECK(mr_parse_info_line(" Channel: 1", &i));
    CHECK_INT(i.ch, 1);
    CHECK(mr_parse_info_line("    RSSI: -54", &i));
    CHECK_INT(i.rssi, -54);
    CHECK(mr_parse_info_line("  Frames: 10", &i));
    CHECK_INT(i.frames, 10);
    CHECK(mr_parse_info_line("Stations: 1", &i));
    CHECK_INT(i.stations, 1);
    CHECK(mr_parse_info_line("   Brand: Sagemcom", &i));
    CHECK_STR(i.brand, "Sagemcom");
    CHECK(mr_parse_info_line("   Brand: ", &i));
    CHECK_STR(i.brand, "");
    CHECK(!mr_parse_info_line("Complete EAPOL: FALSE", &i));
    CHECK(mr_parse_info_line("Security: WPA2", &i));
    CHECK_STR(i.security, "WPA2");
    CHECK(!mr_parse_info_line("> ", &i));
    CHECK(!mr_parse_info_line("#info -a 6", &i));
}

TEST(suspect_lines) {
    MrSuspect s;
    CHECK(mr_parse_suspect(
        "MAC: 00:13:37:A1:B2:C3 CH: 6 RSSI: -50 DET: SUSP_OUI SSID: FreeWiFi", &s));
    CHECK_INT(s.mac[0], 0x00);
    CHECK_INT(s.mac[2], 0x37);
    CHECK_INT(s.ch, 6);
    CHECK_INT(s.rssi, -50);
    CHECK_STR(s.det, "SUSP_OUI");
    CHECK_STR(s.ssid, "FreeWiFi");
    CHECK_INT(s.ssids, 0);
    CHECK(
        mr_parse_suspect("MAC: 00:13:37:A1:B2:C3 CH: 11 RSSI: -71 DET: TAG+SUSP_CAP SSID: ", &s));
    CHECK_STR(s.det, "TAG+SUSP_CAP");
    CHECK_STR(s.ssid, "");
    CHECK(mr_parse_suspect(
        "MAC: 02:AA:BB:CC:DD:EE CH: 1 RSSI: -62 SSIDs: 7 SSID: Airport WiFi", &s));
    CHECK_INT(s.ssids, 7);
    CHECK_STR(s.det, "");
    CHECK_STR(s.ssid, "Airport WiFi");
    CHECK(!mr_parse_suspect("MAC: 02:AA:BB:CC:DD CH: 1 RSSI: -62 SSIDs: 7 SSID: x", &s));
    CHECK(!mr_parse_suspect("Name: ChanHop", &s));
}

TEST(sae_line) {
    uint8_t a[6], b[6];
    CHECK(mr_parse_sae("02:11:22:33:44:55 -> 44:aa:bb:cc:dd:64 ACT: 01 02 Frame Len: 120", a, b));
    CHECK_INT(a[0], 0x02);
    CHECK_INT(b[5], 0x64);
    CHECK(mr_parse_sae("02:11:22:33:44:55 -> 44:aa:bb:cc:dd:64", a, b));
    CHECK(!mr_parse_sae("-61 Ch: 6 a4:9d:12:f0:1b:6c -> ff:ff:ff:ff:ff:ff", a, b));
    CHECK(!mr_parse_sae("StartingCommit sniff. Stop with stopscan", a, b));
}

TEST(pwn_lines) {
    char name[MR_ESSID_MAX];
    int n = -1;
    CHECK(mr_parse_pwn_name("Name: pwnagotchi", name));
    CHECK_STR(name, "pwnagotchi");
    CHECK(!mr_parse_pwn_name("Pwnd #: 3", name));
    CHECK(mr_parse_pwn_count("Pwnd #: 12", &n));
    CHECK_INT(n, 12);
    CHECK(!mr_parse_pwn_count("Pwnd #: x", &n));
}

TEST(setting_value) {
    bool v = false;
    CHECK(mr_parse_setting_value("Value: true", &v));
    CHECK(v);
    CHECK(mr_parse_setting_value("Value: false", &v));
    CHECK(!v);
    CHECK(!mr_parse_setting_value("Value: ", &v));
    CHECK(!mr_parse_setting_value("Type: bool", &v));
}

int main(void) {
    RUN(linebuf_splits_and_strips_cr);
    RUN(linebuf_cuts_overlong_lines_safely);
    RUN(linebuf_ignores_nul_bytes);
    RUN(linebuf_drops_prompt_prefix);
    RUN(foxhunt_line);
    RUN(deauth_line);
    RUN(ap_line);
    RUN(ap_name_is_truncated_not_overflowed);
    RUN(station_lines);
    RUN(beacon_line);
    RUN(scan_ap_line);
    RUN(scan_station_line);
    RUN(info_block);
    RUN(suspect_lines);
    RUN(sae_line);
    RUN(pwn_lines);
    RUN(setting_value);
    DONE();
}
