// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "atomic")]];
[[profiles::exempt(std::concurrency, angle_header: "latch")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];

#include <atomic>
#include <latch>
#include <mutex>

namespace std
{
  class [[profiles::suppress(std::concurrency)]] rcu_domain
  {
  public:
    void lock () noexcept {}
    bool try_lock () noexcept { return true; }
    void unlock () noexcept {}
  };
  rcu_domain &rcu_default_domain () noexcept;

  template <typename T>
  class rcu_obj_base {};

  template <typename T>
  class hazard_pointer_obj_base {};

  class [[profiles::suppress(std::concurrency)]] hazard_pointer
  {
  public:
    template <typename T>
    T *protect (const std::atomic<T *> &src) noexcept { return src.load (); }
    void reset_protection () noexcept {}
  };
}

std::atomic<int> g_a{0};

// 1. Non-seq_cst memory orders rejected without suppression (Paper D §2).
void
bad_memory_orders ()
{
  (void) g_a.load (std::memory_order_relaxed); // { dg-error "memory order other than 'memory_order_seq_cst'" }
  g_a.store (1, std::memory_order_release); // { dg-error "memory order other than 'memory_order_seq_cst'" }
  std::atomic_thread_fence (std::memory_order_acquire); // { dg-error "memory order other than 'memory_order_seq_cst'" }
}

// 2. RCU accesses outside critical section and non-const/non-atomic reads inside one (Paper D §3).
struct Node : std::rcu_obj_base<Node>
{
  const int key = 1;
  int payload = 2;
};

int
bad_rcu_outside (Node *n)
{
  return n->key; // { dg-error "outside an RCU read-side critical section" }
}

int
bad_rcu_non_const_read (Node *n)
{
  std::scoped_lock rd{std::rcu_default_domain ()};
  return n->payload; // { dg-error "reading non-const, non-atomic member 'Node::payload' of RCU-protected object" }
}

void
bad_rcu_wait (std::latch &l)
{
  std::scoped_lock rd{std::rcu_default_domain ()};
  l.wait (); // { dg-error "waiting operation.*not permitted while holding a 'shared' or 'existence' guard" }
}

// 3. Hazard pointer: non-const/non-atomic read & use after epoch ended (Paper D §4).
struct HpNode : std::hazard_pointer_obj_base<HpNode>
{
  const int key = 1;
  int mutable_val = 2;
};

int
bad_hp_non_const (std::atomic<HpNode *> &src)
{
  std::hazard_pointer hp;
  HpNode *p = hp.protect (src);
  return p->mutable_val; // { dg-error "reading non-const, non-atomic member 'HpNode::mutable_val' under a hazard-pointer" }
}

int
bad_hp_after_epoch (std::atomic<HpNode *> &src)
{
  std::hazard_pointer hp;
  HpNode *p = hp.protect (src);
  hp.reset_protection ();
  return p->key; // { dg-error "after its protection epoch ended" }
}

// 4. [[lock_free]] calling non-[[lock_free]] or waiting or non-lock-free atomic (Paper D §5).
void non_lf_fn ();
struct Huge { long arr[8]; };
std::atomic<Huge> g_huge;

void
bad_lock_free (std::latch &l) [[lock_free]]
{
  non_lf_fn (); // { dg-error "or waiting function" }
  l.wait (); // { dg-error "or waiting function" }
  (void) g_huge.load (); // { dg-error "atomic operation on non-lock-free type" }
}
