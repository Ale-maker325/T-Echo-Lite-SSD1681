/*
 * Пример 19. Меню программ: плата прошивает себя сама, без компьютера.
 *
 * ЗАЧЕМ: на диске ECHO-DISK (4 МБ) лежат несколько готовых программ, например
 *   Meshtastic и компас. Меню показывает их список. Вы выбираете нужную
 *   кнопкой, и плата записывает её в контроллер. Это занимает до минуты.
 *
 * ВАЖНО: программа записывается НА МЕСТО МЕНЮ. Чтобы вернуть меню, нажмите
 *   RST, а когда загорится LED1, нажмите и держите BOOT 3 секунды. Так умеют
 *   все наши примеры. Меню они берут с диска, поэтому положите на ECHO-DISK
 *   и само меню, файл 19_program_menu.uf2. Другие файлы при этом не пропадают.
 *
 * ЕСЛИ ПРОГРАММА ТАК НЕ УМЕЕТ: откройте диск NRF52BOOT (нажмите RST, подождите
 *   чуть больше полсекунды, нажмите RST ещё раз) и скопируйте на него файл
 *   uf2/19_program_menu.uf2 с компьютера.
 *
 * КАК ПОЛЬЗОВАТЬСЯ:
 *   1. Скопируйте на диск ECHO-DISK файлы .uf2. Файлы наших примеров после
 *      сборки лежат в папке uf2/. Переименовывать их не нужно, но на экране
 *      видны только первые 15 символов имени.
 *   2. Выберите файл и удерживайте BOOT. Меню проверит файл и спросит ещё раз.
 *   3. Удерживайте BOOT снова. Светодиод мигает - идёт запись. НЕ ВЫКЛЮЧАЙТЕ!
 *
 * КНОПКА BOOT:
 *   короткое нажатие - следующая строка;
 *   двойное нажатие  - предыдущая;
 *   удержание        - выбрать.
 *
 * ЕСЛИ ПРОПАЛО ПИТАНИЕ ВО ВРЕМЯ ЗАПИСИ: загрузчик цел. Подключите плату к
 *   компьютеру: должен открыться диск NRF52BOOT. Если нет - откройте его
 *   двойным RST. Скопируйте на него меню или любую другую программу.
 *
 * СТРОКА "Open NRF52BOOT" открывает диск загрузчика, как двойной RST. Диск
 *   ECHO-DISK в это время не виден: его показывает меню, а оно не работает.
 *   Вернуться в меню - нажать RST.
 *
 * ЧТО НУЖНО: только плата и USB-кабель или заряженный аккумулятор. Диск
 *   должен быть отформатирован примером 18.
 */
#include "program_file.h"

#include <EchoBoard.h>
#include <EchoDisk.h>
#include <EchoDisplay.h>

static const int NAME_LENGTH = 15; // столько букв имени помещается на экран
static const int ROWS_ON_SCREEN = 5;

// Строка меню
struct MenuItem
{
    uint16_t place; // номер строки в списке файлов диска
    char name[NAME_LENGTH + 1];
};

static MenuItem items[PROGRAM_MAX_FILES];
static int fileCount = 0;
static int selected = 0; // выбранная строка. Равна fileCount - это "Open NRF52BOOT"

static DiskState diskState;

// Что сейчас на экране
enum Page
{
    PAGE_MENU,     // список программ
    PAGE_ERROR,    // сообщение об ошибке
    PAGE_QUESTION, // "прошить?"
};
static Page shownPage = PAGE_MENU;

static ProgramFile program;         // около 10 КБ, поэтому не внутри функции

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
    displayShow();
}

static void readMenu()
{
    static char name[256];
    fileCount = 0;
    if (diskLock())
    {
        File32 folder, file;
        folder.open(&diskFiles, "/", O_RDONLY);
        while (fileCount < PROGRAM_MAX_FILES && file.openNext(&folder, O_RDONLY))
        {
            file.getName(name, sizeof(name));
            char *ending = strrchr(name, '.');
            // С точки начинаются служебные файлы телефонов и Mac
            if (!file.isDir() && !file.isHidden() && name[0] != '.' && ending != nullptr &&
                strcasecmp(ending, ".uf2") == 0)
            {
                Serial.printf("[19] %d: %s, %lu bytes\n", fileCount + 1, name, (unsigned long)file.fileSize());
                *ending = '\0'; // ".uf2" на экране не нужно
                MenuItem &item = items[fileCount++];
                item.place = file.dirIndex();
                snprintf(item.name, sizeof(item.name), "%s", name);
            }
            file.close();
        }
        folder.close();
    }
    diskUnlock();
    Serial.printf("[19] programs on disk: %d\n", fileCount);
    selected = min(selected, fileCount);
}

static void showMenu()
{
    shownPage = PAGE_MENU;
    displayTitle("Program menu");
    // Показываем ту "страницу" списка, где стоит выбранная строка
    int firstRow = selected / ROWS_ON_SCREEN * ROWS_ON_SCREEN;
    for (int row = 0; row < ROWS_ON_SCREEN && firstRow + row <= fileCount; row++)
    {
        int number = firstRow + row;
        int top = 32 + row * 28;
        bool isSelected = number == selected;
        display.fillRect(0, top, DISPLAY_WIDTH, 26, isSelected ? GxEPD_BLACK : GxEPD_WHITE);
        display.setTextColor(isSelected ? GxEPD_WHITE : GxEPD_BLACK);
        display.setCursor(6, top + 6);
        display.print(number < fileCount ? items[number].name : "Open NRF52BOOT");
    }
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(4, 180);
    display.print("Hold: select");
    displayShow();
}

