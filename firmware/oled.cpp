#include "hal.h"

static THD_WORKING_AREA(waoledThread, 512);

void InitOLED()
{
    chThdCreateStatic(waoledThread, sizeof(waoledThread), NORMALPRIO, _show_oled_thd, nullptr);
}

void _show_oled_thd(void*)
{

    
}