#include "demo.h"
#include <M5Unified.hpp>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cstdio>

static const char *TAG = "demo";

static const char *kindName(ChainKind k)
{
    switch (k)
    {
    case ChainKind::Encoder:
        return "Encoder";
    case ChainKind::Joystick:
        return "Joystick";
    case ChainKind::Rgb:
        return "RGB";
    case ChainKind::Tof:
        return "ToF";
    default:
        return "Unknown";
    }
}
static const char *patternName(int p)
{
    switch (p)
    {
    case 0:
        return "Rainbow";
    case 1:
        return "Chase";
    case 2:
        return "Columns";
    default:
        return "Off";
    }
}
static const char *liveValue(const ChainDevice &d)
{
    static char buf[40];
    switch (d.kind)
    {
    case ChainKind::Encoder:
        snprintf(buf, sizeof(buf), "value %d", (int)d.value);
        break;
    case ChainKind::Joystick:
        snprintf(buf, sizeof(buf), "x %d  y %d", d.x, d.y);
        break;
    case ChainKind::Tof:
        snprintf(buf, sizeof(buf), "%d mm", d.distance_mm);
        break;
    case ChainKind::Rgb:
        snprintf(buf, sizeof(buf), "8x8 matrix");
        break;
    default:
        snprintf(buf, sizeof(buf), "type 0x%04X", d.type);
        break;
    }
    return buf;
}
static void text(int x, int y, const char *s, uint16_t color)
{
    M5.Display.setTextColor(color, 0x0000);
    M5.Display.drawString(s, x, y);
}
static void bigText(int x, int y, const char *s, uint16_t color)
{
    M5.Display.setTextColor(color, 0x0000);
    M5.Display.setTextSize(2.0f, 2.0f);
    M5.Display.drawString(s, x, y);
    M5.Display.setTextSize(1.0f, 1.0f);
}

uint16_t Demo::rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
void Demo::hsv(int hue, uint8_t &r, uint8_t &g, uint8_t &b)
{
    hue = ((hue % 360) + 360) % 360;
    int sector = hue / 60, rem = hue % 60;
    int v = 255, hi = 255 - (rem * 255) / 60, lo = 255 - ((60 - rem) * 255) / 60;
    switch (sector)
    {
    case 0:
        r = v;
        g = (uint8_t)hi;
        b = (uint8_t)lo;
        break;
    case 1:
        r = (uint8_t)hi;
        g = v;
        b = (uint8_t)lo;
        break;
    case 2:
        r = (uint8_t)lo;
        g = v;
        b = (uint8_t)hi;
        break;
    case 3:
        r = (uint8_t)lo;
        g = (uint8_t)hi;
        b = v;
        break;
    case 4:
        r = (uint8_t)hi;
        g = (uint8_t)lo;
        b = v;
        break;
    default:
        r = v;
        g = (uint8_t)lo;
        b = (uint8_t)hi;
        break;
    }
}
uint16_t Demo::hsv565(int hue, int sat, int val)
{
    uint8_t r, g, b;
    hsv(hue, r, g, b);
    if (sat < 255)
    {
        r = (uint8_t)(r * sat / 255);
        g = (uint8_t)(g * sat / 255);
        b = (uint8_t)(b * sat / 255);
    }
    r = (uint8_t)(r * val / 255);
    g = (uint8_t)(g * val / 255);
    b = (uint8_t)(b * val / 255);
    return rgb565(r, g, b);
}

bool Demo::start()
{
    if (!busA_.init() || !busB_.init())
        return false;
    xTaskCreate(worker, "chain", 8192, this, 5, nullptr);
    ESP_LOGI(TAG, "chain worker started");
    return true;
}

std::vector<ChainDevice> Demo::snapshot()
{
    std::lock_guard<std::mutex> lock(mtx_);
    return devices_;
}
void Demo::select(int i) { sel_ = i; }
void Demo::openDetail(bool open)
{
    detail_ = open;
    if (detail_)
        rgbPhase_ = 0;
}
void Demo::cycleRgbPattern(int dir) { rgbPattern_ = (rgbPattern_ + dir + 4) % 4; }
bool Demo::next()
{
    auto snap = snapshot();
    if (snap.empty())
        return false;
    sel_ = (sel_ + 1) % (int)snap.size();
    return true;
}
bool Demo::prev()
{
    auto snap = snapshot();
    if (snap.empty())
        return false;
    sel_ = (sel_ - 1 + (int)snap.size()) % (int)snap.size();
    return true;
}

