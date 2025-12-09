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

#include <modem/nrf_modem_lib.h>
#include <nrf_modem_at.h>
#include <modem/lte_lc.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/mqtt.h>
//#include <zephyr/logging/log.h>
//#include <modem/pdn.h>
#include <nrf_modem_gnss.h>

#include "mqtt_connection.h"
#include "npm1300.h"
#include "accelBMI270.h"
#include <time.h>
#include <hw_id.h>

//#define LOG
//LOG_MODULE_REGISTER(ElderCareClock, LOG_LEVEL_INF);

//RTOS defines
#define STACK_SIZE	2048
#define GNSS_THREAD_PRIORITY		7u
#define SEND_DATA_THREAD_PRIORITY	6u

#define SLEEP_TIME_MS   1000

/* The devicetree node identifier for the "led0" alias. */
#define LED0_NODE DT_ALIAS(led0)
#define LED1_NODE DT_ALIAS(led1)
#define LED2_NODE DT_ALIAS(led2)

#define SW0_NODE	DT_ALIAS(sw0)
#define BMI270_NODE	DT_NODELABEL(accelerometer_hp)


K_THREAD_STACK_DEFINE(SendDatatThreadStack, STACK_SIZE);
K_THREAD_STACK_DEFINE(GNSSThreadStack, STACK_SIZE);

struct k_thread SendDataThreadData, GNSSThreadData;

static struct nrf_modem_gnss_pvt_data_frame	pvtData;
static bool GNSSFixGet = false;


//#define LOG


static K_SEM_DEFINE(lte_connected, 0, 1);
static K_SEM_DEFINE(sendDataSEM, 0, 1);
K_MUTEX_DEFINE(lte_mutex);



