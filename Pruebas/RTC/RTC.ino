#include <Wire.h>
#include "RTClib.h"

RTC_DS3231 rtc;

void setup () {
  Serial.begin(115200);
  if (! rtc.begin()) {
    Serial.println("No se encuentra el RTC");
    while (1);
  }
  // Ajustar a la hora actual al compilar
  // rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
}

void loop () {
  DateTime now = rtc.now();
  Serial.print(now.year(), DEC);
  Serial.print('/');
  Serial.print(now.month(), DEC);
  Serial.print('/');
  Serial.println(now.day(), DEC);
  Serial.println(now.secondstime(), DEC);
  // Serial.println(now.toString(char *buffer));
  delay(1000);
}
