/**
 * @file moka_log_printer_test.cpp
 * @brief Проверки вывода журнала moka::log::printer.
 */

#include "moka_log_tests.h"

#include "moka_log_printer.h"
#include "moka_log_ram_storage.h"
#include "moka_log_record.h"
#include "moka_log_ring.h"
#include "moka_log_timeline.h"
#include "moka_log_value_writer.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>


namespace moka::log::test::p
{

/** @brief Описатель записи о запуске. */
constexpr moka::log::site BOOT{"Boot: Moka %s.", "log", "src/log/moka_log_journal.cpp", 10,
                               moka::log::severity::info};

/** @brief Описатель записи о часах. */
constexpr moka::log::site CLOCK{"Clock set by %s.", "log", "src/log/moka_log_journal.cpp", 20,
                                moka::log::severity::info};

/** @brief Описатель обычной записи с числом. */
constexpr moka::log::site HELLO{"Hello %d", "test", "test.cpp", 12, moka::log::severity::info};

/** @brief Описатель предупреждения без значений. */
constexpr moka::log::site CAREFUL{"Careful", "vt", "vt.cpp", 7, moka::log::severity::warning};

/**
 * @brief Находит описатель по номеру: 1 — запуск, 2 — часы, 3 и 4 —
 *        обычные.
 * @param id Номер.
 * @return Описатель или @c nullptr.
 */
const moka::log::site *resolve(std::uint32_t id)
{
    switch (id)
    {
    case 1:
        return &moka::log::test::p::BOOT;
    case 2:
        return &moka::log::test::p::CLOCK;
    case 3:
        return &moka::log::test::p::HELLO;
    case 4:
        return &moka::log::test::p::CAREFUL;
    default:
        return nullptr;
    }
}

/**
 * @brief Выводит время буквой @c W и микросекундами от 2026-01-01 00:00 UTC.
 * @param unix_us Время Unix, микросекунды.
 * @param text Куда дописать.
 */
void format_time(std::int64_t unix_us, std::string &text)
{
    text += 'W';
    text += std::to_string(unix_us - moka::log::EPOCH_UNIX_SECONDS * 1000000);
}

/**
 * @brief Добавляет в журнал запись.
 * @param ring Журнал.
 * @param seq Номер записи.
 * @param timestamp Время.
 * @param site Номер описателя.
 * @param is_dated Время — настоящее.
 * @param writer Значения.
 * @return @c true, если запись легла.
 */
bool append(moka::log::ring &ring, std::uint32_t seq, std::uint64_t timestamp, std::uint32_t site,
            bool is_dated, const moka::log::value_writer &writer)
{
    moka::log::record record;
    record.header.seq = seq;
    record.header.timestamp = timestamp;
    record.header.site = site;
    record.header.is_dated = is_dated;
    const moka::log::site *const descriptor = moka::log::test::p::resolve(site);
    record.header.severity = descriptor ? descriptor->severity : moka::log::severity::info;
    record.values = writer.values();
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> bytes{};
    const std::size_t size = record.encode(bytes);
    return size > 0 && ring.append(std::span<const std::uint8_t>{bytes}.first(size));
}

/**
 * @brief Выводит журнал в строки.
 * @param ring Журнал.
 * @param with_location Дописывать файл и строку вызова.
 * @return Строки.
 */
std::vector<std::string> lines(const moka::log::ring &ring, bool with_location)
{
    std::vector<std::string> result;
    const moka::log::printer printer{ring, &moka::log::test::p::resolve, moka::log::test::p::BOOT,
                                     moka::log::test::p::CLOCK, &moka::log::test::p::format_time};
    printer.print(
        [&result](std::string_view line)
        {
            result.emplace_back(line);
            return true;
        },
        with_location);
    return result;
}

}


/**
 * @brief Проверяет вывод журнала.
 * @param context Счёт проверок.
 */
