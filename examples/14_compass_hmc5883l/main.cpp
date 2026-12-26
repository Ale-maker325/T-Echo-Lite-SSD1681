/*
 * Пример 14. Компас на модуле HMC5883L (GY-271, GY-273).
 *
 * ЧТО ДЕЛАЕТ: показывает компас, а по нажатию BOOT - поле по трём осям.
 * ВАЖНО: на модулях с надписью HMC5883L часто стоит другой чип - QMC5883L.
 *   Адрес и регистры у него другие. Пример сам узнаёт, какой чип у вас:
 *   0x1E - HMC5883L, 0x0D - QMC5883L.
 * КАК ПРОВЕРИТЬ: медленно поворачивайте плату, держа датчик ровно.
 *   Поле Земли даёт Total примерно 25-65 мкТл.
 * КАЛИБРОВКА (без неё компас врёт): держите BOOT до надписи Calibration
 *   и 30 секунд крутите плату во все стороны, подальше от железа.
 *
 * ВЫВОДЫ МОДУЛЯ. Нужны только первые четыре.
 *   VCC  -> 3V3         питание
 *   GND  -> GND         общий провод (минус)
 *   SCL  -> P1.02       такт шины I2C
 *   SDA  -> P1.04       данные шины I2C
 *   DRDY                сигнал "данные готовы", здесь не используется
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoCompass.h>
#include <EchoDisplay.h>
#include <EchoI2C.h>
#include <EchoProgram.h>

enum Chip // какой чип нашёлся на модуле
{
    CHIP_NONE,
    CHIP_HMC, // HMC5883L
    CHIP_QMC  // QMC5883L
};

static Chip chip = CHIP_NONE;
static const char *chipName = "HMC5883L";
static Vector3 offset = HMC5883L_OFFSET; // лишнее поле, найденное калибровкой
static bool details = false;             // false - компас, true - числа по осям
static float shownHeading = 0;           // курс, который сейчас на экране
static uint32_t lastMeasureTime = 0;

void sensorBegin()
{
    // У настоящего HMC5883L в регистрах 10-12 записаны буквы "H43"
    uint8_t chipId[3] = {0};
    if (i2cRead(HMC5883L_ADDRESS, 0x0A, chipId, 3) && chipId[0] == 'H' && chipId[1] == '4' &&
        chipId[2] == '3')
    {
        chip = CHIP_HMC;
        i2cWrite(HMC5883L_ADDRESS, 0x00, 0x78); // среднее из 8 замеров, 75 раз в секунду
        i2cWrite(HMC5883L_ADDRESS, 0x01, 0x20); // диапазон +-130 мкТл
        i2cWrite(HMC5883L_ADDRESS, 0x02, 0x00); // измерять непрерывно
    }
    else if (i2cWrite(QMC5883L_ADDRESS, 0x0A, 0x80)) // ответил - значит, есть. Сброс.
    {
        chip = CHIP_QMC;
        chipName = "QMC5883L";
        delay(10);
        i2cWrite(QMC5883L_ADDRESS, 0x0B, 0x01); // так велит даташит
        i2cWrite(QMC5883L_ADDRESS, 0x09, 0x15); // непрерывно, 50 Гц, +-800 мкТл
    }
    delay(50);
}

// Измерить поле в микротеслах, без поправки калибровки
bool measure(Vector3 &raw)
{
    uint8_t bytes[6];
    if (chip == CHIP_HMC)
    {
        if (!i2cRead(HMC5883L_ADDRESS, 0x03, bytes, 6))
        {
            return false;
        }
        // Порядок осей у HMC необычный: X, Z, Y. Старший байт первым.
        int16_t x = toSigned16(bytes[0], bytes[1]), z = toSigned16(bytes[2], bytes[3]),
                y = toSigned16(bytes[4], bytes[5]);
        if (x == -4096 || y == -4096 || z == -4096)
        {
            return false; // так чип сообщает, что поле слишком сильное
        }
        const float scale = 100.0f / 1090.0f; // 1090 единиц = 1 гаусс = 100 мкТл
        raw = {x * scale, y * scale, z * scale};
        return true;
    }
    if (chip == CHIP_QMC)
    {
        if (!i2cRead(QMC5883L_ADDRESS, 0x00, bytes, 6))
        {
            return false;
        }
        // У QMC порядок обычный: X, Y, Z. Младший байт первым.
        const float scale = 100.0f / 3000.0f; // 3000 единиц = 1 гаусс = 100 мкТл
        raw = {toSigned16(bytes[1], bytes[0]) * scale, toSigned16(bytes[3], bytes[2]) * scale,
               toSigned16(bytes[5], bytes[4]) * scale};
        return true;
    }
    return false;
}

void showMessage(const char *line1, const char *line2 = "")
{
    displayTitle(chipName);
    display.setCursor(4, 80);
    display.print(line1);
    display.setCursor(4, 110);
    display.print(line2);
    displayShow();
    Serial.printf("[14] %s %s\n", line1, line2);
}

// Калибровка: 30 секунд собираем показания, пока плату крутят во все стороны
void calibrate()
{
    showMessage("Calibration", "Rotate 30 s");
    CompassCalibration calibration;
    calibration.start();
    uint32_t start = millis();
    while (millis() - start < COMPASS_CALIBRATION_MS)
    {
        Vector3 raw;
        if (measure(raw))
        {
            calibration.add(raw);
        }
        delay(20);
    }
    if (calibration.finish(offset))
    {
        // Эту строку можно скопировать в include/board_config.h
        Serial.printf("[14] #define HMC5883L_OFFSET {%.1f, %.1f, %.1f}\n", offset.x, offset.y,
                      offset.z);
        showMessage("Done!");
    }
    else
    {
        showMessage("Rotate more", "Try again");
    }
}

void draw(const Vector3 &field, float heading)
{
    if (!details)
    {
        display.fillScreen(GxEPD_WHITE);
        displayCompass(100, 108, 88, heading);
        return;
    }
    displayTitle(chipName);
    display.setCursor(4, 40);
    display.printf("X  %6.1f uT", field.x);
    display.setCursor(4, 70);
    display.printf("Y  %6.1f uT", field.y);
    display.setCursor(4, 100);
    display.printf("Z  %6.1f uT", field.z);
    display.setCursor(4, 140);
    display.printf("Total %6.1f", vectorLength(field));
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    i2cBegin();
    sensorBegin();
    if (chip == CHIP_NONE)
    {
        showMessage("Not found");
        return;
    }
    Serial.printf("[14] chip: %s\n", chipName);
}

void loop()
{
    static bool redraw = true; // true - перерисовать, не дожидаясь поворота
    if (chip == CHIP_NONE)
    {
        return; // датчика нет
    }

    ButtonEvent event = buttonRead();
    if (event == BUTTON_LONG)
    {
        calibrate();
        redraw = true;
    }
    else if (event != BUTTON_NONE)
    {
        details = !details; // ! означает "наоборот": компас <-> числа
        redraw = true;
    }

    if (millis() - lastMeasureTime < MOTION_MEASURE_MS)
    {
        return; // измерять ещё рано
    }
    lastMeasureTime = millis();

    Vector3 field;
    if (!measure(field))
    {
        Serial.println("[14] read error");
        return;
    }
    field = {field.x - offset.x, field.y - offset.y, field.z - offset.z};
    // Акселерометра здесь нет, поэтому считаем, что датчик лежит ровно
    float heading = headingDegrees(field, {0, 0, 1});
    Serial.printf("[14] X=%.1f Y=%.1f Z=%.1f total=%.1f uT, heading=%.0f\n", field.x, field.y,
                  field.z, vectorLength(field), heading);

    ScreenPlan plan =
        displayPlanMotion(redraw || angleDifference(heading, shownHeading) >= MOTION_STEP_DEG);
    if (plan != SCREEN_WAIT)
    {
        draw(field, heading);
        displayShow(plan == SCREEN_FULL);
        shownHeading = heading;
        redraw = false;
    }
}
