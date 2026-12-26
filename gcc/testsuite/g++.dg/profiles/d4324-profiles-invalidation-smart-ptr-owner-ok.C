// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <memory>

void
ok_unique_ptr ()
{
  int *p [[owner]] = new int (1);
  std::unique_ptr<int> u (p);
  u.reset (new int (2));
  u.reset ();
  int *q [[owner]] = u.release ();
  delete q;
}

void
ok_unique_ptr_array ()
{
  int *a [[owner]] = new int[4]{};
  std::unique_ptr<int[]> u (a);
  u.reset (new int[2]{});
  u.reset ();
  int *b [[owner]] = u.release ();
  delete[] b;
}

void
ok_shared_ptr ()
{
  int *p [[owner]] = new int (1);
  std::shared_ptr<int> s (p);
  s.reset (new int (2));
  s.reset ();
}

struct FancyPtr
{
  int *p = nullptr;
  FancyPtr () = default;
  FancyPtr (std::nullptr_t) {}
  explicit operator bool () const { return p != nullptr; }
  bool operator== (const FancyPtr &o) const { return p == o.p; }
  bool operator!= (const FancyPtr &o) const { return p != o.p; }
};

struct FancyDeleter
{
  using pointer = FancyPtr;
  void operator() (FancyPtr) const {}
};

void
ok_fancy_pointer_unique_ptr ()
{
  std::unique_ptr<int, FancyDeleter> u (FancyPtr{});
  FancyPtr r = u.release ();
  u.reset (r);
}
