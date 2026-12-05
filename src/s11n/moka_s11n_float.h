#pragma once

#include "moka_s11n.h"
#include "moka_s11n_error.h"

#include "yyjson.h"

#include <expected>
#include <string_view>


namespace moka
{

template<>
class s11n<float>
{

public:

    s11n() = delete;

    static std::string_view type();
    static yyjson_mut_val *json_type_spec(yyjson_mut_doc *doc);
    static yyjson_mut_val *to_json(yyjson_mut_doc *doc, float value);
    static std::expected<float, moka::s11n_error> from_json(const yyjson_val *json);
};

}
