#include "aniparse/utility/Result.hpp"

namespace aniparse::detail {

unexpected<RequestError> current_request_failure() {
    try {
        throw;
    } catch (tl::bad_expected_access<RequestError>& failure) {
        return unexpected(std::move(failure).error());
    }
}

} // namespace aniparse::detail