static void applyEffects(ChainBus &bus, std::vector<ChainDevice> &side, Demo *demo, uint32_t phase)
{
    for (auto &d : side)
    {
        if (d.kind == ChainKind::Encoder)
        {
            uint8_t r, g, b;
            Demo::hsv((int)d.value, r, g, b);
            if (r != d.r || g != d.g || b != d.b)
                bus.setLed(d, r, g, b);
        }
        else if (d.kind == ChainKind::Joystick)
        {
            if (d.pressed)
            {
                if (d.r != 255 || d.g != 120 || d.b != 0)
                    bus.setLed(d, 255, 120, 0);
            }
            else if (d.r != 0 || d.g != 200 || d.b != 80)
                bus.setLed(d, 0, 200, 80);
        }
        else if (d.kind == ChainKind::Tof)
        {
            uint8_t want = d.distance_mm < 80 ? 0 : d.distance_mm < 300 ? 1
                                                : d.distance_mm < 600   ? 2
                                                                        : 3;
            uint8_t col[4][3] = {{255, 40, 40}, {40, 220, 60}, {60, 120, 255}, {180, 60, 255}};
            if (d.r != col[want][0] || d.g != col[want][1] || d.b != col[want][2])
                bus.setLed(d, col[want][0], col[want][1], col[want][2]);
        }
    }
    // RGB matrix only while its detail screen is open
    for (auto &d : side)
    {
        if (d.kind != ChainKind::Rgb)
            continue;
        if (!demo->detailOpen() || demo->selected() >= (int)demo->snapshot().size() ||
            demo->snapshot()[demo->selected()].uid != d.uid)
            continue;
        uint16_t px[64];
        int pat = demo->rgbPattern();
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
            {
                if (pat == 0)
                    px[y * 8 + x] = Demo::hsv565(x * 45 + (int)phase * 12, 255, 255);
                else if (pat == 1)
                    px[y * 8 + x] = (x == (int)(phase % 8) && y == (int)((phase / 8) % 8)) ? 0xFFFF : 0x1111;
                else if (pat == 2)
                    px[y * 8 + x] = Demo::hsv565(x * 45, 255, 255);
                else
                    px[y * 8 + x] = 0x0000;
            }
        bus.rgbMatrix(d, px);
    }
}

void Demo::worker(void *self)
{
    Demo *demo = (Demo *)self;
    std::vector<ChainDevice> a, b;
    vTaskDelay(pdMS_TO_TICKS(400)); // modules need bootloader time
    while (true)
    {
        demo->busA_.scan(a);
        demo->busB_.scan(b);
        for (int poll = 0; poll < 25; poll++)
        {
            for (auto &d : a)
                demo->busA_.poll(d);
            for (auto &d : b)
                demo->busB_.poll(d);
            {
                std::lock_guard<std::mutex> lock(demo->mtx_);
                demo->devices_ = a;
                demo->devices_.insert(demo->devices_.end(), b.begin(), b.end());
                if (demo->sel_ >= (int)demo->devices_.size())
                    demo->sel_ = 0;
            }
            if (poll % 2 == 0)
            {
                demo->rgbPhase_++;
                applyEffects(demo->busA_, a, demo, demo->rgbPhase_.load());
                applyEffects(demo->busB_, b, demo, demo->rgbPhase_.load());
            }
            vTaskDelay(pdMS_TO_TICKS(60));
        }
    }
}

