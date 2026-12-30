#include <M5Unified.hpp>
#include "demo.h"
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static Demo demo;

extern "C" void app_main()
{
    M5.begin();
    M5.Display.setBrightness(100);
    bool power_ok = M5.Power.setExtOutput(true); // power for chain ports
    ESP_LOGI("main", "chain port power setExtOutput=%d", power_ok);
    ESP_LOGI("main", "Chain Captain chain demo starting");
    if (!demo.start())
    {
        M5.Display.fillScreen(0x0000);
        M5.Display.setFont(&fonts::AsciiFont8x16);
        M5.Display.drawString("Chain bus failed", 16, 120);
        while (true)
            vTaskDelay(pdMS_TO_TICKS(1000));
    }
    vTaskDelay(pdMS_TO_TICKS(200));
    while (true)
    {
        M5.update();
        if (M5.BtnA.wasPressed())
        {
            if (demo.detailOpen())
                demo.cycleRgbPattern(1);
            else
                demo.next();
        }
        if (M5.BtnB.wasPressed())
        {
            if (demo.detailOpen())
                demo.cycleRgbPattern(-1);
            else
                demo.prev();
        }
        if (M5.BtnC.wasPressed())
        {
            demo.openDetail(!demo.detailOpen());
        }
        demo.render();
        vTaskDelay(pdMS_TO_TICKS(80));
    }
}
