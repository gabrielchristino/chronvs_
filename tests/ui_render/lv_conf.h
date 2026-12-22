/* LVGL on the PC: the watch's configuration, with a larger heap because
 * pointers take 8 bytes here instead of 4. */
#include "../../src/c3/lv_conf.h"
#undef LV_MEM_SIZE
#define LV_MEM_SIZE (256U * 1024U)
