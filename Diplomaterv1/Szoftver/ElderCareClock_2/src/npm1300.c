#include "npm1300.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>

static const struct i2c_dt_spec dev_i2c = I2C_DT_SPEC_GET(I2C_NODE);

bool npmIsReady(void)
{
    	if(!device_is_ready(dev_i2c.bus))
	{
		printk("I2C bus %s is not ready\n", dev_i2c.bus->name);
		return false;
	}

    return true;
}

uint16_t measureBatteryVoltage(void)
{
	uint8_t measureBufferAddress[2] = {MEASUREMENTS, VBAT_MEASURE_TRIGGER_LSB};
	uint16_t result = 0;
	uint8_t tmp;
	int err;

	err = i2c_write_dt(&dev_i2c, measureBufferAddress, sizeof(measureBufferAddress));
	if(err != 0)
	{
		printk("Failed to write to I2C device address 0x%c at Reg. 0x%c\n", dev_i2c.addr, MEASUREMENTS);
	}

	k_sleep(K_MSEC(10));

	measureBufferAddress[1] = VBAT_MEASURE_RESULT_MSB;
	err = i2c_write_dt(&dev_i2c, measureBufferAddress, sizeof(measureBufferAddress));
	if(err != 0)
	{
		printk("Failed to write to I2C device address 0x%c at Reg. 0x%c\n", dev_i2c.addr, VBAT_MEASURE_RESULT_MSB);
	}

	err = i2c_read_dt(&dev_i2c, &tmp, sizeof(tmp));
	if(err != 0)
	{
		printk("Failed to read to I2C device address 0x%c at Reg. 0x%c\n", dev_i2c.addr, MEASUREMENTS);
	}
	else
	{
		result = (tmp << 2u);
	}

	measureBufferAddress[1] = VBAT_MEASURE_RESULT_LSB;
	err = i2c_write_dt(&dev_i2c, measureBufferAddress, sizeof(measureBufferAddress));
	if(err != 0)
	{
		printk("Failed to write to I2C device address 0x%c at Reg. 0x%c\n", dev_i2c.addr, VBAT_MEASURE_RESULT_LSB);
	}

	err = i2c_read_dt(&dev_i2c, &tmp, sizeof(tmp));
	if(err != 0)
	{
		printk("Failed to read to I2C device address 0x%c at Reg. 0x%c\n", dev_i2c.addr, MEASUREMENTS);
	}
	else
	{
		result |= tmp;
	}

	result = (result*5000)/1024;

	printk("Battery voltage: %d mV\n", result);

	return result;
}