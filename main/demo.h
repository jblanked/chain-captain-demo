#pragma once
#include "chain.h"
#include <driver/uart.h>
#include <atomic>
#include <mutex>
#include <vector>

class Demo
{
public:
    bool start();
    std::vector<ChainDevice> snapshot();
    int selected() const { return sel_; }
    void select(int i);
    bool detailOpen() const { return detail_; }
    void openDetail(bool open);
    int rgbPattern() const { return rgbPattern_; }
    void cycleRgbPattern(int dir);
    bool next();
    bool prev();
    void render();
    static void hsv(int hue, uint8_t &r, uint8_t &g, uint8_t &b);
    static uint16_t hsv565(int hue, int sat, int val);
    static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b);

private:
    ChainBus busA_{0, UART_NUM_1, GPIO_NUM_6, GPIO_NUM_7};
    ChainBus busB_{1, UART_NUM_2, GPIO_NUM_17, GPIO_NUM_18};
    std::mutex mtx_;
    std::vector<ChainDevice> devices_;
    int sel_ = 0;
    bool detail_ = false;
    int rgbPattern_ = 0;
    std::atomic<uint32_t> rgbPhase_{0};
    static void worker(void *self);
};
