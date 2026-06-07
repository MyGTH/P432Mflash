 
#include "wavplay.h"
#include "touch.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/******************************************************************************************************/
/* FreeRTOS任务定义 */

/* MUSIC 播放任务参数
 * 参数: 任务优先级 任务堆栈大小 任务句柄
 */
#define MUSIC_PRIO      4                   /* 音乐播放任务优先级 */
#define MUSIC_STK_SIZE  5*1024              /* 音乐播放任务堆栈大小 */
TaskHandle_t            MUSICTask_Handler;  /* 音乐播放任务句柄 */
void music(void *pvParameters);             /* 音乐播放任务函数 */

static portMUX_TYPE my_spinlock = portMUX_INITIALIZER_UNLOCKED;   /* 临界区互斥锁 */

/******************************************************************************************************/

__wavctrl wavctrl;                          /* WAV控制结构体，保存音频参数和播放信息 */
UINT bytes_write = 0;                       /* 写入I2S的数据大小 */
volatile long long int i2s_table_size = 0;  /* 已传输到I2S的总数据字节数（不含偏移） */
esp_err_t i2s_play_end = ESP_FAIL;          /* 播放结束标志 */
esp_err_t i2s_play_next_prev = ESP_FAIL;    /* 上一首/下一首切换标志 */
FSIZE_t file_read_pos = 0;                  /* 记录WAV文件读取位置（用于暂停恢复） */

/**
 * @brief       WAV文件解码初始化
 * @param       fname : 文件路径+文件名
 * @param       wavx  : 保存音频信息的结构体指针
 * @retval      0, 初始化成功
 *              1, 文件打开失败
 *              2, 非WAV文件
 *              3, DATA块未找到
 */
uint8_t wav_decode_init(uint8_t *fname, __wavctrl *wavx)
{
    FIL *ftemp;
    uint8_t *buf; 
    uint32_t br = 0;
    uint8_t res = 0;

    ChunkRIFF *riff;
    ChunkFMT *fmt;
    ChunkFACT *fact;
    ChunkDATA *data;
    
    ftemp = (FIL*)malloc(sizeof(FIL));
    buf = malloc(512);
    
    if (ftemp && buf)
    {
        res = f_open(ftemp, (TCHAR*)fname, FA_READ);            /* 打开文件 */
        
        if (res == FR_OK)
        {
            f_read(ftemp, buf, 512, (UINT *)&br);               /* 读取前512字节到缓冲区 */
            riff = (ChunkRIFF *)buf;
            
            if (riff->Format == 0x45564157)                     /* 校验是否为WAV文件 */
            {
                fmt = (ChunkFMT *)(buf + 12);
                fact = (ChunkFACT *)(buf + 12 + 8 + fmt->ChunkSize);
                
                /* 判断是否存在 fact 或 LIST 块 */
                if (fact->ChunkID == 0x74636166 || fact->ChunkID == 0x5453494C)
                {
                    wavx->datastart = 12 + 8 + fmt->ChunkSize + 8 + fact->ChunkSize;
                }
                else
                {
                    wavx->datastart = 12 + 8 + fmt->ChunkSize;
                }
                
                data = (ChunkDATA *)(buf + wavx->datastart);
                
                if (data->ChunkID == 0x61746164)                /* 找到数据块 */
                {
                    wavx->audioformat = fmt->AudioFormat;       /* 音频格式 */
                    wavx->nchannels = fmt->NumOfChannels;       /* 声道数 */
                    wavx->samplerate = fmt->SampleRate;         /* 采样率 */
                    wavx->bitrate = fmt->ByteRate * 8;
                    wavx->blockalign = fmt->BlockAlign;
                    wavx->bps = fmt->BitsPerSample;
                    
                    wavx->datasize = data->ChunkSize;
                    wavx->datastart = wavx->datastart + 8;
                     
                    /* 打印WAV音频参数 */
                    printf("wavx->audioformat:%d\r\n", wavx->audioformat);
                    printf("wavx->nchannels:%d\r\n", wavx->nchannels);
                    printf("wavx->samplerate:%ld\r\n", wavx->samplerate);
                    printf("wavx->bitrate:%ld\r\n", wavx->bitrate);
                    printf("wavx->blockalign:%d\r\n", wavx->blockalign);
                    printf("wavx->bps:%d\r\n", wavx->bps);
                    printf("wavx->datasize:%ld\r\n", wavx->datasize);
                    printf("wavx->datastart:%ld\r\n", wavx->datastart);  
                }
                else
                {
                    res = 3;    /* 未找到data块 */
                }
            }
            else
            {
                res = 2;        /* 非WAV文件 */
            }
        }
        else
        {
            res = 1;            /* 文件打开失败 */
        }
    }
    
    f_close(ftemp);
    free(ftemp);
    free(buf); 
    
    return 0;
}

