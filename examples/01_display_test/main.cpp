/*
 * Пример 01. Проверка экрана.
 *
 * ЧТО ДЕЛАЕТ: рисует рамку по самому краю экрана, текст и фигуры.
 * КАК ПРОВЕРИТЬ: рамка должна быть видна целиком со всех четырёх сторон.
 *   Нажмите BOOT - появится координатная сетка. В каждой клетке написаны
 *   X и Y её левого верхнего угла. Ещё одно нажатие вернёт картинку.
 * ЧТО НУЖНО: только плата с экраном.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>

static bool showGrid = false; // false - картинка, true - сетка

void drawPicture()
{
    display.fillScreen(GxEPD_WHITE); // начинаем с чистого белого листа

    // Двойная рамка: первая по самому краю, вторая на 3 пикселя внутрь
    display.drawRect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, GxEPD_BLACK);
    display.drawRect(3, 3, DISPLAY_WIDTH - 6, DISPLAY_HEIGHT - 6, GxEPD_BLACK);

    // Чёрный квадрат отмечает левый верхний угол
    display.fillRect(8, 8, 20, 20, GxEPD_BLACK);

    display.setTextSize(2);
    display.setCursor(44, 14); // куда поставить следующую надпись
    display.print("T-Echo-Lite");
    display.setCursor(44, 44);
    display.print("SSD1681");
    display.setCursor(44, 70);
    display.printf("%dx%d", DISPLAY_WIDTH, DISPLAY_HEIGHT);

    // Шахматная доска 7x7: закрашиваем клетки, где сумма координат чётная
    for (int row = 0; row < 7; row++)
    {
        for (int column = 0; column < 7; column++)
        {
            if ((row + column) % 2 == 0)
            {
                display.fillRect(12 + column * 8, 120 + row * 8, 8, 8, GxEPD_BLACK);
            }
        }
    }

    // Вертикальные полоски через каждые 4 пикселя
    for (int x = 78; x < 122; x += 4)
    {
        display.drawFastVLine(x, 120, 56, GxEPD_BLACK);
    }

    // Круг с перекрестием: если он похож на овал, размеры экрана неверны
    display.drawCircle(158, 148, 28, GxEPD_BLACK);
    display.drawFastHLine(130, 148, 57, GxEPD_BLACK);
    display.drawFastVLine(158, 120, 57, GxEPD_BLACK);
}

void drawGrid()
{
    display.fillScreen(GxEPD_WHITE);
    display.setTextSize(1);

    for (int x = 0; x < DISPLAY_WIDTH; x += 24)
    {
        display.drawFastVLine(x, 0, DISPLAY_HEIGHT, GxEPD_BLACK);
        for (int y = 0; y < DISPLAY_HEIGHT; y += 24)
        {
            display.drawFastHLine(0, y, DISPLAY_WIDTH, GxEPD_BLACK);
            display.setCursor(x + 4, y + 4);
            display.print(x);
            display.setCursor(x + 4, y + 14);
            display.print(y);
        }
    }
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему

    drawPicture();
    uint32_t start = millis();
    displayShow(true);
    Serial.printf("[01] picture shown in %lu ms\n", (unsigned long)(millis() - start));
}

void loop()
{
    if (buttonRead() == BUTTON_CLICK)
    {
        showGrid = !showGrid; // переключить вид
        if (showGrid)
        {
            drawGrid();
        }
        else
        {
            drawPicture();
        }
        displayShow(true);
        Serial.println(showGrid ? "[01] grid" : "[01] picture");
    }
}
