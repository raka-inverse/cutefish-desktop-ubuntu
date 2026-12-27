#include "shortcutbindrequest.h"

#include <type_traits>
#include <utility>

using Request = ShortcutBindRequest;

static_assert(!std::is_copy_constructible_v<Request>);
static_assert(!std::is_copy_assignable_v<Request>);

static_assert(std::is_base_of_v<
    std::enable_shared_from_this<Request>, Request>);

static_assert(std::is_constructible_v<
    Request,
    Request::Connection *,
    Request::MethodCall,
    Request::Session *,
    std::string,
    std::string,
    Request::Approved,
    Request::Finished>);

static_assert(std::is_same_v<
    decltype(std::declval<Request &>().cancel()),
    void>);

static_assert(std::is_same_v<
    decltype(std::declval<Request &>().finish(uint32_t{})),
    void>);

static_assert(std::is_same_v<
    decltype(std::declval<const Request &>().done()),
    bool>);

static_assert(std::is_same_v<
    decltype(std::declval<const Request &>().generation()),
    uint64_t>);

static_assert(std::is_same_v<
    decltype(std::declval<const Request &>().session()),
    GlobalShortcutsSession *>);

static_assert(std::is_same_v<
    decltype(std::declval<Request &>().start(
        Request::Entries{},
        std::string{},
        std::string{})),
    bool>);

int main()
{
    return 0;
}
