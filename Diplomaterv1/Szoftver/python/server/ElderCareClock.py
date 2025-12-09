from datetime import datetime, timedelta
import json
import re
import os

class ElderCareClock:
    def __init__(self, deviceID="ECC00001", deviceName="Clock"):
        self.deviceID = deviceID
        self.deviceName = deviceName

        self.deviceLongitude = 0.0
        self.deviceLatitude = 0.0
        self.deviceAltitude = 0.0
        self.deviceStepCounter = 0
        self.fallDetected = False
        self.buttonPushed = False
        self.lastData = None
        self.heartRate = 0.0
        self.batteryVoltage = 0

        try:
            os.mkdir("devices")
        except FileExistsError:
            print("Directory devices already exists")

        try:
            os.mkdir("devices" + "/" + self.deviceID)
        except FileExistsError:
            print(f"Directory {self.deviceID} already exists")
        except PermissionError:
            print(f"Permission denied")

        self.jsonFilePath = "devices" + "/" + str(self.deviceID) + "/" + "datas.json"

    def getDeviceID(self):
        return self.deviceID

    def setDeviceID(self, deviceID: str):
        self.deviceID = deviceID

    def getDeviceName(self):
        return self.deviceName

    def setDeviceName(self, deviceName: str):
        self.deviceName = deviceName

    def getDeviceLongitude(self):
        return self.deviceLongitude

    def setDeviceLongitude(self, deviceLongitude: float):
        self.deviceLongitude = deviceLongitude

    def getDeviceLatitude(self):
        return self.deviceLatitude

    def setDeviceLatitude(self, deviceLatitude: float):
        self.deviceLatitude = deviceLatitude

    def getDeviceAltitude(self):
        return self.deviceAltitude

    def setDeviceAltitude(self, deviceAltitude: float):
        self.deviceAltitude = deviceAltitude

    def getDeviceStepCounter(self):
        return self.deviceStepCounter

    def setDeviceStepCounter(self, deviceStepCounter: int):
        self.deviceStepCounter = deviceStepCounter

    def getFallDetected(self):
        return self.fallDetected

    def setFallDetected(self, fallDetected: bool):
        self.fallDetected = fallDetected

    def getButtonPushed(self):
        return self.buttonPushed

    def setButtonPushed(self, buttonPushed: bool):
        self.buttonPushed = buttonPushed

    def setLastData(self, lastData: datetime):
        self.lastData = lastData

    def getLastData(self):
        return self.lastData

    def getHearRate(self):
        return self.heartRate

    def setHeartRate(self, heartRate: float):
        self.heartRate = heartRate

    def getBatteryVoltage(self):
        return self.batteryVoltage

    def setBatteryVoltage(self, batteryVoltage):
        self.batteryVoltage = batteryVoltage

    def processJSON(self, data):

        self.lastData = data["time_utc"]
        self.deviceLatitude = data["latitude"]
        self.deviceLongitude = data["longitude"]
        self.deviceAltitude = data["altitude"]
        self.deviceStepCounter = data["stepcounter"]
        self.fallDetected = data["fall_detected"]
        self.buttonPushed = data["button_pushed"]
        self.batteryVoltage = data["battery_voltage"]

        self.write_to_json()

    def write_to_json(self):
        timestamp = str(datetime.now())
        iso_format = timestamp.replace(" ", "T")
        print(iso_format)

        new_entry = \
            {
                "device_id": self.deviceID, #eszköz azonosító
                "time_utc": self.lastData, #az utolsó érvényes koordináta mérésének ideje (UTC)
                "last_data": iso_format, #a mentés ideje (számítógép ideje)
                "latitude": self.deviceLatitude, #a mért szélességi érték
                "longitude": self.deviceLongitude, #a mért hosszúsági érték
                "altitude": self.deviceAltitude, #mért magasság
                "stepcounter": self.deviceStepCounter, #lépés szám
                "fall_detected": self.fallDetected, # esés érzékelés
                "button_pushed": self.buttonPushed, #pánik gomb nyomása
                "battery_voltage": self.batteryVoltage #akkumulátor feszültsége
            }

        data = []

        if os.path.exists(self.jsonFilePath):
            f = open(self.jsonFilePath, "r")
            try:
                data = json.load(f)
                f.close()
            except json.JSONDecodeError:
                print("Üres vagy hibás jájl")

        data.append(new_entry)

        f = open(self.jsonFilePath, "w")
        json.dump(data, f, indent=2)
        f.close()

    def dataInJson(self):

        data = {
            "device_id": self.deviceID,
            "time_utc": self.lastData,
            "latitude": self.deviceLatitude,
            "longitude": self.deviceLongitude,
            "altitude": self.deviceAltitude,
            "stepcounter": self.deviceStepCounter,
            "fall_detected": self.fallDetected,
            "button_pushed": self.buttonPushed,
            "battery_voltage": self.batteryVoltage
        }

        dataInJson = json.dumps(data)

        print(f"Data in JSON: {dataInJson}")

        return dataInJson

    def getEntrysFromDate(self, date):
        try:
            f = open(self.jsonFilePath, "r")
            data = json.load(f)
            f.close()
        except (FileNotFoundError, json.JSONDecodeError):
            print("Hiba a fájl olvasásakor")
            return []

        entries = []

        for entry in data:
            try:
                ts = datetime.fromisoformat(entry["time_utc"])
                if ts.date() == date:
                    entries.append(entry)
            except Exception as e:
                print(f"Hibás időformátum: {entry.get('time_utc')}, hiba: {e}")
                return []

        return entries

    def getTodayGNSS(self):

        today = datetime.now().today().date()
        todayEntries = self.getEntrysFromDate(today)

        try:
            filteredData = [
                {
                    "time_utc": item["time_utc"],
                    "latitude": item["latitude"],
                    "longitude": item["longitude"],
                    "altitude": item["altitude"]
                }

                for item in todayEntries
                if "time_utc" in item and "latitude" in item and "longitude" in item and "altitude" in item
            ]
        except json.JSONDecodeError:
            print("Hiba a fájl olvasásakor")
            return []

        return json.dumps(filteredData)

    def __repr__(self):
        return f"Device ID: {self.deviceID}, time_utc: {self.lastData}, Latitude: {self.deviceLatitude}, Longitude: {self.deviceLongitude}," \
               f" Altitude: {self.deviceAltitude}, stepCounter: {self.deviceStepCounter}, Fall detected: {self.fallDetected}," \
               f" Button pushed: {self.buttonPushed}, Battery Voltage: {self.batteryVoltage} mV"
