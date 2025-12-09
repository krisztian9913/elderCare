#include <stdio.h>
#include <string.h>
#include <ncs_version.h>

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/mqtt.h>
#include <nrf_modem_at.h>
#include <hw_id.h>

//#include <dk_buttons_and_leds.h>
#include "mqtt_connection.h"

#include <zephyr/random/random.h>

/* STEP 2.4 - Include the header file for the modem key management library */
#include<modem/modem_key_mgmt.h>

/* STEP 3.3 - Include certificate.h */
#include "certificate.h"

//#define LOG

/* Buffers for MQTT client. */
static uint8_t rx_buffer[CONFIG_MQTT_MESSAGE_BUFFER_SIZE];
static uint8_t tx_buffer[CONFIG_MQTT_MESSAGE_BUFFER_SIZE];
static uint8_t payload_buf[CONFIG_MQTT_PAYLOAD_BUFFER_SIZE];

/* MQTT Broker details. */
static struct sockaddr_storage broker;

#ifdef LOG
	LOG_MODULE_DECLARE(Thread_test_GNSS);
#endif
extern volatile bool connected;
//extern atomic_t mqtt_connected;

/**@brief Function to store the server x.509 root certificate to the modem 
 */
/* STEP 4.2 - Add the function certificate_provision() that will store the certificate to the modem.*/
int certificate_provision()
{
	int err = 0;
	bool exists;

	err = modem_key_mgmt_exists(CONFIG_MQTT_TLS_SEC_TAG, MODEM_KEY_MGMT_CRED_TYPE_CA_CHAIN, &exists);

	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to check for certificates err %d\n", err);
		#else 
			printk("Failed to check for certificates err %d\n", err);
		#endif
		return err;
	}

	if(exists)
	{
		err = modem_key_mgmt_cmp(CONFIG_MQTT_TLS_SEC_TAG, MODEM_KEY_MGMT_CRED_TYPE_CA_CHAIN, CA_CERTIFICATE, strlen(CA_CERTIFICATE));

		#ifdef LOG
			LOG_INF("%s\n", err ? "mismatch" : "match");
		#else
			printk("%s\n", err ? "mismatch" : "match");
		#endif

		if(!err)
		{
			return 0;
		}
	}
	#ifdef LOG
		LOG_INF("Provisioning certificates");
	#else
		printk("Provisioning certificates\n");
	#endif
	err = modem_key_mgmt_write(CONFIG_MQTT_TLS_SEC_TAG, MODEM_KEY_MGMT_CRED_TYPE_CA_CHAIN, CA_CERTIFICATE, strlen(CA_CERTIFICATE));

	if(err)
	{
		#ifdef LOG
			LOG_ERR("Failed to provision CA certificate: %d", err);
		#else
			printk("Failed to provision CA certificate: %d\n", err);
		#endif
		return err;
	}

	return err;
}

int generateTopic(char *topic, topic_type_t topicType)
{
	char nrfID[25];
	char tmp[5];
	uint8_t i;
	int err;

	err = hw_id_get(nrfID, sizeof(nrfID));
	if(err)
	{
		printk("Failed to get nRFID, err %d\n", err);
		return err;
	}

	for(i = 0; i < sizeof(tmp) - 1; i++)
	{
		tmp[i] = nrfID[i];
	}

	tmp[i] = '\0';

	printk("TMP: %s\n", tmp);

	if(topicType == DATA_TOPIC)
	{
		sprintf(topic, "nrf-%s/data", tmp);
	}
	else if(topicType == PARAMETER_TOPIC)
	{
		sprintf(topic, "nrf-%s/parameters", tmp);
	}

	printk("Generated topic: %s\n", topic);

	return 0;
}

/**@brief Function to get the payload of recived data.
 */
static int get_received_payload(struct mqtt_client *c, size_t length)
{
	int ret;
	int err = 0;

	/* Return an error if the payload is larger than the payload buffer.
	 * Note: To allow new messages, we have to read the payload before returning.
	 */
	if (length > sizeof(payload_buf)) {
		err = -EMSGSIZE;
	}

	/* Truncate payload until it fits in the payload buffer. */
	while (length > sizeof(payload_buf)) {
		ret = mqtt_read_publish_payload_blocking(
				c, payload_buf, (length - sizeof(payload_buf)));
		if (ret == 0) {
			return -EIO;
		} else if (ret < 0) {
			return ret;
		}

		length -= ret;
	}

	ret = mqtt_readall_publish_payload(c, payload_buf, length);
	if (ret) {
		return ret;
	}

	return err;
}

/**@brief Function to subscribe to the configured topic
 */
