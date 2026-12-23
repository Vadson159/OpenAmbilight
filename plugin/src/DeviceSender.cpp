/*---------------------------------------------------------*\
| DeviceSender.cpp                                          |
\*---------------------------------------------------------*/

#include "DeviceSender.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>

#include "Log.h"
#include "RGBController.h"
#include "ScreenGrabber.h"

namespace ambi
{

static std::string LowerCopy(const std::string& name)
{
    std::string lowered = name;

    for(char& c : lowered)
    {
        c = (char)std::tolower((unsigned char)c);
    }

    return lowered;
}

static bool ContainsDirect(const std::string& name)
{
    return LowerCopy(name).find("direct") != std::string::npos;
}

DeviceSender::DeviceSender()
{
    core.SetDispatch([this](const std::vector<SchedWrite>& writes, std::vector<SchedEntry*>& sent)
    {
        Dispatch(writes, sent);
    });
}

DeviceSender::~DeviceSender()
{
    Stop();
}

void DeviceSender::SetControllers(const std::vector<RGBController*>& controllers)
{
    std::vector<SchedEntry> plan;

    for(RGBController* controller : controllers)
    {
        std::vector<unsigned int> zone_leds;

        for(const zone& z : controller->zones)
        {
            zone_leds.push_back(z.leds_count);
        }

        double latency_ms, busy_ms;

        DeviceTimingMs(controller->name, controller->description, zone_leds, latency_ms, busy_ms);
        plan.push_back(SchedulerCore::MakeEntry(controller, (int)plan.size(), controller->name, latency_ms, busy_ms));
    }

    std::lock_guard<std::mutex> lock(mutex);

    core.SetPlan(plan);
    left_alone.clear();
    RebuildCalibrationLocked();

    if(running)
    {
        int switched = EnsureDirectModeLocked();

        if(switched > 0)
        {
            Log("Switched %d device(s) to Direct mode", switched);
        }

        wake = true;
        cv.notify_one();
    }
}

int DeviceSender::EnsureDirectModeLocked()
{
    int switched = 0;

    for(SchedEntry& entry : core.plan)
    {
        RGBController* controller = (RGBController*)entry.target;
        int            active     = controller->active_mode;

        /*-------------------------------------------------*\
        | Direct mode is what makes per-frame colour        |
        | possible. Changing mode is a controller-side      |
        | switch that can swallow colours for up to a       |
        | second, so only touch a device not there yet.     |
        \*-------------------------------------------------*/
        if(active >= 0 && active < (int)controller->modes.size() && ContainsDirect(controller->modes[active].name))
        {
            continue;
        }

        for(size_t mode_idx = 0; mode_idx < controller->modes.size(); mode_idx++)
        {
            if(ContainsDirect(controller->modes[mode_idx].name))
            {
                controller->SetMode((int)mode_idx);
                switched++;
                break;
            }
        }
    }

    return switched;
}

int DeviceSender::EnsureDirectMode()
{
    std::lock_guard<std::mutex> lock(mutex);
    return EnsureDirectModeLocked();
}

void DeviceSender::Start(bool sync, double brightness)
{
    Stop();

    std::lock_guard<std::mutex> lock(mutex);

    core.SetSync(sync);
    core.SetBrightness(brightness);
    core.Reset();

    stopping = false;
    wake     = false;
    running  = true;
    worker   = std::thread(&DeviceSender::Run, this);
}

void DeviceSender::Stop()
{
    {
        std::lock_guard<std::mutex> lock(mutex);

        if(!worker.joinable())
        {
            return;
        }

        stopping = true;
        cv.notify_one();
    }

    worker.join();

    std::lock_guard<std::mutex> lock(mutex);
    running = false;
}

bool DeviceSender::Running() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return running;
}

void DeviceSender::Send(const RGBi& rgb)
{
    std::lock_guard<std::mutex> lock(mutex);

    core.SetLatest(NowSeconds(), rgb);
    wake = true;
    cv.notify_one();
}

void DeviceSender::SetSync(bool sync)
{
    std::lock_guard<std::mutex> lock(mutex);

    if(core.GetSync() != sync)
    {
        core.SetSync(sync);
        wake = true;
        cv.notify_one();
    }
}

