// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "atomic")]];
[[profiles::exempt(std::concurrency, angle_header: "condition_variable")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "shared_mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "vector")]];

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <shared_mutex>
#include <vector>

// 1. User-defined [[mutex_type]] lock (Paper C §2.3 tas_lock).
class [[profiles::suppress(std::concurrency), mutex_type]] tas_lock
{
  std::atomic<bool> locked_{false};
public:
  bool try_lock () { return !locked_.exchange (true, std::memory_order_acquire); }
  void lock () { while (!try_lock ()) {} }
  void unlock () { locked_.store (false, std::memory_order_release); }
};

tas_lock g_tas;
long g_tas_counter [[guarded_by(g_tas)]] = 0;

void
ok_tas_inc ()
{
  std::unique_lock lk (g_tas);
  ++g_tas_counter;
}

void
ok_tas_try_inc ()
{
  std::unique_lock lk (g_tas, std::try_to_lock);
  if (lk.owns_lock ())
    ++g_tas_counter;
}

// 2. Shared mutex: read under shared_lock, write under unique_lock (Paper C §3.1).
std::shared_mutex g_sm;
long g_shared_counter [[guarded_by(g_sm)]] = 0;

long
ok_shared_get ()
{
  std::shared_lock lk (g_sm);
  return g_shared_counter;
}

void
ok_unique_set (long v)
{
  std::unique_lock lk (g_sm);
  g_shared_counter = v;
}

// 3. [[requires_lock(m)]] + [[lockless]] helper + [[guards(...)]] (Paper C §3.3, §3.6).
void ok_lockless_helper () [[lockless]] {}

class Account
{
  std::mutex m;
  long balance [[guarded_by(m)]] = 0;
  std::vector<long> log [[guarded_by(m)]];
  bool busy [[guarded_by(m)]] = false;

  void audit_unlocked () [[requires_lock(m)]] { (void) balance; }

public:
  void deposit (long x)
  {
    std::scoped_lock lk{m};
    balance += x;
    log.push_back (x);
    ok_lockless_helper ();
    audit_unlocked ();
  }

  friend std::unique_lock<std::mutex> hold (Account &a) [[acquires(unique)]];
  friend std::unique_lock<std::mutex> hold_if_idle (Account &a);
  friend void use_returned (Account &a);
  friend void use_returned_cond (Account &a);
};

// 4. Non-lexical RAII: returned lock objects (Paper C §3.4).
std::unique_lock<std::mutex>
hold (Account &a) [[acquires(unique)]]
{
  return std::unique_lock{a.m};
}

std::unique_lock<std::mutex>
hold_if_idle (Account &a)
{
  std::unique_lock lk{a.m, std::try_to_lock};
  if (lk && a.busy)
    lk = {};
  return lk;
}

void
use_returned (Account &a)
{
  auto lk = hold (a);
  a.balance += 1;
}

void
use_returned_cond (Account &a)
{
  if (auto lk = hold_if_idle (a); lk)
    a.balance += 1;
}

// 5. Condition variable with predicate (Paper C §3.5).
std::mutex g_cv_m;
std::condition_variable g_cv;
bool g_ready [[guarded_by(g_cv_m)]] = false;

void
ok_cv_wait ()
{
  std::unique_lock lk{g_cv_m};
  g_cv.wait (lk, [] { return g_ready; });
}

void
ok_cv_signal ()
{
  {
    std::scoped_lock lk{g_cv_m};
    g_ready = true;
  }
  g_cv.notify_one ();
}

// 6. Lock ordering with [[acquired_after]] + atomic scoped_lock (Paper C §3.7).
std::mutex g_m1;
std::mutex g_m2 [[acquired_after(g_m1)]];

void
ok_lock_order ()
{
  std::scoped_lock a{g_m1};
  std::scoped_lock b{g_m2};
}

void
ok_atomic_multi ()
{
  std::scoped_lock both{g_m1, g_m2};
}