static int subscribe(struct mqtt_client *const c)
{
	char topic[64];

	generateTopic(topic, PARAMETER_TOPIC);

	struct mqtt_topic subscribe_topic = {
		.topic = {
			.utf8 = topic,
			.size = strlen(topic)
		},
		.qos = MQTT_QOS_1_AT_LEAST_ONCE
	};

	const struct mqtt_subscription_list subscription_list = {
		.list = &subscribe_topic,
		.list_count = 1,
		.message_id = 1234
	};

	#ifdef LOG
		LOG_INF("Subscribing to: %s len %u", topic,
			(unsigned int)strlen(topic));
	#else
		printk("Subscribing to: %s len %u\n", topic,
		(unsigned int)strlen(topic));
	#endif

	return mqtt_subscribe(c, &subscription_list);
}

/**@brief Function to print strings without null-termination
 */
static void data_print(uint8_t *prefix, uint8_t *data, size_t len)
{
	char buf[len + 1];

	memcpy(buf, data, len);
	buf[len] = 0;
	#ifdef LOG
		LOG_INF("%s%s", (char *)prefix, (char *)buf);
	#else
		printk("%s%s\n", (char *)prefix, (char *)buf);
	#endif
}

/**@brief Function to publish data on the configured topic
 */
int data_publish(struct mqtt_client *c, enum mqtt_qos qos,
	uint8_t *data, size_t len)
{
	struct mqtt_publish_param param;

	char topic[64];
	int err;

	err = generateTopic(topic, DATA_TOPIC);

	param.message.topic.qos = qos;
	param.message.topic.topic.utf8 = topic;
	param.message.topic.topic.size = strlen(topic);
	param.message.payload.data = data;
	param.message.payload.len = len;
	param.message_id = sys_rand32_get();
	param.dup_flag = 0;
	param.retain_flag = 0;

	data_print("Publishing: ", data, len);
	#ifdef LOG
		LOG_INF(" to topic: %s len: %u",
			CONFIG_MQTT_PUB_TOPIC,
			(unsigned int)strlen(CONFIG_MQTT_PUB_TOPIC));
	#else
		printk(" to topic: %s len: %u\n",
			topic,
			(unsigned int)strlen(topic));
	#endif

	return mqtt_publish(c, &param);
}
/**@brief MQTT client event handler
 */
void mqtt_evt_handler(struct mqtt_client *const c,
		      const struct mqtt_evt *evt)
{
	int err;

	switch (evt->type) {
	case MQTT_EVT_CONNACK:
		if (evt->result != 0) {
			#ifdef LOG
				LOG_ERR("MQTT connect failed: %d", evt->result);
			#else
				printk("MQTT connect failed: %d\n", evt->result);
			#endif
			
			break;
		}

		connected = true;
		//atomic_set(&mqtt_connected, 1);

		#ifdef LOG
			LOG_INF("MQTT client connected");
		#else
			printk("MQTT client connected\n");
		#endif
		subscribe(c);
		
		break;

	case MQTT_EVT_DISCONNECT:
		#ifdef LOG
			LOG_INF("MQTT client disconnected: %d", evt->result);
		#else
			printk("MQTT client disconnected: %d\n", evt->result);
		#endif
		break;

	case MQTT_EVT_PUBLISH:
	{
		const struct mqtt_publish_param *p = &evt->param.publish;
		//Print the length of the recived message 
		#ifdef LOG
			LOG_INF("MQTT PUBLISH result=%d len=%d",
				evt->result, p->message.payload.len);
		#else
			printk("MQTT PUBLISH result=%d len=%d\n",
			evt->result, p->message.payload.len);
		#endif

		//Extract the data of the recived message 
		err = get_received_payload(c, p->message.payload.len);
		
		//Send acknowledgment to the broker on receiving QoS1 publish message 
		if (p->message.topic.qos == MQTT_QOS_1_AT_LEAST_ONCE) {
			const struct mqtt_puback_param ack = {
				.message_id = p->message_id
			};

			/* Send acknowledgment. */
			mqtt_publish_qos1_ack(c, &ack);
		}
		
		//On successful extraction of data 
		if (err >= 0) {
			data_print("Received: ", payload_buf, p->message.payload.len);
			// Control the LED 
			if(strncmp(payload_buf,CONFIG_TURN_LED_ON_CMD,sizeof(CONFIG_TURN_LED_ON_CMD)-1) == 0){
				//dk_set_led_on(LED_CONTROL_OVER_MQTT);
			}
			else if(strncmp(payload_buf,CONFIG_TURN_LED_OFF_CMD,sizeof(CONFIG_TURN_LED_OFF_CMD)-1) == 0){
				//dk_set_led_off(LED_CONTROL_OVER_MQTT);
			}
		// On failed extraction of data - Payload buffer is smaller than the recived data . Increase 
		} else if (err == -EMSGSIZE) {
			#ifdef LOG
				LOG_ERR("Received payload (%d bytes) is larger than the payload buffer "
					"size (%d bytes).",
					p->message.payload.len, sizeof(payload_buf));
			#else
				printk("Received payload (%d bytes) is larger than the payload buffer "
					"size (%d bytes).\n",
					p->message.payload.len, sizeof(payload_buf));
			#endif
		//On failed extraction of data - Failed to extract data, disconnect 
		} else {
			#ifdef LOG
				LOG_ERR("get_received_payload failed: %d", err);
				LOG_INF("Disconnecting MQTT client...");
			#else
				printk("get_received_payload failed: %d\n", err);
				printk("Disconnecting MQTT client...\n");
			#endif

			err = mqtt_disconnect(c, NULL);
			if (err) {
				#ifdef LOG
					LOG_ERR("Could not disconnect: %d", err);
				#else
					printk("Could not disconnect: %d\n", err);
				#endif
			}
		}
	} break;

	case MQTT_EVT_PUBACK:
		if (evt->result != 0) {
			#ifdef LOG
				LOG_ERR("MQTT PUBACK error: %d", evt->result);
			#else
				printk("MQTT PUBACK error: %d\n", evt->result);
			#endif
			
			break;
		}

		#ifdef LOG
			LOG_INF("PUBACK packet id: %u", evt->param.puback.message_id);
		#else
			printk("PUBACK packet id: %u\n", evt->param.puback.message_id);
		#endif
		
		break;

	case MQTT_EVT_SUBACK:
		if (evt->result != 0) {
			#ifdef LOG
				LOG_ERR("MQTT SUBACK error: %d", evt->result);
			#else
				printk("MQTT SUBACK error: %d\n", evt->result);
			#endif
			
			break;
		}

		#ifdef LOG
			LOG_INF("SUBACK packet id: %u", evt->param.suback.message_id);
		#else
			printk("SUBACK packet id: %u\n", evt->param.suback.message_id);
		#endif
		
		break;

	case MQTT_EVT_PINGRESP:
		if (evt->result != 0) {
			#ifdef LOG
				LOG_ERR("MQTT PINGRESP error: %d", evt->result);
			#else
				printk("MQTT PINGRESP error: %d\n", evt->result);
			#endif
			
		}
		break;

	default:

		#ifdef LOG
			LOG_INF("Unhandled MQTT event type: %d", evt->type);
		#else
			printk("Unhandled MQTT event type: %d\n", evt->type);
		#endif
		
		break;
	}
}