// Хватит ли питания до конца записи
static bool powerIsEnough()
{
    bool usbConnected = NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk;
    return usbConnected || batteryVoltage() >= PROGRAM_MIN_BATTERY;
}

// Проверить выбранный файл. Вызывать под diskLock().
// Возвращает nullptr, если его можно прошивать, или текст ошибки.
static const char *checkProgram(const MenuItem &item)
{
    if (!programBoardIsKnown())
    {
        return "Unknown board";
    }
    if (!powerIsEnough())
    {
        return "Low battery";
    }

    const char *error = "Can not open";
    File32 folder, file;
    folder.open(&diskFiles, "/", O_RDONLY);
    if (file.open(&folder, item.place, O_RDONLY))
    {
        error = programFileCheck(file, program);
        file.close();
    }
    folder.close();

    // Прочитать ещё раз тем кодом, который будет прошивать
    if (error == nullptr && programReadTest(program) != program.checksum)
    {
        error = "Read error";
    }
    Serial.printf("[19] %s: %s\n", item.name, error == nullptr ? "file is OK" : error);
    return error;
}

static void showError(const MenuItem &item, const char *error)
{
    shownPage = PAGE_ERROR;
    showText("Can not flash", item.name, error, "", "Press BOOT");
}

// Проверить файл и спросить, прошивать ли его
static void askToWrite(const MenuItem &item)
{
    showText("Program menu", item.name, "Checking...");
    const char *error = "Disk error";
    if (diskLock())
    {
        error = checkProgram(item);
    }
    diskUnlock();
    if (error != nullptr)
    {
        showError(item, error);
        return;
    }
    char size[NAME_LENGTH + 2];
    snprintf(size, sizeof(size), "Size %lu KB", (unsigned long)(program.blockCount * PROGRAM_PART_SIZE / 1024));
    shownPage = PAGE_QUESTION;
    showText("Flash it?", item.name, size, "Hold:  YES", "Press: NO");
}

// Записать программу. Если всё хорошо, функция не возвращается.
static void writeProgram(const MenuItem &item)
{
    showText("Flashing...", item.name, "Do NOT turn off", "Up to 1 minute", "LED blinks");
    const char *error = "Disk error";
    if (diskLock())
    {
        // Проверяем заново: пока ждали ответа, файл могли заменить. Замок не
        // отпускаем до конца, поэтому теперь он уже не изменится.
        error = checkProgram(item);
        if (error == nullptr)
        {
            Serial.println("[19] flashing, the board will restart");
            Serial.flush();
            delay(100);
            TinyUSBDevice.detach(); // для компьютера плата "отключилась"
            delay(100);
            programWrite(program);
            TinyUSBDevice.attach(); // сюда попадём, только если запись не началась
            error = "Not started";
        }
    }
    diskUnlock();
    showError(item, error);
}

static void openBootloaderDisk()
{
    Serial.println("[19] opening bootloader disk NRF52BOOT");
    showText("NRF52BOOT", "Copy .uf2 file", "to the disk", "NRF52BOOT.", "Exit: press RST");
    enterUf2Dfu(); // перезапуск в загрузчик, отсюда программа не возвращается
}

void setup()
{
    diskState = diskBegin(); // до boardBegin(), см. EchoDisk.h
    boardBegin();
    displayBegin();

    if (diskState == DISK_READY)
    {
        readMenu();
        showMenu();
    }
    else
    {
        showText("Program menu", diskState == DISK_NO_CHIP ? "No flash chip" : "Disk is not",
                 diskState == DISK_NO_CHIP ? "" : "formatted.", diskState == DISK_NO_CHIP ? "" : "Use example 18");
    }
}

void loop()
{
    ButtonEvent button = buttonRead();
    if (diskState != DISK_READY)
    {
        return;
    }

    // Пока компьютер копирует файлы, горит светодиод, а меню ждёт
    ledSet(PIN_LED_A, diskIsBusy());
    if (diskIsBusy())
    {
        return;
    }
    if (diskChanged())
    {
        readMenu();
        showMenu();
    }

    if (button == BUTTON_NONE)
    {
        return;
    }
    if (shownPage == PAGE_QUESTION && button == BUTTON_LONG)
    {
        writeProgram(items[selected]);
        return;
    }
    if (shownPage != PAGE_MENU)
    {
        showMenu(); // любое другое нажатие возвращает к списку
        return;
    }
    int rowCount = fileCount + 1; // файлы и строка "Open NRF52BOOT"
    if (button == BUTTON_CLICK)
    {
        selected = (selected + 1) % rowCount;
        showMenu();
    }
    else if (button == BUTTON_DOUBLE)
    {
        selected = (selected + rowCount - 1) % rowCount;
        showMenu();
    }
    else if (selected < fileCount)
    {
        askToWrite(items[selected]);
    }
    else
    {
        openBootloaderDisk();
    }
}
