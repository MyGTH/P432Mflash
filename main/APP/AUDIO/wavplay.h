#ifndef __WAVPLAY_H
#define __WAVPLAY_H

#include "audioplay.h"
#include "ff.h"
#include "es8311_codec.h"
#include "es_common.h"
#include "key.h"
#include "driver/i2s_std.h"
#include "led.h"
#include "myi2s.h"

/* 外部 ES8311 句柄，定义在 main.c 或其他文件中 */
extern const audio_codec_if_t *es8311_handle;

#define WAV_TX_BUFSIZE    3072  /* 定义WAV TX缓冲区大小 */

/* 触摸屏操作键值定义 */
#define TP_NONE      0   /* 无操作 */
#define TP_NEXT      1   /* 下一首 */
#define TP_PREV      2   /* 上一首 */
#define TP_PLAYPAUSE 3   /* 播放/暂停 */

typedef struct
{
    uint32_t ChunkID;           /* chunk id; 通常为 "RIFF", 即 0X46464952 */
    uint32_t ChunkSize;         /* 文件块大小; 等于文件总大小-8 */
    uint32_t Format;            /* 格式; WAVE, 即 0X45564157 */
} ChunkRIFF;                    /* RIFF块 */

typedef struct
{
    uint32_t ChunkID;           /* chunk id; 通常为 "fmt ", 即 0X20746D66 */
    uint32_t ChunkSize;         /* 块数据大小(不包括 chunk ID 和 Size); 通常为:20 */
    uint16_t AudioFormat;       /* 音频格式; 0X01表示线性PCM; 0X11表示IMA ADPCM */
    uint16_t NumOfChannels;     /* 声道数量; 1表示单声道; 2表示立体声 */
    uint32_t SampleRate;        /* 采样率; 例如 0X1F40 表示 8Khz */
    uint32_t ByteRate;          /* 字节率(每秒字节数) */
    uint16_t BlockAlign;        /* 块对齐(字节数) */
    uint16_t BitsPerSample;     /* 每个采样的位数; 对于4位ADPCM，该值为4 */
/*  uint16_t ByteExtraData;     额外数据; 2字节; 对于PCM格式，通常没有该字段 */
} ChunkFMT;                     /* fmt块 */

typedef struct 
{
    uint32_t ChunkID;           /* chunk id; 通常为 "fact", 即 0X74636166 */
    uint32_t ChunkSize;         /* 块数据大小(不包括 chunk ID 和 Size); 通常为:4 */
    uint32_t NumOfSamples;      /* 采样总数 */
} ChunkFACT;                    /* fact块 */

typedef struct 
{
    uint32_t ChunkID;           /* chunk id; 通常为 "LIST", 即 0X5453494C */
    uint32_t ChunkSize;         /* 块数据大小(不包括 chunk ID 和 Size); 通常为:4 */
} ChunkLIST;                    /* LIST块 */

typedef struct
{
    uint32_t ChunkID;           /* chunk id; 通常为 "data", 即 0X61746164 */
    uint32_t ChunkSize;         /* 数据块大小(不包括 chunk ID 和 Size) */
} ChunkDATA;                    /* data块 */

typedef struct
{ 
    ChunkRIFF riff;             /* riff块 */
    ChunkFMT fmt;               /* fmt块 */
/*  ChunkFACT fact;            fact块, 对于非PCM格式可能包含 */
    ChunkDATA data;             /* data块 */
} __WaveHeader;                 /* WAV文件头结构 */

typedef struct
{ 
    uint16_t audioformat;       /* 音频格式; 0X01表示线性PCM; 0X11表示IMA ADPCM */
    uint16_t nchannels;         /* 声道数量; 1表示单声道; 2表示立体声 */
    uint16_t blockalign;        /* 块对齐(字节数) */
    uint32_t datasize;          /* WAV数据块大小 */

    uint32_t totsec;            /* 总时长, 单位:秒 */
    uint32_t cursec;            /* 当前播放时间 */

    uint32_t bitrate;           /* 比特率(位/秒) */
    uint32_t samplerate;        /* 采样率 */
    uint16_t bps;               /* 位深, 如16bit,24bit,32bit */

    uint32_t datastart;         /* 数据起始偏移地址(相对于文件开头) */
} __wavctrl;                    /* wav控制结构体，保存播放相关信息 */

/* 函数声明 */
uint8_t wav_decode_init(uint8_t *fname, __wavctrl *wavx);   /* WAV文件解码初始化 */
uint8_t wav_play_song(uint8_t *fname);                      /* 播放指定的WAV文件 */

#endif