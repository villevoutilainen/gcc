// { dg-do run { target c++20 } }
// { dg-additional-options "-O2" }

// D4126 (P4126R2) std::frame_cb: a coroutine_handle<> backed by a
// non-coroutine object.

#include <coroutine>
#include <exception>
#include <type_traits>
#include <testsuite_hooks.h>

#ifndef __glibcxx_frame_cb
# error "__glibcxx_frame_cb is not defined"
#endif

// Not usable on its own: the destructor is protected, and it is
// immovable.
static_assert(!std::is_destructible_v<std::frame_cb>);
static_assert(!std::is_copy_constructible_v<std::frame_cb>);
static_assert(!std::is_move_constructible_v<std::frame_cb>);
static_assert(!std::is_copy_assignable_v<std::frame_cb>);
static_assert(!std::is_move_assignable_v<std::frame_cb>);

// GCC's coroutine frame prefix is two pointers to functions.
static_assert(sizeof(std::frame_cb) == 2 * sizeof(void(*)()));
static_assert(std::is_standard_layout_v<std::frame_cb>);

struct counter : std::frame_cb
{
  int resumed = 0;
  int destroyed = 0;

  static void on_resume(std::frame_cb* p)
  { ++static_cast<counter*>(p)->resumed; }

  static void on_destroy(std::frame_cb* p) noexcept
  { ++static_cast<counter*>(p)->destroyed; }

  counter() noexcept
  : std::frame_cb(std::frame_cb_target<&on_resume, &on_destroy>{})
  { }
};

static_assert(std::is_nothrow_default_constructible_v<counter>);

// Observers, identity, and dispatch.
void
test01()
{
  counter c;
  std::coroutine_handle<> h = c.handle();
  VERIFY( bool(h) );
  VERIFY( !h.done() );
  VERIFY( h.address() != nullptr );
  VERIFY( h == c.handle() );
  VERIFY( h != std::coroutine_handle<>(std::noop_coroutine()) );
  VERIFY( std::coroutine_handle<>::from_address(h.address()) == h );

  counter other;
  VERIFY( other.handle() != h );

  h.resume();
  h();
  VERIFY( c.resumed == 2 );
  VERIFY( c.destroyed == 0 );
  VERIFY( !h.done() );

  h.destroy();
  VERIFY( c.resumed == 2 );
  VERIFY( c.destroyed == 1 );
}

// Resume may throw; the exception leaves h.resume(), and destroy() is
// still valid afterwards.
struct thrower : std::frame_cb
{
  bool destroyed = false;

  static void on_resume(std::frame_cb*) { throw 42; }

  static void on_destroy(std::frame_cb* p) noexcept
  { static_cast<thrower*>(p)->destroyed = true; }

  thrower() : std::frame_cb(std::frame_cb_target<&on_resume, &on_destroy>{})
  { }
};

void
test02()
{
  thrower t;
  auto h = t.handle();
  int caught = 0;
  try
    {
      h.resume();
    }
  catch (int i)
    {
      caught = i;
    }
  VERIFY( caught == 42 );
  h.destroy();
  VERIFY( t.destroyed );
}

// Either callback may end the object's lifetime.
int self_deleted = 0;

struct self_deleting final : private std::frame_cb
{
  static void on_resume(std::frame_cb* p)
  { ++self_deleted; delete static_cast<self_deleting*>(p); }

  static void on_destroy(std::frame_cb* p) noexcept
  { self_deleted += 10; delete static_cast<self_deleting*>(p); }

  self_deleting()
  : std::frame_cb(std::frame_cb_target<&on_resume, &on_destroy>{})
  { }

  using std::frame_cb::handle;
};

void
test03()
{
  (new self_deleting)->handle().resume();
  VERIFY( self_deleted == 1 );
  (new self_deleting)->handle().destroy();
  VERIFY( self_deleted == 11 );
}

// A child coroutine's final_suspend can transfer into a frame_cb.
struct task
{
  struct promise_type
  {
    std::coroutine_handle<> cont;
    int value = 0;

    task get_return_object()
    { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }

    std::suspend_always initial_suspend() noexcept { return {}; }

    struct final_awaiter
    {
      bool await_ready() noexcept { return false; }

      std::coroutine_handle<>
      await_suspend(std::coroutine_handle<promise_type> h) noexcept
      { return h.promise().cont; }

      void await_resume() noexcept { }
    };

    final_awaiter final_suspend() noexcept { return {}; }
    void return_value(int v) { value = v; }
    void unhandled_exception() { std::terminate(); }
  };

  std::coroutine_handle<promise_type> h;
};

task child(int x) { co_return x * 2; }

struct waiter final : private std::frame_cb
{
  task t;
  int result = 0;

  static void on_resume(std::frame_cb* p)
  {
    auto* self = static_cast<waiter*>(p);
    self->result = self->t.h.promise().value;
    self->t.h.destroy();
  }

  static void on_destroy(std::frame_cb*) noexcept { }

  explicit waiter(task t)
  : std::frame_cb(std::frame_cb_target<&on_resume, &on_destroy>{}), t(t)
  { }

  void start()
  {
    t.h.promise().cont = handle();
    t.h.resume();
  }
};

void
test04()
{
  waiter w(child(21));
  w.start();
  VERIFY( w.result == 42 );
}

// Constant initialization, and no exit-time destructor.
struct static_cb : std::frame_cb
{
  static inline int resumed = 0;
  static void on_resume(std::frame_cb*) { ++resumed; }
  static void on_destroy(std::frame_cb*) noexcept { }

  constexpr static_cb()
  : std::frame_cb(std::frame_cb_target<&on_resume, &on_destroy>{})
  { }
};

static_assert(std::is_trivially_destructible_v<static_cb>);

constinit static_cb global_cb;

void
test05()
{
  global_cb.handle().resume();
  VERIFY( static_cb::resumed == 1 );
}

// Resume and Destroy may be noexcept; Resume converts.
struct both_noexcept : std::frame_cb
{
  static void r(std::frame_cb*) noexcept { }
  static void d(std::frame_cb*) noexcept { }
  both_noexcept() : std::frame_cb(std::frame_cb_target<&r, &d>{}) { }
};

void
test06()
{
  both_noexcept b;
  b.handle().resume();
  b.handle().destroy();
}

int
main()
{
  test01();
  test02();
  test03();
  test04();
  test05();
  test06();
}