/**@brief Resolves the configured hostname and
 * initializes the MQTT broker structure
 */
static int broker_init(void)
{
	int err;
	struct addrinfo *result;
	struct addrinfo *addr;
	struct addrinfo hints = {
		.ai_family = AF_INET,
		.ai_socktype = SOCK_STREAM
	};

	err = getaddrinfo(CONFIG_MQTT_BROKER_HOSTNAME, NULL, &hints, &result);
	if (err) {
		#ifdef LOG
			LOG_ERR("getaddrinfo failed: %d", err);
		#else
			printk("getaddrinfo failed: %d\n", err);
		#endif
		
		return -ECHILD;
	}

	addr = result;

	/* Look for address of the broker. */
	while (addr != NULL) {
		/* IPv4 Address. */
		if (addr->ai_addrlen == sizeof(struct sockaddr_in)) {
			struct sockaddr_in *broker4 =
				((struct sockaddr_in *)&broker);
			char ipv4_addr[NET_IPV4_ADDR_LEN];

			broker4->sin_addr.s_addr =
				((struct sockaddr_in *)addr->ai_addr)
				->sin_addr.s_addr;
			broker4->sin_family = AF_INET;
			broker4->sin_port = htons(CONFIG_MQTT_BROKER_PORT);

			inet_ntop(AF_INET, &broker4->sin_addr.s_addr,
				  ipv4_addr, sizeof(ipv4_addr));

			#ifdef LOG
				LOG_INF("IPv4 Address found %s", (char *)(ipv4_addr));
			#else
			  	printk("IPv4 Address found %s\n", (char *)(ipv4_addr));
			#endif
			
			memcpy(&broker, broker4, sizeof(struct sockaddr_in));

			break;
		} else {
			#ifdef LOG
				LOG_ERR("ai_addrlen = %u should be %u or %u",
					(unsigned int)addr->ai_addrlen,
					(unsigned int)sizeof(struct sockaddr_in),
					(unsigned int)sizeof(struct sockaddr_in6));
			#else
			  	printk("ai_addrlen = %u should be %u or %u\n",
					(unsigned int)addr->ai_addrlen,
					(unsigned int)sizeof(struct sockaddr_in),
					(unsigned int)sizeof(struct sockaddr_in6));
			#endif
			
		}

		addr = addr->ai_next;
	}

	

	/* Free the address. */
	freeaddrinfo(result);

	return err;
}

