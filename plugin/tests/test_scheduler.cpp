/*---------------------------------------------------------*\
| test_scheduler.cpp                                        |
|                                                           |
|   tests/test_color_sender.py, ported to SchedulerCore.    |
|   Deterministic: no OpenRGB, no LEDs, no clock.           |
|                                                           |
|   The Python tests for the raw SDK socket and the direct  |
|   HID keyboard have no counterpart: inside OpenRGB there  |
|   is no socket, and OpenRGB drives the keyboard itself.   |
\*---------------------------------------------------------*/

#include <cmath>
#include <cstdio>
#include <functional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "DeviceScheduler.h"
#include "KeyboardPatterns.h"

using namespace ambi;

static int failures = 0;
static int checks   = 0;

#define CHECK(cond) do { checks++; if(!(cond)) { failures++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while(0)

static bool AlmostEqual(double a, double b)
{
    /* unittest.assertAlmostEqual: round(a - b, 7) == 0 */
    return std::fabs(a - b) < 0.5e-7;
}

static RGBi C(int r, int g, int b)
{
    RGBi c;
    c.r = r;
    c.g = g;
    c.b = b;
    return c;
}

struct Sent
{
    double t;
    int    dev;
    RGBi   rgb;
};

struct Harness
{
    SchedulerCore     core;
    std::vector<Sent> sent;
    double            now          = 10.0;
    bool              drop_writes  = false;

    explicit Harness(bool sync = true)
    {
        std::vector<SchedEntry> plan;

        plan.push_back(SchedulerCore::MakeEntry(nullptr, 0, "slow",   200, 200));
        plan.push_back(SchedulerCore::MakeEntry(nullptr, 1, "medium",  80,  80));
        plan.push_back(SchedulerCore::MakeEntry(nullptr, 2, "fast",    10,  10));

        core.SetSync(sync);
        core.SetPlan(plan);
        core.SetBrightness(1.0);
        core.SetDispatch([this](const std::vector<SchedWrite>& writes, std::vector<SchedEntry*>& out)
        {
            if(drop_writes)
            {
                return;
            }

            for(const SchedWrite& write : writes)
            {
                sent.push_back({ now, write.first->id, write.second });
                out.push_back(write.first);
            }
        });
    }

    double Tick(double at)
    {
        now = at;
        return core.Tick(at);
    }

    double Tick(double at, const RGBi& rgb)
    {
        now = at;
        core.SetLatest(at, rgb);
        return core.Tick(at);
    }
};

static void test_first_frame_and_inflight_frame_use_one_color()
{
    Harness h;

    h.Tick(10, C(10, 20, 30));
    h.Tick(10.12, C(200, 150, 100));
    h.Tick(10.19);

    CHECK(h.sent.size() == 3);
    for(size_t i = 0; i < h.sent.size(); i++)
    {
        CHECK(h.sent[i].dev == (int)i);
        CHECK(h.sent[i].rgb == C(10, 20, 30));
        CHECK(AlmostEqual(h.sent[i].t + h.core.plan[h.sent[i].dev].lat, 10.2));
    }
}

static void test_stream_has_identical_sequences_and_bounded_cadence()
{
    Harness h;

    for(int i = 0; i < 2001; i++)
    {
        h.Tick(10 + i / 1000.0, C(i / 17, 50, 70));
    }

    /*-----------------------------------------------------*\
    | Drain the frozen cohort without starting another one  |
    \*-----------------------------------------------------*/
    h.core.SetSync(false);
    while(h.core.frame_active)
    {
        h.Tick(h.now + .001);
    }

    std::vector<std::vector<Sent>> per_device(3);
    for(const Sent& s : h.sent)
    {
        per_device[s.dev].push_back(s);
    }

    CHECK(per_device[0].size() > 5);
    CHECK(per_device[0].size() == per_device[1].size());
    CHECK(per_device[0].size() == per_device[2].size());

    for(size_t i = 0; i < per_device[0].size() && i < per_device[1].size() && i < per_device[2].size(); i++)
    {
        CHECK(per_device[0][i].rgb == per_device[1][i].rgb);
        CHECK(per_device[0][i].rgb == per_device[2][i].rgb);
    }

    for(const std::vector<Sent>& records : per_device)
    {
        for(size_t i = 1; i < records.size(); i++)
        {
            CHECK(records[i].t - records[i - 1].t >= .299);
        }
    }
}

