// { dg-do compile { target c++20 } }
// { dg-additional-options "-fsanitize=undefined" }

// D4126 (P4126R2): frame_cb_target's null-pointer constraint must stay a
// constant expression under -fsanitize=undefined.

#include <coroutine>

void r(std::frame_cb*) { }
void d(std::frame_cb*) noexcept { }

template<void (*R)(std::frame_cb*), void (*D)(std::frame_cb*) noexcept>
  concept bindable = requires { std::frame_cb_target<R, D>{}; };

static_assert(bindable<&r, &d>);
static_assert(!bindable<nullptr, &d>);
static_assert(!bindable<&r, nullptr>);

struct cb : std::frame_cb
{
  constexpr cb() : std::frame_cb(std::frame_cb_target<&r, &d>{}) { }
};

constinit cb global;
