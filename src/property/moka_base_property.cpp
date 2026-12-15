/**
 * @file moka_base_property.h
 * @brief Объявление общей части свойств moka::base_property.
 */

/**
 * @file moka_base_property.cpp
 * @brief Свойства — настройки программы, которые помнятся после перезапуска.
 */

#include "moka_base_property.h"

#include "moka_log.h"

#include <nvs.h>

#include <cassert>
#include <cstring>


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "property";

}


namespace moka::p
{

/** @brief Пространство имён NVS, в котором хранятся свойства. */
constexpr const char *PROPERTY_NAMESPACE = "properties";

}


// Ключ свойства (moka::property_key()) — ключ NVS: не длиннее, чем она
// допускает.
static_assert(moka::PROPERTY_KEY_SIZE == NVS_KEY_NAME_MAX_SIZE);


/**
 * @class moka::base_property
 * @brief Свойство — настройка программы, которая помнится после
 *        перезапуска: общая часть свойств любого типа.
 *
 * Свойство объявляется один раз, статическим объектом moka::property: с
 * именем, справкой на двух языках (moka::property_info), значением по
 * умолчанию и проверкой значения. Конструктор добавляет его в список всех
 * свойств, упорядоченный по имени. Список держится в самих свойствах — по
 * указателю на следующее, — без памяти из кучи; по нему оболочка делает
 * каждое свойство словом Форта, которое кладёт описатель свойства, и
 * выводит все свойства (@c .pr).
 *
 * Значения хранятся в NVS через moka::config: каждое — под своим ключом
 * (key()), текстом JSON (moka::s11n). Ключ — имя свойства, а длинное имя,
 * которое в ключ NVS не помещается, заменяют его начало и хеш
 * (moka::property_key()). При запуске значения читает load_all(), до тех
 * пор у свойств значения по умолчанию. Новое значение сохраняется сразу, а
 * действует — сразу, если у свойства есть обработчик изменения
 * (moka::property::set_change_handler()), или после перезапуска
 * (requires_restart()).
 *
 * Справка свойства лежит во флеш-памяти, а в ОЗУ — только указатели на
 * имя и справку, значение, значение по умолчанию и обработчик. Свойства меняет только
 * задача оболочки, а при запуске — главная задача, пока оболочка не
 * запущена; читать значения можно из любой задачи.
 */

/**
 * @typedef moka::property_variant
 * @brief Значение свойства любого типа: логическое значение, целое,
 *        вещественное число или строка.
 *
 * Так значение передают коду, который не знает типа свойства, — словам
 * оболочки. Флагом Форта логическое значение делают они: ff_push_bool()
 * кладёт @c true или @c false, ff_pop_bool() берёт любое число.
 */

/**
 * @fn std::string_view moka::base_property::type() const
 * @brief Возвращает имя типа значения: @c int32, @c float, @c bool,
 *        @c string.
 * @return Имя из moka::s11n.
 */

/**
 * @fn moka::property_variant moka::base_property::variant() const
 * @brief Возвращает значение свойства.
 * @return Логическое значение, целое, вещественное число или строка — по
 *         типу свойства.
 */

/**
 * @fn moka::property_variant moka::base_property::default_variant() const
 * @brief Возвращает значение свойства по умолчанию.
 * @return Логическое значение, целое, вещественное число или строка — по
 *         типу свойства.
 */

/**
 * @fn esp_err_t moka::base_property::set_variant(const moka::property_variant &value)
 * @brief Задаёт значение свойства, как moka::property::set_value().
 * @param value Значение того же вида, что variant().
 * @return @c ESP_OK; @c ESP_ERR_INVALID_ARG, если значение другого вида, не
 *         помещается в тип свойства или недопустимо, — тогда свойство не
 *         меняется; иначе ошибка сохранения в NVS.
 */

/**
 * @fn esp_err_t moka::base_property::reset()
 * @brief Возвращает свойству значение по умолчанию, как moka::property::reset().
 * @return @c ESP_OK или ошибка NVS.
 */

/**
 * @fn esp_err_t moka::base_property::load(moka::config &config)
 * @brief Читает значение свойства из хранилища.
 * @param config Хранилище свойств.
 * @return @c ESP_OK; @c ESP_ERR_NVS_NOT_FOUND, если значения там нет;
 *         @c ESP_ERR_INVALID_ARG, если сохранённое значение недопустимо;
 *         иначе ошибка чтения. Кроме как при @c ESP_OK, свойство получает
 *         значение по умолчанию.
 */

// Свойства создаются до app_main(), при запуске статических объектов, и в
// неизвестном порядке; начало списка инициализируется раньше всех них —
// постоянной.
constinit moka::base_property *moka::base_property::_first = nullptr;


// Открытые

