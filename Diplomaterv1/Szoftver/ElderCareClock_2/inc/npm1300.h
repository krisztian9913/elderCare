#ifndef _NPM1300_H_
#define _NPM1300_H_

#include <stdint.h>
#include <stdbool.h>

#define I2C_NODE	DT_NODELABEL(pmic_main)

#define MEASUREMENTS				0x05
#define VBAT_MEASURE_TRIGGER_LSB	0x00
#define VBAT_MEASURE_RESULT_MSB	(VBAT_MEASURE_TRIGGER_LSB + 0x11)
#define VBAT_MEASURE_RESULT_LSB (VBAT_MEASURE_TRIGGER_LSB + 0x1A)

bool npmIsReady(void);
uint16_t measureBatteryVoltage(void);

#endif