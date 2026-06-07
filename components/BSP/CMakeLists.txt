set(src_dirs
            LED
            LCD
            MYIIC
            TOUCH
            SDMMC
            SPIFFS
            KEY
            MYI2S
            ES8311)
            

set(include_dirs
            LED
            LCD
            MYIIC
            TOUCH
            SDMMC
            SPIFFS
            KEY
            MYI2S
            ES8311)

set(requires
            driver
            esp_lcd
            esp_common
            fatfs
            spiffs
            esp_codec_dev)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})

component_compile_options(-ffast-math -O3 -Wno-error=format=-Wno-format)