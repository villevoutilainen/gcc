// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "atomic")]];
[[profiles::exempt(std::concurrency, angle_header: "future")]];
[[profiles::exempt(std::concurrency, angle_header: "memory")]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];
[[profiles::exempt(std::concurrency, angle_header: "thread")]];
[[profiles::exempt(std::concurrency, angle_header: "vector")]];

#include <atomic>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

// 1. Mutable global static rejected (Paper B §4.6).
int g_bad = 0; // { dg-error "static-storage object 'g_bad'" }

// 2. Mutable function-local static rejected (Soundness Fix #1 on Paper B §4.6).
int
bad_local_static ()
{
  static int s = 0; // { dg-error "static-storage object 's'" }
  return ++s;
}

// 3. std::thread and detach() rejected (Paper B §5).
void
bad_thread_and_detach ()
{
  std::thread t ([] {}); // { dg-error "'std::thread' is not permitted" }
  t.detach (); // { dg-error "'detach\\(\\)' is not permitted" }
}

// 4. std::async without explicit launch policy rejected (Paper B §5).
void
bad_async ()
{
  auto f = std::async ([] { return 1; }); // { dg-error "'std::async' must be called with an explicit 'std::launch' policy" }
  (void) f;
}

// 5. Scoped jthread: parent touching handed-over local before join (Paper B §4.4).
void
bad_scoped_jthread_use_before_join ()
{
  std::vector<int> v;
  {
    std::jthread t ([&v] { v.clear (); });
    v.push_back (0); // { dg-error "access to 'v' while handed to scoped 'std::jthread' 't'" }
  }
}

// 6. shared_ptr<non-shareable> crossing boundary rejected (Paper B §4.3 t6).
struct Widget { int x = 0; void run () { ++x; } };
void
bad_shared_ptr ()
{
  auto s = std::make_shared<Widget> ();
  std::jthread t ([s] { s->run (); }); // { dg-error "cannot cross a thread boundary" }
}

// 7. Moving owning unique_lock across thread boundary rejected (Paper C SC34 / Paper F §5).
void
bad_move_unique_lock (std::mutex &m)
{
  std::unique_lock lk{m};
  std::jthread t ([l = std::move (lk)] {}); // { dg-error "owning lock object cannot cross a thread boundary" }
}

// 8. External unannotated calls & opaque const& rejected (Paper B §4.2, §4.3).
struct Opaque;
struct MutableCache { mutable int c = 0; };
void ext_unannotated (std::vector<int> &v);
void ext_opaque (const Opaque &o);
void ext_mutable_cache (const MutableCache &mc);

void
bad_external_calls (const Opaque &opq, const MutableCache &mc)
{
  std::vector<int> v;
  ext_unannotated (v); // { dg-error "thread-confined object 'v' cannot cross" }
  ext_opaque (opq); // { dg-error "cannot cross a thread boundary" }
  ext_mutable_cache (mc); // { dg-error "cannot cross a thread boundary" }
}

// 9. Callee passing non-[[cross_thread]] parameter to [[cross_thread]] sink (Paper B §4.2).
void sink (std::vector<int> &v [[cross_thread]]);
void
bad_callee_cross (std::vector<int> &v)
{
  sink (v); // { dg-error "parameter 'v' crosses a thread boundary without being declared" }
}

// 10. Non-atomic volatile crossing boundary rejected (Paper B §5).
void
bad_volatile ()
{
  volatile int flag = 0;
  std::jthread t ([&flag] { int r = flag; (void) r; }); // { dg-error "'volatile' non-atomic object cannot cross" }
}

// 11. [[confined]] param passed to indirect callable (Paper E [profiles.conc.share] p5).
void
bad_confined_to_callable (int &x [[confined]], void (*cb) (int &))
{
  cb (x); // { dg-error "cannot be passed to an unannotated callable" }
}
