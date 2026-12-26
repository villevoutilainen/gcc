// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "cstddef")]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <cstddef>
#include <memory>

void take_owner (int *p [[owner]]);
int *g_owner [[owner]] = nullptr;

struct ToyVec
{
  int *ptr = nullptr;
  int *owned [[owner]] = nullptr;
  int size () const;
  int &operator[] [[not_invalidating]] (std::size_t i);
  void push_back (int x);
  virtual void virt_ni [[not_invalidating]] ();

  void b01_direct [[not_invalidating]] () { push_back (1); } // { dg-error "invalidating operation on" }
  void b05_virt [[not_invalidating]] () { virt_ni (); } // { dg-error "invalidating operation on" }
  void b10a_ptr_assign [[not_invalidating]] () { ptr = nullptr; } // { dg-error "invalidating operation on" }
  void b11a_delete [[not_invalidating]] () { delete owned; } // { dg-error "invalidating operation on" }
  void b12a_sink [[not_invalidating]] ();
  void b12b_glob [[not_invalidating]] ();
  void b14_ool [[not_invalidating]] ();
};

void ToyVec::b12a_sink () { take_owner (owned); } // { dg-error "invalidating operation on" }
void ToyVec::b12b_glob () { g_owner = owned; } // { dg-error "invalidating operation on" }
void ToyVec::b14_ool () { push_back (1); } // { dg-error "invalidating operation on" }

struct Inner
{
  ToyVec vec;
};

struct Outer
{
  ToyVec vec;
  Inner *inner = nullptr;
  void b02_subobj [[not_invalidating]] () { vec.push_back (1); } // { dg-error "invalidating operation on" }
  void b03_deep [[not_invalidating]] () { inner->vec.push_back (1); } // { dg-error "invalidating operation on" }
};

void mutate_ref (ToyVec &v);
void mutate_ptr (ToyVec *v);

struct BadFree
{
  ToyVec vec;
  void b04a_ref [[not_invalidating]] () { mutate_ref (vec); } // { dg-error "invalidating operation on" }
  void b04b_ptr [[not_invalidating]] () { mutate_ptr (&vec); } // { dg-error "invalidating operation on" }
};

void
b06_param_call (ToyVec &v [[not_invalidating]])
{
  v.push_back (1); // { dg-error "invalidating operation on" }
}

void
b07_broken_chain (ToyVec &v [[not_invalidating]])
{
  mutate_ref (v); // { dg-error "invalidating operation on" }
}

void
b08a_ptr_alias (ToyVec &v [[not_invalidating]])
{
  ToyVec *p = &v;
  p->push_back (1); // { dg-error "invalidating operation on" }
}

void
b08b_ref_alias (ToyVec &v [[not_invalidating]])
{
  ToyVec &r = v;
  r.push_back (1); // { dg-error "invalidating operation on" }
}

void
b09_indirect (ToyVec &v [[not_invalidating]], void (*fp) (ToyVec &))
{
  fp (v); // { dg-error "invalidating operation on" }
}

void
b10b_pp (int **pp [[not_invalidating]])
{
  *pp = nullptr; // { dg-error "invalidating operation on" }
}

void
b11b_destroy (ToyVec *p [[not_invalidating]])
{
  std::destroy_at (p); // { dg-error "invalidating operation on" }
}

void
b13_multi (ToyVec &a [[not_invalidating]], ToyVec &b)
{
  b.push_back (1);
  a.push_back (2); // { dg-error "invalidating operation on" }
}

struct Helper
{
  int acc = 0;
  void bad_from (ToyVec &src [[not_invalidating]])
  {
    src.push_back (acc); // { dg-error "invalidating operation on" }
  }
};

struct Poly
{
  virtual ~Poly () = default;
};

struct Holder
{
  Poly *p [[owner]] = nullptr;
  void bad_del_poly [[not_invalidating]] () { delete p; } // { dg-error "invalidating operation on" }
};

template <class C>
void
t_bad (C &c [[not_invalidating]])
{
  c.push_back (1); // { dg-error "invalidating operation on" }
}

void
instantiate (ToyVec &v)
{
  t_bad (v);
}
