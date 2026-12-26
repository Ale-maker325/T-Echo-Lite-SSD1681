#include "EchoDisk.h"

#include <Adafruit_SPIFlash.h>
#include <Adafruit_TinyUSB.h>
#include <SPI.h>

static const uint32_t SECTOR_SIZE = 512; // компьютер читает и пишет такими кусками

static SPIClass flashSpi(NRF_SPIM3, PIN_FLASH_MISO, PIN_FLASH_SCLK, PIN_FLASH_MOSI);
static Adafruit_FlashTransport_SPI flashTransport(PIN_FLASH_CS, flashSpi);
static Adafruit_SPIFlash flash(&flashTransport);
static Adafruit_USBD_MSC usbDisk; // MSC (Mass Storage Class) - "флешка" на языке USB

FatVolume diskFiles;

// LILYGO ставит одну из двух микросхем. Библиотека их не знает, поэтому
// описываем сами. Числа взяты из примера LILYGO Flash.ino.
static const SPIFlash_Device_t KNOWN_CHIPS[] = {
    {
        .total_size = 4UL * 1024 * 1024,
        .start_up_time_us = 12000,
        .manufacturer_id = 0xBA,
        .memory_type = 0x60, // ZD25WQ32C
        .capacity = 0x16,
        .max_clock_speed_mhz = 104,
        .quad_enable_bit_mask = 0x02,
        .has_sector_protection = false,
        .supports_fast_read = true,
        .supports_qspi = true,
        .supports_qspi_writes = true,
        .write_status_register_split = false,
        .single_status_byte = false,
        .is_fram = false,
    },
    {
        .total_size = 4UL * 1024 * 1024,
        .start_up_time_us = 12000,
        .manufacturer_id = 0xBA,
        .memory_type = 0x40, // ZD25Q32D
        .capacity = 0x16,
        .max_clock_speed_mhz = 133,
        .quad_enable_bit_mask = 0x02,
        .has_sector_protection = false,
        .supports_fast_read = true,
        .supports_qspi = true,
        .supports_qspi_writes = true,
        .write_status_register_split = true,
        .single_status_byte = false,
        .is_fram = false,
    },
};

// Замок: пока его держит программа, компьютер ждёт, и наоборот.
// USB обслуживает отдельная задача, она работает одновременно с loop().
static SemaphoreHandle_t diskMutex;

// volatile: эти переменные меняет другая задача
static volatile bool contentChanged = false; // компьютер писал, программа ещё не знает
static volatile bool mountNeeded = true;     // перед чтением файлов открыть диск заново
static volatile uint32_t lastWriteTime = 0;

// ---------------------------------------------------------------------------
//  Запросы компьютера. Ответ - сколько байтов обработано;
//  0 = "память занята, спроси ещё раз", -1 = ошибка.
// ---------------------------------------------------------------------------

static int32_t onComputerRead(uint32_t sector, void *buffer, uint32_t size)
{
    if (xSemaphoreTake(diskMutex, pdMS_TO_TICKS(5)) != pdTRUE)
    {
        return 0;
    }
    bool success = flash.readSectors(sector, (uint8_t *)buffer, size / SECTOR_SIZE);
    xSemaphoreGive(diskMutex);
    return success ? (int32_t)size : -1;
}

static int32_t onComputerWrite(uint32_t sector, uint8_t *buffer, uint32_t size)
{
    if (xSemaphoreTake(diskMutex, pdMS_TO_TICKS(5)) != pdTRUE)
    {
        return 0;
    }
    bool success = flash.writeSectors(sector, buffer, size / SECTOR_SIZE);
    lastWriteTime = millis();
    contentChanged = true;
    mountNeeded = true;
    xSemaphoreGive(diskMutex);
    return success ? (int32_t)size : -1;
}

// Компьютер закончил очередной кусок: дописать в микросхему то, что ещё
// лежит в памяти процессора
static void onComputerFlush()
{
    xSemaphoreTake(diskMutex, portMAX_DELAY);
    flash.syncBlocks();
    lastWriteTime = millis();
    xSemaphoreGive(diskMutex);
}

