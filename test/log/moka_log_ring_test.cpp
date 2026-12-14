/**
 * @file moka_log_ring_test.cpp
 * @brief Проверки кольца секторов журнала moka::log::ring.
 */

#include "moka_log_tests.h"

#include "moka_log_ram_storage.h"
#include "moka_log_record.h"
#include "moka_log_ring.h"
#include "moka_log_value_writer.h"

#include <array>
#include <cstdint>
#include <vector>


namespace moka::log::test::p
{

/** @brief Сборка, которой принадлежит журнал проверок. */
constexpr std::uint32_t BUILD = 0x7C41E0B2U;

/** @brief Другая сборка. */
constexpr std::uint32_t OTHER_BUILD = 0x5D2F8A19U;

/** @brief Секторов в месте журнала, как на плате: 48 КБ. */
constexpr std::size_t SECTORS = 12;

/**
 * @brief Добавляет в журнал запись с номером, временем и одним числом.
 * @param ring Журнал.
 * @param seq Номер записи.
 * @param number Число — значение записи.
 * @return @c true, если запись легла.
 */
bool append(moka::log::ring &ring, std::uint32_t seq, int number)
{
    moka::log::value_writer writer;
    writer.add(number);
    moka::log::record record;
    record.header.seq = seq;
    record.header.timestamp = 1000ULL * seq;
    record.header.site = 1;
    record.values = writer.values();
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> bytes{};
    const std::size_t size = record.encode(bytes);
    return size > 0 && ring.append(std::span<const std::uint8_t>{bytes}.first(size));
}

/**
 * @brief Возвращает номера записей журнала по порядку.
 * @param ring Журнал.
 * @return Номера.
 */
std::vector<std::uint32_t> seqs(const moka::log::ring &ring)
{
    std::vector<std::uint32_t> result;
    ring.for_each(
        [&result](const moka::log::record &record)
        {
            result.push_back(record.header.seq);
            return true;
        });
    return result;
}

}


/**
 * @brief Проверяет кольцо секторов.
 * @param context Счёт проверок.
 */
