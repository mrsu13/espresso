/**
 * @file moka_log_ring.h
 * @brief Объявление кольца секторов журнала moka::log::ring.
 */

/**
 * @file moka_log_ring.cpp
 * @brief Кольцо секторов журнала: записи по порядку, сектор за сектором,
 *        и стирание самого старого.
 */

#include "moka_log_ring.h"

#include "moka_log_p.h"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>


/**
 * @class moka::log::ring
 * @brief Кольцо секторов журнала во флеш-памяти.
 *
 * Место журнала (moka::log::storage) — сектора по @c SECTOR_SIZE байтов.
 * Каждый сектор начинается заголовком (moka::log::sector_header), записи
 * (moka::log::record) идут за ним одна за другой. Сектор заполнился —
 * стирается следующий, самый старый, и записи продолжаются в нём; номер в
 * заголовке у каждого нового сектора на 1 больше. Так каждый сектор
 * стирается раз за оборот кольца, и флеш-память изнашивается равномерно.
 *
 * open() читает заголовки: сектор с наибольшим номером — текущий, а конец
 * записей в нём — стёртая флеш-память. Запись, которую оборвало
 * пропадание питания, не сходится по сумме: на ней чтение сектора
 * кончается, а следующая запись начинает новый сектор. Журнал другой
 * сборки прошивки open() стирает: записи хранят адреса описателей вызовов
 * (moka::log::site), а у другой сборки они другие (раздел 7.11 документа
 * об устройстве). Блока сведений, где начало и конец журнала, нет: его
 * пришлось бы стирать при каждой записи.
 *
 * Кольцо не знает о задачах: его вызовы упорядочивает moka::log::journal.
 */


// Открытые

/**
 * @brief Создаёт кольцо; журнал ещё не открыт (open()).
 * @param storage Место журнала; должно жить дольше кольца.
 */
moka::log::ring::ring(moka::log::storage &storage)
    : _storage{storage}
    , _build{0}
    , _is_open{false}
    , _was_cleared{false}
    , _current{0}
    , _number{0}
    , _offset{moka::log::SECTOR_SIZE}
    , _last_seq{0}
    , _last_timestamp{0}
{
}

/**
 * @brief Открывает журнал: находит текущий сектор и конец записей в нём.
 *
 * Номер и время последней записи берутся из всех записей, и из записей
 * журнала другой сборки тоже: их счёт продолжается и после очистки. Если
 * журнала нет — место стёрто или занято чем-то другим — или его писала
 * другая сборка, место стирается и журнал начинается заново.
 *
 * @param build Сборка работающей прошивки (moka::log::sector_header::build).
 * @return @c true, если журнал открыт; @c false — место не читается или не
 *         стирается, или в нём меньше двух секторов.
 */
bool moka::log::ring::open(std::uint32_t build)
{
    _build = build;
    _is_open = false;
    _was_cleared = false;
    const std::size_t count = sector_count();
    if (count < 2)
        return false;

    bool has_log = false;
    bool is_foreign = false;
    std::size_t newest = 0;
    std::uint32_t newest_number = 0;
    for (std::size_t sector = 0; sector < count; ++sector)
    {
        const std::optional<moka::log::sector_header> header = read_header(sector);
        if (!header)
            continue;
        if (header->build != build)
            is_foreign = true;
        if (!has_log || header->number > newest_number)
        {
            newest = sector;
            newest_number = header->number;
            has_log = true;
        }
    }

    _last_seq = 0;
    _last_timestamp = 0;
    if (has_log)
        visit_all(
            [this](const moka::log::record &record)
            {
                _last_seq = record.header.seq;
                _last_timestamp = record.header.timestamp;
                return true;
            });
    if (!has_log || is_foreign)
    {
        if (!clear())
            return false;
        _was_cleared = has_log;
        return true;
    }

    _current = newest;
    _number = newest_number;
    std::size_t end = moka::log::SECTOR_SIZE;
    visit_sector(newest, [](const moka::log::record &) { return true; }, end);
    _offset = end;
    _is_open = true;
    return true;
}

/**
 * @brief Добавляет запись в конец журнала.
 *
 * Не помещается в текущий сектор — стирается следующий, и запись
 * начинает его: из сектора в сектор запись не переходит.
 *
 * @param record Запись в байтах (moka::log::record::encode()).
 * @return @c true, если запись легла; @c false — журнал не открыт, запись
 *         не помещается в сектор или флеш-память не пишется.
 */
bool moka::log::ring::append(std::span<const std::uint8_t> record)
{
    if (!_is_open || record.size() < moka::log::RECORD_HEADER_SIZE
        || record.size() > moka::log::SECTOR_SIZE - moka::log::SECTOR_HEADER_SIZE)
        return false;
    if (_offset + record.size() > moka::log::SECTOR_SIZE
        && !start_sector((_current + 1) % sector_count(), _number + 1))
        return false;
    if (!_storage.write(_current * moka::log::SECTOR_SIZE + _offset, record))
    {
        // Недописанная запись испортила сектор: следующая начнёт новый.
        _offset = moka::log::SECTOR_SIZE;
        return false;
    }
    _offset += record.size();
    note(record);
    return true;
}

/**
 * @brief Стирает журнал: все сектора, — и начинает новый.
 *
 * Номер и время последней записи остаются: их счёт продолжается.
 *
 * @return @c true, если стёрлось; иначе журнал закрыт.
 */
