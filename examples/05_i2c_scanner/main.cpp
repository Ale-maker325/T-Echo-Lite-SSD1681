/*
 * Пример 05. Поиск устройств на шине I2C.
 *
 * ЧТО ДЕЛАЕТ: опрашивает все адреса I2C и показывает, кто ответил.
 *   С этого примера стоит начинать подключение любого датчика I2C.
 * КАК ПРОВЕРИТЬ: подключите датчик - на экране появится его адрес.
 *   BOOT - повторить поиск. "No devices" без датчика - это нормально.
 * ЧТО НУЖНО: плата с экраном и любой модуль I2C НА 3.3 В:
 *   VCC -> 3V3, GND -> GND, SDA -> P1.04, SCL -> P1.02 (см. docs/PINOUT.md)
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>
#include <Wire.h> // стандартная библиотека Arduino для I2C

// Подсказка: какие популярные модули живут на этом адресе.
// Один адрес бывает у разных устройств, поэтому это лишь предположение.
const char *guessDevice(uint8_t address)
{
    switch (address)
    {
    case 0x0C: return "AK09916 magnet"; // магнитометр внутри ICM20948
    case 0x0D: return "QMC5883L magnet";
    case 0x1E: return "HMC5883L magnet";
    case 0x20:
    case 0x21:
    case 0x22: return "RM3100 magnet";
    case 0x23: return "RM3100/BH1750";
    case 0x34: return "TCA8418 keys";
    case 0x38: return "AHT20/AHT21 temp";
    case 0x3C: return "OLED";
    case 0x40: return "INA219/HTU21";
    case 0x44: return "SHT3x temp";
    case 0x48: return "ADS1115 ADC";
    case 0x52:
    case 0x53: return "ENS160 air";
    case 0x68:
    case 0x69: return "ICM20948/MPU6050";
    case 0x76:
    case 0x77: return "BMP280/BME680";
    // Адреса нет в списке: на экране будет, например, "0x5A  UNKNOWN device"
    default: return "UNKNOWN device";
    }
}

void scan()
{
    displayTitle("I2C scanner");
    display.setTextSize(1);

    int found = 0;
    // Адреса 0x00-0x07 и 0x78-0x7F зарезервированы стандартом, их пропускаем
    for (uint8_t address = 0x08; address < 0x78; address++)
    {
        // Зовём устройство по адресу. endTransmission() вернёт 0, если ответили.
        Wire.beginTransmission(address);
        if (Wire.endTransmission() != 0)
        {
            continue; // тишина - переходим к следующему адресу
        }

        Serial.printf("[05] found 0x%02X  %s\n", address, guessDevice(address));
        if (found < 12) // больше строк на экран не поместится
        {
            display.setCursor(4, 34 + found * 12);
            display.printf("0x%02X  %s", address, guessDevice(address));
        }
        found++;
    }

    if (found == 0)
    {
        display.setTextSize(2);
        display.setCursor(4, 90);
        display.print("No devices");
    }
    Serial.printf("[05] total: %d\n", found);

    display.setTextSize(1);
    display.setCursor(4, 186);
    display.printf("Total: %d   BOOT: scan again", found);
    displayShow();
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему

    Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL); // сначала указать ножки...
    Wire.begin();                           // ...и только потом запускать шину
    scan();
}

void loop()
{
    if (buttonRead() != BUTTON_NONE)
    {
        scan();
    }
}
