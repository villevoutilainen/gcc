// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];

#include <memory>

struct X
{
  int m;
  ~X ();
};

// P4416R0 [profiles.init.life] Example 1: k(X* p [[ref_to_uninit]])
void
bad_double_construct_destroy (X *p [[ref_to_uninit]])
{
  std::construct_at (p, X{ 1 });
  std::construct_at (p, X{ 2 }); // { dg-error "already be initialized" }
  std::destroy_at (p);
  std::destroy_at (p); // { dg-error "already be uninitialized" }
}

// Double construct on an already-initialized local:
void
bad_construct_initialized ()
{
  X x{ 1 };
  std::construct_at (&x, X{ 2 }); // { dg-error "already be initialized" }
}

// Destroy on a [[ref_to_uninit]] pointer before any construction:
void
bad_destroy_uninit_param (X *p [[ref_to_uninit]])
{
  std::destroy_at (p); // { dg-error "already be uninitialized" }
}

// Explicit dtor twice:
void
bad_explicit_double_dtor (X *p [[ref_to_uninit]])
{
  std::construct_at (p, X{ 1 });
  p->~X ();
  p->~X (); // { dg-error "already be uninitialized" }
}

// Indeterminate state (conditional construct) into construct_at / destroy_at:
void
bad_indet_construct (X *p [[ref_to_uninit]], bool b)
{
  if (b)
    std::construct_at (p, X{ 1 });
  std::construct_at (p, X{ 2 }); // { dg-error "already be initialized" }
}

void
bad_indet_destroy (X *p [[ref_to_uninit]], bool b)
{
  if (b)
    std::construct_at (p, X{ 1 });
  std::destroy_at (p); // { dg-error "already be uninitialized" }
}

// Destroyed non-trivially destructible local left uninitialized at scope exit:
void
bad_scope_exit_after_destroy ()
{
  X x{ 1 }; // { dg-error "may be uninitialized at scope exit" }
  std::destroy_at (&x);
}

// Destroyed on one branch, left uninitialized at scope exit:
void
bad_branch_destroy_exit (bool b)
{
  X x{ 1 }; // { dg-error "may be uninitialized at scope exit" }
  if (b)
    std::destroy_at (&x);
}

// Read after destroy_at:
int
bad_read_after_destroy ()
{
  int x = 1;
  std::destroy_at (&x);
  return x; // { dg-error "read while uninitialized after destruction" }
}

// P4416R0 [profiles.init.life] Example 1: h(bool b)
void
bad_uninit_nontriv_branch (bool b)
{
  X x [[uninit]];
  if (b)
    std::construct_at (&x, X{ 1 });
} // { dg-error "address of.*before it is provably initialized" }
