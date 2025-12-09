/*
 * Copyright (c) 2016 Intel Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/pwm.h> 
#include <zephyr/sys/printk.h>
#include <zephyr/drivers/uart.h>

#include <zephyr/logging/log.h>
#include <modem/nrf_modem_lib.h>
#include <nrf_modem_at.h>
#include <modem/lte_lc.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/mqtt.h>
//#include <zephyr/logging/log.h>
//#include <modem/pdn.h>

#include "mqtt_connection.h"
#include <time.h>
#include <hw_id.h>

//#define LOG
//LOG_MODULE_REGISTER(ElderCareClock, LOG_LEVEL_INF);

//RTOS defines
#define STACK_SIZE	2048
#define SEND_DATA_THREAD_PRIORITY	6u

K_THREAD_STACK_DEFINE(SendDatatThreadStack, STACK_SIZE);

struct k_thread SendDataThreadData;


#define SLEEP_TIME_MS   1000


/* The devicetree node identifier for the "led0" alias. */
//#define LED0_NODE DT_ALIAS(led0)

#define SW0_NODE	DT_ALIAS(sw0)

//#define LOG


static K_SEM_DEFINE(lte_connected, 0, 1);
static K_SEM_DEFINE(sendDataSEM, 0, 1);
K_MUTEX_DEFINE(lte_mutex);



/*
 * A build error on this line means your board is unsupported.
 * See the sample documentation for information on how to fix this.
 */
//static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(SW0_NODE, gpios);

struct clockData_t
{
	char deviceID[5];  //!< e.g nrf-<E5F6>
	struct tm time;    //!< year, month, day, hour, minute, seconds. it will get time from the GNSS or the Server
	float latitude;    //!< latitude from GNSS 6digit precision
	float longitude;   //!< longitude from GNSS 6digit precision
	float altitude;	   //!< altitude from GNSS 6digit precision
	uint32_t stepCounter; //!< stepcounter holder for the BMI270 sensor
	bool fallDetected;    //!< True when detect a fall event, else False
	bool buttonPressed;   //!< When press the button set this True, else False
	uint16_t batteryVoltage; //!< The battery voltage in mV
};

struct clockData_t datas;

static struct mqtt_client client;
static struct pollfd fds;
volatile bool connected = false;

void button_pressed(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	datas.buttonPressed = true;
	printk("Button pressed\n");
	k_sem_give(&sendDataSEM);
}

static struct gpio_callback button_cb_data;

static void lte_handler(const struct lte_lc_evt *const evt)
{
	switch(evt->type)
	{
		case LTE_LC_EVT_NW_REG_STATUS:
			if((evt->nw_reg_status != LTE_LC_NW_REG_REGISTERED_HOME) &&
				(evt->nw_reg_status != LTE_LC_NW_REG_REGISTERED_ROAMING))
				{
					break;
				}
				#ifdef LOG
					LOG_INF("Network registration status: %s", evt->nw_reg_status == LTE_LC_NW_REG_REGISTERED_HOME ? 
							"Connected - home network" : "Connected - roaming");
				#else
					printk("Network registration status: %s", evt->nw_reg_status == LTE_LC_NW_REG_REGISTERED_HOME ? 
							"Connected - home network" : "Connected - roaming");

				#endif
				
				k_sem_give(&lte_connected);


			break;

		case LTE_LC_EVT_RRC_UPDATE:
			#ifdef LOG
				LOG_INF("RRC mode: %s", evt->rrc_mode == LTE_LC_RRC_MODE_CONNECTED ? "Connected" : "Idle");
			#else
				printk("RRC mode: %s", evt->rrc_mode == LTE_LC_RRC_MODE_CONNECTED ? "Connected" : "Idle");
			#endif
			break;

		case LTE_LC_EVT_CELL_UPDATE:
			#ifdef LOG
				LOG_INF("LTE cell changed: Cell ID: %d, Tracking area: %d\n", evt->cell.id, evt->cell.tac);
			#else
				printk("LTE cell changed: Cell ID: %d, Tracking area: %d\n", evt->cell.id, evt->cell.tac);
			#endif
			break;

		default:
			break;
	}
}

