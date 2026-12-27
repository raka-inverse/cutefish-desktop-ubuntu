#include "globalshortcutssession.h"

#include <type_traits>
#include <utility>

using Session = GlobalShortcutsSession;

static_assert(!std::is_copy_constructible_v<Session>);
static_assert(!std::is_copy_assignable_v<Session>);

static_assert(std::is_constructible_v<
    Session,
    Session::Connection *,
    std::string,
    std::string,
    std::string,
    Session::Cleanup>);

static_assert(std::is_same_v<
    decltype(std::declval<Session &>().close()),
    bool>);

static_assert(std::is_same_v<
    decltype(std::declval<Session &>().exportObject()),
    bool>);

static_assert(std::is_same_v<
    decltype(std::declval<const Session &>().bindings()),
    const ShortcutApprovalBatch &>);

static_assert(std::is_same_v<
    decltype(std::declval<Session &>().state()),
    GlobalShortcutState &>);

static_assert(std::is_same_v<
    decltype(std::declval<Session &>().commitBindings(
        uint64_t{}, ShortcutApprovalBatch{})),
    bool>);

int main()
{
    return 0;
}
