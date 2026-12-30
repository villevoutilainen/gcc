// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "atomic")]];
[[profiles::exempt(std::concurrency, angle_header: "future")]];
[[profiles::exempt(std::concurrency, angle_header: "memory")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "span")]];
[[profiles::exempt(std::concurrency, angle_header: "thread")]];
[[profiles::exempt(std::concurrency, angle_header: "vector")]];

#include <atomic>
#include <future>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

// 1. Valid static-storage objects (Paper B §4.6).
std::atomic<int> g_atomic{0};
std::mutex g_mtx;
int g_guarded [[guarded_by(g_mtx)]] = 0;
int g_guarded_rev = 0;
std::mutex g_mtx_rev [[guards(g_guarded_rev)]];
thread_local int g_tls = 0;
const int g_const = 42;

struct Config { int timeout = 10; };
const Config g_cfg{};

class [[synchronized]] Monitor { public: void ping () {} };
Monitor g_mon;

struct Account
{
  std::mutex m;
  long balance [[guarded_by(m)]] = 0;
  void deposit (long x) { std::scoped_lock lk{m}; balance += x; }
};

struct Widget { void run () {} };

// External declarations.
void ext_confined (std::vector<int> &v [[confined]]);
void ext_const_cfg (const Config &c);

// In-dominion [[cross_thread]] wrapper.
struct Pool
{
  void submit (int &x [[cross_thread]]) { (void) x; }
};

void
ok_cross_forwarding (Pool &p, std::atomic<int> &a [[cross_thread]])
{
  (void) p;
  (void) a;
}

// 2. Valid crossings: guarded, const-shareable, atomic, moved unique_ptr,
//    [[confined]] external call, visible const-shareable external call.
void
ok_crossings (Account &acc, const Config &cfg)
{
  std::vector<int> v;
  auto p = std::make_unique<Widget> ();
  std::atomic<int> hits{0};
  auto sm = std::make_shared<Monitor> ();

  std::jthread t1 ([&acc] { acc.deposit (1); });
  std::jthread t2 ([&cfg] { (void) cfg.timeout; });
  std::jthread t3 ([&hits] { ++hits; });
  std::jthread t4 ([w = std::move (p)] { w->run (); });
  std::jthread t5 ([sm] { sm->ping (); });

  ext_confined (v);
  ext_const_cfg (cfg);

  auto fut = std::async (std::launch::async, [&hits] { return hits.load (); });
  (void) fut;
}

// 3. Scoped jthread two-half rule (Paper B §4.4): v handed over, regained after join.
void
ok_scoped_jthread ()
{
  std::vector<int> v{3, 1, 2};
  {
    std::jthread t ([&v] { v.push_back (4); });
  }
  v.push_back (5);
}

// 4. Function running scoped jthread on non-[[cross_thread]] param (Paper B §4.2 run_now).
void
ok_run_now (std::vector<int> &v)
{
  std::jthread t ([&v] { v.push_back (1); });
}

// 5. std::now_exclusive escape hatch (Paper B §4.7).
void
ok_now_exclusive (std::span<int> data)
{
  auto slice = std::now_exclusive (data.subspan (0, 1));
  std::jthread t ([slice] { (void) slice.size (); });
}
