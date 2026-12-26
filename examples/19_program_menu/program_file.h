/*
 * Проверка файла .uf2, который лежит на диске.
 */
#pragma once

#include <EchoDisk.h>
#include <EchoProgram.h>

// Проверить файл и запомнить, где на диске лежит каждый его блок: во время
// прошивки файловая система уже будет стёрта. Вызывать под diskLock().
// Возвращает nullptr, если файл годится, или текст ошибки (до 16 символов).
const char *programFileCheck(File32 &file, ProgramFile &program);
