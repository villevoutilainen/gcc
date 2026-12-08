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

// The transfer form's must-tail call has to survive UBSan instrumentation:
// constant-initializing the object instantiates the resume function.
std::coroutine_handle<> rt(std::frame_cb*) { return std::noop_coroutine(); }

template<std::coroutine_handle<> (*R)(std::frame_cb*),
	 void (*D)(std::frame_cb*) noexcept>
  concept transfer_bindable
    = requires { std::frame_cb_transfer_target<R, D>{}; };

static_assert(transfer_bindable<&rt, &d>);
static_assert(!transfer_bindable<nullptr, &d>);
static_assert(!transfer_bindable<&rt, nullptr>);

struct transfer_cb : std::frame_cb
{
  constexpr transfer_cb()
  : std::frame_cb(std::frame_cb_transfer_target<&rt, &d>{}) { }
};

constinit transfer_cb global_transfer;
