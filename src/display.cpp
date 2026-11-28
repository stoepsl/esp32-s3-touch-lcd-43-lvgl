#include "display.h"
#include "ch422g.h"
#include "board_config.h"
#include "hal/lcd_types.h"

Display display;

bool Display::begin(CH422G *exp)
{
    _exp = exp;

    // LCD-Reset über IO-Expander (EXIO3), laut offiziellem Board-Config
    exp->digitalWrite(CH422G_PIN_LCD_RST, LOW);
    delay(10);
    exp->digitalWrite(CH422G_PIN_LCD_RST, HIGH);
    delay(120);

    esp_lcd_rgb_panel_config_t cfg = {};
    cfg.clk_src = LCD_CLK_SRC_PLL160M;
    cfg.timings.pclk_hz = LCD_PCLK_HZ;
    cfg.timings.h_res = LCD_HOR_RES;
    cfg.timings.v_res = LCD_VER_RES;
    cfg.timings.hsync_pulse_width = LCD_HSYNC_PULSE;
    cfg.timings.hsync_back_porch = LCD_HSYNC_BACK;
    cfg.timings.hsync_front_porch = LCD_HSYNC_FRONT;
    cfg.timings.vsync_pulse_width = LCD_VSYNC_PULSE;
    cfg.timings.vsync_back_porch = LCD_VSYNC_BACK;
    cfg.timings.vsync_front_porch = LCD_VSYNC_FRONT;
    cfg.timings.flags.pclk_active_neg = LCD_PCLK_ACTIVE_NEG;

    cfg.data_width = 16;        // 16 Datenleitungen
    cfg.bits_per_pixel = 16;    // RGB565
    cfg.num_fbs = 2;            // 2 Framebuffer im PSRAM (flüssiger, weniger Tearing)
    cfg.bounce_buffer_size_px = LCD_HOR_RES * 10;  // Bounce-Buffer im DRAM für DMA
    cfg.flags.fb_in_psram = 1;

    cfg.hsync_gpio_num = LCD_PIN_HSYNC;
    cfg.vsync_gpio_num = LCD_PIN_VSYNC;
    cfg.de_gpio_num = LCD_PIN_DE;
    cfg.pclk_gpio_num = LCD_PIN_PCLK;
    cfg.disp_gpio_num = -1;     // DISP hängt am CH422G

    cfg.data_gpio_nums[0] = LCD_PIN_DATA0;
    cfg.data_gpio_nums[1] = LCD_PIN_DATA1;
    cfg.data_gpio_nums[2] = LCD_PIN_DATA2;
    cfg.data_gpio_nums[3] = LCD_PIN_DATA3;
    cfg.data_gpio_nums[4] = LCD_PIN_DATA4;
    cfg.data_gpio_nums[5] = LCD_PIN_DATA5;
    cfg.data_gpio_nums[6] = LCD_PIN_DATA6;
    cfg.data_gpio_nums[7] = LCD_PIN_DATA7;
    cfg.data_gpio_nums[8] = LCD_PIN_DATA8;
    cfg.data_gpio_nums[9] = LCD_PIN_DATA9;
    cfg.data_gpio_nums[10] = LCD_PIN_DATA10;
    cfg.data_gpio_nums[11] = LCD_PIN_DATA11;
    cfg.data_gpio_nums[12] = LCD_PIN_DATA12;
    cfg.data_gpio_nums[13] = LCD_PIN_DATA13;
    cfg.data_gpio_nums[14] = LCD_PIN_DATA14;
    cfg.data_gpio_nums[15] = LCD_PIN_DATA15;

    esp_err_t err = esp_lcd_new_rgb_panel(&cfg, &_panel);
    if (err != ESP_OK) {
        Serial.printf("esp_lcd_new_rgb_panel fehlgeschlagen: 0x%x\n", err);
        return false;
    }
    esp_lcd_panel_reset(_panel);
    esp_lcd_panel_init(_panel);

    backlight(true);
    esp_lcd_panel_disp_on_off(_panel, true);

    Serial.printf("LCD OK: %dx%d RGB565, %d Framebuffer im PSRAM\n",
                  LCD_HOR_RES, LCD_VER_RES, 2);
    return true;
}

void Display::backlight(bool on)
{
    if (_exp) {
        _exp->digitalWrite(CH422G_PIN_LCD_BL, on ? HIGH : LOW);
    }
}
