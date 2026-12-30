#include "chain.h"
#include <cstring>
#include <algorithm>
#include <driver/uart.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>

static const char *TAG = "chain";

constexpr uint8_t HDR0 = 0xAA, HDR1 = 0x55, TAIL0 = 0x55, TAIL1 = 0xAA;
constexpr uint8_t CMD_COUNT = 0xFE, CMD_TYPE = 0xFB, CMD_UID = 0xF8, CMD_KEY = 0xE1;
constexpr uint8_t CMD_SET_RGB = 0x20, CMD_GET_RGB = 0x21;
constexpr uint8_t CMD_ENC_VAL = 0x10, CMD_ENC_DELTA = 0x11;
constexpr uint8_t CMD_JOY = 0x35;
constexpr uint8_t CMD_TOF = 0x50;
constexpr uint8_t CMD_RGB_MODE = 0x10, CMD_RGB_BRIGHT = 0xE2, CMD_RGB_BUFFER = 0x31;
constexpr uint16_t TYPE_ENCODER = 0x0001, TYPE_JOYSTICK = 0x0004, TYPE_TOF = 0x0005, TYPE_RGB = 0x000E;
constexpr int BAUD = 115200, TIMEOUT_MS = 35;
constexpr size_t MAX_PACKET = 137;

static uint32_t now_ms() { return (uint32_t)(esp_timer_get_time() / 1000); }

ChainBus::ChainBus(int port, uart_port_t uart, gpio_num_t rx, gpio_num_t tx) : port_(port), uart_(uart), rx_(rx), tx_(tx) {}

static uint8_t checksum(const uint8_t *d, size_t n)
{
    uint8_t v = 0;
    for (size_t i = 0; i < n; i++)
        v = (uint8_t)(v + d[i]);
    return v;
}

