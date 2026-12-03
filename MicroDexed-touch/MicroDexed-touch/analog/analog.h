#ifndef _ANALOG_H_
#define _ANALOG_H_
#include "Arduino.h"

void analog_update_all_settings();          // ANALOG 1 and ANALOG 2
void analog_update_instance(uint8_t inst);   // one instance (0, 1)
void analog_update_single_setting();
void update_analog_params();

#endif