#include "bsp/dp32g030/gpio.h"
extern volatile GPIO_Bank_t gTestGpioC;
#undef GPIOC
#define GPIOC (&gTestGpioC)
