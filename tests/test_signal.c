#include "t.h"
#include "../core/signal.h"

TEST(first_reading_is_taken_as_is) {
    Sig s;
    sig_reset(&s);
    CHECK(!s.has);
    sig_push(&s, -70, 1000, SigSmoothMedium);
    CHECK(s.has);
    CHECK_NEAR(s.value, -70, 0.01);
    CHECK_NEAR(s.peak, -70, 0.01);
}

TEST(smoothing_moves_part_way) {
    Sig s;
    sig_reset(&s);
    sig_push(&s, -70, 0, SigSmoothMedium);
    sig_push(&s, -50, 100, SigSmoothMedium); /* alpha 0.35 */
    CHECK_NEAR(s.value, -63, 0.01);
    Sig f;
    sig_reset(&f);
    sig_push(&f, -70, 0, SigSmoothLow);
    sig_push(&f, -50, 100, SigSmoothLow); /* alpha 0.6 */
    CHECK_NEAR(f.value, -58, 0.01);
}

TEST(peak_holds_and_resets) {
    Sig s;
    sig_reset(&s);
    sig_push(&s, -50, 0, SigSmoothLow);
    sig_push(&s, -80, 100, SigSmoothLow);
    CHECK_NEAR(s.peak, -50, 0.01);
    sig_reset_peak(&s);
    CHECK_NEAR(s.peak, s.value, 0.01);
}

TEST(lost_after_three_seconds) {
    Sig s;
    sig_reset(&s);
    CHECK(sig_lost(&s, 0)); /* never heard */
    sig_push(&s, -60, 1000, SigSmoothMedium);
    CHECK(!sig_lost(&s, 3999));
    CHECK(sig_lost(&s, 4001));
}

TEST(lost_survives_tick_wraparound) {
    Sig s;
    sig_reset(&s);
    sig_push(&s, -60, 0xFFFFFF00u, SigSmoothMedium);
    CHECK(!sig_lost(&s, 0x00000100u)); /* 512 ms later, after the counter wrapped */
}

TEST(bands) {
    CHECK_INT(sig_band(-40), SigBandHere);
    CHECK_INT(sig_band(-50), SigBandHere);
    CHECK_INT(sig_band(-51), SigBandClose);
    CHECK_INT(sig_band(-62), SigBandClose);
    CHECK_INT(sig_band(-63), SigBandNear);
    CHECK_INT(sig_band(-75), SigBandNear);
    CHECK_INT(sig_band(-76), SigBandFar);
    CHECK_STR(sig_band_name(SigBandHere), "HERE");
    CHECK_STR(sig_band_name(SigBandFar), "FAR");
}

TEST(trend) {
    Sig s;
    sig_reset(&s);
    for(int i = 0; i < 10; i++)
        sig_push(&s, -70, i * 100, SigSmoothLow);
    CHECK_INT(sig_trend(&s), SigTrendSteady); /* not enough history yet */
    for(int i = 0; i < 16; i++)
        sig_push(&s, -70, 1000 + i * 100, SigSmoothLow);
    CHECK_INT(sig_trend(&s), SigTrendSteady);
    for(int i = 0; i < 8; i++)
        sig_push(&s, -55, 3000 + i * 100, SigSmoothLow);
    CHECK_INT(sig_trend(&s), SigTrendWarmer);
    for(int i = 0; i < 16; i++)
        sig_push(&s, -85, 4000 + i * 100, SigSmoothLow);
    CHECK_INT(sig_trend(&s), SigTrendColder);
}

TEST(click_speed) {
    CHECK_INT(sig_click_ms(-30), 90);
    CHECK_INT(sig_click_ms(-60), 650);
    CHECK_INT(sig_click_ms(-95), 1200);
}

int main(void) {
    RUN(first_reading_is_taken_as_is);
    RUN(smoothing_moves_part_way);
    RUN(peak_holds_and_resets);
    RUN(lost_after_three_seconds);
    RUN(lost_survives_tick_wraparound);
    RUN(bands);
    RUN(trend);
    RUN(click_speed);
    DONE();
}