static int modem_configure(void)
{
	int err;

	printk("Initailizing modem library\n");

	err = nrf_modem_lib_init();
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to initialize the modem library, error: %d\n", err);
		#else
			printk("Failed to initialize the modem library, error: %d\n", err);
		#endif

		return err;
	}

	err = certificate_provision();
	if(err != 0)
	{
		#ifdef LOG
			LOG_ERR("Failed to provision certificates");
		#else
			printk("Failed to provision certificates\n");
		#endif

		return err;
	}

	// Modem offline
	nrf_modem_at_printf("AT+CFUN=0");

	// RFFE eszköz regisztrálása (Infineon BGSA143)
	err = nrf_modem_at_printf("AT%%XMIPIRFFEDEV=1,6,50,26,184");
	if(err != 0)
	{
		#ifdef LOG
			LOG_ERR("Failed to register RFFE device, err %d", err);
		#else
			printk("Failed to register RFFE device, err %d\n", err);
		#endif
		return err;
	}


	//INIT állapot
	err = nrf_modem_at_printf("AT%%XMIPIRFFECTRL=1,0,1,28,184");
	if(err != 0)
	{
		#ifdef LOG
			LOG_ERR("Failed to configure INIT state, err %d", err);
		#else
			printk("Failed to configure INIT state, err %d\n", err);
		#endif
		return err;
	}

	// OFF állapot
	err = nrf_modem_at_printf("AT%%XMIPIRFFECTRL=1,2,1,28,184");
    if (err < 0) {

		#ifdef LOG
        	LOG_ERR("Failed to configure OFF state, err %d", err);
		#else
			printk("Failed to configure OFF state, err %d\n", err);
		#endif

        return err;
    }

	// Modem online
    nrf_modem_at_printf("AT+CFUN=1");

	#ifdef LOG
    	LOG_INF("RFFE device configured successfully");
		LOG_INF("Connecting to LTE network\n");
	#else
		printk("RFFE device configured successfully\n");
		printk("Connecting to LTE network\n");
	#endif


	
	err = lte_lc_connect_async(lte_handler);
	if(err!= 0)
	{
		#ifdef LOG
			LOG_ERR("Error in lte_lc_connect_async, err: %d\n", err);
		#else
			printk("Error in lte_lc_connect_async, err: %d\n", err);
		#endif

		return err;
	}

	return 0;
}

int connect2MQTTBroker(void)
{

	uint32_t connectAttempt = 0;
	int err;

	
	#ifdef LOG
		LOG_INF("Connected to LTE network");
	#else
		printk("Connected to LTE network\n");
	#endif

	err = client_init(&client);
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to initialize MQTT client: %d", err);
		#else
			printk("Failed to initialize MQTT client: %d\n", err);
		#endif

		return err;
	}

	if(connectAttempt++ > 0)
	{
		#ifdef LOG
			LOG_INF("Reconnecting in %d seconds...",
				CONFIG_MQTT_RECONNECT_DELAY_S);
		#else
			printk("Reconnecting in %d seconds...",
				CONFIG_MQTT_RECONNECT_DELAY_S);
		#endif

		k_sleep(K_SECONDS(CONFIG_MQTT_RECONNECT_DELAY_S));
	}

	err = mqtt_connect(&client);
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Error in mqtt_connect: %d", err);
		#else
			printk("Error in mqtt_connect: %d\n", err);
		#endif

		return err;
	}

	while(!connected)
	{
		mqtt_input(&client);
		mqtt_live(&client);
		k_sleep(K_MSEC(100));
	}

	connected = false;

	err = fds_init(&client,&fds);
	if (err) {
		#ifdef LOG
			LOG_ERR("Error in fds_init: %d", err);
		#else
			printk("Error in fds_init: %d", err);
		#endif
		
		return err;
	}

	return 0;
}

void sendClockData(struct clockData_t data)
{
	int err;
	char jsonFormat[256];

	snprintf(jsonFormat, sizeof(jsonFormat), 
			"{\n"
				"\"device_id\":\"%s\",\n"
				"\"time_utc\":\"%04d-%02d-%02dT%02d:%02d:%02dZ\",\n"
				"\"latitude\":%.6f,\n"
				"\"longitude\":%.6f,\n"
				"\"altitude\":%.2f,\n"
				"\"stepcounter\":%d,\n"
				"\"fall_detected\":%s,\n"
				"\"button_pushed\":%s,\n"
				"\"battery_voltage\":%d\n"
			"}", 
			data.deviceID, data.time.tm_year + 1900, data.time.tm_mon + 1, 
			data.time.tm_mday, data.time.tm_hour, data.time.tm_min, data.time.tm_sec,
			(double)data.latitude, (double)data.longitude, (double)data.altitude, data.stepCounter, data.fallDetected ? "true" : "false",
			data.buttonPressed ? "true" : "false", data.batteryVoltage);

	#ifdef LOG
		LOG_INF("JSON Format: %s\n", jsonFormat);
	#else
		printk("JSON Format: %s\n", jsonFormat);
	#endif

	err = data_publish(&client, MQTT_QOS_1_AT_LEAST_ONCE, (uint8_t *)jsonFormat, strlen(jsonFormat));
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Error indata_publish, err %d", err);
		#else
			printk("Error indata_publish, err %d\n", err);
		#endif
	}
}

