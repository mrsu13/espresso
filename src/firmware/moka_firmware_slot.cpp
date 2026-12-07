/**
 * @file moka_firmware_slot.h
 * @brief Объявление слота прошивки moka::firmware::slot.
 */

/**
 * @file moka_firmware_slot.cpp
 * @brief Слоты прошивки: что в них лежит, и подтверждение новой прошивки.
 */

#include "moka_firmware_slot.h"

#include "moka_log.h"

#include <esp_err.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>


/**
 * @class moka::firmware::slot
 * @brief Слот прошивки — раздел флеш-памяти для неё — и что в нём лежит
 *        (раздел 7.9 документа об устройстве).
 *
 * Слотов два, @c ota_0 и @c ota_1 (partitions.csv): из одного работает
 * прошивка, в другой пишет обновление moka::firmware::update, и в нём же
 * остаётся прежняя прошивка, к которой плата может вернуться. Список
 * слотов с их состоянием (moka::firmware::slot_state) даёт all() — для
 * слова @c .firmware.
 *
 * Новая прошивка работает «на пробу», пока сама себя не подтвердит:
 * confirm_running() вызывает оболочка, когда запустилась.
 */


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGV (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "firmware";

}


// Открытые

/**
 * @brief Возвращает слоты прошивки по порядку таблицы разделов, каждый — с
 *        тем, что в нём лежит.
 *
 * Образ в слоте, из которого прошивка не работает, проверяется целиком —
 * заголовки, контрольные суммы и подпись, — как перед обновлением: на
 * образ в 1 МБ уходят доли секунды.
 *
 * @return Слоты; пусто, если в таблице разделов слотов нет.
 */
std::vector<moka::firmware::slot> moka::firmware::slot::all()
{
    const esp_partition_t *const running = esp_ota_get_running_partition();
    const esp_partition_t *const boot = esp_ota_get_boot_partition();
    std::vector<moka::firmware::slot> slots;
    // Перебор кончается, когда разделов больше нет: тогда
    // esp_partition_next() освобождает итератор сама.
    for (esp_partition_iterator_t iterator =
             esp_partition_find(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, nullptr);
         iterator; iterator = esp_partition_next(iterator))
        slots.push_back(examine(esp_partition_get(iterator), running, boot));
    return slots;
}

/**
 * @brief Подтверждает прошивку, которая работает «на пробу».
 *
 * После обновления загрузчик запускает новую прошивку один раз «на пробу».
 * Если она себя не подтвердит, следующий запуск — после сбоя, сторожевого
 * таймера или кнопки K2 — вернёт прежнюю прошивку, а эту загрузчик больше
 * не запустит. Оболочка подтверждает прошивку, когда запустилась: значит,
 * прошивка работает. Прошивку, записанную по USB, загрузчик запускает без
 * пробы, и подтверждать её не нужно.
 *
 * @return @c true, если прошивка работала «на пробу» и теперь подтверждена.
 */
bool moka::firmware::slot::confirm_running()
{
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK
        || state != ESP_OTA_IMG_PENDING_VERIFY)
        return false;

    const esp_err_t error = esp_ota_mark_app_valid_cancel_rollback();
    if (error != ESP_OK)
    {
        // Неподтверждённую прошивку следующий запуск заменит прежней.
        MOKA_LOGE("Firmware not confirmed: %s.", esp_err_to_name(error));
        return false;
    }
    return true;
}


// Закрытые

/**
 * @brief Создаёт описание слота.
 * @param partition Раздел флеш-памяти слота.
 * @param state Что в слоте.
 * @param app Описание прошивки в слоте.
 */
moka::firmware::slot::slot(const esp_partition_t *partition, moka::firmware::slot_state state,
                           const esp_app_desc_t &app)
    : _partition{partition}
    , _state{state}
    , _app{app}
{
}

/**
 * @brief Узнаёт, что лежит в слоте.
 *
 * Слот, из которого работает прошивка, — @c running. В другом слоте
 * сначала ищется описание приложения: без него слот пуст. Прошивка,
 * которую загрузчик запускал «на пробу» и от которой вернулся, —
 * @c failed. Остальное проверяется целиком, как перед обновлением: образ,
 * который проверку не проходит, — @c invalid. Целый образ загрузчик
 * запустит следующим (@c next), если его только что записали, а иначе это
 * прежняя прошивка (@c previous).
 *
 * @param partition Раздел флеш-памяти слота.
 * @param running Раздел, из которого работает прошивка.
 * @param boot Раздел, который загрузчик запустит при следующем запуске.
 * @return Описание слота.
 */
moka::firmware::slot moka::firmware::slot::examine(const esp_partition_t *partition,
                                                   const esp_partition_t *running,
                                                   const esp_partition_t *boot)
{
    if (partition == running)
        return slot{partition, moka::firmware::slot_state::running, *esp_app_get_description()};

    esp_app_desc_t app{};
    if (esp_ota_get_partition_description(partition, &app) != ESP_OK)
        return slot{partition, moka::firmware::slot_state::empty, esp_app_desc_t{}};

    esp_ota_img_states_t ota_state = ESP_OTA_IMG_UNDEFINED;
    if (esp_ota_get_state_partition(partition, &ota_state) == ESP_OK
        && (ota_state == ESP_OTA_IMG_INVALID || ota_state == ESP_OTA_IMG_ABORTED))
        return slot{partition, moka::firmware::slot_state::failed, app};

    // Проверка молчит об ошибках в образе, кроме ошибки подписи: о ней
    // ESP-IDF пишет в журнал всегда.
    const esp_partition_pos_t position{partition->address, partition->size};
    esp_image_metadata_t metadata{};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &position, &metadata) != ESP_OK)
        return slot{partition, moka::firmware::slot_state::invalid, app};

    return slot{partition,
                partition == boot ? moka::firmware::slot_state::next
                                  : moka::firmware::slot_state::previous,
                app};
}
