/*
 * EchoI2C - простое общение с датчиками по шине I2C.
 *
 * КАК УСТРОЕН ДАТЧИК I2C
 *   Внутри датчика есть регистры - пронумерованные ячейки по одному байту.
 *   В одни мы пишем настройки, из других читаем измерения.
 *   Номера регистров берут из документации (даташита) датчика.
 */
#pragma once

#include <Arduino.h>

// Запустить шину I2C на ножках из board_config.h. Вызывать после boardBegin().
void i2cBegin();

// Записать один байт value в регистр registerAddress. Вернёт true, если датчик ответил.
bool i2cWrite(uint8_t address, uint8_t registerAddress, uint8_t value);

// Прочитать length байтов подряд, начиная с регистра registerAddress, в массив data.
bool i2cRead(uint8_t address, uint8_t registerAddress, uint8_t *data, uint8_t length);

// Прочитать один байт. Если датчик не ответил, вернёт 0.
uint8_t i2cReadByte(uint8_t address, uint8_t registerAddress);

// Собрать число со знаком из двух байтов: старшего (high) и младшего (low)
int16_t toSigned16(uint8_t high, uint8_t low);