/*
 * A build error on this line means your board is unsupported.
 * See the sample documentation for information on how to fix this.
 */
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);
static const struct gpio_dt_spec led1 = GPIO_DT_SPEC_GET(LED1_NODE, gpios);
static const struct gpio_dt_spec led2 = GPIO_DT_SPEC_GET(LED2_NODE, gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(SW0_NODE, gpios);
static const struct gpio_dt_spec bmi270Int = GPIO_DT_SPEC_GET(BMI270_NODE, irq_gpios);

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

//static atomic_t mqtt_connected = ATOMIC_INIT(0);

void button_pressed(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	datas.buttonPressed = true;
	printk("Button pressed\n");
	k_sem_give(&sendDataSEM);
}

void bmi270_int_cb(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	datas.stepCounter = read_step_count();
	printk("BMI270 INT!\n");
	gpio_pin_toggle_dt(&led2);
}

static struct gpio_callback button_cb_data;
static struct gpio_callback bmi270_int_cb_data;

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
					printk("Network registration status: %s\n", evt->nw_reg_status == LTE_LC_NW_REG_REGISTERED_HOME ? 
							"Connected - home network" : "Connected - roaming");

				#endif
				
				k_sem_give(&lte_connected);


			break;

		case LTE_LC_EVT_RRC_UPDATE:
			#ifdef LOG
				LOG_INF("RRC mode: %s", evt->rrc_mode == LTE_LC_RRC_MODE_CONNECTED ? "Connected" : "Idle");
			#else
				printk("RRC mode: %s\n", evt->rrc_mode == LTE_LC_RRC_MODE_CONNECTED ? "Connected" : "Idle");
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

static void printFixData(struct nrf_modem_gnss_pvt_data_frame *pvt_data)
{
	printk("Latitude:		%.06f\n", pvt_data->latitude);
	printk("Longitude:		%.06f\n", pvt_data->longitude);
	printk("Altitude:		%.02f m\n", (double)pvt_data->altitude);
	printk("Time (UTC):		%02d-%02d-%02dT%02d:%02d:%02dZ\n", pvt_data->datetime.year, pvt_data->datetime.month, pvt_data->datetime.day,
								pvt_data->datetime.hour, pvt_data->datetime.minute, pvt_data->datetime.seconds);
			
	datas.latitude = pvt_data->latitude;
	datas.longitude = pvt_data->longitude;
	datas.altitude = pvt_data->altitude;

	datas.time.tm_year = pvt_data->datetime.year - 1900;
	datas.time.tm_mon = pvt_data->datetime.month - 1;
	datas.time.tm_mday = pvt_data->datetime.day;
	datas.time.tm_hour = pvt_data->datetime.hour;
	datas.time.tm_min = pvt_data->datetime.minute;
	datas.time.tm_sec = pvt_data->datetime.seconds;
}

static void gnss_event_handler(int event)
{
	int err;
	uint16_t numSatellits;
	
	switch(event)
	{
		case NRF_MODEM_GNSS_EVT_PVT:
			numSatellits = 0;

			for(uint8_t i = 0; i < 12; i++)
			{
				if(pvtData.sv[i].signal != 0)
				{
					numSatellits++;
				}
			}

			printk("Searching. Current satellites: %d\n", numSatellits);
			gpio_pin_toggle_dt(&led);

			err = nrf_modem_gnss_read(&pvtData, sizeof(pvtData), NRF_MODEM_GNSS_DATA_PVT);
			if(err)
			{
				printk("nrf_modem_gnss_read failed, err %d\n", err);
				return;
			}

			if(pvtData.flags & NRF_MODEM_GNSS_PVT_FLAG_FIX_VALID)
			{
				printFixData(&pvtData);
				GNSSFixGet = true;
			}

			if(pvtData.flags & NRF_MODEM_GNSS_PVT_FLAG_DEADLINE_MISSED)
			{
				printk("GNSS blocked by LTE activity\n");
			}

			break;

		case NRF_MODEM_GNSS_EVT_PERIODIC_WAKEUP:
			printk("GNSS has woken up\n");
			break;

		case NRF_MODEM_GNSS_EVT_SLEEP_AFTER_FIX:
			printk("GNSS enters sleep after fix\n");
			break;

		default:
			break;
	}
}

int connect2MQTTBroker(void)
{

	//static uint32_t connectAttempt = 0;
	int err;

	
	#ifdef LOG
		LOG_INF("Connected to LTE network");
	#else
		printk("Connected to LTE network\n");
	#endif

	/*if(connectAttempt++ > 0)
	{
		#ifdef LOG
			LOG_INF("Reconnecting in %d seconds...",
				CONFIG_MQTT_RECONNECT_DELAY_S);
		#else
			printk("Reconnecting in %d seconds...",
				CONFIG_MQTT_RECONNECT_DELAY_S);
		#endif

		k_sleep(K_SECONDS(CONFIG_MQTT_RECONNECT_DELAY_S));
	}*/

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
			printk("Error in fds_init: %d\n", err);
		#endif
		
		return err;
	}

	printk("connected\n");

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
	int64_t startTime;

	k_sem_take(&sendDataSEM, K_FOREVER);

	err = lte_lc_func_mode_set(LTE_LC_FUNC_MODE_NORMAL);
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to enable LTE function mode\n");
		#else
			printk("Failed to enable LTE function mode\n");
		#endif
	}

	k_sem_take(&lte_connected, K_FOREVER);

	err = client_init(&client);
	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to initialize MQTT client: %d", err);
		#else
			printk("Failed to initialize MQTT client: %d\n", err);
		#endif

		return;
	}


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

	k_sem_give(&sendDataSEM);

	for(;;)
	{
		k_sem_take(&sendDataSEM, K_FOREVER);

		gpio_pin_set_dt(&led1, 1);

		#ifdef LOG
			LOG_INF("Start send Data\n");
		#else
			printk("Start send Data\n");
		#endif

		datas.batteryVoltage = measureBatteryVoltage();
		datas.stepCounter = read_step_count();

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

		if(datas.buttonPressed)
		{
			datas.buttonPressed = false;
		}

		if(datas.fallDetected)
		{
			datas.fallDetected = false;
		}

		startTime = k_uptime_get();
		printk("Start time: %lld\n", startTime);

		while(1)
		{
			if((k_uptime_get() - startTime) > 200)
			{
				printk("Time occured\n");
				break;
			}

			int to = mqtt_keepalive_time_left(&client);
			if(to < 100)
			{
				to = 100;
			}

			err = poll(&fds, 1, to);
			if(err < 0)
			{
				printk("Error in poll(): %d\n", err);
				break;
			}

			if(err == 0)
			{
				err = mqtt_live(&client);
				if((err != 0) && (err != -EAGAIN))
				{
					printk("Error in mqtt_live: %d\n", err);
					break;
				}
			}
			else
			{
				if((fds.revents & POLLIN) == POLLIN)
				{
					err = mqtt_input(&client);
					if(err != 0)
					{
						printk("Error in mqtt_input: %d\n", err);
						break;
					}
				}

				if((fds.revents & POLLERR) == POLLERR)
				{
					printk("POLLER\n");
					break;
				}

				if((fds.revents & POLLNVAL) == POLLNVAL)
				{
					printk("POLLNVAL");
					break;
				}
			}
		}

		printk("Disconnecting MQTT client\n");
		
		err = mqtt_disconnect(&client, NULL);
		if(err)
		{
			printk("Could not disconnect MQTT client: %d\n", err);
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

		gpio_pin_set_dt(&led1, 0);
	}
}

