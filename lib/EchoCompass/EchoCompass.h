/*
 * EchoCompass - расчёты для компасов и датчиков движения.
 */
#pragma once

#include <Arduino.h>

// Три числа по осям X, Y, Z - так удобно хранить показания датчика
struct Vector3
{
    float x, y, z;
};

// Длина вектора: теорема Пифагора для трёх осей
float vectorLength(const Vector3 &vector);

// Наклон в градусах по показаниям акселерометра (в покое он чувствует тяжесть)
float pitchDegrees(const Vector3 &acceleration); // вокруг оси Y: нос вверх или вниз
float rollDegrees(const Vector3 &acceleration);  // вокруг оси X: набок

// Курс: куда смотрит ось X датчика. 0 - магнитный север, 90 - восток, 180 - юг.
//   magnetic - показания магнитометра
//   up       - где верх: показания акселерометра. Если акселерометра нет,
//              передайте {0, 0, 1} и держите датчик ровно.
float headingDegrees(const Vector3 &magnetic, const Vector3 &up);

// Самая короткая разница между углами: между 359 и 1 градусом она равна 2
float angleDifference(float first, float second);

// Калибровка магнитометра.
// Железо и магниты рядом с датчиком добавляют к полю Земли своё, постоянное.
// Если покрутить датчик во все стороны, середина между самым большим и самым
// маленьким показанием по каждой оси и есть эта лишняя добавка. Её вычитаем.
class CompassCalibration
{
public:
    void start();                 // начать сбор показаний
    void add(const Vector3 &raw); // добавить очередное показание
    // Закончить. Вернёт false, если датчик крутили мало: offset не изменится.
    bool finish(Vector3 &offset);

private:
    Vector3 _min, _max;
};