bool moka::log::ring::clear()
{
    _is_open = false;
    const std::size_t count = sector_count();
    for (std::size_t sector = 0; sector < count; ++sector)
        if (!_storage.erase_sector(sector))
            return false;
    std::array<std::uint8_t, moka::log::SECTOR_HEADER_SIZE> header{};
    moka::log::sector_header{.build = _build, .number = 1}.encode(header);
    if (!_storage.write(0, header))
        return false;
    _current = 0;
    _number = 1;
    _offset = moka::log::SECTOR_HEADER_SIZE;
    _is_open = true;
    return true;
}

/**
 * @brief Обходит записи журнала от старых к новым.
 * @param visit Обходчик.
 * @return @c true, если обошёл все; @c false — журнал не открыт или
 *         обходчик остановил обход.
 */
bool moka::log::ring::for_each(const visit_fn &visit) const
{
    return _is_open && visit_all(visit);
}


// Закрытые

/**
 * @brief Возвращает число секторов в месте журнала.
 * @return Сектора.
 */
std::size_t moka::log::ring::sector_count() const
{
    return _storage.size() / moka::log::SECTOR_SIZE;
}

/**
 * @brief Читает заголовок сектора.
 * @param sector Номер сектора в месте журнала.
 * @return Заголовок; пусто — сектор не журнала: стёртый, недописанный или
 *         не читается.
 */
std::optional<moka::log::sector_header> moka::log::ring::read_header(std::size_t sector) const
{
    std::array<std::uint8_t, moka::log::SECTOR_HEADER_SIZE> bytes{};
    if (!_storage.read(sector * moka::log::SECTOR_SIZE, bytes))
        return std::nullopt;
    return moka::log::sector_header::decode(bytes);
}

/**
 * @brief Обходит записи всех секторов журнала — по возрастанию их номеров,
 *        какой бы сборке они ни принадлежали.
 * @param visit Обходчик.
 * @return @c true, если обошёл все; @c false — обходчик остановил обход.
 */
bool moka::log::ring::visit_all(const visit_fn &visit) const
{
    const std::size_t count = sector_count();
    std::vector<std::pair<std::uint32_t, std::size_t>> sectors;
    sectors.reserve(count);
    for (std::size_t sector = 0; sector < count; ++sector)
        if (const std::optional<moka::log::sector_header> header = read_header(sector))
            sectors.emplace_back(header->number, sector);
    std::sort(sectors.begin(), sectors.end());

    for (const std::pair<std::uint32_t, std::size_t> &sector : sectors)
    {
        std::size_t end = moka::log::SECTOR_SIZE;
        if (!visit_sector(sector.second, visit, end))
            return false;
    }
    return true;
}

/**
 * @brief Обходит записи сектора.
 *
 * Обход сектора кончается на стёртой флеш-памяти — там, куда ляжет
 * следующая запись, — или на испорченной записи: тогда сектор считается
 * заполненным.
 *
 * @param sector Номер сектора в месте журнала.
 * @param visit Обходчик.
 * @param end Куда записать конец записей, байты от начала сектора;
 *        @c SECTOR_SIZE — дописывать в сектор нельзя.
 * @return @c true, если обошёл все записи сектора; @c false — обходчик
 *         остановил обход.
 */
bool moka::log::ring::visit_sector(std::size_t sector, const visit_fn &visit,
                                   std::size_t &end) const
{
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> bytes{};
    std::array<moka::log::value, moka::log::MAX_VALUES> values{};
    std::size_t offset = moka::log::SECTOR_HEADER_SIZE;
    while (offset + moka::log::RECORD_HEADER_SIZE <= moka::log::SECTOR_SIZE)
    {
        const std::size_t length =
            std::min(moka::log::MAX_RECORD_SIZE, moka::log::SECTOR_SIZE - offset);
        const std::span<std::uint8_t> chunk = std::span<std::uint8_t>{bytes}.first(length);
        if (!_storage.read(sector * moka::log::SECTOR_SIZE + offset, chunk))
        {
            end = moka::log::SECTOR_SIZE;
            return true;
        }
        const std::expected<moka::log::record, moka::log::record_error> record =
            moka::log::record::decode(chunk, values);
        if (!record)
        {
            end = record.error() == moka::log::record_error::erased ? offset
                                                                    : moka::log::SECTOR_SIZE;
            return true;
        }
        if (!visit(*record))
            return false;
        offset += record->header.size;
    }
    end = moka::log::SECTOR_SIZE;
    return true;
}

/**
 * @brief Начинает сектор: стирает его и пишет заголовок.
 * @param sector Номер сектора в месте журнала.
 * @param number Номер сектора журнала.
 * @return @c true, если сектор начат.
 */
bool moka::log::ring::start_sector(std::size_t sector, std::uint32_t number)
{
    std::array<std::uint8_t, moka::log::SECTOR_HEADER_SIZE> header{};
    moka::log::sector_header{.build = _build, .number = number}.encode(header);
    if (!_storage.erase_sector(sector) || !_storage.write(sector * moka::log::SECTOR_SIZE, header))
        return false;
    _current = sector;
    _number = number;
    _offset = moka::log::SECTOR_HEADER_SIZE;
    return true;
}

/**
 * @brief Запоминает номер и время записи, которая легла последней.
 * @param record Запись в байтах.
 */
void moka::log::ring::note(std::span<const std::uint8_t> record)
{
    _last_seq = moka::log::p::load_le<std::uint32_t>(record.data() + 4);
    _last_timestamp = moka::log::p::load_le<std::uint64_t>(record.data() + 8);
}
