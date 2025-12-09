#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>
#include "bmi270.h"
#include "bmi270_config_file.h"

#define BMI270_NODE DT_NODELABEL(accelerometer_hp)

static struct bmi2_dev bmi2dev;
static const struct i2c_dt_spec bmi270_i2c = I2C_DT_SPEC_GET(BMI270_NODE);
static uint8_t i2c_addr = BMI2_I2C_PRIM_ADDR;  //0x68

int8_t set_feature_config(struct bmi2_dev *bmi2dev)
{
    int8_t rslt;

    struct bmi2_sens_config config;

    config.type = BMI2_STEP_COUNTER;

    rslt = bmi270_get_sensor_config(&config, 1, bmi2dev);
    if(rslt == BMI2_OK)
    {
        config.cfg.step_counter.watermark_level = 1;

        rslt = bmi270_set_sensor_config(&config, 1, bmi2dev);
    }

    return rslt;
}

int8_t bmi2_i2c_read(uint8_t reg_addr, uint8_t *reg_data, uint32_t len, void *intf_ptr)
{
    int8_t ret;
    if(!device_is_ready(bmi270_i2c.bus))
    {
        printk("BMI270 bus is not ready!\n");
        return BMI2_E_COM_FAIL;
    }

    ret = i2c_burst_read_dt(&bmi270_i2c, reg_addr, reg_data, len);

    return (ret == 0) ? BMI2_OK : BMI2_E_COM_FAIL;
}

int8_t bmi2_i2c_write(uint8_t reg_addr, uint8_t *reg_data, uint32_t len, void *intf_ptr)
{
    int8_t ret;
    
    if(!device_is_ready(bmi270_i2c.bus))
    {
        printk("BMI270 bus is not ready!\n");
        return BMI2_E_COM_FAIL;
    }

    ret = i2c_burst_write_dt(&bmi270_i2c, reg_addr, reg_data, len);

    return (ret == 0) ? BMI2_OK : BMI2_E_COM_FAIL;
}

void bmi2_delay_us(uint32_t period, void *intf_ptr)
{
    k_usleep(period);
}

/*int8_t bmi270_init_step_feature(void)
{
    int8_t rslt;
    

    bmi2dev.intf = BMI2_I2C_INTF;
    bmi2dev.read = bmi2_i2c_read;
    bmi2dev.write = bmi2_i2c_write;
    bmi2dev.delay_us = bmi2_delay_us;
    bmi2dev.read_write_len = (uint16_t)32;
    bmi2dev.intf_ptr = NULL;
    bmi2dev.config_file_ptr = bmi270_config;
    bmi2dev.config_size = sizeof(bmi270_config);

    rslt = bmi270_init(&bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("bmi270_init error: %d\n", rslt);
        return rslt;
    }

    uint8_t sens_list[] = {BMI2_ACCEL, BMI2_STEP_COUNTER};

    rslt = bmi270_sensor_enable(sens_list, 1, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("sensor_enable error: %d\n", rslt);
        return rslt;
    }

    struct bmi2_sens_config cfg;
    cfg.type = BMI2_STEP_COUNTER;

    rslt = bmi270_get_sensor_config(&cfg, 1, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("get_sensor_config error: %d\n", rslt);
        return rslt;
    }

    rslt = bmi270_set_sensor_config(&cfg, 1, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("set_sensor_config error: %d\n", rslt);
        return rslt;
    }

    struct bmi2_int_pin_config int_cfg = {
        .pin_type = BMI2_INT1,
        .int_latch = BMI2_INT_NON_LATCH,
        .pin_cfg[0].lvl = BMI2_INT_ACTIVE_HIGH,
        .pin_cfg[0].od = BMI2_INT_PUSH_PULL,
        .pin_cfg[0].output_en = BMI2_INT_OUTPUT_ENABLE,
        .pin_cfg[0].input_en = BMI2_INT_INPUT_DISABLE,
    };

    rslt = bmi2_set_int_pin_config(&int_cfg, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("set_pin_config error: %d\n", rslt);
        return rslt;
    }

    rslt = bmi2_map_feat_int(BMI2_STEP_COUNTER, BMI2_INT1, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("map_feat_int error: %d\n", rslt);
        return rslt;
    }

    return BMI2_OK;
}*/

int8_t bmi270_init_step_feature(void)
{
    int8_t rslt;
    

    bmi2dev.intf = BMI2_I2C_INTF;
    bmi2dev.read = bmi2_i2c_read;
    bmi2dev.write = bmi2_i2c_write;
    bmi2dev.delay_us = bmi2_delay_us;
    bmi2dev.read_write_len = (uint16_t)32;
    bmi2dev.intf_ptr = NULL;
    bmi2dev.config_file_ptr = bmi270_config;
    bmi2dev.config_size = sizeof(bmi270_config);

    struct bmi2_feat_sensor_data sensor_data = { 0 };

    uint8_t sensor_sel[2] = {BMI2_ACCEL, BMI2_STEP_COUNTER};
    uint16_t int_status = 0;

    struct bmi2_sens_int_config sens_int = {.type = BMI2_STEP_COUNTER, .hw_int_pin = BMI2_INT1};

    sensor_data.type = BMI2_STEP_COUNTER;

    rslt = bmi270_init(&bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("bmi270_init error: %d\n", rslt);
        return rslt;
    }

    rslt = bmi270_sensor_enable(sensor_sel, 2, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("bmi270_sensor_enable error: %d\n", rslt);
        return rslt;
    }

    rslt = set_feature_config(&bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("watermark not set to 1 (20 steps)\nerror code: %d\n", rslt);
        return rslt;
    }

    rslt = bmi270_map_feat_int(&sens_int, 1, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("Interrupt not set\nerror code: %d\n", rslt);
        return rslt;
    }

    printk("Step counter set\n");
    return BMI2_OK;

}

uint32_t read_step_count(void)
{
    int8_t rslt;
    uint32_t steps;
    struct bmi2_feat_sensor_data sens_data = {0};

    sens_data.type = BMI2_STEP_COUNTER;

    rslt = bmi270_get_feature_data(&sens_data, 1, &bmi2dev);
    if(rslt != BMI2_OK)
    {
        printk("get_sensor_data error: %d\n", rslt);
        return 0;
    }

    steps = sens_data.sens_data.step_counter_output;

    return steps;
}