static void test_skipped_first_write_is_retried_with_offsets_preserved()
{
    Harness h;

    h.drop_writes = true;
    h.Tick(10, C(20, 40, 60));
    CHECK(!h.core.plan[0].has_last);

    h.drop_writes = false;
    h.Tick(10.04, C(90, 90, 90));
    h.Tick(10.161);
    h.Tick(10.231);

    CHECK(h.sent.size() == 3);
    if(h.sent.size() == 3)
    {
        CHECK(h.sent[0].dev == 0 && h.sent[1].dev == 1 && h.sent[2].dev == 2);
        for(const Sent& s : h.sent)
        {
            CHECK(s.rgb == C(20, 40, 60));
        }
        CHECK(AlmostEqual(h.sent[2].t - h.sent[0].t, .191));
    }
}

static void test_idle_waits_for_keepalive_and_wakes_for_final_color()
{
    Harness h;

    h.Tick(10, C(1, 2, 3));
    h.Tick(10.12);
    h.Tick(10.19);

    CHECK(h.Tick(10.3) == 11);
    CHECK(h.sent.size() == 3);

    h.Tick(10.4, C(4, 5, 6));
    h.Tick(10.521);
    h.Tick(10.591);

    CHECK(h.sent.size() == 6);
    for(size_t i = 3; i < h.sent.size(); i++)
    {
        CHECK(h.sent[i].rgb == C(4, 5, 6));
    }
}

static void test_enabling_sync_drains_independent_writes()
{
    Harness h(false);

    h.Tick(10, C(10, 20, 30));
    h.core.SetSync(true);

    CHECK(AlmostEqual(h.Tick(10.05, C(20, 30, 40)), 10.3));
    CHECK(h.sent.size() == 3);

    h.Tick(10.3);
    CHECK(h.sent.back().dev == 0);
    CHECK(h.sent.back().rgb == C(20, 30, 40));
}

static void test_disabling_sync_finishes_current_cohort()
{
    Harness h;

    h.Tick(10, C(10, 20, 30));
    h.core.SetSync(false);
    h.Tick(10.12, C(200, 150, 100));
    h.Tick(10.19);

    CHECK(h.sent.size() == 3);
    for(const Sent& s : h.sent)
    {
        CHECK(s.rgb == C(10, 20, 30));
    }
}

static void test_failed_independent_write_does_not_suppress_retry()
{
    Harness h(false);

    h.drop_writes = true;
    h.Tick(10, C(10, 20, 30));
    for(const SchedEntry& e : h.core.plan)
    {
        CHECK(!e.has_last);
    }

    h.drop_writes = false;
    h.Tick(10.005);
    CHECK(h.sent.size() == 3);
}

static void test_sequential_msi_zones_align_midpoint_but_keep_full_busy_time()
{
    double latency, busy;

    DeviceTimingMs("MSI MYSTIC LIGHT", "MSI Mystic Light Device (761-byte)", { 0, 0, 60, 60 }, latency, busy);
    CHECK(latency == 138.75);
    CHECK(busy == 185.0);

    SchedEntry entry = SchedulerCore::MakeEntry(nullptr, 2, "MSI MYSTIC LIGHT", latency, busy);
    CHECK(AlmostEqual(entry.period, .2775));
}

