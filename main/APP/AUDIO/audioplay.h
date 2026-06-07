 

#ifndef __AUDIOPLAY_H
#define __AUDIOPLAY_H

#include "ff.h"
#include "wavplay.h"
#include "exfuns.h"
#include "myi2s.h"
#include "mipi_lcd.h"
#include "text.h"

/* 音频设备结构体 */
typedef struct
{
    uint8_t *tbuf;      /* 临时缓冲区，仅在24bit解码时使用 */
    FIL *file;          /* 音频文件指针 */

    uint8_t status;     /* 状态标志位：
                           bit0: 0=暂停播放, 1=继续播放
                           bit1: 0=结束播放, 1=开始播放 */
} __audiodev;

extern __audiodev g_audiodev;   /* 全局音频设备对象 */

/* 函数声明 */
void audio_start(void);                                                 /* 开始音频播放 */
void audio_stop(void);                                                  /* 停止音频播放 */
uint16_t audio_get_tnum(uint8_t *path);                                 /* 获取指定路径下目标文件的总数 */
void audio_index_show(uint16_t index, uint16_t total);                  /* 显示曲目索引 */
void audio_msg_show(uint32_t totsec, uint32_t cursec, uint32_t bitrate);/* 显示播放时间、比特率等信息 */
void audio_play(void);                                                  /* 播放音乐 */
uint8_t audio_play_song(uint8_t *fname);                                /* 播放指定的音频文件 */

#endif