// ---------------------------------------------------------------------------
//  Запуск
// ---------------------------------------------------------------------------

DiskState diskBegin()
{
    diskMutex = xSemaphoreCreateMutex();

    // Память питается от 3.3 В, которые включает программа
    pinMode(PIN_POWER_3V3, OUTPUT);
    digitalWrite(PIN_POWER_3V3, HIGH);

    // WP - запрет записи, HOLD - пауза обмена. Оба действуют при LOW,
    // поэтому держим HIGH, чтобы они не мешали.
    pinMode(PIN_FLASH_WP, OUTPUT);
    digitalWrite(PIN_FLASH_WP, HIGH);
    pinMode(PIN_FLASH_HOLD, OUTPUT);
    digitalWrite(PIN_FLASH_HOLD, HIGH);
    delay(20); // микросхеме нужно до 12 мс, чтобы проснуться

    const size_t chipCount = sizeof(KNOWN_CHIPS) / sizeof(KNOWN_CHIPS[0]);
    if (!flash.begin(KNOWN_CHIPS, chipCount))
    {
        return DISK_NO_CHIP;
    }

    bool formatted = diskFiles.begin(&flash);

    // Не больше 8 и 16 символов: так компьютер назовёт устройство
    usbDisk.setID("T-Echo", "Lite photo disk", "1.0");
    usbDisk.setReadWriteCallback(onComputerRead, onComputerWrite, onComputerFlush);
    usbDisk.setCapacity(flash.size() / SECTOR_SIZE, SECTOR_SIZE);
    // Неразмеченный диск компьютеру не показываем: он предложил бы его
    // отформатировать, и данные могли бы пропасть случайно
    usbDisk.setUnitReady(formatted);
    usbDisk.begin();

    // Как будто вынули и снова вставили кабель: иначе компьютер,
    // уже видевший плату, не заметит, что у неё появился диск
    TinyUSBDevice.detach();
    delay(50);
    TinyUSBDevice.attach();

    return formatted ? DISK_READY : DISK_NOT_FORMATTED;
}

uint32_t diskChipId()
{
    return flash.getJEDECID();
}

const char *diskChipName()
{
    switch (diskChipId())
    {
    case 0xBA6016:
        return "ZD25WQ32C";
    case 0xBA4016:
        return "ZD25Q32D";
    default:
        return "unknown";
    }
}

uint32_t diskCountUsedBytes()
{
    static uint8_t buffer[SECTOR_SIZE];
    uint32_t used = 0;
    xSemaphoreTake(diskMutex, portMAX_DELAY);
    for (uint32_t address = 0; address < flash.size(); address += SECTOR_SIZE)
    {
        flash.readBuffer(address, buffer, SECTOR_SIZE);
        for (uint8_t value : buffer)
        {
            used += (value != 0xFF);
        }
    }
    xSemaphoreGive(diskMutex);
    return used;
}

// ---------------------------------------------------------------------------
//  Форматирование
// ---------------------------------------------------------------------------
// Создаём самую простую файловую систему FAT16, её понимают все компьютеры.
// Диск состоит из 8192 секторов по 512 байтов:
//   0..7     служебные, в нулевом - описание диска
//   8..71    две одинаковые таблицы FAT: какие места заняты и чем продолжаются
//   72..103  список файлов (512 строк)
//   104...   сами файлы

static const uint32_t RESERVED_SECTORS = 8;
static const uint32_t TABLE_SECTORS = 32; // одна таблица FAT
static const uint32_t TABLE_COUNT = 2;
static const uint32_t DIRECTORY_SECTORS = 32;
static const uint32_t FIRST_DATA_SECTOR =
    RESERVED_SECTORS + TABLE_SECTORS * TABLE_COUNT + DIRECTORY_SECTORS;

