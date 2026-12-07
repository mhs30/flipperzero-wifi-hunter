#include "t.h"
#include <stdlib.h>
#include "../core/classify.h"
#include "../core/marauder.h"

/* In-memory reader over a record array. */
typedef struct {
    const uint8_t* data;
} Mem;
static bool mem_read(void* ctx, uint32_t i, uint8_t rec[OUI_REC]) {
    memcpy(rec, ((Mem*)ctx)->data + i * OUI_REC, OUI_REC);
    return true;
}
/* The generated SD-card file, read from disk like the app does. */
static uint8_t* bin;
static uint32_t bin_count;
static void load_bin(void) {
    FILE* f = fopen("files/oui.bin", "rb");
    if(!f) return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bin = malloc(n);
    if(fread(bin, 1, n, f) != (size_t)n) n = 0;
    fclose(f);
    bin_count = n / OUI_REC;
}
static DevInfo dev(const char* mac_s) {
    uint8_t mac[6];
    DevInfo d;
    Mem m = {bin};
    mr_parse_mac(mac_s, mac);
    classify_device(mac, mem_read, &m, bin_count, &d);
    return d;
}

TEST(binary_search) {
    const uint8_t recs[] = {0x00, 0x15, 0x5D, 1, 0x24, 0x0A, 0xC4, 2, 0xB8, 0x27, 0xEB, 3};
    Mem m = {recs};
    uint8_t id = 0, mac[6] = {0x24, 0x0A, 0xC4, 1, 2, 3};
    CHECK(oui_find(mem_read, &m, 3, mac, &id));
    CHECK_INT(id, 2);
    mac[0] = 0x00;
    mac[1] = 0x15;
    mac[2] = 0x5D;
    CHECK(oui_find(mem_read, &m, 3, mac, &id));
    CHECK_INT(id, 1);
    mac[0] = 0xB8;
    mac[1] = 0x27;
    mac[2] = 0xEB;
    CHECK(oui_find(mem_read, &m, 3, mac, &id));
    CHECK_INT(id, 3);
    mac[0] = 0x30;
    CHECK(!oui_find(mem_read, &m, 3, mac, &id));
    CHECK(!oui_find(mem_read, &m, 0, mac, &id));
}

TEST(generated_table_is_sorted_and_valid) {
    CHECK(bin_count > 2000);
    CHECK(bin_count * OUI_REC <= 16 * 1024); /* the app stays light on the SD card */
    for(uint32_t i = 0; i + 1 < bin_count; i++) {
        if(memcmp(bin + i * 4, bin + (i + 1) * 4, 3) >= 0) {
            CHECK(!"table not sorted");
            break;
        }
        if(bin[i * 4 + 3] >= maker_count) {
            CHECK(!"maker id out of range");
            break;
        }
    }
}

TEST(real_makers) {
    DevInfo d;
    d = dev("24:0A:C4:88:3F:12");
    CHECK_STR(d.maker, "Espressif");
    CHECK_INT(d.kind, KindSmartHome);
    CHECK(!d.random);
    d = dev("B8:27:EB:41:0C:93");
    CHECK_STR(d.maker, "Raspberry Pi");
    CHECK_INT(d.kind, KindComputer);
    d = dev("A4:C3:F0:11:22:33");
    CHECK_STR(d.maker, "Intel");
    CHECK_INT(d.kind, KindComputer);
    d = dev("3C:2A:F4:11:22:33");
    CHECK_STR(d.maker, "Brother");
    CHECK_INT(d.kind, KindPrinter);
    d = dev("00:15:5D:11:22:33");
    CHECK_STR(d.maker, "Microsoft");
    CHECK_INT(d.kind, KindComputer);
}

TEST(private_and_unknown) {
    DevInfo d = dev("DA:A1:19:7C:2A:0E");
    CHECK(d.random);
    CHECK_INT(d.kind, KindPersonal);
    CHECK(d.maker == NULL);
    d = dev("E8:AB:FA:11:22:33"); /* a real maker we don't classify */
    CHECK(!d.random);
    CHECK_INT(d.kind, KindUnknown);
    CHECK(d.maker == NULL);
}

TEST(kind_names) {
    CHECK_STR(kind_name(KindPersonal), "Phone/laptop");
    CHECK_STR(kind_name(KindComputer), "Laptop/PC");
    CHECK_STR(kind_name(KindSmartHome), "Smart home");
    CHECK_STR(kind_name(KindUnknown), "Unknown");
    CHECK_STR(kind_name(KindCount), "Unknown");
    for(int k = 0; k < KindCount; k++)
        CHECK(strlen(kind_name(k)) <= 12); /* fits the screen */
}

TEST(ssid_kinds) {
    CHECK_INT(classify_ssid("iPhone de Ana"), KindPhone);
    CHECK_INT(classify_ssid("AndroidAP_1234"), KindPhone);
    CHECK_INT(classify_ssid("Galaxy S23 1A2B"), KindPhone);
    CHECK_INT(classify_ssid("Redmi Note 12"), KindPhone);
    CHECK_INT(classify_ssid("DIRECT-7B-HP OfficeJet 8010"), KindPrinter);
    CHECK_INT(classify_ssid("DIRECT-xy-[TV] Samsung Q60"), KindTv);
    CHECK_INT(classify_ssid("ESP_3C1E0A"), KindSmartHome);
    CHECK_INT(classify_ssid("shelly1-A1B2C3"), KindSmartHome);
    CHECK_INT(classify_ssid("MOVISTAR_0A1B"), KindRouter);
    CHECK_INT(classify_ssid("Vodafone-C3B1"), KindRouter);
    CHECK_INT(classify_ssid("DIGIFIBRA-PLUS-x9"), KindRouter);
    CHECK_INT(classify_ssid("Casa"), KindUnknown);
    CHECK_INT(classify_ssid(""), KindUnknown);
}

int main(void) {
    load_bin();
    RUN(binary_search);
    RUN(generated_table_is_sorted_and_valid);
    RUN(real_makers);
    RUN(private_and_unknown);
    RUN(kind_names);
    RUN(ssid_kinds);
    DONE();
}
