#include "aniparse/runtime/DecodeResponse.hpp"

namespace aniparse::detail {

unexpected<RequestError> make_decode_response_error(const boost::json::value& document,
                                                    std::string_view description,
                                                    std::string message) {
    return make_request_error(RequestErrorCode::UnexpectedResponse,
                              std::string(description) + ": " + message,
                              std::nullopt, boost::json::serialize(document));
}

} // namespace aniparse::detail
