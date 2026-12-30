#pragma once
#include <cstdint>
#include <vector>
#include <driver/gpio.h>
#include <driver/uart.h>

enum class ChainKind : uint8_t
{
    Unknown,
    Encoder,
    Joystick,
    Rgb,
    Tof
};

struct ChainDevice
{
    ChainKind kind = ChainKind::Unknown;
    uint16_t type = 0;
    uint32_t uid = 0;
    uint8_t index = 0; // 1-based position in its chain
    int port = 0;      // 0 = Port A (left), 1 = Port B (right)
    // live values (only fields for its kind are meaningful)
    int32_t value = 0; // encoder position
    int32_t delta = 0; // encoder step since last poll
    int x = 0, y = 0;  // joystick, -127..127
    bool pressed = false;
    int distance_mm = 0;         // ToF
    uint8_t r = 0, g = 0, b = 0; // last LED colour read back
};

class ChainBus
{
public:
    ChainBus(int port, uart_port_t uart, gpio_num_t rx, gpio_num_t tx);
    bool init();
    bool scan(std::vector<ChainDevice> &out);
    bool poll(ChainDevice &d);
    bool setLed(ChainDevice &d, uint8_t r, uint8_t g, uint8_t b);
    // RGB chain 8x8 matrix: 64 RGB565 pixels, row-major
    bool rgbMatrix(ChainDevice &d, const uint16_t *pixels);

private:
    int port_ = 0;
    uart_port_t uart_ = UART_NUM_1;
    gpio_num_t rx_ = GPIO_NUM_6, tx_ = GPIO_NUM_7;
    bool installed_ = false;
    bool transact(uint8_t index, uint8_t cmd, const uint8_t *payload, uint16_t len, std::vector<uint8_t> &resp);
    bool query(uint8_t index, uint8_t cmd, std::vector<uint8_t> &resp);
    bool getType(uint8_t index, uint16_t &type);
    bool getUid(uint8_t index, uint32_t &uid);
};
