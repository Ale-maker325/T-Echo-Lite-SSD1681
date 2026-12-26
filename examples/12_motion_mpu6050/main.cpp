/*
 * Пример 12. Датчик движения MPU6050: уровень с пузырьком.
 *
 * ЧТО ДЕЛАЕТ: показывает наклон числами и точкой в круге, как строительный
 *   уровень. Точка в центре - плата лежит ровно, на краю - наклон 45 градусов.
 *   Внутри MPU6050 акселерометр и гироскоп. Магнитометра нет, поэтому
 *   компас на нём сделать нельзя.
 * КНОПКА BOOT: уровень или все числа датчика.
 * КАК ПРОВЕРИТЬ: наклоняйте плату. Лёжа на столе, Pitch и Roll около 0.
 *
 * ВЫВОДЫ МОДУЛЯ (обычная плата GY-521). Нужны только первые четыре.
 *   VCC -> 3V3          питание
 *   GND -> GND          общий провод (минус)
 *   SCL -> P1.02        такт шины I2C
 *   SDA -> P1.04        данные шины I2C
 *   XDA, XCL            отдельная шина для дополнительного датчика, не нужны
 *   AD0                 адрес: не подключён или GND = 0x68, 3V3 = 0x69
 *   INT                 сигнал "есть новые данные", здесь не используется
 *
 * У ICM20948 такие же адреса. Чтобы подключить оба датчика сразу,
 * у одного из них нужно изменить адрес.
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

// Регистры MPU6050 (из даташита)
static const uint8_t REGISTER_FILTER = 0x1A;   // сглаживание
static const uint8_t REGISTER_DATA = 0x3B;     // 14 байт: ускорение, температура, поворот
static const uint8_t REGISTER_POWER = 0x6B;    // питание
static const uint8_t REGISTER_WHO_AM_I = 0x75; // "кто я": у MPU6050 это 0x68

static const float ACCELERATION_SCALE = 16384.0f; // единиц на 1 g (диапазон +-2 g)
static const float ROTATION_SCALE = 131.0f;  // единиц на 1 градус в секунду

static uint8_t address = 0;   // адрес датчика, 0 - не найден
static Vector3 acceleration, rotation;     // последние показания
static bool details = false;  // false - уровень, true - числа
static float shownPitch = 0, shownRoll = 0; // что сейчас на экране
static uint32_t lastMeasureTime = 0;

bool sensorBegin()
{
    const uint8_t addresses[] = {MOTION_ADDRESS_A, MOTION_ADDRESS_B};
    for (uint8_t candidate : addresses) // по очереди пробуем каждый адрес
    {
        uint8_t chipId = i2cReadByte(candidate, REGISTER_WHO_AM_I);
        // На дешёвых модулях часто стоят родственные чипы с другим номером:
        // 0x70 - MPU6500, 0x71 - MPU9250. Читаются они точно так же.
        if (chipId == 0x68 || chipId == 0x70 || chipId == 0x71)
        {
            Serial.printf("[12] sensor at 0x%02X, id 0x%02X\n", candidate, chipId);
            address = candidate;
            break;
        }
    }
    if (address == 0)
    {
        return false;
    }
    i2cWrite(address, REGISTER_POWER, 0x01);  // после включения датчик спит - будим
    i2cWrite(address, REGISTER_FILTER, 0x05); // сгладить дрожание (фильтр 10 Гц)
    delay(100);
    return true;
}

bool measure()
{
    uint8_t bytes[14];
    if (!i2cRead(address, REGISTER_DATA, bytes, sizeof(bytes)))
    {
        return false;
    }
    acceleration = {toSigned16(bytes[0], bytes[1]) / ACCELERATION_SCALE,
                    toSigned16(bytes[2], bytes[3]) / ACCELERATION_SCALE,
                    toSigned16(bytes[4], bytes[5]) / ACCELERATION_SCALE};
    // Байты 6 и 7 - температура самого чипа, она нам не нужна
    rotation = {toSigned16(bytes[8], bytes[9]) / ROTATION_SCALE,
                toSigned16(bytes[10], bytes[11]) / ROTATION_SCALE,
                toSigned16(bytes[12], bytes[13]) / ROTATION_SCALE};
    if (MOTION_UPSIDE_DOWN) // модуль перевёрнут: оси Y и Z смотрят наоборот
    {
        acceleration = {acceleration.x, -acceleration.y, -acceleration.z};
        rotation = {rotation.x, -rotation.y, -rotation.z};
    }
    return true;
}

// Уровень: круг и точка, которая сдвигается при наклоне
void drawLevel(float pitch, float roll)
{
    const int centerX = 100, centerY = 72, radius = 66;
    display.drawCircle(centerX, centerY, radius, GxEPD_BLACK);
    display.drawCircle(centerX, centerY, radius - 1, GxEPD_BLACK);
    display.drawCircle(centerX, centerY, 15, GxEPD_BLACK); // "ровно" - точка внутри этого круга
    display.drawFastHLine(centerX - radius, centerY, radius * 2, GxEPD_BLACK);
    display.drawFastVLine(centerX, centerY - radius, radius * 2, GxEPD_BLACK);

    // Градусы превращаем в точки экрана: 45 градусов - это край круга
    const float limit = radius - 12;
    float offsetX = roll / 45.0f * limit;
    float offsetY = pitch / 45.0f * limit;
    float distance = sqrtf(offsetX * offsetX + offsetY * offsetY);
    if (distance > limit) // не выпускаем точку за край
    {
        offsetX = offsetX / distance * limit;
        offsetY = offsetY / distance * limit;
    }
    display.fillCircle(centerX + lroundf(offsetX), centerY + lroundf(offsetY), 11, GxEPD_BLACK);
}

void draw(float pitch, float roll)
{
    if (!details)
    {
        display.fillScreen(GxEPD_WHITE);
        drawLevel(pitch, roll);
        displayAngle(50, "Pitch", pitch);
        displayAngle(150, "Roll", roll);
        return;
    }
    displayTitle("MPU6050");
    const char *axes[3] = {"X", "Y", "Z"};
    const float accelerationValues[3] = {acceleration.x, acceleration.y, acceleration.z};
    const float rotationValues[3] = {rotation.x, rotation.y, rotation.z};
    display.setCursor(4, 40);
    display.print("       g   d/s");
    for (int axis = 0; axis < 3; axis++)
    {
        display.setCursor(4, 75 + axis * 35);
        display.printf("%s %6.2f %5.0f", axes[axis], accelerationValues[axis],
                       rotationValues[axis]);
    }
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    i2cBegin();
    if (!sensorBegin())
    {
        displayTitle("MPU6050");
        display.setCursor(4, 90);
        display.print("Not found");
        displayShow();
        Serial.println("[12] Not found");
    }
}

void loop()
{
    static bool redraw = true; // true - перерисовать, не дожидаясь движения
    if (address == 0)
    {
        return; // датчика нет
    }
    if (buttonRead() != BUTTON_NONE)
    {
        details = !details; // ! означает "наоборот": уровень <-> числа
        redraw = true;
    }
    if (millis() - lastMeasureTime < MOTION_MEASURE_MS)
    {
        return; // измерять ещё рано
    }
    lastMeasureTime = millis();
    if (!measure())
    {
        Serial.println("[12] read error");
        return;
    }

    float pitch = pitchDegrees(acceleration);
    float roll = rollDegrees(acceleration);
    Serial.printf("[12] acc %.2f %.2f %.2f g | gyro %.1f %.1f %.1f dps | pitch %.0f roll %.0f\n",
                  acceleration.x, acceleration.y, acceleration.z, rotation.x, rotation.y,
                  rotation.z, pitch, roll);

    bool moved = angleDifference(pitch, shownPitch) >= MOTION_STEP_DEG ||
                 angleDifference(roll, shownRoll) >= MOTION_STEP_DEG;
    ScreenPlan plan = displayPlanMotion(redraw || moved);
    if (plan != SCREEN_WAIT)
    {
        draw(pitch, roll);
        displayShow(plan == SCREEN_FULL);
        shownPitch = pitch;
        shownRoll = roll;
        redraw = false;
    }
}
