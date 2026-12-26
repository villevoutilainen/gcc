// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

template <class Ptr>
struct SmartLike
{
  explicit SmartLike (Ptr p [[owner]]);
  void reset (Ptr p [[owner]] = Ptr ());
  Ptr release [[owner]] ();
};

struct FancyPtr
{
  int *p = nullptr;
};

void
ok_raw_and_fancy ()
{
  int *p [[owner]] = new int (1);
  SmartLike<int *> u (p);
  int *q [[owner]] = u.release ();
  delete q;

  SmartLike<FancyPtr> f (FancyPtr{});
  (void) f.release ();
}

void
bad_leaked_release ()
{
  int *p [[owner]] = new int (1);
  SmartLike<int *> u (p);
  int *leaked = u.release (); // { dg-error "never deleted or passed on" }
  (void) leaked;
}