void moka::log::test::printer_tests(moka::test::context &context)
{
    moka::log::test::ram_storage storage{4};
    moka::log::ring ring{storage};
    MOKA_CHECK(context, ring.open(1));

    const auto add = [&ring](std::uint32_t seq, std::uint64_t timestamp, std::uint32_t site,
                             bool is_dated, const moka::log::value_writer &writer)
    { return moka::log::test::p::append(ring, seq, timestamp, site, is_dated, writer); };
    moka::log::value_writer version;
    version.add("0.1.0");
    moka::log::value_writer none;

    // Запуск 1: время не известно, потом часы поставили.
    moka::log::value_writer hello_42;
    hello_42.add(42);
    moka::log::value_writer clock_1;
    clock_1.add("sntp");
    clock_1.add(std::uint64_t{1000000000});
    moka::log::value_writer hello_43;
    hello_43.add(43);
    MOKA_CHECK(context, add(1, 100, 1, false, version));
    MOKA_CHECK(context, add(2, 200, 3, false, hello_42));
    MOKA_CHECK(context, add(3, 300, 2, false, clock_1));
    MOKA_CHECK(context, add(4, 1000000100, 3, true, hello_43));
    // Запуск 2: часы так и не поставили.
    MOKA_CHECK(context, add(5, 1000000200, 1, false, version));
    MOKA_CHECK(context, add(6, 1061234200, 4, false, none));
    // Запуск 3: часы пережили перезапуск и ушли назад.
    moka::log::value_writer clock_back;
    clock_back.add("sntp");
    clock_back.add(std::uint64_t{1999000000});
    moka::log::value_writer hello_44;
    hello_44.add(44);
    MOKA_CHECK(context, add(7, 2000000000, 1, true, version));
    MOKA_CHECK(context, add(8, 2000000500, 2, true, clock_back));
    MOKA_CHECK(context, add(9, 2000001000, 3, true, hello_44));
    MOKA_CHECK(context, add(10, 2000002000, 99, true, none));

    context.set_case("printer lines");
    const std::vector<std::string> lines = moka::log::test::p::lines(ring, false);
    const std::vector<std::string> expected{
        "W999999800 I log: Boot: Moka 0.1.0.",
        "W999999900 I test: Hello 42",
        "W1000000000 I log: Clock set by sntp.",
        "W1000000100 I test: Hello 43",
        "+00:00:00.000 I log: Boot: Moka 0.1.0.",
        "+00:01:01.234 W vt: Careful",
        "W2000000000 I log: Boot: Moka 0.1.0.",
        "W1999000000 I log: Clock set by sntp.",
        "W1999000500 I test: Hello 44",
        "W1999001500 I ?: (unknown message)",
    };
    MOKA_CHECK_EQUAL(context, static_cast<long long>(lines.size()),
                     static_cast<long long>(expected.size()));
    for (std::size_t i = 0; i < std::min(lines.size(), expected.size()); ++i)
        MOKA_CHECK_EQUAL(context, lines[i], expected[i]);

    context.set_case("printer location");
    const std::vector<std::string> located = moka::log::test::p::lines(ring, true);
    MOKA_CHECK(context, located.size() > 1
                            && located[1] == "W999999900 I test: Hello 42 (test.cpp:12)");

    context.set_case("printer stops");
    int count = 0;
    const moka::log::printer printer{ring, &moka::log::test::p::resolve, moka::log::test::p::BOOT,
                                     moka::log::test::p::CLOCK, &moka::log::test::p::format_time};
    MOKA_CHECK(context, !printer.print(
                            [&count](std::string_view)
                            {
                                ++count;
                                return count < 2;
                            },
                            false));
    MOKA_CHECK_EQUAL(context, count, 2);

    // Записи о запуске уже нет: недатированные записи до записи о часах
    // сдвигает она, а без неё время — от первой записи.
    context.set_case("printer without boot record");
    moka::log::test::ram_storage other_storage{2};
    moka::log::ring other{other_storage};
    MOKA_CHECK(context, other.open(1));
    moka::log::value_writer hello_1;
    hello_1.add(1);
    moka::log::value_writer clock_word;
    clock_word.add("word");
    clock_word.add(std::uint64_t{1000});
    MOKA_CHECK(context, moka::log::test::p::append(other, 1, 50, 3, false, hello_1));
    MOKA_CHECK(context, moka::log::test::p::append(other, 2, 60, 2, false, clock_word));
    MOKA_CHECK(context, (moka::log::test::p::lines(other, false)
                         == std::vector<std::string>{"W990 I test: Hello 1",
                                                     "W1000 I log: Clock set by word."}));

    moka::log::test::ram_storage bare_storage{2};
    moka::log::ring bare{bare_storage};
    MOKA_CHECK(context, bare.open(1));
    moka::log::value_writer hello_7;
    hello_7.add(7);
    MOKA_CHECK(context, moka::log::test::p::append(bare, 1, 5000, 3, false, hello_7));
    MOKA_CHECK(context, (moka::log::test::p::lines(bare, false)
                         == std::vector<std::string>{"+00:00:00.000 I test: Hello 7"}));
}
