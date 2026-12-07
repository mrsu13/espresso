#pragma once


/**
 * @file
 * @brief Распределитель памяти PSRAM для контейнеров std: moka::external_allocator.
 */


#ifdef ESP_PLATFORM
#   include <esp_heap_caps.h>
#endif

#include <cstddef>
#include <cstdlib>
#include <vector>


namespace moka
{

/**
 * @brief Распределитель для контейнеров std с данными, которые нужны
 *        редко: берёт память из PSRAM, а без неё — из внутренней ОЗУ.
 *
 * Внутренней ОЗУ у ESP32 мало, и почти всю её занимает буфер кадра: каждый
 * килобайт, отданный PSRAM, — лишние строки изображения в видеорежимах,
 * которым памяти не хватает. В PSRAM уходят данные, к которым обращаются
 * редко и без спешки, — история экрана, история строк: PSRAM медленнее, но
 * для них это незаметно. Куча PSRAM в Moka выдаёт память только по
 * запросу (@c CONFIG_SPIRAM_USE_CAPS_ALLOC, @c MALLOC_CAP_SPIRAM):
 * обычный @c malloc её не трогает, и буфер кадра, буферы DMA и данные
 * обработчиков прерываний остаются во внутренней ОЗУ.
 *
 * Если в PSRAM не осталось места, память берётся из внутренней ОЗУ, как у
 * @c std::allocator. Если нет и её, программа останавливается, как при
 * неудачном @c new: исключений в сборке нет. Без самой PSRAM прошивка не
 * запускается (sdkconfig.defaults). На ПК, в проверках, распределитель
 * берёт память у @c malloc.
 *
 * @code
 * moka::external_vector<moka::vt::cell> cells;
 * @endcode
 *
 * @tparam T Тип элементов.
 */
template<typename T>
class external_allocator
{

public:

    /** @brief Тип элементов. */
    using value_type = T;

    external_allocator() = default;

    /** @brief Копия для элементов другого типа: такие копии делают контейнеры. */
    template<typename U>
    constexpr external_allocator(const moka::external_allocator<U> &) noexcept
    {
    }

    T *allocate(std::size_t count);
    void deallocate(T *pointer, std::size_t count) noexcept;

    /** @brief Распределители равны: память любого освобождает любой. */
    friend bool operator==(const external_allocator &, const external_allocator &) noexcept
    {
        return true;
    }
};

/** @brief Вектор, элементы которого лежат в PSRAM (moka::external_allocator). */
template<typename T>
using external_vector = std::vector<T, moka::external_allocator<T>>;

}


// Реализация

// Открытые

/**
 * @brief Выделяет память под @p count элементов: в PSRAM, а если там нет
 *        места — во внутренней ОЗУ.
 * @param count Число элементов.
 * @return Память; если её нет нигде, программа останавливается.
 */
template<typename T>
T *moka::external_allocator<T>::allocate(std::size_t count)
{
    const std::size_t size = count * sizeof(T);
#ifdef ESP_PLATFORM
    void *const memory = heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                                 MALLOC_CAP_DEFAULT | MALLOC_CAP_INTERNAL);
#else
    void *const memory = std::malloc(size);
#endif
    if (!memory)
        std::abort();
    return static_cast<T *>(memory);
}

/**
 * @brief Освобождает память, выделенную allocate(), — из какой бы кучи она
 *        ни была.
 * @param pointer Память.
 * @param count Число элементов, как при выделении.
 */
template<typename T>
void moka::external_allocator<T>::deallocate(T *pointer, std::size_t count) noexcept
{
    static_cast<void>(count);
#ifdef ESP_PLATFORM
    heap_caps_free(pointer);
#else
    std::free(pointer);
#endif
}