void GNSSThread(void *arg1, void *arg2, void *arg3)
{

	int err;
	enum lte_lc_func_mode mode;

	if(lte_lc_func_mode_set(LTE_LC_FUNC_MODE_ACTIVATE_GNSS) != 0)
	{
		printk("Failed to activate GNSS functional mode\n");
	}

	if(nrf_modem_gnss_event_handler_set(gnss_event_handler) != 0)
	{
		printk("Failed to set GNSS event handler\n");
		return;
	}

	for(;;)
	{
		printk("GNSS Thread Start\n");

		err = lte_lc_func_mode_set(LTE_LC_FUNC_MODE_ACTIVATE_GNSS);
		if(err)
		{
			printk("Failed to activate GNSS functional mode, err %d\n", err);
		}

		if(nrf_modem_gnss_start() != 0)
		{
			printk("Failed to strat GNSS\n");
		}

		while(!GNSSFixGet)
		{
			lte_lc_func_mode_get(&mode);
			if(LTE_LC_FUNC_MODE_OFFLINE == mode)
			{
				lte_lc_func_mode_set(LTE_LC_FUNC_MODE_ACTIVATE_GNSS);
				if(nrf_modem_gnss_start() != 0)
				{
					printk("Failed to strat GNSS\n");
				}
			}
			k_sleep(K_MSEC(100));
		}

		GNSSFixGet = false;

		if(nrf_modem_gnss_stop() != 0)
		{
			printk("Failed to stop GNSS\n");
		}

		if(lte_lc_func_mode_set(LTE_LC_FUNC_MODE_OFFLINE) != 0)
		{
			printk("Failed to turn off the RF modul\n");
		}

		gpio_pin_set_dt(&led, 0);

		k_sem_give(&sendDataSEM);

		k_sleep(K_SECONDS(1200));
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
	
	k_tid_t thread0ID, thread1ID;
	int err;

	if(!device_is_ready(button.port))
	{
		return -1;
	}

	if(!device_is_ready(led.port))
	{
		return -1;
	}

	if(!device_is_ready(led1.port))
	{
		return -1;
	}

	gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led1, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led2, GPIO_OUTPUT_INACTIVE);

	gpio_pin_configure_dt(&button, GPIO_INPUT);
	gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&button_cb_data, button_pressed, BIT(button.pin));
	gpio_add_callback(button.port, &button_cb_data);

	gpio_pin_configure_dt(&bmi270Int, GPIO_INPUT);
	gpio_pin_interrupt_configure_dt(&bmi270Int, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&bmi270_int_cb_data, &bmi270_int_cb, BIT(bmi270Int.pin));
	gpio_add_callback(bmi270Int.port, &bmi270_int_cb_data);

	

	
	initClokcDatas();

	if(!npmIsReady())
	{
		return -1;
	}
	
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

	if(lte_lc_func_mode_set(LTE_LC_FUNC_MODE_OFFLINE) != 0)
	{
		printk("Failed to turn off the RF modul\n");
	}
	else
	{
		printk("Turn off the RF modul\n");
	}

	//LTEConnected = false;

	#ifdef LOG
		LOG_INF("Init Threads\n");
	#else
		printk("Init Threads\n");
	#endif

	bmi270_init_step_feature();

	thread0ID = k_thread_create(&SendDataThreadData, SendDatatThreadStack, K_THREAD_STACK_SIZEOF(SendDatatThreadStack), sendDataThread, NULL, NULL, NULL, SEND_DATA_THREAD_PRIORITY, 0, K_NO_WAIT);
	//thread1ID = k_thread_create(&GNSSThreadData, GNSSThreadStack, K_THREAD_STACK_SIZEOF(GNSSThreadStack), GNSSThread, NULL, NULL, NULL, GNSS_THREAD_PRIORITY, 0, K_NO_WAIT);

}