/**
 * @brief Убирает свойство из списка всех свойств.
 */
moka::base_property::~base_property()
{
    moka::base_property **link = &_first;
    while (*link && *link != this)
        link = &(*link)->_next;
    if (*link)
        *link = _next;
}

/**
 * @brief Возвращает первое по имени свойство.
 * @return Свойство; @c nullptr, если свойств нет.
 */
moka::base_property *moka::base_property::first()
{
    return _first;
}

/**
 * @brief Находит свойство по имени.
 * @param name Имя свойства.
 * @return Свойство; @c nullptr, если такого нет.
 */
moka::base_property *moka::base_property::find(std::string_view name)
{
    for (moka::base_property *property = _first; property; property = property->_next)
    {
        if (name == property->name())
            return property;
    }
    return nullptr;
}

/**
 * @brief Открывает хранилище свойств и читает из него значения всех свойств.
 *
 * Вызывается один раз при запуске, до того как свойствами начнут
 * пользоваться. Свойство, чьего значения в хранилище нет, оставляет
 * значение по умолчанию; так же — свойство с недопустимым или нечитаемым
 * значением, и об этом пишется в журнал. Обработчики изменения не
 * вызываются: программа сама берёт значения, когда запускается.
 *
 * @return @c ESP_OK; если хранилище не открылось — его ошибка, и тогда у
 *         всех свойств значения по умолчанию, а новые значения не
 *         сохраняются.
 */
esp_err_t moka::base_property::load_all()
{
    moka::config &config = storage();
    const esp_err_t err = config.open(moka::p::PROPERTY_NAMESPACE);
    if (err != ESP_OK)
        return err;

    for (moka::base_property *property = _first; property; property = property->_next)
    {
        const esp_err_t load_err = property->load(config);
        if (load_err == ESP_ERR_INVALID_ARG)
            MOKA_LOGW("Saved value of property '%s' is not allowed; the default is used.",
                      property->name());
        else if (load_err != ESP_OK && load_err != ESP_ERR_NVS_NOT_FOUND)
            MOKA_LOGW("Property '%s' not loaded: %s; the default is used.", property->name(),
                      esp_err_to_name(load_err));
    }

    MOKA_LOGD("Properties loaded.");

    return ESP_OK;
}

/**
 * @brief Открывает хранилище свойств, стирает в нём все значения и даёт
 *        всем свойствам значения по умолчанию.
 *
 * Вызывается при запуске вместо load_all(), когда K1 держат, пока плата
 * запускается (раздел 12 документа об устройстве): так можно выйти из
 * настроек, с которыми не видно экрана. Стираются только значения
 * свойств — пространство имён NVS @c properties. Обработчики изменения не
 * вызываются: программа сама берёт значения, когда запускается.
 *
 * @return @c ESP_OK или ошибка хранилища; значения по умолчанию свойства
 *         получают и при ошибке, но тогда сохранённые значения могли
 *         остаться и появятся после перезапуска.
 */
esp_err_t moka::base_property::reset_all()
{
    moka::config &config = storage();
    esp_err_t err = config.open(moka::p::PROPERTY_NAMESPACE);
    if (err == ESP_OK)
        err = config.reset();

    // Значений в хранилище больше нет, и чтение даёт каждому свойству
    // значение по умолчанию, даже если оно уже читало своё.
    for (moka::base_property *property = _first; property; property = property->_next)
        static_cast<void>(property->load(config));

    MOKA_LOGD("Properties reset to defaults.");

    return err;
}


// Защищённые

/**
 * @brief Добавляет свойство в список всех свойств, на место по имени.
 *
 * У двух свойств имена разные, и ключи NVS (key()) — тоже: ключ длинного
 * имени — его начало и хеш, и у двух имён он мог бы совпасть. И то и
 * другое проверяет @c assert.
 *
 * @param info Имя, справка и когда действует новое значение; имя и
 *        справка — литералы, они живут всё время работы программы.
 */
moka::base_property::base_property(const moka::property_info &info)
    : _info{info}
    , _next{nullptr}
{
    assert(!find(info.name));
#ifndef NDEBUG
    for (const moka::base_property *property = _first; property; property = property->_next)
        assert(std::strcmp(property->key().data(), key().data()) != 0);
#endif

    moka::base_property **link = &_first;
    while (*link && std::strcmp((*link)->name(), info.name) < 0)
        link = &(*link)->_next;
    _next = *link;
    *link = this;
}

/**
 * @brief Возвращает хранилище свойств.
 *
 * Хранилище создаётся при первом обращении, а открывает его load_all():
 * пока оно закрыто, новые значения свойств не сохраняются.
 *
 * @return Хранилище — пространство имён NVS @c properties.
 */
moka::config &moka::base_property::storage()
{
    static moka::config config;
    return config;
}
