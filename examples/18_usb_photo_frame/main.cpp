/*
 * Пример 18. Фоторамка с USB-диском.
 *
 * ЧТО ДЕЛАЕТ: плата видна компьютеру или телефону как флешка ECHO-DISK на
 *   4 МБ. Скопируйте на неё фото JPG - через пару секунд оно на экране.
 *   Картинки хранятся в отдельной микросхеме памяти и не пропадают без
 *   питания. А чернильный экран показывает последнюю даже без батареи.
 *
 * ПЕРВЫЙ ЗАПУСК: память нужно один раз отформатировать. Программа сама
 *   скажет об этом. Удерживайте BOOT. ВСЁ, ЧТО БЫЛО В МИКРОСХЕМЕ, СОТРЁТСЯ!
 *   Прошивка платы хранится в другом месте, с ней ничего не случится.
 *
 * КНОПКА BOOT:
 *   короткое нажатие - следующая картинка;
 *   двойное нажатие  - предыдущая;
 *   удержание        - включить или выключить показ по очереди.
 *
 * ФОТО С ТЕЛЕФОНА: подключите плату к телефону (Type-C - Type-C или через
 *   переходник OTG). Телефон увидит её как USB-накопитель. Скопируйте на него
 *   фото программой "Файлы" и нажмите "Извлечь". Папки программа не
 *   просматривает: кладите фото прямо на диск.
 *   Поворачивать, обрезать и делать чёрно-белым не нужно, плата всё сделает
 *   сама. Но диск маленький: снимок прямо с камеры (3-5 МБ) может не войти.
 *   Уменьшите его в галерее ("Изменить размер") до 1000-1600 точек по длинной
 *   стороне: таких войдёт 10-20.
 *
 * КАКИЕ ФАЙЛЫ: JPG и BMP (BMP удобен для рисунков 200x200 точка в точку).
 *   iPhone снимает в HEIC, его плата не понимает. Включите в настройках:
 *   "Камера" - "Форматы" - "Наиболее совместимые".
 *
 * ЧТО НУЖНО: только плата и USB-кабель.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include "picture.h"

#include <EchoBoard.h>
#include <EchoDisk.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>

// Что мы помним о картинке. Имя узнаём, когда открываем файл.
struct Picture
{
    uint16_t place;   // номер строки в списке файлов диска
    uint32_t version; // меняется, если файл перезаписали
};

static Picture pictures[PICTURE_MAX_COUNT];
static int pictureCount = 0;
static int currentPicture = 0;

static DiskState diskState;
static bool slideShow = false;      // показ по очереди включён
static uint32_t lastPictureTime = 0; // когда сменили картинку

// Показать заголовок и до четырёх строк текста (в строке до 16 символов)
static void showText(const char *title, const char *line1, const char *line2 = "",
                     const char *line3 = "", const char *line4 = "")
{
    displayTitle(title);
    const char *lines[] = {line1, line2, line3, line4};
    for (int number = 0; number < 4; number++)
    {
        display.setCursor(4, 44 + number * 36);
        display.print(lines[number]);
    }
    displayShow(true);
}

// Похоже ли имя файла на картинку
static bool isPictureName(const char *name)
{
    // Последние четыре вида плата не прочитает, но подскажет, что делать
    const char *endings[] = {".jpg", ".jpeg", ".bmp", ".png", ".heic", ".heif", ".webp"};
    const char *ending = strrchr(name, '.'); // последняя точка в имени
    if (ending == nullptr || name[0] == '.') // с точки начинаются служебные файлы
    {
        return false;
    }
    for (const char *known : endings)
    {
        if (strcasecmp(ending, known) == 0)
        {
            return true;
        }
    }
    return false;
}

// Составить список картинок. Возвращает номер новой или изменённой, иначе -1.
static int readPictureList()
{
    static Picture oldPictures[PICTURE_MAX_COUNT];
    static char name[256];
    int oldCount = pictureCount;
    memcpy(oldPictures, pictures, sizeof(pictures));
    pictureCount = 0;
    int newPicture = -1;

    if (diskLock())
    {
        File32 folder, file;
        folder.open(&diskFiles, "/", O_RDONLY);
        while (pictureCount < PICTURE_MAX_COUNT && file.openNext(&folder, O_RDONLY))
        {
            file.getName(name, sizeof(name));
            if (!file.isDir() && !file.isHidden() && isPictureName(name))
            {
                uint16_t date = 0, time = 0;
                file.getModifyDateTime(&date, &time);
                Picture picture;
                picture.place = file.dirIndex();
                // Смешиваем дату, время, размер и место файла в одно число
                picture.version = (((uint32_t)date << 16) | time) ^ (file.fileSize() * 31) ^
                                  (file.firstCluster() * 131071UL);

                bool known = false;
                for (int number = 0; number < oldCount; number++)
                {
                    known |= oldPictures[number].place == picture.place &&
                             oldPictures[number].version == picture.version;
                }
                if (!known)
                {
                    newPicture = pictureCount;
                }
                pictures[pictureCount++] = picture;
                Serial.printf("[18] %d: %s, %lu bytes%s\n", pictureCount, name,
                              (unsigned long)file.fileSize(), known ? "" : " (new)");
            }
            file.close();
        }
        folder.close();
    }
    diskUnlock();
    Serial.printf("[18] pictures on disk: %d\n", pictureCount);
    return newPicture;
}

static void showCurrentPicture()
{
    lastPictureTime = millis();
    if (pictureCount == 0)
    {
        showText("USB photo frame", "Disk ECHO-DISK", "is ready.", "Copy JPG photos", "from phone or PC");
        return;
    }

    static char name[256];
    const char *error = "Can not open";
    uint32_t startedAt = millis();
    if (diskLock())
    {
        File32 folder, file;
        folder.open(&diskFiles, "/", O_RDONLY);
        if (file.open(&folder, pictures[currentPicture].place, O_RDONLY))
        {
            file.getName(name, sizeof(name));
            error = pictureRead(file);
            file.close();
        }
        folder.close();
    }
    diskUnlock(); // экран рисуем уже без замка: компьютер не ждёт

    Serial.printf("[18] show %d of %d: %s, read in %lu ms, %s\n", currentPicture + 1, pictureCount, name,
                  (unsigned long)(millis() - startedAt), error == nullptr ? "OK" : error);
    if (error != nullptr)
    {
        name[16] = '\0'; // длинное имя обрезать по ширине экрана
        showText("Picture error", name, error);
        return;
    }
    pictureDraw();
    displayShow(true); // полное обновление: на фото серые следы заметнее всего
    lastPictureTime = millis();
}

// Перейти на step картинок вперёд или назад, по кругу
static void changePicture(int step)
{
    if (pictureCount > 0)
    {
        currentPicture = (currentPicture + step + pictureCount) % pictureCount;
        showCurrentPicture();
    }
}

static void showFormatQuestion()
{
    showText("USB photo frame", "Checking memory");
    uint32_t used = diskCountUsedBytes();
    Serial.printf("[18] memory is not formatted, bytes in use: %lu\n", (unsigned long)used);
    Serial.println("[18] hold BOOT to ERASE EVERYTHING and make a disk");
    showText("USB photo frame", used == 0 ? "Memory is empty" : "Memory HAS DATA!", "Hold BOOT to",
             "ERASE ALL and", "make a disk");
}

static void formatDisk()
{
    Serial.println("[18] formatting...");
    showText("USB photo frame", "Formatting...", "Do not unplug");
    uint32_t startedAt = millis();
    bool success = diskFormat();
    Serial.printf("[18] format: %s, %lu ms\n", success ? "OK" : "ERROR", (unsigned long)(millis() - startedAt));
    if (!success)
    {
        showText("USB photo frame", "Format ERROR", "Hold BOOT to", "try again");
        return;
    }
    diskState = DISK_READY;
    readPictureList();
    showCurrentPicture();
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    diskState = diskBegin(); // до boardBegin(), см. EchoDisk.h
    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему

    Serial.printf("[18] flash chip: %s, ID 0x%06lX\n", diskChipName(), (unsigned long)diskChipId());
    if (diskState == DISK_NO_CHIP)
    {
        showText("USB photo frame", "Flash chip", "not found");
    }
    else if (diskState == DISK_NOT_FORMATTED)
    {
        showFormatQuestion();
    }
    else
    {
        readPictureList();
        showCurrentPicture();
    }
}

void loop()
{
    ButtonEvent button = buttonRead();

    if (diskState != DISK_READY)
    {
        if (diskState == DISK_NOT_FORMATTED && button == BUTTON_LONG)
        {
            formatDisk();
        }
        return;
    }

    // Пока компьютер пишет, горит светодиод, а картинки не трогаем:
    // файл может быть записан только наполовину
    ledSet(PIN_LED_A, diskIsBusy());
    if (diskIsBusy())
    {
        return;
    }

    if (diskChanged())
    {
        int oldCount = pictureCount;
        int newPicture = readPictureList();
        if (newPicture >= 0)
        {
            currentPicture = newPicture; // сразу показать то, что скопировали
        }
        if (newPicture >= 0 || pictureCount != oldCount)
        {
            if (currentPicture >= pictureCount)
            {
                currentPicture = 0; // показанную картинку удалили
            }
            showCurrentPicture();
        }
    }

    switch (button)
    {
    case BUTTON_CLICK:
        changePicture(+1);
        break;
    case BUTTON_DOUBLE:
        changePicture(-1);
        break;
    case BUTTON_LONG:
        slideShow = !slideShow;
        lastPictureTime = millis();
        ledSet(PIN_LED_B, slideShow);
        Serial.printf("[18] slide show: %s\n", slideShow ? "ON" : "OFF");
        break;
    default:
        break;
    }

    if (slideShow && pictureCount > 1 && millis() - lastPictureTime >= PICTURE_SLIDE_MS)
    {
        changePicture(+1);
    }
}
