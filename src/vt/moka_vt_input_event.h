#pragma once


/**
 * @file
 * @brief Событие ввода moka::vt::input_event: событие клавиатуры или мыши.
 */


#include "moka_vt_key_event.h"
#include "moka_vt_mouse_event.h"

#include <variant>


namespace moka::vt
{

/**
 * @brief Событие ввода: клавиатуры или мыши.
 *
 * Его отдаёт moka::vt::terminal::read_event(); тому, кому мышь не нужна,
 * — moka::vt::terminal::read_key(), который события мыши пропускает.
 */
using input_event = std::variant<moka::vt::key_event, moka::vt::mouse_event>;

}
