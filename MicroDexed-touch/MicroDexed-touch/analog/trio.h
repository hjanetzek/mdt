#ifndef _TRIO_H_
#define _TRIO_H_
#include "Arduino.h"

void trio_update_all_settings();          // TRIO 1 and TRIO 2
void trio_update_instance(uint8_t inst);   // one instance (0, 1)
void trio_update_single_setting();
void update_trio_params();

#endif