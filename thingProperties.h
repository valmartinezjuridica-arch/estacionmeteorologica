#ifndef THING_PROPERTIES_H
#define THING_PROPERTIES_H

#include <ArduinoIoTCloud.h>
#include <Arduino_ConnectionHandler.h>

const char DEVICE_LOGIN_NAME[] = "TU_DEVICE_ID";
const char DEVICE_KEY[] = SECRET_DEVICE_KEY;

float temperatura;
float humedad;
float presion;

WiFiConnectionHandler ArduinoIoTPreferredConnection(SECRET_SSID, SECRET_OPTIONAL_PASS);

void initProperties() {
  ArduinoCloud.setBoardId(DEVICE_LOGIN_NAME);
  ArduinoCloud.setSecretDeviceKey(DEVICE_KEY);
  ArduinoCloud.addProperty(temperatura, READ, ON_CHANGE, NULL);
  ArduinoCloud.addProperty(humedad, READ, ON_CHANGE, NULL);
  ArduinoCloud.addProperty(presion, READ, ON_CHANGE, NULL);
}

#endif
