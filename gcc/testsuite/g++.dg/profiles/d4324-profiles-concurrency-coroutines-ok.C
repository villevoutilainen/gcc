// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "coroutine")]];
[[profiles::exempt(std::concurrency, angle_header: "cstddef")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "span")]];
[[profiles::exempt(std::concurrency, angle_header: "thread")]];
[[profiles::exempt(std::concurrency, angle_header: "utility")]];

#include <coroutine>
#include <cstddef>
#include <mutex>
#include <span>
#include <thread>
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

struct [[profiles::suppress(std::concurrency)]] ReadTask
{
  struct promise_type
  {
    ReadTask get_return_object () { return {}; }
    std::suspend_always initial_suspend () noexcept { return {}; }
    std::suspend_always final_suspend () noexcept { return {}; }
    void return_value (std::size_t) {}
    void unhandled_exception () {}
  };
  bool await_ready () const noexcept { return false; }
  void await_suspend (std::coroutine_handle<>) const noexcept {}
  std::size_t await_resume () const noexcept { return 0; }
};

struct [[synchronized]] Socket
{
  ReadTask read_some (std::span<char> buf);
  Task write (std::span<char> buf);
};

struct Pool
{
  void submit (Task t [[cross_thread]]) { (void) t; }
};

Task f_by_ref (int &x);
Task f_by_val (int x);
void run_to_completion (Task t [[confined]]);

// 1. Falco g2: by-value coroutine launched to pool — OK!
void
ok_launch_by_val (Pool &pool)
{
  int x = 1;
  pool.submit (f_by_val (x));
}

// 2. Paper F §4 / g3: scoped co_await of by-reference coroutine — OK!
Task
ok_scoped_await ()
{
  int x = 1;
  co_await f_by_ref (x);
}

// 3. Paper F §4: canonical coroutine server session reading into frame buffer — OK!
Task
ok_server_session (Socket &s)
{
  char buf[256];
  std::size_t n = co_await s.read_some (buf);
  if (n > 0)
    co_await s.write (std::span<char> (buf, n));
}

// 4. Voutilainen g4: scoped jthread running by-ref coroutine — OK!
void
ok_scoped_thread_coro ()
{
  int x = 1;
  std::jthread t ([&x] { run_to_completion (f_by_ref (x)); });
}

// 5. Paper F §5: lock released BEFORE co_await — OK!
std::mutex g_cm;
int g_cc [[guarded_by(g_cm)]] = 0;

Task
ok_lock_released_before_await ()
{
  {
    std::unique_lock lk{g_cm};
    ++g_cc;
  }
  co_await std::suspend_always{};
  {
    std::unique_lock lk{g_cm};
    ++g_cc;
  }
}
