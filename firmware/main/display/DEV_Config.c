#include "DEV_Config.h"
bool display_fault=false;
UBYTE DEV_Module_Init(void) {
 gpio_config_t c={.pin_bit_mask=(1ULL<<13)|(1ULL<<14)|(1ULL<<15)|(1ULL<<26)|(1ULL<<27),.mode=GPIO_MODE_OUTPUT};
 gpio_config(&c); gpio_set_direction(25,GPIO_MODE_INPUT); gpio_set_level(15,1); return 0;
}
void DEV_SPI_WriteByte(UBYTE data) {
 gpio_set_level(15,0);
 for(int i=0;i<8;i++){gpio_set_level(14,!!(data&128)); data<<=1; gpio_set_level(13,1); gpio_set_level(13,0);}
 gpio_set_level(15,1);
}
