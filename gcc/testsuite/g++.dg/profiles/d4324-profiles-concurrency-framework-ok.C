// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency(locking: hierarchy))]];
[[profiles::exempt(std::concurrency, angle_header: "memory")]];
[[profiles::exempt(std::concurrency, angle_header: "span")]];

#include <memory>
#include <span>

static_assert (__has_cpp_attribute (synchronized));
static_assert (__has_cpp_attribute (mutex_type));
static_assert (__has_cpp_attribute (guarded_by));
static_assert (__has_cpp_attribute (guards));
static_assert (__has_cpp_attribute (confined));
static_assert (__has_cpp_attribute (cross_thread));
static_assert (__has_cpp_attribute (exclusive));
static_assert (__has_cpp_attribute (acquires));
static_assert (__has_cpp_attribute (try_acquires));
static_assert (__has_cpp_attribute (requires_lock));
static_assert (__has_cpp_attribute (acquired_after));
static_assert (__has_cpp_attribute (lockless));
static_assert (__has_cpp_attribute (lock_free));

class [[mutex_type]] DummyLock {};
class [[synchronized]] Monitor {};

struct Account
{
  long balance [[guarded_by(m)]] = 0; // forward reference to member m
  DummyLock m;
  DummyLock m2 [[acquired_after(m)]];

  void audit_unlocked () [[requires_lock(m)]] {}
  [[lockless]] void helper1 () {}
  void helper2 () [[lockless]] {}
  void bump () [[lock_free]] {}
};

template <typename T>
struct TemplatedLedger
{
  T balance;
  T log;
  DummyLock m [[guards(balance, log)]];
};

void ext_confined (int &x [[confined]]);
void ext_cross (int &x [[cross_thread]]);
void ext_excl (int &x [[exclusive]]);
int ext_acq () [[acquires(unique)]];
bool ext_try () [[try_acquires(shared)]];
void ext_req_lk (DummyLock &lk [[requires_lock]]);

void
test_now_exclusive (std::span<int> s, int &x)
{
  TemplatedLedger<int> tl{};
  (void) tl;
  auto &rx = std::now_exclusive (x);
  auto rs = std::now_exclusive (s);
  (void) rx;
  (void) rs;
}
