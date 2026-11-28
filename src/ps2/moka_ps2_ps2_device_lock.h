// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Захват устройства PS/2 на время блока moka::ps2::ps2_device_lock.
 */


#include "moka_non_copyable.h"
#include "moka_ps2_ps2_device.h"


namespace moka::ps2
{

/**
 * @brief Захватывает устройство PS/2 на время жизни объекта.
 *
 * Конструктор ждёт захвата без ограничения времени, деструктор освобождает
 * устройство — так последовательность команд не перемешается с командами
 * других задач.
 */
class ps2_device_lock : moka::non_copyable
{

public:

    inline explicit ps2_device_lock(moka::ps2::ps2_device *device);
    inline ~ps2_device_lock();

private:

    /** @brief Захваченное устройство. */
    moka::ps2::ps2_device *_device;
};

}


// Реализация

// Открытые

/**
 * @brief Захватывает устройство, ожидая сколько потребуется.
 * @param device Устройство; должно существовать дольше объекта захвата.
 */
moka::ps2::ps2_device_lock::ps2_device_lock(moka::ps2::ps2_device *device)
    : _device{device}
{
    _device->lock(-1);
}

/**
 * @brief Освобождает устройство.
 */
moka::ps2::ps2_device_lock::~ps2_device_lock()
{
    _device->unlock();
}
