#ifndef _ACCELBMI270_H_
#define _ACCELBMI270_H_

#include <stdint.h>
#include <stdbool.h>


int8_t bmi270_init_step_feature(void);
uint32_t read_step_count(void);

#endif