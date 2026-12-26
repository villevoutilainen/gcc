// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <memory>

void
bad_non_owner_into_unique_ptr (int *raw)
{
  std::unique_ptr<int> u (raw); // { dg-error "must be marked" }
}

void
bad_non_owner_into_unique_reset (std::unique_ptr<int> &u, int *raw)
{
  u.reset (raw); // { dg-error "must be marked" }
}

void
bad_leaked_unique_release (std::unique_ptr<int> &u)
{
  int *p = u.release (); // { dg-error "never deleted or passed on" }
  (void) p;
}

void
bad_non_owner_into_shared_ptr (int *raw)
{
  std::shared_ptr<int> s (raw); // { dg-error "must be marked" }
}

void
bad_non_owner_into_shared_reset (std::shared_ptr<int> &s, int *raw)
{
  s.reset (raw); // { dg-error "must be marked" }
}

void
bad_use_after_unique_takes_ownership ()
{
  int *p [[owner]] = new int (1);
  std::unique_ptr<int> u (p);
  *p = 2; // { dg-error "already being consumed" }
}