static void test_latency_table_matches_device_names()
{
    CHECK(DeviceLatencyMs("Kingston Fury DDR5 DRAM") == 140.0);
    CHECK(DeviceLatencyMs("XPG Summoner Gaming Keyboard") == 31.0);
    CHECK(DeviceLatencyMs("Roccat Burst Pro") == 2.0);
    CHECK(DeviceLatencyMs("MSI MYSTIC LIGHT") == 185.0);
    CHECK(DeviceLatencyMs("Something Else") == DEFAULT_LATENCY_MS);

    double latency, busy;

    /* a non-761 MSI board keeps the table value for both */
    DeviceTimingMs("MSI MYSTIC LIGHT", "MSI Mystic Light Device (185-byte)", { 60, 60 }, latency, busy);
    CHECK(latency == 185.0 && busy == 185.0);

    /* a 761 board with every header at 0 LEDs as well */
    DeviceTimingMs("MSI MYSTIC LIGHT", "MSI Mystic Light Device (761-byte)", { 0, 0, 0, 0 }, latency, busy);
    CHECK(latency == 185.0 && busy == 185.0);
}

static void test_brightness_scales_like_python()
{
    Harness h(false);

    h.core.SetBrightness(0.55);
    h.Tick(10, C(255, 100, 3));
    CHECK(h.sent.size() == 3);
    /* int(255 * .55) = 140, int(100 * .55) = 55, int(3 * .55) = 1 */
    CHECK(h.sent[0].rgb == C(140, 55, 1));
}

static void test_new_plan_keeps_color_and_resends()
{
    Harness h(false);

    h.Tick(10, C(9, 9, 9));
    CHECK(h.sent.size() == 3);

    std::vector<SchedEntry> plan;
    plan.push_back(SchedulerCore::MakeEntry(nullptr, 0, "fast", 10, 10));
    h.core.SetPlan(plan);

    h.Tick(10.001);
    CHECK(h.sent.size() == 4);
    CHECK(h.sent.back().rgb == C(9, 9, 9));
}

static void test_force_refresh_resends_same_color()
{
    Harness h(false);

    h.Tick(10, C(120, 120, 120));
    CHECK(h.sent.size() == 3);

    /* Without ForceRefresh, an unchanged colour waits for keep-alive. */
    h.Tick(10.5);
    CHECK(h.sent.size() == 3);

    h.core.ForceRefresh();
    h.Tick(10.5);
    CHECK(h.sent.size() == 6);
    CHECK(h.sent.back().rgb == C(120, 120, 120));
}

static void test_compensate_led_color()
{
    LedChannelGain healthy = { 1.0, 1.0, 1.0 };
    CHECK(CompensateLedColor(C(255, 255, 255), healthy, 100) == C(255, 255, 255));

    LedChannelGain weak_red = { 0.2, 1.0, 1.0 };
    /* White saturates red at 255 -> G and B attenuate to preserve neutral white. */
    CHECK(CompensateLedColor(C(255, 255, 255), weak_red, 100) == C(255, 51, 51));
    /* Magenta saturates red -> blue scales down to match red output. */
    CHECK(CompensateLedColor(C(255, 0, 255), weak_red, 100) == C(255, 0, 51));
    /* Yellow saturates red -> green scales down to match red output. */
    CHECK(CompensateLedColor(C(255, 255, 0), weak_red, 100) == C(255, 51, 0));
    /* Pure green, blue and cyan need no red -> 100% untouched. */
    CHECK(CompensateLedColor(C(0, 255, 255), weak_red, 100) == C(0, 255, 255));
    CHECK(CompensateLedColor(C(0, 255, 0), weak_red, 100) == C(0, 255, 0));
    /* Pure red stays at max red. */
    CHECK(CompensateLedColor(C(255, 0, 0), weak_red, 100) == C(255, 0, 0));
    /* When red has headroom (30 / 0.2 = 150 <= 255), boost red directly with zero brightness loss. */
    CHECK(CompensateLedColor(C(30, 200, 200), weak_red, 100) == C(150, 200, 200));

    /* Strength > 100% strengthens attenuation; < 100% softens it. */
    CHECK(CompensateLedColor(C(255, 255, 255), weak_red, 200) == C(255, 26, 26));
    CHECK(CompensateLedColor(C(255, 255, 255), weak_red, 50)  == C(255, 102, 102));

    /* Dead red channel (0.0): keeps full brightness on every colour by substituting
       missing red brightness into working G/B channels on red/orange/crimson, while
       leaving already-bright colours (white, magenta, yellow, cyan) at full output. */
    LedChannelGain dead_red = { 0.0, 1.0, 1.0 };
    CHECK(CompensateLedColor(C(0, 0, 0),       dead_red, 100) == C(0, 0, 0));
    CHECK(CompensateLedColor(C(255, 255, 255), dead_red, 100) == C(255, 255, 255));
    CHECK(CompensateLedColor(C(255, 0, 255),   dead_red, 100) == C(255, 0, 255));
    CHECK(CompensateLedColor(C(255, 255, 0),   dead_red, 100) == C(255, 255, 0));
    CHECK(CompensateLedColor(C(0, 180, 220),   dead_red, 100) == C(0, 180, 220));
    /* Pure red, orange and crimson stay bright instead of going dark/dim. */
    CHECK(CompensateLedColor(C(255, 0, 0),     dead_red, 100) == C(255, 255, 255));
    CHECK(CompensateLedColor(C(100, 0, 0),     dead_red, 100) == C(100, 100, 100));
    CHECK(CompensateLedColor(C(255, 128, 0),   dead_red, 100) == C(255, 255, 127));
    CHECK(CompensateLedColor(C(255, 0, 80),    dead_red, 100) == C(255, 175, 255));
    /* Lowering strength to 50% halves the brightness substitution on pure red. */
    CHECK(CompensateLedColor(C(255, 0, 0),     dead_red, 50)  == C(255, 128, 128));
}

