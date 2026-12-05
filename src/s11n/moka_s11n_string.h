#pragma once

#include "moka_s11n.h"
#include "moka_s11n_error.h"

#include "yyjson.h"

#include <expected>
#include <string>
#include <string_view>


namespace moka
{

template<>
class s11n<std::string>
{

public:

    s11n() = delete;

    static std::string_view type();
    static yyjson_mut_val *json_type_spec(yyjson_mut_doc *doc);
    static yyjson_mut_val *to_json(yyjson_mut_doc *doc, const std::string &value);
    static std::expected<std::string, moka::s11n_error> from_json(const yyjson_val *json);
};

}