/* Function to get the client id */
static const uint8_t* client_id_get(void)
{
	static uint8_t client_id[MAX(sizeof(CONFIG_MQTT_CLIENT_ID),
				     CLIENT_ID_LEN)];

	if (strlen(CONFIG_MQTT_CLIENT_ID) > 0) {
		snprintf(client_id, sizeof(client_id), "%s",
			 CONFIG_MQTT_CLIENT_ID);
		goto exit;
	}

	char imei_buf[CGSN_RESPONSE_LENGTH + 1];
	int err;

	err = nrf_modem_at_cmd(imei_buf, sizeof(imei_buf), "AT+CGSN");
	if (err) {
		#ifdef LOG
			LOG_ERR("Failed to obtain IMEI, error: %d", err);
		#else
		  	printk("Failed to obtain IMEI, error: %d\n", err);
		#endif
		
		goto exit;
	}

	imei_buf[IMEI_LEN] = '\0';

	snprintf(client_id, sizeof(client_id), "nrf-%.*s", IMEI_LEN, imei_buf);

exit:
		#ifdef LOG
			LOG_DBG("client_id = %s", (char *)(client_id));
			LOG_INF("client_id = %s", (char *)(client_id));
		#else
		  	printk("client_id = %s\n", (char *)(client_id));
			printk("client_id = %s\n", (char *)(client_id));
		#endif
	

	return client_id;
}


/**@brief Initialize the MQTT client structure
 */
int client_init(struct mqtt_client *client)
{
	int err;
	static struct mqtt_utf8 password;
	static struct mqtt_utf8 username;
	/* Initializes the client instance. */
	mqtt_client_init(client);

	/* Resolves the configured hostname and initializes the MQTT broker structure */
	err = broker_init();
	if (err) {
		#ifdef LOG
			LOG_ERR("Failed to initialize broker connection");
		#else
		  	printk("Failed to initialize broker connection\n");
		#endif
		
		return err;
	}

	/* MQTT client configuration */
	client->broker = &broker;
	client->evt_cb = mqtt_evt_handler;
	client->client_id.utf8 = client_id_get();
	client->client_id.size = strlen(client->client_id.utf8);

	username.utf8 = CONFIG_MQTT_USERNAME;
	username.size = sizeof(CONFIG_MQTT_USERNAME) - 1;

	client->user_name = &username;

	password.utf8 = CONFIG_MQTT_PASSWORD;
	password.size = sizeof(CONFIG_MQTT_PASSWORD) - 1;

	client->password = &password;
	
	client->protocol_version = MQTT_VERSION_3_1_1;

	/* MQTT buffers configuration */
	client->rx_buf = rx_buffer;
	client->rx_buf_size = sizeof(rx_buffer);
	client->tx_buf = tx_buffer;
	client->tx_buf_size = sizeof(tx_buffer);

	/* STEP 5 - Modify the client client_init() function to use Secure TCP transport instead of non-secure TCP transport.  */
	struct mqtt_sec_config *tls_cfg = &(client->transport).tls.config;
	static sec_tag_t sec_tag_list[] = {CONFIG_MQTT_TLS_SEC_TAG};

	#ifdef LOG
		LOG_INF("TLS enabled");
	#else
	  	printk("TLS enabled\n");
	#endif
	
	client->transport.type = MQTT_TRANSPORT_SECURE;

	tls_cfg->peer_verify = CONFIG_MQTT_TLS_PEER_VERIFY;
	tls_cfg->cipher_list = NULL;
	tls_cfg->cipher_count = 0;
	tls_cfg->sec_tag_count = ARRAY_SIZE(sec_tag_list);
	tls_cfg->sec_tag_list = sec_tag_list;
	tls_cfg->hostname = CONFIG_MQTT_BROKER_HOSTNAME;

	tls_cfg->session_cache = IS_ENABLED(CONFIG_MQTT_TLS_SESSION_CACHING) ? TLS_SESSION_CACHE_ENABLED : TLS_SESSION_CACHE_DISABLED;

	return err;
}

/**@brief Initialize the file descriptor structure used by poll.
 */
int fds_init(struct mqtt_client *c, struct pollfd *fds)
{
	if (c->transport.type == MQTT_TRANSPORT_NON_SECURE) {
		fds->fd = c->transport.tcp.sock;
	} else {
		/* STEP 6 - Update the file descriptor for the socket to use TLS socket instead of a plain TCP socket.*/
		//return -ENOTSUP;
		fds->fd = c->transport.tls.sock;
	}

	fds->events = POLLIN;

	return 0;
}