bool ChainBus::init()
{
    uart_config_t cfg{};
    cfg.baud_rate = BAUD;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    esp_err_t e = uart_driver_install(uart_, 512, 0, 0, nullptr, 0);
    if (e == ESP_OK)
        e = uart_param_config(uart_, &cfg);
    if (e == ESP_OK)
        e = uart_set_pin(uart_, tx_, rx_, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (e != ESP_OK)
    {
        uart_driver_delete(uart_);
        ESP_LOGE(TAG, "Port %d UART fail %s", port_, esp_err_to_name(e));
        return false;
    }
    installed_ = true;
    uart_flush_input(uart_);
    ESP_LOGI(TAG, "Port %s UART ready TX=%d RX=%d", port_ == 0 ? "A" : "B", tx_, rx_);
    return true;
}

static bool read_resp(uart_port_t port, uint8_t want_idx, uint8_t want_cmd, std::vector<uint8_t> &out)
{
    uint8_t buf[MAX_PACKET];
    size_t buffered = 0;
    int64_t deadline = esp_timer_get_time() + (int64_t)TIMEOUT_MS * 1000;
    while (esp_timer_get_time() < deadline)
    {
        size_t avail = 0;
        uart_get_buffered_data_len(port, &avail);
        size_t want = avail == 0 ? 1 : std::min(avail, sizeof(buf) - buffered);
        int got = uart_read_bytes(port, buf + buffered, want, avail == 0 ? pdMS_TO_TICKS(5) : 0);
        if (got <= 0)
            continue;
        buffered += (size_t)got;
        while (buffered >= 2)
        {
            size_t hdr = 0;
            while (hdr + 1 < buffered && (buf[hdr] != HDR0 || buf[hdr + 1] != HDR1))
                hdr++;
            if (hdr)
            {
                memmove(buf, buf + hdr, buffered - hdr);
                buffered -= hdr;
            }
            if (buffered < 4)
                break;
            size_t declared = buf[2] | ((size_t)buf[3] << 8);
            size_t packet = declared + 6;
            if (declared < 3 || packet > sizeof(buf))
            {
                memmove(buf, buf + 1, --buffered);
                continue;
            }
            if (buffered < packet)
                break;
            bool ok = buf[packet - 2] == TAIL0 && buf[packet - 1] == TAIL1 &&
                      buf[packet - 3] == checksum(buf + 4, declared - 1) &&
                      buf[4] == want_idx && buf[5] == want_cmd;
            if (ok)
            {
                out.assign(buf + 6, buf + packet - 3);
                return true;
            }
            memmove(buf, buf + packet, buffered - packet);
            buffered -= packet;
        }
        if (buffered == sizeof(buf))
            buffered = 0;
    }
    return false;
}

bool ChainBus::transact(uint8_t idx, uint8_t cmd, const uint8_t *payload, uint16_t len, std::vector<uint8_t> &resp)
{
    if (!installed_ || len + 9 > MAX_PACKET)
        return false;
    uint8_t pkt[MAX_PACKET];
    size_t ps = len + 9;
    uint16_t declared = len + 3;
    pkt[0] = HDR0;
    pkt[1] = HDR1;
    pkt[2] = (uint8_t)declared;
    pkt[3] = (uint8_t)(declared >> 8);
    pkt[4] = idx;
    pkt[5] = cmd;
    if (payload && len)
        memcpy(pkt + 6, payload, len);
    pkt[6 + len] = checksum(pkt + 4, len + 2);
    pkt[7 + len] = TAIL0;
    pkt[8 + len] = TAIL1;
    uart_flush_input(uart_);
    if (uart_write_bytes(uart_, pkt, ps) != (int)ps || uart_wait_tx_done(uart_, pdMS_TO_TICKS(TIMEOUT_MS)) != ESP_OK)
        return false;
    return read_resp(uart_, idx, cmd, resp);
}

bool ChainBus::query(uint8_t idx, uint8_t cmd, std::vector<uint8_t> &resp) { return transact(idx, cmd, nullptr, 0, resp); }

bool ChainBus::getType(uint8_t idx, uint16_t &type)
{
    std::vector<uint8_t> r;
    if (!query(idx, CMD_TYPE, r) || r.size() < 2)
        return false;
    type = r[0] | ((uint16_t)r[1] << 8);
    return true;
}

bool ChainBus::getUid(uint8_t idx, uint32_t &uid)
{
    uint8_t one = 0;
    std::vector<uint8_t> r;
    if (!transact(idx, CMD_UID, &one, 1, r) || r.size() < 5 || r[0] != 1)
        return false;
    uid = (uint32_t)r[1] | ((uint32_t)r[2] << 8) | ((uint32_t)r[3] << 16) | ((uint32_t)r[4] << 24);
    return uid != 0;
}

bool ChainBus::scan(std::vector<ChainDevice> &out)
{
    uint8_t zero = 0;
    std::vector<uint8_t> r;
    if (!transact(0xFF, CMD_COUNT, &zero, 1, r) || r.empty())
    {
        ESP_LOGI(TAG, "Port %s: no chain (count fail)", port_ == 0 ? "A" : "B");
        return false;
    }
    size_t count = std::min<size_t>(r[0], 16);
    ESP_LOGI(TAG, "Port %s: %u chain(s)", port_ == 0 ? "A" : "B", (unsigned)count);
    out.clear();
    for (size_t i = 0; i < count; i++)
    {
        uint8_t idx = (uint8_t)(i + 1);
        uint16_t type = 0;
        uint32_t uid = 0;
        if (!getType(idx, type) || !getUid(idx, uid))
        {
            ESP_LOGW(TAG, "Port %s idx %u: identify failed", port_ == 0 ? "A" : "B", idx);
            continue;
        }
        ChainDevice d;
        d.port = port_;
        d.index = idx;
        d.type = type;
        d.uid = uid;
        switch (type)
        {
        case TYPE_ENCODER:
            d.kind = ChainKind::Encoder;
            break;
        case TYPE_JOYSTICK:
            d.kind = ChainKind::Joystick;
            break;
        case TYPE_RGB:
            d.kind = ChainKind::Rgb;
            break;
        case TYPE_TOF:
            d.kind = ChainKind::Tof;
            break;
        default:
            d.kind = ChainKind::Unknown;
            break;
        }
        ESP_LOGI(TAG, "  Port %s idx %u type 0x%04X uid %08X -> %s", port_ == 0 ? "A" : "B", idx, type, uid,
                 d.kind == ChainKind::Encoder ? "Encoder" : d.kind == ChainKind::Joystick ? "Joystick"
                                                        : d.kind == ChainKind::Rgb        ? "RGB"
                                                        : d.kind == ChainKind::Tof        ? "ToF"
                                                                                          : "unknown");
        out.push_back(d);
    }
    return !out.empty();
}

static int16_t le16(const std::vector<uint8_t> &r) { return (int16_t)(r[0] | ((uint16_t)r[1] << 8)); }
static int8_t dec8(uint8_t v) { return v < 128 ? (int8_t)v : (int8_t)((int)v - 256); }

bool ChainBus::poll(ChainDevice &d)
{
    std::vector<uint8_t> r;
    switch (d.kind)
    {
    case ChainKind::Encoder:
        if (query(d.index, CMD_KEY, r) && !r.empty())
            d.pressed = r[0] != 0;
        if (query(d.index, CMD_ENC_VAL, r) && r.size() >= 2)
            d.value = le16(r);
        if (query(d.index, CMD_ENC_DELTA, r) && r.size() >= 2)
            d.delta = le16(r);
        break;
    case ChainKind::Joystick:
        if (query(d.index, CMD_JOY, r) && r.size() >= 2)
        {
            d.x = dec8(r[0]);
            d.y = dec8(r[1]);
        }
        if (query(d.index, CMD_KEY, r) && !r.empty())
            d.pressed = r[0] != 0;
        break;
    case ChainKind::Tof:
        if (query(d.index, CMD_TOF, r) && r.size() >= 2)
            d.distance_mm = (uint16_t)(r[0] | ((uint16_t)r[1] << 8));
        break;
    case ChainKind::Rgb:
        break; // matrix is written from the UI side
    default:
        break;
    }
    return true;
}

bool ChainBus::setLed(ChainDevice &d, uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t payload[5] = {0, 1, r, g, b};
    std::vector<uint8_t> resp;
    if (!transact(d.index, CMD_SET_RGB, payload, 5, resp) || resp.empty() || resp[0] != 1)
        return false;
    d.r = r;
    d.g = g;
    d.b = b;
    return true;
}

bool ChainBus::rgbMatrix(ChainDevice &d, const uint16_t *pixels)
{
    uint8_t mode = 0;
    uint8_t bright[2] = {50, 0};
    std::vector<uint8_t> resp;
    if (!transact(d.index, CMD_RGB_MODE, &mode, 1, resp))
        return false;
    if (!transact(d.index, CMD_RGB_BRIGHT, bright, 2, resp))
        return false;
    uint8_t buf[128];
    for (int i = 0; i < 64; i++)
    {
        buf[2 * i] = (uint8_t)pixels[i];
        buf[2 * i + 1] = (uint8_t)(pixels[i] >> 8);
    }
    return transact(d.index, CMD_RGB_BUFFER, buf, 128, resp);
}
