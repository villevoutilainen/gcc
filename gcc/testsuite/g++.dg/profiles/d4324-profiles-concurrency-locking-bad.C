// { dg-do compile { target c++20 } }
// { dg-options "-Wno-unused-result" }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "condition_variable")]];
[[profiles::exempt(std::concurrency, angle_header: "functional")]];
[[profiles::exempt(std::concurrency, angle_header: "latch")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "shared_mutex")]];

#include <condition_variable>
#include <functional>
#include <latch>
#include <mutex>
#include <shared_mutex>

std::mutex g_m;
long g_x [[guarded_by(g_m)]] = 0;

// 1. Direct mutex lock/unlock + unguarded access (Paper C §2.3, §3.4).
void
bad_direct_lock ()
{
  g_m.lock (); // { dg-error "direct call to mutex member function" }
  ++g_x; // { dg-error "accessing guarded object 'g_x' without holding 'g_m'" }
  g_m.unlock (); // { dg-error "direct call to mutex member function" }
}

// 2. Unnamed lock + post-construction unlock() + defer_lock (Paper C §3.4).
void
bad_raii_misuse ()
{
  std::lock_guard<std::mutex>{g_m}; // { dg-error "unnamed lock object" }
  std::unique_lock lk{g_m};
  lk.unlock (); // { dg-error "on a lock object after construction" }
  std::unique_lock lk2{g_m, std::defer_lock}; // { dg-error "'std::defer_lock' is not permitted" }
}

// 3. Conditional branch merge: lock not held on all paths (Paper C §3.2).
void
bad_branch_lock (bool fast)
{
  if (fast)
    {
      std::scoped_lock lk{g_m};
      g_x += 1;
    }
  g_x += 1; // { dg-error "accessing guarded object 'g_x' without holding 'g_m'" }
}

// 4. try_to_lock accessed outside owns_lock() branch (Paper C §2.3).
void
bad_untested_try ()
{
  std::unique_lock lk{g_m, std::try_to_lock};
  if (lk.owns_lock ())
    ++g_x;
  ++g_x; // { dg-error "accessing guarded object 'g_x' without holding 'g_m'" }
}

// 5. Shared mutex: write under shared_lock + waiting under shared_lock (Paper C §3.1).
std::shared_mutex g_sm;
long g_sc [[guarded_by(g_sm)]] = 0;

void
bad_write_under_shared (long v)
{
  std::shared_lock lk{g_sm};
  g_sc = v; // { dg-error "requires a 'unique' guard" }
}

long
bad_wait_under_shared (std::latch &ready)
{
  std::shared_lock lk{g_sm};
  ready.wait (); // { dg-error "waiting operation.*not permitted while holding a 'shared' or 'existence' guard" }
  return g_sc;
}

// 6. Calling unknown / unannotated code while holding a lock (Paper C §3.6).
void unannotated_fn ();
void
bad_unknown_under_lock (std::function<void()> cb)
{
  std::scoped_lock lk{g_m};
  cb (); // { dg-error "invoking callable" }
  unannotated_fn (); // { dg-error "calling unannotated function" }
}

// 7. [[requires_lock(m)]] violated at caller (Paper C §3.3).
void needs_gm () [[requires_lock(g_m)]] { ++g_x; }
void
bad_missing_requires ()
{
  needs_gm (); // { dg-error "requires holding guard 'g_m'" }
}

// 8. Condition variable without predicate + condition_variable_any on plain mutex (Paper C §3.5).
std::condition_variable g_cv;
std::condition_variable_any g_cva;
void
bad_cv ()
{
  std::unique_lock lk{g_m};
  g_cv.wait (lk); // { dg-error "must be called with a predicate" }
  g_cva.wait (lk, [] { return true; }); // { dg-error "'std::condition_variable_any' on plain 'std::mutex'" }
}

// 9. Lock order violation (Paper C §3.7).
std::mutex g_m1;
std::mutex g_m2 [[acquired_after(g_m1)]];
void
bad_lock_order ()
{
  std::scoped_lock b{g_m2};
  std::scoped_lock a{g_m1}; // { dg-error "lock order violated" }
}

// 10. [[lockless]] function acquiring a lock.
void
bad_lockless () [[lockless]]
{
  std::scoped_lock lk{g_m}; // { dg-error "cannot acquire a lock" }
}

// 11. CV predicate reading variable guarded by a DIFFERENT mutex (Paper E [profiles.conc.lock] p6).
bool g_other_ready [[guarded_by(g_m2)]] = false;
void
bad_cv_wrong_mutex_pred ()
{
  std::unique_lock lk{g_m1};
  g_cv.wait (lk, [] { return g_other_ready; }); // { dg-error "accessing guarded object 'g_other_ready' without holding 'g_m2'" }
}
