// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "atomic")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];

#include <atomic>
#include <mutex>

// Minimal C++26 N5054 <rcu> / <hazard_pointer> declarations for testing.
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
  class rcu_obj_base
  {
  public:
    void retire () noexcept {}
  };

  template <typename T>
  class hazard_pointer_obj_base
  {
  public:
    void retire () noexcept {}
  };

  class [[profiles::suppress(std::concurrency)]] hazard_pointer
  {
  public:
    template <typename T>
    T *protect (const std::atomic<T *> &src) noexcept { return src.load (); }
    void reset_protection () noexcept {}
  };
}

// 1. Default seq_cst atomics (Paper D §2).
std::atomic<int> g_cnt{0};

void
ok_seq_cst ()
{
  g_cnt.fetch_add (1);
  g_cnt.store (2, std::memory_order_seq_cst);
  int v = g_cnt.load (std::memory_order_seq_cst);
  (void) v;
}

// 2. Paper D §3 RCU List example: reader under rcu_default_domain reads
//    const key and atomic next; writer serializes on mutex upd.
struct Node : std::rcu_obj_base<Node>
{
  const int key;
  std::atomic<Node *> next{nullptr};
  int mutable_payload = 0;
  explicit Node (int k) : key (k) {}
};

class RcuList
{
  std::atomic<Node *> head{nullptr};
  std::mutex upd [[guards(head)]];
public:
  bool contains (int k)
  {
    std::scoped_lock rd{std::rcu_default_domain ()};
    for (Node *n = head.load (); n; n = n->next.load ())
      if (n->key == k)
	return true;
    return false;
  }

  void clear_head ()
  {
    std::scoped_lock wr{upd};
    head.store (nullptr);
  }
};

// 3. Paper D §4 Hazard-pointer epoch reading const/atomic members.
struct HpNode : std::hazard_pointer_obj_base<HpNode>
{
  const int key;
  std::atomic<int> version{0};
  explicit HpNode (int k) : key (k) {}
};

int
ok_hp_read (std::atomic<HpNode *> &src)
{
  std::hazard_pointer hp;
  HpNode *p = hp.protect (src);
  if (!p)
    return 0;
  return p->key + p->version.load ();
}

// 4. Paper D §5 [[lock_free]] composition.
int ok_lf_leaf () [[lock_free]] { return g_cnt.load (); }
int ok_lf_caller () [[lock_free]] { return ok_lf_leaf () + 1; }