void sendDataThread(void *arg1, void *arg2, void *arg3)
{

	int err;

	err = connect2MQTTBroker();
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to connect to the MQTT Broker\n");
		#else
			printk("Failed to connect to the MQTT Broker\n");
		#endif

		NVIC_SystemReset;
		return;
	}

	

	err = data_publish(&client, MQTT_QOS_1_AT_LEAST_ONCE, (uint8_t *)"Hello", sizeof("Hello"));
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Error in data_publish, err %d", err);
		#else
			printk("Error in data_publish, err %d", err);
		#endif
		
	}

	k_sleep(K_MSEC(100));

	err = lte_lc_func_mode_set(LTE_LC_FUNC_MODE_OFFLINE);
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to turn off the RF modul\n");
		#else
			printk("Failed to turn off the RF modul\n");
		#endif
	}

	#ifdef LOG
		LOG_INF("Turn off LTE\n");
	#else
		printk("Turn off LTE\n");
	#endif

	for(;;)
	{
		k_sem_take(&sendDataSEM, K_FOREVER);

		#ifdef LOG
			LOG_INF("Start send Data\n");
		#else
			printk("Start send Data\n");
		#endif

		k_mutex_lock(&lte_mutex, K_FOREVER);

		err = lte_lc_func_mode_set(LTE_LC_FUNC_MODE_NORMAL);
		if(err)
		{
			#ifdef LOG
				LOG_ERR("Failed to enable LTE function mode\n");
			#else
				printk("Failed to enable LTE function mode\n");
			#endif
		}

		#ifdef LOG
			LOG_INF("Wait LTE connect\n");
		#else
			printk("Wait LTE connect\n");
		#endif

		k_sleep(K_MSEC(10));
		k_sem_take(&lte_connected, K_FOREVER);

		k_mutex_unlock(&lte_mutex);

		#ifdef LOG
			LOG_INF("LTE connected\n");
		#else
			printk("LTE connected\n");
		#endif

		err = mqtt_live(&client);

		if(err)
		{
			err = connect2MQTTBroker();
			if(err)
			{
				#ifdef LOG
					LOG_ERR("Failed to connect to the MQTT Broker\n");
				#else
					printk("Failed to connect to the MQTT Broker\n");
				#endif
				//return;
			}
		}
		

		sendClockData(datas);
		k_sleep(K_MSEC(100));

		if(datas.buttonPressed)
		{
			datas.buttonPressed = false;
		}

		if(datas.fallDetected)
		{
			datas.fallDetected = false;
		}

		err = lte_lc_func_mode_set(LTE_LC_FUNC_MODE_OFFLINE);
		if(err)
		{
			#ifdef LOG
				LOG_ERR("Failed to turn off the RF modul\n");
			#else
				printk("Failed to turn off the RF modul\n");
			#endif
		}

		#ifdef LOG
			LOG_INF("Turn off LTE\n");
		#else
			printk("Turn off LTE\n");
		#endif
	}
}

void initClokcDatas(void)
{
	int err;
	char id[25];
	uint8_t i;

	err = hw_id_get(id, sizeof(id));
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to get nRFID, err %d\n", err);
		#else
			printk("Failed to get nRFID, err %d\n", err);
		#endif

		return;
	}

	for(i = 0; i < sizeof(datas.deviceID) - 1; i++)
	{
		datas.deviceID[i] = id[i];
	}

	#ifdef LOG
		LOG_INF("Device is: %s", datas.deviceID);
	#else
		printk("Device is: %s\n", datas.deviceID);
	#endif

	datas.time.tm_year = 2025 - 1900; //GNSS konevrtálás miatt kel majd a -1900
	datas.time.tm_mon = 10 - 1; //GNSS konevrtálás miatt kel majd a -1
	datas.time.tm_mday = 12;
	datas.time.tm_hour = 11;
	datas.time.tm_min = 54;
	datas.time.tm_sec = 30;

	datas.latitude = 0.00000;
	datas.longitude = 0.00000;
	datas.altitude = 0.00000;

	datas.stepCounter = 0;
	datas.fallDetected = false;
	datas.buttonPressed = false;
	datas.batteryVoltage = 3300;
}

int main(void)
{
	
	k_tid_t thread0ID;;
	int err;
	

	if(!device_is_ready(button.port))
	{
		return -1;
	}

	gpio_pin_configure_dt(&button, GPIO_INPUT);
	gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&button_cb_data, button_pressed, BIT(button.pin));
	gpio_add_callback(button.port, &button_cb_data);

	
	initClokcDatas();


	err = modem_configure();
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to configure the modem");
		#else
			printk("Failed to configure the modem\n");
		#endif

		return err;
	}

	k_sem_take(&lte_connected, K_FOREVER);
	//LTEConnected = false;

	#ifdef LOG
		LOG_INF("Init Threads\n");
	#else
		printk("Init Threads\n");
	#endif

	thread0ID = k_thread_create(&SendDataThreadData, SendDatatThreadStack, K_THREAD_STACK_SIZEOF(SendDatatThreadStack), sendDataThread, NULL, NULL, NULL, SEND_DATA_THREAD_PRIORITY, 0, K_NO_WAIT);
	

}
