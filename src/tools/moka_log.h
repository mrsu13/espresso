#pragma once


/**
 * @file
 * @brief Журнал Moka: сообщения в журнал ESP-IDF с меткой файла.
 *
 * Файл, который пишет в журнал, задаёт свою метку — @c MOKA_LOG_TAG в
 * безымянном пространстве имён — и пишет макросами @c MOKA_LOGE …
 * @c MOKA_LOGV, не называя метку в каждом вызове:
 *
 * @code
 * namespace
 * {
 *
 * constexpr const char *MOKA_LOG_TAG = "sdcard";
 *
 * }
 *
 * MOKA_LOGE("Failed to mount filesystem: %s.", esp_err_to_name(ret));
 * @endcode
 *
 * Макросы — только для файлов .cpp: встроенная функция заголовка взяла бы
 * метку файла, который включил заголовок. Сообщение выводят макросы
 * @c ESP_LOGx, поэтому уровни, их выбор по метке (@c esp_log_level_set())
 * и отбор при сборке (@c LOG_LOCAL_LEVEL) — те же, что у них.
 */


#include <esp_log.h>


/** @brief Ошибка в журнал (@c ESP_LOGE) с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGE(format, ...) ESP_LOGE(MOKA_LOG_TAG, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Предупреждение в журнал (@c ESP_LOGW) с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGW(format, ...) ESP_LOGW(MOKA_LOG_TAG, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Сведения в журнал (@c ESP_LOGI) с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGI(format, ...) ESP_LOGI(MOKA_LOG_TAG, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Отладочное сообщение в журнал (@c ESP_LOGD) с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGD(format, ...) ESP_LOGD(MOKA_LOG_TAG, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Подробное сообщение в журнал (@c ESP_LOGV) с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGV(format, ...) ESP_LOGV(MOKA_LOG_TAG, format __VA_OPT__(, ) __VA_ARGS__)
