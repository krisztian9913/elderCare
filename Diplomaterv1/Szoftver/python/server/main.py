import datetime
import Person
import Gender
import ElderCareClock as clock
import paho.mqtt.client as paho
from paho import mqtt
import json

persons = {}
clocks = {}

client = paho.Client(client_id="python_mqtt", userdata=None, protocol=paho.MQTTv311)


def on_connect(client, userdata, flags, rc, properties=None):
    print("Connack received with code %s", rc)
    client.subscribe("#", qos=1)


def on_publish(client, userdata, mid, properties=None):
    print("mid: " + str(mid))


def on_subscribe(client, userdata, mid, granted_qos, properties=None):
    print("Subscribed: " + str(mid) + " " + str(granted_qos))


def on_message(client, userdata, msg):
    #print(msg.topic + " qos: " + str(msg.qos) + " " + str(msg.payload))

    string = msg.payload.decode("utf-8")

    if "/data" in msg.topic:
        print(msg.topic)
        try:
            data = json.loads(string)

            if not data["device_id"] in clocks.keys():
                add_new_clock(data["device_id"])

            clocks[data["device_id"]].processJSON(data)

            print(clocks[data["device_id"]])

            client.publish("nrf-" + data["device_id"] + "/parameters", "Hello", qos=1)
        except Exception as e:

            print(e)

    elif "getLatestData" in msg.topic:
        print(msg.topic)
        try:
            data = json.loads(string)
            device_id = data["device_id"]

            if device_id in clocks.keys():
                data = clocks[data["device_id"]].dataInJson()
                client.publish("nrf-" + device_id + "/latestData", data, qos=1)
            else:
                print(f"{device_id} not on the list")
                print(clocks)
        except Exception as e:
            print(e)

    elif "getTodayGNSS" in msg.topic:
        print(msg.topic)

        try:
            data = json.loads(string)
            device_id = data["device_id"]

            if device_id in clocks.keys():
                data = clocks[device_id].getTodayGNSS()
                client.publish("nrf-" + device_id + "/todayGNSS", data, qos=1)

        except Exception as e:
            print(e)



def on_disconnect(client, userdata, rc):
    print("Disconnected %s", rc)
    client.connect("e2f51f5d457d46a88721445a6d521eaf.s1.eu.hivemq.cloud", 8883)


def add_new_clock(ID):

    if ID in clocks:
        print(f"{ID} already exists")
    else:
        ECC = clock.ElderCareClock("nrf-" + ID, ID)
        clocks[ID] = ECC


if __name__ == "__main__":

    client.on_connect = on_connect #on_connect callback függvény
    client.tls_set(tls_version=mqtt.client.ssl.PROTOCOL_TLS) #TLS titkosítás beállítása, HiveMQ miatt kell

    client.username_pw_set("USER-NAME", "USER-PASSWORD") #HiveMQ cluster felhasználónév és jelszó
    client.connect("e2f51f5d457d46a88721445a6d521eaf.s1.eu.hivemq.cloud", 8883) #HiveMQ cluster címe és portja

    client.on_subscribe = on_subscribe #on_subbscribe callback függvény
    client.on_message = on_message #on_message callback függvény
    client.on_publish = on_publish #on_publish callback függvény
    client.on_disconnect = on_disconnect #on_disconnect callback függvény

    client.loop_forever() #MQTT kommunikáció indítása