static void test_keyboard_patterns_hide_defect_keys()
{
    /* Code round-trip for every pattern. */
    for(int p = 0; p < (int)KeyboardPattern::Count; p++)
    {
        KeyboardPattern pat = (KeyboardPattern)p;
        CHECK(KeyboardPatternFromCode(KeyboardPatternCode(pat)) == pat);
    }
    CHECK(KeyboardPatternFromCode("unknown_pattern") == KeyboardPattern::None);

    const char* protected_keys[] = {
        "Key: F3", "Key: F4", "Key: 4", "Key: 5",
        "Key: R",  "Key: T",  "Key: G", "Key: B", "Key: I",
    };
    const RGBi inputs[] = {
        C(255, 0, 0), C(255, 255, 255), C(255, 128, 0),
        C(255, 0, 200), C(0, 255, 0), C(0, 0, 255), C(0, 0, 0),
    };

    /* Every active pattern must keep R == 0 and stay bright on all 9 affected keys. */
    for(int p = 1; p < (int)KeyboardPattern::Count; p++)
    {
        KeyboardPattern pat = (KeyboardPattern)p;

        for(const char* key : protected_keys)
        {
            double cx = 0.0, row = 0.0;
            CHECK(LookupAnsiKeyCoord(key, cx, row));

            for(const RGBi& inp : inputs)
            {
                RGBi out = EvaluateKeyboardPattern(pat, key, cx, row, inp, 1.0);
                CHECK(out.r == 0);
                if(inp == C(0, 0, 0))
                {
                    CHECK(out == C(0, 0, 0));
                }
                else
                {
                    CHECK(std::max(out.g, out.b) >= 95);
                }
            }
        }
    }

    /* Healthy stripe keys follow live Ambilight input on adaptive patterns. */
    double cx_w = 0.0, row_w = 0.0;
    CHECK(LookupAnsiKeyCoord("Key: W", cx_w, row_w));
    CHECK(EvaluateKeyboardPattern(KeyboardPattern::DiagonalAmbi, "Key: W", cx_w, row_w, C(255, 60, 10), 1.0) == C(255, 60, 10));
    CHECK(EvaluateKeyboardPattern(KeyboardPattern::VerticalAmbi, "Key: W", cx_w, row_w, C(255, 60, 10), 1.0) == C(255, 60, 10));

    /* Static patterns scale with brightness. */
    RGBi full = EvaluateKeyboardPattern(KeyboardPattern::WhiteCyanStripes, "Key: W", cx_w, row_w, C(255, 255, 255), 1.0);
    RGBi half = EvaluateKeyboardPattern(KeyboardPattern::WhiteCyanStripes, "Key: W", cx_w, row_w, C(255, 255, 255), 0.5);
    CHECK(full == C(255, 255, 255));
    CHECK(half == C(128, 128, 128));
}

