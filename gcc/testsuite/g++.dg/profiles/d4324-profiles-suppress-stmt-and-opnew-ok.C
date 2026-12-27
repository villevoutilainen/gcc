// { dg-do compile { target c++17 } }
// { dg-options "-Wno-return-local-addr" }

[[profiles::enforce(std::invalidation)]];

#include <cstddef>

struct CustomAlloc
{
  [[profiles::suppress(std::invalidation)]]
  static void *operator new (std::size_t) = delete;

  [[profiles::suppress(std::invalidation)]]
  static void *operator new (std::size_t, void *p) noexcept { return p; }

  [[profiles::suppress(std::invalidation)]]
  static void operator delete (void *p) noexcept { ::operator delete (p); }
};

int *
ok_block_suppress_return_local ()
{
  [[profiles::suppress(std::invalidation)]]
  {
    int x = 0;
    return &x;
  }
}

int *
ok_stmt_suppress_reinterpret_cast (void *p)
{
  int *q = nullptr;
  [[profiles::suppress(std::invalidation)]]
  q = reinterpret_cast<int *> (p);
  return q;
}
