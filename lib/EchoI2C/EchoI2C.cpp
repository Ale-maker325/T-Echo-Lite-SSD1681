#include "EchoI2C.h"

#include <Adafruit_TinyUSB.h> // без неё не собирается библиотека Wire
#include <Wire.h>
#include <board_config.h>

void i2cBegin()
{
    Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL); // сначала указать ножки...
    Wire.begin();                           // ...и только потом запускать шину
    delay(100); // датчикам нужно время проснуться после включения питания
}

bool i2cWrite(uint8_t address, uint8_t registerAddress, uint8_t value)
{
    Wire.beginTransmission(address);
    Wire.write(registerAddress);
    Wire.write(value);
    return Wire.endTransmission() == 0; // 0 - датчик подтвердил приём
}

bool i2cRead(uint8_t address, uint8_t registerAddress, uint8_t *data, uint8_t length)
{
    Wire.beginTransmission(address);
    Wire.write(registerAddress); // сначала говорим, откуда читать
    if (Wire.endTransmission() != 0)
    {
        return false;
    }
    if (Wire.requestFrom(address, length) != length)
    {
        return false;
    }
    for (uint8_t index = 0; index < length; index++)
    {
        data[index] = Wire.read();
    }
    return true;
}

uint8_t i2cReadByte(uint8_t address, uint8_t registerAddress)
{
    uint8_t value = 0;
    i2cRead(address, registerAddress, &value, 1);
    return value;
}

int16_t toSigned16(uint8_t high, uint8_t low)
{
    return (int16_t)(((uint16_t)high << 8) | low);
}
