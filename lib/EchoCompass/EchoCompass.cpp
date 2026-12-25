#include "EchoCompass.h"

#include <board_config.h>

// Перевод радианов (в них считает процессор) в привычные градусы
static const float DEGREES = 180.0f / PI;

float vectorLength(const Vector3 &vector)
{
    return sqrtf(vector.x * vector.x + vector.y * vector.y + vector.z * vector.z);
}

float pitchDegrees(const Vector3 &acceleration)
{
    return atan2f(-acceleration.x,
                  sqrtf(acceleration.y * acceleration.y + acceleration.z * acceleration.z)) *
           DEGREES;
}

float rollDegrees(const Vector3 &acceleration)
{
    return atan2f(acceleration.y, acceleration.z) * DEGREES;
}

// Векторное произведение: даёт направление, перпендикулярное обоим векторам
static Vector3 cross(const Vector3 &first, const Vector3 &second)
{
    return {first.y * second.z - first.z * second.y, first.z * second.x - first.x * second.z,
            first.x * second.y - first.y * second.x};
}

float headingDegrees(const Vector3 &magnetic, const Vector3 &up)
{
    // Магнитное поле смотрит на север и ещё в землю. Поэтому сначала находим
    // восток (он перпендикулярен и полю, и вертикали), а по нему - север.
    Vector3 east = cross(magnetic, up);
    Vector3 north = cross(up, east);
    float upLength = vectorLength(up);
    // Насколько ось X датчика смотрит на восток и на север
    float heading = atan2f(east.x * upLength, north.x) * DEGREES;
    return heading < 0 ? heading + 360.0f : heading;
}

float angleDifference(float first, float second)
{
    float difference = fabsf(first - second);
    return difference > 180.0f ? 360.0f - difference : difference;
}

void CompassCalibration::start()
{
    _min = {1e9f, 1e9f, 1e9f};    // заведомо больше любого показания
    _max = {-1e9f, -1e9f, -1e9f}; // заведомо меньше любого показания
}

void CompassCalibration::add(const Vector3 &raw)
{
    _min = {min(_min.x, raw.x), min(_min.y, raw.y), min(_min.z, raw.z)};
    _max = {max(_max.x, raw.x), max(_max.y, raw.y), max(_max.z, raw.z)};
}

bool CompassCalibration::finish(Vector3 &offset)
{
    if (_max.x - _min.x < COMPASS_CALIBRATION_SPAN_UT ||
        _max.y - _min.y < COMPASS_CALIBRATION_SPAN_UT ||
        _max.z - _min.z < COMPASS_CALIBRATION_SPAN_UT)
    {
        return false;
    }
    offset = {(_max.x + _min.x) / 2, (_max.y + _min.y) / 2, (_max.z + _min.z) / 2};
    return true;
}
