
#ifndef __JPEG_H_
#define __JPEG_H_

#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "piclib.h"
#include "esp_vfs_fat.h"
#include "driver/jpeg_decode.h"


/* º¯ÊıÉùÃ÷ */
TickType_t jpeg_decode(const char *filename, int width, int height); /* JPEG½âÂë */

#endif