#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "myiic.h"

#include "lcd.h"
#include "touch.h"
#include "es8311_codec.h"
#include "esp_codec_dev_defaults.h"
#include "esp_codec_dev.h"

/* PA 功放使能引脚 (ESP32-P4 默认 GPIO 53) */
#define PA_CTRL_IO      GPIO_NUM_53

#include "myi2s.h"
#include "sdmmc.h"
#include "text.h"
#include "fonts.h"
#include "exfuns.h"
#include "audioplay.h"
#include <stdio.h>

/* ES8311 音频编解码器句柄，全局供其他模块使用 */
const audio_codec_if_t *es8311_handle = NULL; 

/**
 * @brief   主函数，系统入口
 * @param   无
 * @retval  无
 */
void app_main(void)
{
    esp_err_t ret;
    uint8_t key = 0;

    /* 初始化 NVS 闪存，用于存储配置信息 */
    ret = nvs_flash_init();    

    /* 如果 NVS 分区空间不足或版本不匹配，则擦除后重新初始化 */
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    /* 初始化 LCD 显示屏 */
    lcd_init();
    printf("lcd_init done\n");

    /* 初始化 I2C 总线（用于触摸屏和音频编解码器） */
    myiic_init();
    printf("myiic_init done\n");

    /* 初始化触摸屏 */
    tp_init();
    printf("tp_init done\n");

    /* 配置音频编解码器的 I2C 控制接口 */
    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = 0,                              /* I2C 端口号 */
        .addr = ES8311_CODEC_DEFAULT_ADDR,      /* ES8311 的 I2C 地址 */
        .bus_handle = bus_handle,               /* I2C 总线句柄（已在 myiic_init 中初始化） */
    };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    printf("i2c ctrl created: %p\n", ctrl_if);

    /* 创建 GPIO 控制接口（用于功放使能） */
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();

    /* 配置 ES8311 编解码器参数 */
    es8311_codec_cfg_t codec_cfg = {
        .ctrl_if     = ctrl_if,
        .gpio_if     = gpio_if,                 /* GPIO 控制接口 */
        .codec_mode  = ESP_CODEC_DEV_WORK_MODE_DAC,  /* 仅使用 DAC 输出模式 */
        .pa_pin      = PA_CTRL_IO,              /* 功放使能引脚 */
        .pa_reverted = false,                   /* 功放使能信号不反向 */
        .master_mode = false,                   /* ES8311 作为 I2S 从设备 */
        .use_mclk    = true,                    /* 使用主时钟 MCLK */
        .digital_mic = false,                   /* 不使用数字麦克风 */
        .invert_mclk = false,                   /* 不反转 MCLK 极性 */
        .invert_sclk = false,                   /* 不反转 SCLK 极性 */
        .no_dac_ref  = false,                   /* 保留 DAC 参考电压 */
        .mclk_div    = 256,                     /* MCLK / LRCK = 256，设置采样率相关分频 */
    };

    /* 创建 ES8311 编解码器实例 */
    es8311_handle = es8311_codec_new(&codec_cfg);
    printf("es8311 handle: %p\n", es8311_handle);
    if (es8311_handle == NULL) {
        printf("ES8311 init failed!\n");
        /* 初始化失败，LCD 显示错误并死循环 */
        while (1) {
            lcd_show_string(30, 110, 200, 16, 16, "ES8311 Error!", RED);
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }

    /* 检查并初始化 SD 卡（音频文件存储介质） */
    printf("checking SD card...\n");
    while (sdmmc_init())         /* 若 SD 卡初始化失败则重试 */
    {
        lcd_show_string(30, 110, 200, 16, 16, "SD Card Error!", RED);
        vTaskDelay(pdMS_TO_TICKS(200));
        lcd_fill(30, 110, 239, 126, WHITE);
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    /* 初始化 exFAT 文件系统支持 */
    ret = exfuns_init();    

    /* 检查并更新字库（从 SD 卡加载字体） */
    printf("checking fonts...\n");
    while (fonts_init())    
    {
        lcd_clear(WHITE);
        lcd_show_string(30, 30, 200, 16, 16, "ESP32-P4", RED);
        
        /* 尝试更新字库，返回值非 0 表示更新失败 */
        key = fonts_update_font(30, 50, 16, (uint8_t *)"0:", RED);   
        
        while (key)         /* 字库更新失败则反复提示重试 */
        {
            lcd_show_string(30, 50, 200, 16, 16, "Font Update Failed!", RED);
            vTaskDelay(pdMS_TO_TICKS(200));
            lcd_fill(20, 50, 200 + 20, 90 + 16, WHITE);
            vTaskDelay(pdMS_TO_TICKS(200));
        }

        lcd_show_string(30, 50, 200, 16, 16, "Font Update Success!   ", RED);
        vTaskDelay(pdMS_TO_TICKS(1000));
        lcd_clear(WHITE);   
    }

    /* 在 LCD 上显示一些提示信息 */
    text_show_string(30, 50,  200, 16, "333-333", 16, 0, RED);
    text_show_string(30, 70,  200, 16, "222 3322", 16, 0, RED);
    text_show_string(30, 90,  200, 16, "1111@ALIENTEK", 16, 0, RED);
    text_show_string(30, 110, 200, 16, "<<  PREV | PAUSE | NEXT  >>", 16, 0, RED);
    text_show_string(30, 130, 200, 16, "Touch screen to control", 16, 0, RED);

    vTaskDelay(pdMS_TO_TICKS(1000));

    /* 主循环：持续播放音频（具体播放逻辑在 audio_play 中实现） */
    while (1)
    {
        audio_play();      
    }
}