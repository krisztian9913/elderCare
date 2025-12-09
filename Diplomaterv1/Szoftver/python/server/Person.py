import Gender
import datetime
import ElderCareClock

class Person:
    def __init__(self, name: str, birthday: datetime, clockDevice: ElderCareClock,  gender: Gender, phoneNumber: str, email="example@example.com"):

        self.name = name
        self.birthday = birthday
        self.clockDevice = clockDevice
        self.phoneNumber = phoneNumber
        self.email = email
        self.gender = gender

    def setName(self, name: str):
        self.name = name

    def getName(self):
        return self.name

    def setBirthday(self, birthday: datetime):
        self.birthday = birthday

    def getBirthday(self):
        return self.birthday

    def setClockDevice(self, clockDevice):
        self.clockDevice = clockDevice

    def getClockDevice(self):
        return self.clockDevice

    def setPhoneNumber(self, phoneNumber):
        self.phoneNumber = phoneNumber

    def getPhoneNumber(self):
        return self.phoneNumber

    def setEmail(self, email):
        self.email = email

    def getEmail(self, email):
        return self.email

    def setGender(self, gender):
        self.gender = gender

    def getGender(self):
        return self.gender

    def getAge(self):
        today = datetime.date.today()

        age = today.year - self.birthday.year - ((today.month, today.day) < (self.birthday.month, self.birthday.day))

        return age

    def setBirthday(self, birthday):
        self.birthday = birthday

    def __repr__(self):
        return f"Person(name='{self.name}', birthday='{self.birthday}', age='{self.getAge()}', phone number='{self.phoneNumber}'," \
               f" email='{self.email}', gender='{self.gender}', ClokcDeviceID='{self.clockDevice.getDeviceID()}')"