static void fillDiskDescription(uint8_t *sector)
{
    // Числа больше 255 хранятся с младшего байта: 512 = 0x0200 = 0x00, 0x02
    static const uint8_t DESCRIPTION[] = {
        0xEB, 0x3C, 0x90,                       // переход на загрузчик, требование формата
        'M', 'S', 'D', 'O', 'S', '5', '.', '0', // кто форматировал
        0x00, 0x02,                             // байтов в секторе: 512
        1,                                      // секторов в кластере (кусочке файла)
        RESERVED_SECTORS, 0,                    // служебных секторов
        TABLE_COUNT,                            // таблиц FAT
        0x00, 0x02,                             // строк в списке файлов: 512
        0x00, 0x20,                             // всего секторов: 8192
        0xF8,                                   // тип носителя: обычный диск
        TABLE_SECTORS, 0,                       // секторов в одной таблице
        63, 0, 255, 0,                          // дорожки и головки, для старых программ
        0, 0, 0, 0,                             // секторов до диска
        0, 0, 0, 0,                             // сюда пишут число секторов, если их больше 65535
        0x80, 0, 0x29,                          // номер диска и признак, что дальше есть имя
    };
    memset(sector, 0, SECTOR_SIZE);
    memcpy(sector, DESCRIPTION, sizeof(DESCRIPTION));
    uint32_t serialNumber = micros(); // просто разный номер у разных дисков
    memcpy(sector + 39, &serialNumber, sizeof(serialNumber));
    memcpy(sector + 43, "ECHO-DISK  ", 11); // имя, ровно 11 символов
    memcpy(sector + 54, "FAT16   ", 8);
    sector[510] = 0x55; // подпись: "этот сектор настоящий"
    sector[511] = 0xAA;
}

bool diskFormat()
{
    static uint8_t sector[SECTOR_SIZE];

    // Программа рассчитана ровно на 4 МБ
    if (flash.size() != 8192 * SECTOR_SIZE)
    {
        return false;
    }

    xSemaphoreTake(diskMutex, portMAX_DELAY);
    usbDisk.setUnitReady(false);

    bool success = flash.eraseChip(); // стирает всё, до 20-30 секунд
    flash.waitUntilReady();
    for (uint32_t number = 0; number < FIRST_DATA_SECTOR && success; number++)
    {
        memset(sector, 0, sizeof(sector));
        if (number == 0)
        {
            fillDiskDescription(sector);
        }
        else if (number == RESERVED_SECTORS || number == RESERVED_SECTORS + TABLE_SECTORS)
        {
            // Первые две записи каждой таблицы служебные
            const uint8_t firstEntries[] = {0xF8, 0xFF, 0xFF, 0xFF};
            memcpy(sector, firstEntries, sizeof(firstEntries));
        }
        else if (number == RESERVED_SECTORS + TABLE_SECTORS * TABLE_COUNT)
        {
            // Первая строка списка файлов - имя диска, его показывает Проводник
            memcpy(sector, "ECHO-DISK  ", 11);
            sector[11] = 0x08; // признак "это имя диска, а не файл"
        }
        success = flash.writeSectors(number, sector, 1);
    }
    flash.syncBlocks();

    success = success && diskFiles.begin(&flash);
    mountNeeded = true;
    contentChanged = false;
    usbDisk.setUnitReady(success); // теперь диск можно показать компьютеру
    xSemaphoreGive(diskMutex);
    return success;
}

// ---------------------------------------------------------------------------
//  Работа программы с диском
// ---------------------------------------------------------------------------

bool diskIsBusy()
{
    return contentChanged && millis() - lastWriteTime < DISK_QUIET_MS;
}

bool diskChanged()
{
    if (!contentChanged || diskIsBusy())
    {
        return false;
    }
    contentChanged = false;
    return true;
}

bool diskLock()
{
    xSemaphoreTake(diskMutex, portMAX_DELAY);
    flash.syncBlocks(); // дописать в микросхему всё, что прислал компьютер
    if (mountNeeded)
    {
        // Прочитать описание диска заново: компьютер мог его изменить
        mountNeeded = !diskFiles.begin(&flash);
    }
    return !mountNeeded;
}

void diskUnlock()
{
    xSemaphoreGive(diskMutex);
}