double DeviceSender::SyncPeriod() const
{
    std::lock_guard<std::mutex> lock(mutex);

    return core.GetSync() ? core.FramePeriod() : 0.0;
}

void DeviceSender::SetBrightness(double brightness)
{
    std::lock_guard<std::mutex> lock(mutex);

    bool changed = std::fabs(core.GetBrightness() - brightness) > 1e-4;
    core.SetBrightness(brightness);

    if(changed && kb_fix.pattern != KeyboardPattern::None)
    {
        core.ForceRefresh();

        if(running)
        {
            wake = true;
            cv.notify_one();
        }
    }
}

void DeviceSender::SetKeyboardLedFix(const KeyboardLedFixConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);

    if(kb_fix == config)
    {
        return;
    }

    kb_fix = config;
    RebuildCalibrationLocked();
    core.ForceRefresh();

    if(running)
    {
        wake = true;
        cv.notify_one();
    }
}

void DeviceSender::RebuildCalibrationLocked()
{
    led_overrides.clear();
    keyboard_layouts.clear();

    std::string filter_lower = LowerCopy(kb_fix.device_filter);

    std::unordered_map<std::string, LedChannelGain> lowered_cal;

    for(const auto& kv : kb_fix.calibration)
    {
        lowered_cal[LowerCopy(kv.first)] = kv.second;
    }

    for(const SchedEntry& entry : core.plan)
    {
        RGBController* controller = (RGBController*)entry.target;

        if(!controller)
        {
            continue;
        }

        bool matches_filter = filter_lower.empty()
                           || LowerCopy(controller->name).find(filter_lower) != std::string::npos;

        if(matches_filter && !lowered_cal.empty())
        {
            std::vector<LedOverride> list;

            for(size_t led_idx = 0; led_idx < controller->leds.size(); led_idx++)
            {
                auto it = lowered_cal.find(LowerCopy(controller->leds[led_idx].name));

                if(it != lowered_cal.end())
                {
                    list.push_back({ led_idx, it->second });
                }
            }

            if(!list.empty())
            {
                led_overrides[controller] = std::move(list);
            }
        }

        bool is_keyboard = (controller->type == DEVICE_TYPE_KEYBOARD)
                        || (!filter_lower.empty() && matches_filter);

        if(is_keyboard && !controller->leds.empty())
        {
            std::unordered_map<unsigned int, std::pair<double, double>> matrix_coords;

            for(const zone& z : controller->zones)
            {
                if(z.matrix_map != NULL && z.matrix_map->map != NULL
                   && z.matrix_map->width > 0 && z.matrix_map->height > 0)
                {
                    unsigned int w = z.matrix_map->width;
                    unsigned int h = z.matrix_map->height;

                    for(unsigned int r = 0; r < h; r++)
                    {
                        for(unsigned int c = 0; c < w; c++)
                        {
                            unsigned int idx = z.matrix_map->map[r * w + c];

                            if(idx != 0xFFFFFFFFu && idx < controller->leds.size())
                            {
                                double mx = (w > 1) ? ((double)c * 22.0 / (double)(w - 1)) : 0.0;
                                double mr = (h > 1) ? ((double)r * 5.0  / (double)(h - 1)) : 0.0;
                                matrix_coords[idx] = { mx, mr };
                            }
                        }
                    }
                }
            }

            std::vector<KeySlot> slots;
            slots.reserve(controller->leds.size());

            for(size_t led_idx = 0; led_idx < controller->leds.size(); led_idx++)
            {
                std::string lname = LowerCopy(controller->leds[led_idx].name);
                double      cx    = 0.0;
                double      row   = 2.5;

                if(!LookupAnsiKeyCoord(lname, cx, row))
                {
                    auto mit = matrix_coords.find((unsigned int)led_idx);

                    if(mit != matrix_coords.end())
                    {
                        cx  = mit->second.first;
                        row = mit->second.second;
                    }
                    else if(controller->leds.size() > 1)
                    {
                        cx = (double)led_idx * 22.0 / (double)(controller->leds.size() - 1);
                    }
                }

                slots.push_back({ std::move(lname), cx, row });
            }

            keyboard_layouts[controller] = std::move(slots);
        }
    }
}

