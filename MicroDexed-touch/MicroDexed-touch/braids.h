#ifndef _BRAIDS_H_
#define _BRAIDS_H_

#include "Arduino.h"

void update_braids_params();
void braids_update_all_settings();
void braids_update_single_setting();
void braids_update_setting(uint8_t row);   // one row of the Braids page -> engine (also MIDI CC)

#endif