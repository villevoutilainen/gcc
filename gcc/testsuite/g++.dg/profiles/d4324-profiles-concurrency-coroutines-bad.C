// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "coroutine")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "utility")]];

#include <coroutine>
#include <mutex>
#include <utility>

struct [[profiles::suppress(std::concurrency)]] Task
{
  struct promise_type
  {
    Task get_return_object () { return {}; }
    std::suspend_always initial_suspend () noexcept { return {}; }
    std::suspend_always final_suspend () noexcept { return {}; }
    void return_void () {}
    void unhandled_exception () {}
  };
  std::coroutine_handle<promise_type> h{};
  bool await_ready () const noexcept { return false; }
  void await_suspend (std::coroutine_handle<>) const noexcept {}
  void await_resume () const noexcept {}
};

struct Pool
{
  void submit (Task t [[cross_thread]]) { (void) t; }
};

Task f_by_ref (int &x);

// 1. Falco Example #1 (Paper F §6): launching a coroutine holding a ref to a
//    thread-confined local across a thread boundary!
void
bad_launch_by_ref (Pool &pool)
{
  int x = 1;
  Task t = f_by_ref (x);
  pool.submit (std::move (t)); // { dg-error "refers to thread-confined object 'x'" }
}

// 2. Falco Example #2 (Paper F §5 / CP.52): holding a lock across co_await!
std::mutex g_cm;
int g_cc [[guarded_by(g_cm)]] = 0;

Task
bad_lock_across_await ()
{
  std::unique_lock lk{g_cm};
  ++g_cc;
  co_await std::suspend_always{}; // { dg-error "holding a lock across a 'co_await' suspension point" }
}