/**
 * @brief       获取当前播放时间
 * @param       fx    : 文件对象
 * @param       wavx  : wav控制结构体指针
 * @retval      无
 */
void wav_get_curtime(FIL *fx, __wavctrl *wavx)
{
    long long fpos = 0;

    wavx->totsec = wavx->datasize / (wavx->bitrate / 8);    /* 计算总时长(单位:秒) */
    fpos = fx->fptr - wavx->datastart;                      /* 获取当前数据偏移量（相对于数据起始） */
    wavx->cursec = fpos * wavx->totsec / wavx->datasize;    /* 按比例计算当前已播秒数 */
}

/**
 * @brief       music任务函数
 * @param       pvParameters : 传入参数(未使用)
 * @retval      无
 */
void music(void *pvParameters)
{
    pvParameters = pvParameters;

    /* ES8311 音频编解码器初始化 */
    es8311_handle->enable(es8311_handle, true);     // 使能 codec
    es8311_handle->set_vol(es8311_handle, 0.0);   // 设置初始音量 (-95.5 ~ +32.0 dB)
    vTaskDelay(pdMS_TO_TICKS(20));
    i2s_tx_write(g_audiodev.tbuf, WAV_TX_BUFSIZE);  // 预写入一次空数据，启动I2S传输

    while(1)
    {
        if ((g_audiodev.status & 0x0F) == 0x03)     /* 播放状态标志 */
        {
            /* 循环读取整个音频数据并送入I2S */
            for(uint16_t readTimes = 0; readTimes < (wavctrl.datasize / WAV_TX_BUFSIZE); readTimes++)
            {
                if ((g_audiodev.status & 0x0F) == 0x00)             /* 暂停状态 */
                {
                    file_read_pos = f_tell(g_audiodev.file);        /* 记录当前读取位置 */

                    while(1)
                    {
                        if ((g_audiodev.status & 0x0F) == 0x03 || i2s_play_next_prev == ESP_OK)     /* 恢复播放或切换歌曲 */
                        {
                            break;
                        }

                        vTaskDelay(pdMS_TO_TICKS(5));               /* 等待 */
                    }

                    if (i2s_play_next_prev != ESP_OK) f_lseek(g_audiodev.file, file_read_pos);        /* 若不是切换歌曲，则恢复原位置 */
                }

                /* 判断播放结束或切换歌曲 */
                if (i2s_table_size >= wavctrl.datasize || i2s_play_next_prev == ESP_OK)
                {
                    audio_stop();                   /* 停止播放 */
                    i2s_deinit();                   /* 释放I2S */
                    i2s_table_size = 0;             /* 清空计数器 */
                    i2s_play_end = ESP_OK;          /* 设置播放结束标志 */
                    vTaskDelete(NULL);              /* 删除当前任务 */
                    vTaskDelay(pdMS_TO_TICKS(5));   /* 等待5ms确保任务彻底删除 */
                    break;                          /* 跳出循环 */
                }

                /* 读取一块音频数据并写入I2S */
                f_read(g_audiodev.file, g_audiodev.tbuf, WAV_TX_BUFSIZE, (UINT*)&bytes_write);
                i2s_table_size = i2s_table_size + i2s_tx_write(g_audiodev.tbuf, WAV_TX_BUFSIZE);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }

    vTaskDelete(NULL);
}

/**
 * @brief       触摸屏区域扫描，返回用户操作
 * @param       无
 * @retval      TP_NONE / TP_NEXT / TP_PREV / TP_PLAYPAUSE
 */
static uint8_t tp_scan_zone(void)
{
    uint16_t bar_y;             /* 控制栏的Y起始坐标 */
    uint16_t zone_w;            /* 每个控制区域的宽度 */
    uint8_t zone;               /* 识别到的区域 */
    static uint8_t last_zone = TP_NONE;  /* 上次识别的区域，用于去抖动 */

    tp_dev.scan(0);             /* 扫描触摸屏 */

    if ((tp_dev.sta & TP_PRES_DOWN) == 0)
    {
        last_zone = TP_NONE;    /* 未按下，清除上次区域 */
        return TP_NONE;
    }

    /* 判断是否点中控制栏区域，控制栏高度为60像素 */
    bar_y = lcddev.height - 60;
    if (tp_dev.y[0] < bar_y)
    {
        return TP_NONE;         /* 点中的位置在控制栏之外，无效 */
    }

    /* 将控制栏水平划分为 3 个区域 */
    zone_w = lcddev.width / 3;

    if (tp_dev.x[0] < zone_w)
    {
        zone = TP_PREV;         /* 左侧：上一首 */
    }
    else if (tp_dev.x[0] > zone_w * 2)
    {
        zone = TP_NEXT;         /* 右侧：下一首 */
    }
    else
    {
        zone = TP_PLAYPAUSE;    /* 中间：播放/暂停 */
    }

    /* 简单防抖：仅当区域变化时才返回有效键值 */
    if (zone != last_zone)
    {
        last_zone = zone;
        return zone;
    }

    return TP_NONE;
}

/**
 * @brief       绘制底部的触摸控制栏
 * @param       无
 * @retval      无
 */
static void tp_draw_control_bar(void)
{
    uint16_t bar_y = lcddev.height - 60;
    uint16_t zone_w = lcddev.width / 3;
    extern uint32_t g_back_color;

    /* 左：绿色 PREV */
    lcd_fill(0, bar_y, zone_w, lcddev.height, 0x07E0);
    g_back_color = 0x07E0;
    lcd_show_string(zone_w / 2 - 12, bar_y + 10, zone_w, 16, 16, "< PREV", 0x0000);

    /* 中：黄色 PAUSE/PLAY */
    lcd_fill(zone_w, bar_y, zone_w * 2, lcddev.height, 0xFFE0);
    g_back_color = 0xFFE0;
    lcd_show_string(zone_w + zone_w / 2 - 18, bar_y + 10, zone_w, 16, 16, "||  >", 0x0000);

    /* 右：蓝色 NEXT */
    lcd_fill(zone_w * 2, bar_y, lcddev.width, lcddev.height, 0x001F);
    g_back_color = 0x001F;
    lcd_show_string(zone_w * 2 + zone_w / 2 - 12, bar_y + 10, zone_w, 16, 16, "NEXT >", 0xFFFF);
}

/**
 * @brief       播放指定的wav文件（支持触摸控制）
 * @param       fname : 文件路径+文件名
 * @retval      TP_NEXT : 下一首
 *              TP_PREV : 上一首
 *              其他值, 播放失败
 */
uint8_t wav_play_song(uint8_t *fname)
{
    uint8_t key = 0;
    uint8_t res = 0;
    
    i2s_play_end = ESP_FAIL;
    i2s_play_next_prev = ESP_FAIL;
    g_audiodev.file = (FIL*)heap_caps_malloc(sizeof(FIL), MALLOC_CAP_DMA);
    g_audiodev.tbuf = heap_caps_malloc(WAV_TX_BUFSIZE, MALLOC_CAP_DMA);       /* 分配DMA缓冲区 */

    myi2s_init();                                   /* I2S硬件初始化 */
    vTaskDelay(pdMS_TO_TICKS(50));                  /* 等待稳定 */

    if (g_audiodev.file && g_audiodev.tbuf)
    {
        memset(g_audiodev.file, 0, sizeof(FIL));      /* 清空文件结构体 */
        memset(g_audiodev.tbuf, 0, WAV_TX_BUFSIZE);   /* 清空缓冲区 */
        memset(&wavctrl, 0, sizeof(__wavctrl));       /* 清空WAV控制结构体 */
        res = wav_decode_init(fname, &wavctrl);       /* 解析WAV文件头信息 */

        if (res == 0)                               /* 解析成功 */
        {
            /* 根据音频位数配置I2S数据宽度 */
            if (wavctrl.bps == 16)                  /* 16位音频，设置I2S为16位模式 */
            {
                i2s_set_samplerate_bits_sample(wavctrl.samplerate, I2S_DATA_BIT_WIDTH_16BIT);
            }
            else if (wavctrl.bps == 24)
            {
                i2s_set_samplerate_bits_sample(wavctrl.samplerate, I2S_DATA_BIT_WIDTH_24BIT);
            }
            /* 配置 ES8311 codec 的采样率、声道数和位深 */
            esp_codec_dev_sample_info_t fs = {
                .sample_rate = wavctrl.samplerate,
                .channel = (wavctrl.nchannels == 2) ? 2 : 1,
                .bits_per_sample = (wavctrl.bps == 24) ? 24 : 16,
            };
            es8311_handle->set_fs(es8311_handle, &fs);      // 同步codec参数
            res = f_open(g_audiodev.file, (TCHAR*)fname, FA_READ);      /* 重新打开音频文件（用于读取数据） */

            if (res == FR_OK)
            {
                audio_start();  /* 使能I2S播放 */
                tp_draw_control_bar();  /* 绘制触摸控制栏 */
                /* 创建音乐播放任务 */
                if (MUSICTask_Handler == NULL && res == FR_OK)
                {
                    taskENTER_CRITICAL(&my_spinlock);
                    xTaskCreate(music, "music", 4096, &MUSICTask_Handler, 5, NULL);
                    taskEXIT_CRITICAL(&my_spinlock);
                }

                while (res == FR_OK)
                { 
                    while (1)
                    {
                        /* 检查播放是否结束 */
                        if (i2s_play_end == ESP_OK)
                        {
                            res = TP_NEXT;
                            break;
                        }

                        /* 扫描触摸屏获取用户操作 */
                        key = tp_scan_zone();

                        switch (key)
                        {
                            case TP_NEXT:       /* 下一首 */
                            case TP_PREV:       /* 上一首 */
                                i2s_play_next_prev = ESP_OK;
                                break;

                            case TP_PLAYPAUSE:  /* 播放/暂停切换 */
                                if ((g_audiodev.status & 0x0F) == 0x03)
                                {
                                    audio_stop();      /* 正在播放，暂停I2S */
                                }
                                else if ((g_audiodev.status & 0x0F) == 0x00)
                                {
                                    audio_start();     /* 暂停状态，恢复播放 */
                                }
                                vTaskDelay(pdMS_TO_TICKS(200));  /* 延时去抖 */
                                break;

                            default:
                                break;
                        }

                        /* 更新播放时间显示 */
                        if ((g_audiodev.status & 0x0F) == 0x03)                 /* 仅在播放时更新 */
                        {
                            wav_get_curtime(g_audiodev.file, &wavctrl);         /* 获取当前播放进度 */
                            audio_msg_show(wavctrl.totsec, wavctrl.cursec, wavctrl.bitrate);
                        }

                        vTaskDelay(pdMS_TO_TICKS(10));
                    }

                    /* 用户点击了上一首/下一首，返回对应键值 */
                    if (key == TP_NEXT || key == TP_PREV)
                    {
                        res = (key == TP_NEXT) ? TP_NEXT : TP_PREV;
                        break;
                    }
                }
            }
            else
            {
                res = 0xFF; /* 文件打开失败 */
            }
        }
        else
        {
            res = 0xFF; /* 文件解析失败 */
        }
    }
    else
    {
        res = 0xFF; /* 内存分配失败 */
    }

    /* 释放资源 */
    heap_caps_free(g_audiodev.file);
    heap_caps_free(g_audiodev.tbuf);
    g_audiodev.tbuf = NULL;
    g_audiodev.file = NULL;
    MUSICTask_Handler = NULL;
    return res;
}
 