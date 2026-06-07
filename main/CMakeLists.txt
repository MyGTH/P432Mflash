idf_component_register(SRCS "main.c"
                            "APP/AUDIO/audioplay.c"
                            "APP/AUDIO/wavplay.c"
                    INCLUDE_DIRS "."
                                 "APP/AUDIO"
                    REQUIRES esp_codec_dev fatfs nvs_flash freertos driver BSP TEXT MYFATFS)
