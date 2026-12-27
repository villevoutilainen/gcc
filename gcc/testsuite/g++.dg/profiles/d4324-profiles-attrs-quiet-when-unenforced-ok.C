// { dg-do compile { target c++14 } }
// { dg-options "-Wall -Wextra -Wpedantic -Wattributes -Werror" }

// When neither std::init nor std::invalidation is enforced, all profile
// attributes must be silently accepted with zero warnings or errors even
// under -Wall -Wextra -Wpedantic -Wattributes -Werror.

struct SpanLike { int *p = nullptr; unsigned n = 0; };

static_assert (__has_cpp_attribute (uninit), "");
static_assert (__has_cpp_attribute (ref_to_uninit), "");
static_assert (__has_cpp_attribute (must_init), "");
static_assert (__has_cpp_attribute (now_init), "");
static_assert (__has_cpp_attribute (owner), "");
static_assert (__has_cpp_attribute (owning_ptr), "");
static_assert (__has_cpp_attribute (not_invalidating), "");
static_assert (__has_cpp_attribute (value), "");
static_assert (__has_cpp_attribute (reference), "");

struct [[value]] ValQuiet { int *p = nullptr; };
struct [[reference]] RefQuiet { int *p = nullptr; };

void f_init (int *p [[ref_to_uninit]], int *q [[must_init]]) { (void) p; (void) q; }
void f_now [[now_init]] (int *p [[ref_to_uninit]]) { (void) p; }
int *f_ret [[ref_to_uninit]] () { return nullptr; }
SpanLike f_span [[ref_to_uninit]] (unsigned);

template <class Ptr>
struct SmartLike
{
  Ptr ptr [[owner]] = Ptr ();
  explicit SmartLike (Ptr p [[owner]]) : ptr (p) {}
  void reset (Ptr p [[owner]] = Ptr ()) { ptr = p; }
  Ptr release [[owner]] () { return ptr; }
  Ptr get [[not_invalidating]] () { return ptr; }
  ~SmartLike () {}
};

struct FancyPtr
{
  int *p = nullptr;
};

void f_ni (SmartLike<int *> &s [[not_invalidating]]) { s.reset (); }

void
exercise_all ()
{
  int x [[uninit]];
  x = 1;
  (void) x;
  int *p [[ref_to_uninit]] = new int;
  int *plain = p;
  (void) plain;

  int *q [[owner]] = new int (1);
  SmartLike<int *> u1 (q);
  int *r = u1.release ();
  delete r;

  SmartLike<FancyPtr> u2 (FancyPtr{});
  (void) u2.release ();
}
