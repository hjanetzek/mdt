//
// pins_arduino.h
//
// Teensy 4.1 pin facts some libraries ask for. The pins themselves are
// served by the board HAL, see arduino_set_pin_handler().
//
#ifndef _arduino_pins_arduino_h
#define _arduino_pins_arduino_h

#define NUM_DIGITAL_PINS	55
#define NUM_ANALOG_INPUTS	18
#define CORE_NUM_DIGITAL	55

#define digitalPinHasPWM(p)	(0)
#define portOutputRegister(pin)	((volatile uint8_t *) 0)
#define portInputRegister(pin)	((volatile uint8_t *) 0)
#define digitalPinToBitMask(pin) (0)

#endif