void Demo::render()
{
    auto snap = snapshot();
    M5.Display.startWrite();
    M5.Display.setFont(&fonts::AsciiFont8x16);
    M5.Display.fillScreen(0x0010);
    text(16, 10, "CHAIN CAPTAIN", 0xFFFF);
    text(16, 34, "chain demo", 0x8888);
    if (snap.empty())
    {
        text(16, 80, "No chains found", 0xFFFF);
        text(16, 104, "Plug a chain into", 0xCCCC);
        text(16, 120, "Port A (left) or", 0xCCCC);
        text(16, 136, "Port B (right).", 0xCCCC);
        text(16, 170, "Rescanning...", 0x7777);
    }
    else if (!detail_)
    {
        int y = 70;
        for (size_t i = 0; i < snap.size(); i++)
        {
            bool sel = (int)i == sel_;
            if (sel)
                M5.Display.fillRect(8, y - 4, 224, 30, 0x2222);
            char line[64];
            snprintf(line, sizeof(line), "%s  Port %s #%u", kindName(snap[i].kind),
                     snap[i].port == 0 ? "A" : "B", snap[i].index);
            text(16, y, line, sel ? 0xFFFF : 0xAAAA);
            text(16, y + 16, liveValue(snap[i]), 0x7777);
            y += 44;
        }
        text(16, 220, "A next  B prev  C open", 0x8888);
    }
    else if (sel_ < (int)snap.size())
    {
        const auto &d = snap[sel_];
        char title[48];
        snprintf(title, sizeof(title), "%s  Port %s #%u", kindName(d.kind), d.port == 0 ? "A" : "B", d.index);
        text(16, 10, title, 0xFFFF);
        if (d.kind == ChainKind::Encoder)
        {
            char buf[40];
            snprintf(buf, sizeof(buf), "%d", (int)d.value);
            bigText(16, 50, buf, rgb565(d.r, d.g, d.b));
            char buf2[48];
            snprintf(buf2, sizeof(buf2), "step %d  %s", (int)d.delta, d.pressed ? "PRESSED" : "released");
            text(16, 110, buf2, 0xCCCC);
            text(16, 140, "Turn the dial:", 0xAAAA);
            text(16, 156, "LED follows the dial.", 0xAAAA);
            M5.Display.fillRect(16, 190, 40, 16, rgb565(d.r, d.g, d.b));
        }
        else if (d.kind == ChainKind::Joystick)
        {
            int cx = 120 + d.x * 7 / 10, cy = 120 + d.y * 7 / 10;
            M5.Display.drawCircle(120, 120, 64, 0x4444);
            M5.Display.fillCircle(cx, cy, d.pressed ? 16 : 12, d.pressed ? 0xFF80 : 0x00C8);
            char buf[40];
            snprintf(buf, sizeof(buf), "x %d   y %d", d.x, d.y);
            text(16, 30, buf, 0xFFFF);
            text(16, 210, d.pressed ? "BOOST!" : "Press the stick!", 0xAAAA);
        }
        else if (d.kind == ChainKind::Rgb)
        {
            text(16, 40, patternName(rgbPattern_), 0xFFFF);
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++)
                {
                    uint16_t col;
                    if (rgbPattern_ == 0)
                        col = hsv565(x * 45 + (int)rgbPhase_ * 12, 255, 255);
                    else if (rgbPattern_ == 1)
                        col = (x == (int)(rgbPhase_ % 8) && y == (int)((rgbPhase_ / 8) % 8)) ? 0xFFFF : 0x1111;
                    else if (rgbPattern_ == 2)
                        col = hsv565(x * 45, 255, 255);
                    else
                        col = 0x0000;
                    M5.Display.fillRect(40 + x * 20, 70 + y * 20, 18, 18, col);
                }
            text(16, 220, "A next  B prev  C back", 0x8888);
        }
        else if (d.kind == ChainKind::Tof)
        {
            char buf[40];
            snprintf(buf, sizeof(buf), "%d mm", d.distance_mm);
            bigText(16, 50, buf, 0xFFFF);
            int bar = d.distance_mm * 200 / 1000;
            if (bar > 200)
                bar = 200;
            M5.Display.drawRect(16, 130, 200, 16, 0x4444);
            M5.Display.fillRect(16, 130, bar, 16, d.distance_mm < 80 ? 0xF808 : d.distance_mm < 300 ? 0x00E0
                                                                                                    : 0x2080);
            text(16, 170, d.distance_mm < 80 ? "TOUCH! wave your hand" : d.distance_mm < 300 ? "close"
                                                                     : d.distance_mm < 600   ? "near"
                                                                                             : "far away",
                 0xCCCC);
        }
        else
        {
            text(16, 60, "Unknown chain type.", 0xCCCC);
            char buf[40];
            snprintf(buf, sizeof(buf), "type 0x%04X", d.type);
            text(16, 84, buf, 0xAAAA);
        }
        if (d.kind != ChainKind::Rgb)
            text(16, 220, "C back", 0x8888);
    }
    M5.Display.endWrite();
}
