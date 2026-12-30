// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency(locking: one_at_a_time))]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];

#include <mutex>

std::mutex m1;
std::mutex m2 [[acquired_after(m1)]];

void
bad_two_locks ()
{
  std::scoped_lock a{m1};
  std::scoped_lock b{m2}; // { dg-error "holding more than one mutex simultaneously" }
}