static void test_capture_rate_follows_synced_devices()
{
    /* This PC: the MSI board's 185 ms x 1.5 = 277.5 ms between colours. */
    const double period = 0.2775;

    CHECK(AlmostEqual(CaptureInterval(1.0 / 60.0, period), period / 8));

    /* A lower FPS set by the user wins; so does any FPS without sync. */
    CHECK(AlmostEqual(CaptureInterval(1.0 / 20.0, period), 1.0 / 20.0));
    CHECK(AlmostEqual(CaptureInterval(1.0 / 60.0, 0.0), 1.0 / 60.0));

    /* Fast devices do not raise it, slow ones do not push it past the idle poll. */
    CHECK(AlmostEqual(CaptureInterval(1.0 / 60.0, 0.003), 1.0 / 60.0));
    CHECK(AlmostEqual(CaptureInterval(1.0 / 60.0, 5.0), DEEP_IDLE_INTERVAL));

    /* The colour the LEDs get is the same to within the 3-step send threshold: ease a
       black-to-white cut at both rates and compare at every synced update. */
    for(int smoothness : { 1, 30, 55, 100 })
    {
        double fast = 0.0, slow = 0.0, t_fast = 0.0, t_slow = 0.0, worst = 0.0;

        for(int update = 1; update <= 20; update++)
        {
            double at = update * period;

            for(double dt = 1.0 / 60.0; t_fast + dt <= at + 1e-9; t_fast += dt) { fast += (255.0 - fast) * SmoothAlpha(smoothness, dt); }
            for(double dt = period / 8; t_slow + dt <= at + 1e-9; t_slow += dt) { slow += (255.0 - slow) * SmoothAlpha(smoothness, dt); }

            /* what is left of the 60 FPS step at this instant */
            double fast_now = fast + (255.0 - fast) * (at - t_fast > 1e-9 ? SmoothAlpha(smoothness, at - t_fast) : 0.0);

            worst = std::max(worst, std::fabs(fast_now - slow));
        }

        CHECK(worst < 3.0);
    }
}

int main()
{
    struct { const char* name; std::function<void()> fn; } tests[] =
    {
        { "first_frame_and_inflight_frame_use_one_color",               test_first_frame_and_inflight_frame_use_one_color },
        { "stream_has_identical_sequences_and_bounded_cadence",         test_stream_has_identical_sequences_and_bounded_cadence },
        { "skipped_first_write_is_retried_with_offsets_preserved",      test_skipped_first_write_is_retried_with_offsets_preserved },
        { "idle_waits_for_keepalive_and_wakes_for_final_color",         test_idle_waits_for_keepalive_and_wakes_for_final_color },
        { "enabling_sync_drains_independent_writes",                    test_enabling_sync_drains_independent_writes },
        { "disabling_sync_finishes_current_cohort",                     test_disabling_sync_finishes_current_cohort },
        { "failed_independent_write_does_not_suppress_retry",           test_failed_independent_write_does_not_suppress_retry },
        { "sequential_msi_zones_align_midpoint_but_keep_full_busy_time", test_sequential_msi_zones_align_midpoint_but_keep_full_busy_time },
        { "latency_table_matches_device_names",                         test_latency_table_matches_device_names },
        { "brightness_scales_like_python",                              test_brightness_scales_like_python },
        { "new_plan_keeps_color_and_resends",                           test_new_plan_keeps_color_and_resends },
        { "force_refresh_resends_same_color",                           test_force_refresh_resends_same_color },
        { "compensate_led_color",                                       test_compensate_led_color },
        { "keyboard_patterns_hide_defect_keys",                         test_keyboard_patterns_hide_defect_keys },
        { "capture_rate_follows_synced_devices",                        test_capture_rate_follows_synced_devices },
    };

    for(auto& test : tests)
    {
        int before = failures;
        test.fn();
        printf("%s %s\n", failures == before ? "ok  " : "FAIL", test.name);
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
