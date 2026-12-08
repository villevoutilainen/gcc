// { dg-do run { target c++20 } }
// { dg-additional-options "-O2" }

// frame_cb_transfer_target (libstdc++ extension to D4126): Resume returns
// the coroutine to run next, and the handle resumes it as a must-tail
// call, so a chain of synchronous completions runs in constant stack.
// -O2 because GCC's own symmetric transfer, which the inbound half of
// each hop uses, is only a tail call when optimizing.

#include <coroutine>
#include <exception>
#include <testsuite_hooks.h>

#ifndef __glibcxx_frame_cb_transfer
# error "__glibcxx_frame_cb_transfer is not defined"
#endif

struct guard
{
  static inline long count = 0;
  ~guard() { ++count; }
};

// A synchronously completing operation: the coroutine transfers into the
// bridge, whose callback hands the coroutine straight back.  The guard
// is a local with a destructor, which would defeat an ordinary tail call.
struct bridge_op : std::frame_cb
{
  std::coroutine_handle<> cont;

  static std::coroutine_handle<> on_resume(std::frame_cb* p)
  {
    guard g;
    return static_cast<bridge_op*>(p)->cont;
  }

  static void on_destroy(std::frame_cb*) noexcept { }

  bridge_op()
  : std::frame_cb(std::frame_cb_transfer_target<&on_resume, &on_destroy>{})
  { }

  bool await_ready() noexcept { return false; }

  std::coroutine_handle<> await_suspend(std::coroutine_handle<> h) noexcept
  { cont = h; return handle(); }

  void await_resume() noexcept { }
};

struct task
{
  struct promise_type
  {
    task get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() { }
    void unhandled_exception() { std::terminate(); }
  };
};

long iterations = 0;

task driver(long n)
{
  for (long i = 0; i < n; ++i)
    {
      bridge_op op;
      co_await op;
      ++iterations;
    }
}

// A million hops would overflow a default stack if each one kept a frame.
void
test01()
{
  const long n = 1000000;
  driver(n);
  VERIFY( iterations == n );
  VERIFY( guard::count == n );
}

// Returning noop_coroutine() goes back to whoever resumed the handle.
struct to_resumer : std::frame_cb
{
  int resumed = 0;

  static std::coroutine_handle<> on_resume(std::frame_cb* p)
  {
    ++static_cast<to_resumer*>(p)->resumed;
    return std::noop_coroutine();
  }

  static void on_destroy(std::frame_cb*) noexcept { }

  to_resumer()
  : std::frame_cb(std::frame_cb_transfer_target<&on_resume, &on_destroy>{})
  { }
};

void
test02()
{
  to_resumer t;
  auto h = t.handle();
  VERIFY( !h.done() );
  h.resume();
  h.resume();
  VERIFY( t.resumed == 2 );
  h.destroy();
}

// An exception from Resume propagates out of resume(); no transfer happens.
struct thrower : std::frame_cb
{
  bool destroyed = false;

  static std::coroutine_handle<> on_resume(std::frame_cb*) { throw 7; }

  static void on_destroy(std::frame_cb* p) noexcept
  { static_cast<thrower*>(p)->destroyed = true; }

  thrower()
  : std::frame_cb(std::frame_cb_transfer_target<&on_resume, &on_destroy>{})
  { }
};

void
test03()
{
  thrower t;
  int caught = 0;
  try
    {
      t.handle().resume();
    }
  catch (int i)
    {
      caught = i;
    }
  VERIFY( caught == 7 );
  t.handle().destroy();
  VERIFY( t.destroyed );
}

// constexpr construction still works.
struct static_cb : std::frame_cb
{
  static std::coroutine_handle<> r(std::frame_cb*) noexcept
  { return std::noop_coroutine(); }
  static void d(std::frame_cb*) noexcept { }
  constexpr static_cb() : std::frame_cb(std::frame_cb_transfer_target<&r, &d>{})
  { }
};

constinit static_cb global_cb;

void
test04()
{
  global_cb.handle().resume();
}

int
main()
{
  test01();
  test02();
  test03();
  test04();
}
