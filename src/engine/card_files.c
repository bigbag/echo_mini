#include "engine/card_files.h"

#include <stddef.h>
#include <stdint.h>

#include "app/update_record.h"
#include "core/resident.h"
#include "engine/bluetooth_store.h"
#include "engine/equalizer_store.h"
#include "engine/listen_history.h"
#include "engine/player.h"
#include "engine/recent_store.h"
#include "engine/settings_store.h"
#include "engine/spoken_store.h"
#include "hal/storage.h"

enum {
    SMALL_FILE_BYTES = CARD_FILE_SMALL_BYTES
};

static const CardFile CARD_FILES[] = {
    {SETTINGS_STORE_PATH, SMALL_FILE_BYTES},  {PLAYER_RESUME_PATH, SMALL_FILE_BYTES},
    {SPOKEN_STORE_PATH, SMALL_FILE_BYTES},    {BLUETOOTH_STORE_PATH, SMALL_FILE_BYTES},
    {EQUALIZER_STORE_PATH, SMALL_FILE_BYTES}, {LISTEN_HISTORY_PATH, HISTORY_FILE_BYTES},
    {UPDATE_RECORD_PATH, SMALL_FILE_BYTES},   {RECENT_STORE_PATH, RECENT_FILE_BYTES},
};

enum {
    ENGINE_FILE_COUNT = sizeof CARD_FILES / sizeof CARD_FILES[0]
};

static const CardFile *file_at(size_t index)
{
    return index < ENGINE_FILE_COUNT ? &CARD_FILES[index]
                                     : &INTERFACE_CARD_FILES[index - ENGINE_FILE_COUNT];
}

static size_t file_count(void)
{
    return ENGINE_FILE_COUNT + INTERFACE_CARD_FILE_COUNT;
}

static HalReserveResult reserve_file(const CardFile *file)
{
    HalReserveResult result = hal_file_reserve(file->path, file->size);
    return result == HAL_RESERVE_EXISTS ? hal_file_grow(file->path, file->size) : result;
}

HalReserveResult card_files_reserve(const char *path)
{
    for (size_t index = 0; index < file_count(); index++) {
        if (file_at(index)->path == path) {
            return reserve_file(file_at(index));
        }
    }
    return HAL_RESERVE_FAILED;
}

ECHO_STARTUP_CODE CardFilesReport card_files_prepare(void (*creating)(void))
{
    CardFilesReport report = {.card_full = false};
    for (size_t index = 0; index < file_count(); index++) {
        const CardFile *file = file_at(index);
        HalReserveResult result = reserve_file(file);
        if (result == HAL_RESERVE_CREATED && creating != NULL) {
            creating();
            creating = NULL;
        }
        report.card_full |= result == HAL_RESERVE_NO_SPACE;
    }
    return report;
}
