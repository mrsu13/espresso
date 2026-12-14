#pragma once

#include "moka_log_record.h"
#include "moka_log_sector_header.h"
#include "moka_log_storage.h"
#include "moka_non_copyable.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>


namespace moka::log
{

class ring : moka::non_copyable
{

public:

    /**
     * @brief Обходчик записей: получает запись — её значения живут, пока он
     *        работает, — и возвращает @c false, чтобы обход остановить.
     */
    using visit_fn = std::function<bool(const moka::log::record &record)>;

    explicit ring(moka::log::storage &storage);

    [[nodiscard]] bool open(std::uint32_t build);
    [[nodiscard]] bool append(std::span<const std::uint8_t> record);
    [[nodiscard]] bool clear();
    bool for_each(const visit_fn &visit) const;

    inline bool is_open() const;
    inline bool was_cleared() const;
    inline std::uint32_t last_seq() const;
    inline std::uint64_t last_timestamp() const;

private:

    std::size_t sector_count() const;
    std::optional<moka::log::sector_header> read_header(std::size_t sector) const;
    bool visit_all(const visit_fn &visit) const;
    bool visit_sector(std::size_t sector, const visit_fn &visit, std::size_t &end) const;
    bool start_sector(std::size_t sector, std::uint32_t number);
    void note(std::span<const std::uint8_t> record);

    /** @brief Место журнала. */
    moka::log::storage &_storage;

    /** @brief Сборка прошивки, которой принадлежит журнал. */
    std::uint32_t _build;

    /** @brief open() нашла журнал или начала новый: в него можно писать. */
    bool _is_open;

    /** @brief open() стёрла журнал другой сборки. */
    bool _was_cleared;

    /** @brief Текущий сектор — в него пишутся записи. */
    std::size_t _current;

    /** @brief Номер текущего сектора. */
    std::uint32_t _number;

    /** @brief Куда в текущем секторе ляжет следующая запись, байты от его начала. */
    std::size_t _offset;

    /** @brief Номер последней записи журнала; 0 — записей не было. */
    std::uint32_t _last_seq;

    /** @brief Время последней записи журнала; 0 — записей не было. */
    std::uint64_t _last_timestamp;
};

}


// Реализация

// Открытые

/**
 * @brief Говорит, открыт ли журнал.
 * @return @c true, если в журнал можно писать.
 */
bool moka::log::ring::is_open() const
{
    return _is_open;
}

/**
 * @brief Говорит, стёрла ли open() журнал другой сборки прошивки.
 * @return @c true, если стёрла.
 */
bool moka::log::ring::was_cleared() const
{
    return _was_cleared;
}

/**
 * @brief Возвращает номер последней записи.
 *
 * Номер переживает очистку журнала: следующая запись продолжает счёт.
 *
 * @return Номер; 0 — записей не было.
 */
std::uint32_t moka::log::ring::last_seq() const
{
    return _last_seq;
}

/**
 * @brief Возвращает время последней записи.
 *
 * Время переживает очистку журнала: время журнала продолжает его
 * (moka::log::timeline).
 *
 * @return Микросекунды от 2026-01-01 00:00 UTC; 0 — записей не было.
 */
std::uint64_t moka::log::ring::last_timestamp() const
{
    return _last_timestamp;
}