void moka::log::test::ring_tests(moka::test::context &context)
{
    // Записи по 29 байтов: 140 в секторе.
    context.set_case("ring new log");
    moka::log::test::ram_storage storage{moka::log::test::p::SECTORS};
    {
        moka::log::ring ring{storage};
        MOKA_CHECK(context, ring.open(moka::log::test::p::BUILD));
        MOKA_CHECK(context, ring.is_open() && !ring.was_cleared());
        MOKA_CHECK_EQUAL(context, static_cast<long long>(ring.last_seq()), 0);
        MOKA_CHECK(context, moka::log::test::p::seqs(ring).empty());
        for (std::uint32_t seq = 1; seq <= 3; ++seq)
            MOKA_CHECK(context, moka::log::test::p::append(ring, seq, static_cast<int>(seq)));
        const std::vector<std::uint32_t> seqs = moka::log::test::p::seqs(ring);
        MOKA_CHECK(context, (seqs == std::vector<std::uint32_t>{1, 2, 3}));
    }

    context.set_case("ring reopen");
    {
        moka::log::ring ring{storage};
        MOKA_CHECK(context, ring.open(moka::log::test::p::BUILD));
        MOKA_CHECK(context, !ring.was_cleared());
        MOKA_CHECK_EQUAL(context, static_cast<long long>(ring.last_seq()), 3);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(ring.last_timestamp()), 3000);
        MOKA_CHECK(context, moka::log::test::p::append(ring, 4, 4));
        MOKA_CHECK(context, (moka::log::test::p::seqs(ring)
                             == std::vector<std::uint32_t>{1, 2, 3, 4}));
    }

    // Записей на 14 секторов: старые 2 сектора стёрты.
    context.set_case("ring wraps");
    {
        moka::log::ring ring{storage};
        MOKA_CHECK(context, ring.open(moka::log::test::p::BUILD));
        const int erases = storage.erases();
        std::uint32_t seq = 5;
        for (; seq <= 140 * 14; ++seq)
            if (!moka::log::test::p::append(ring, seq, static_cast<int>(seq)))
                break;
        MOKA_CHECK_EQUAL(context, static_cast<long long>(seq), 140 * 14 + 1);
        MOKA_CHECK_EQUAL(context, storage.erases() - erases, 13);
        const std::vector<std::uint32_t> seqs = moka::log::test::p::seqs(ring);
        MOKA_CHECK(context, !seqs.empty() && seqs.back() == 140 * 14);
        MOKA_CHECK(context, !seqs.empty() && seqs.front() > 140);
        bool is_sorted = true;
        for (std::size_t i = 1; i < seqs.size(); ++i)
            is_sorted = is_sorted && seqs[i] == seqs[i - 1] + 1;
        MOKA_CHECK(context, is_sorted);
        MOKA_CHECK(context, seqs.size() > 140 * 10);

        moka::log::ring reopened{storage};
        MOKA_CHECK(context, reopened.open(moka::log::test::p::BUILD));
        MOKA_CHECK_EQUAL(context, static_cast<long long>(reopened.last_seq()), 140 * 14);
        MOKA_CHECK(context, moka::log::test::p::seqs(reopened) == seqs);
    }

    // Запись оборвана: открытие пропускает её, следующая начинает новый
    // сектор.
    context.set_case("ring torn record");
    {
        moka::log::test::ram_storage torn{moka::log::test::p::SECTORS};
        moka::log::ring ring{torn};
        MOKA_CHECK(context, ring.open(moka::log::test::p::BUILD));
        MOKA_CHECK(context, moka::log::test::p::append(ring, 1, 1));
        MOKA_CHECK(context, moka::log::test::p::append(ring, 2, 2));
        // Вторая запись — байты 49–77 сектора 0, её число 2 — в байте 70.
        torn.bytes()[70] &= 0xFD;

        moka::log::ring reopened{torn};
        MOKA_CHECK(context, reopened.open(moka::log::test::p::BUILD));
        MOKA_CHECK(context, (moka::log::test::p::seqs(reopened)
                             == std::vector<std::uint32_t>{1}));
        MOKA_CHECK(context, moka::log::test::p::append(reopened, 3, 3));
        MOKA_CHECK(context, (moka::log::test::p::seqs(reopened)
                             == std::vector<std::uint32_t>{1, 3}));
        MOKA_CHECK(context, torn.bytes()[moka::log::SECTOR_SIZE] == 'M');
    }

    context.set_case("ring other build");
    {
        moka::log::ring ring{storage};
        MOKA_CHECK(context, ring.open(moka::log::test::p::OTHER_BUILD));
        MOKA_CHECK(context, ring.was_cleared());
        MOKA_CHECK_EQUAL(context, static_cast<long long>(ring.last_seq()), 140 * 14);
        MOKA_CHECK(context, moka::log::test::p::seqs(ring).empty());
        MOKA_CHECK(context, moka::log::test::p::append(ring, 140 * 14 + 1, 0));

        moka::log::ring reopened{storage};
        MOKA_CHECK(context, reopened.open(moka::log::test::p::OTHER_BUILD));
        MOKA_CHECK(context, !reopened.was_cleared());
        MOKA_CHECK(context, (moka::log::test::p::seqs(reopened)
                             == std::vector<std::uint32_t>{140 * 14 + 1}));
    }

    context.set_case("ring clear");
    {
        moka::log::ring ring{storage};
        MOKA_CHECK(context, ring.open(moka::log::test::p::OTHER_BUILD));
        MOKA_CHECK(context, ring.clear());
        MOKA_CHECK(context, moka::log::test::p::seqs(ring).empty());
        MOKA_CHECK_EQUAL(context, static_cast<long long>(ring.last_seq()), 140 * 14 + 1);
        MOKA_CHECK(context, moka::log::test::p::append(ring, 140 * 14 + 2, 0));
        MOKA_CHECK(context, (moka::log::test::p::seqs(ring)
                             == std::vector<std::uint32_t>{140 * 14 + 2}));
    }

    // Мусор в месте журнала стирается; в одном секторе кольца нет.
    context.set_case("ring garbage and small storage");
    {
        moka::log::test::ram_storage garbage{moka::log::test::p::SECTORS};
        for (std::uint8_t &byte : garbage.bytes())
            byte = 0x5A;
        moka::log::ring ring{garbage};
        MOKA_CHECK(context, ring.open(moka::log::test::p::BUILD));
        MOKA_CHECK(context, !ring.was_cleared());
        MOKA_CHECK_EQUAL(context, garbage.erases(), static_cast<int>(moka::log::test::p::SECTORS));
        MOKA_CHECK(context, moka::log::test::p::seqs(ring).empty());

        moka::log::test::ram_storage one{1};
        moka::log::ring small{one};
        MOKA_CHECK(context, !small.open(moka::log::test::p::BUILD));
        MOKA_CHECK(context, !moka::log::test::p::append(small, 1, 1));
    }
}