std::vector<DeviceInfo> DeviceSender::Devices() const
{
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<DeviceInfo>     list;

    for(const SchedEntry& entry : core.plan)
    {
        list.push_back({ entry.name, entry.latency_ms, entry.busy_ms });
    }

    return list;
}

size_t DeviceSender::DeviceCount() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return core.plan.size();
}

/*---------------------------------------------------------*\
| Whether the device is in a mode where a colour goes to    |
| its LEDs and nowhere else.                                |
|                                                           |
|   Someone can switch a device to a built-in effect while  |
|   Ambilight runs. UpdateLEDs() in such a mode re-sends    |
|   the whole effect, and where the effect lives in the     |
|   device's flash (the Roccat mouse: every mode but        |
|   Direct) that is a flash write -- several per second     |
|   wear out a chip rated for some 100,000 in a day. So     |
|   leave the device alone until it is back in Direct.      |
\*---------------------------------------------------------*/
bool DeviceSender::TakesLiveColorsLocked(RGBController* controller)
{
    int  active = controller->active_mode;
    bool live   = false;

    if(active >= 0 && active < (int)controller->modes.size())
    {
        const mode& current = controller->modes[active];

        live = current.color_mode == MODE_COLORS_PER_LED && !(current.flags & MODE_FLAG_AUTOMATIC_SAVE);
    }

    if(live)
    {
        if(left_alone.erase(controller) > 0)
        {
            Log("%s takes live colours again", controller->name.c_str());
        }
    }
    else if(left_alone.insert(controller).second)
    {
        Log("%s was switched to a built-in effect: leaving it alone until it is back in Direct mode",
            controller->name.c_str());
    }

    return live;
}

/*---------------------------------------------------------*\
| Called by SchedulerCore::Tick(), so with the mutex held   |
\*---------------------------------------------------------*/
void DeviceSender::Dispatch(const std::vector<SchedWrite>& writes, std::vector<SchedEntry*>& sent)
{
    double br = core.GetBrightness();

    for(const SchedWrite& write : writes)
    {
        RGBController* controller = (RGBController*)write.first->target;

        if(!TakesLiveColorsLocked(controller))
        {
            /*---------------------------------------------*\
            | Counts as written, or the scheduler would     |
            | retry it every 5 ms                           |
            \*---------------------------------------------*/
            sent.push_back(write.first);
            continue;
        }

        auto           layout_it  = (kb_fix.pattern != KeyboardPattern::None)
                                  ? keyboard_layouts.find(controller)
                                  : keyboard_layouts.end();

        if(layout_it != keyboard_layouts.end())
        {
            const std::vector<KeySlot>& slots = layout_it->second;
            size_t                      count = std::min(slots.size(), controller->colors.size());

            for(size_t i = 0; i < count; i++)
            {
                RGBi c = EvaluateKeyboardPattern(kb_fix.pattern, slots[i].lower_name,
                                                 slots[i].cx, slots[i].row,
                                                 write.second, br);
                controller->colors[i] = ToRGBColor(c.r, c.g, c.b);
            }
        }
        else
        {
            controller->SetAllLEDs(ToRGBColor(write.second.r, write.second.g, write.second.b));
        }

        if(kb_fix.enabled)
        {
            auto it = led_overrides.find(controller);

            if(it != led_overrides.end())
            {
                for(const LedOverride& ov : it->second)
                {
                    if(ov.index < controller->colors.size())
                    {
                        RGBColor cur = controller->colors[ov.index];
                        RGBi     src = { (int)RGBGetRValue(cur), (int)RGBGetGValue(cur), (int)RGBGetBValue(cur) };
                        RGBi     adj = CompensateLedColor(src, ov.gain, kb_fix.strength);

                        controller->colors[ov.index] = ToRGBColor(adj.r, adj.g, adj.b);
                    }
                }
            }
        }

        controller->UpdateLEDs();

        sent.push_back(write.first);
    }
}

void DeviceSender::Run()
{
    double                       poll = DEVICE_KEEPALIVE;
    std::unique_lock<std::mutex> lock(mutex);

    while(!stopping)
    {
        cv.wait_for(lock, std::chrono::duration<double>(poll), [this] { return wake || stopping; });

        if(stopping)
        {
            break;
        }

        wake = false;

        double wake_at = core.Tick(NowSeconds());

        poll = std::max(0.001, wake_at - NowSeconds());
    }
}

}
