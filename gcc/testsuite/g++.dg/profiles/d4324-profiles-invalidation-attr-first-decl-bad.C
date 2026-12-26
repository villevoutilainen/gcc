// { dg-do compile { target c++14 } }

struct S
{
  void m1 ();
  void m2 ();
  void m3 (int *p);
};

// Member function [[not_invalidating]] added on out-of-line definition:
void S::m1 [[not_invalidating]] () {} // { dg-error "not_invalidating\[^\n\]*but its first declaration was not" }

// Free function parameter [[not_invalidating]] added on redeclaration:
void f_param (int *p);
void f_param (int *p [[not_invalidating]]); // { dg-error "not specified for parameter" }

// Unnamed parameter [[not_invalidating]] added on redeclaration:
void f_unnamed (int *);
void f_unnamed ([[not_invalidating]] int *); // { dg-error "not specified for parameter" }

// Free function return [[owner]] added on redeclaration:
int *f_ret ();
int *f_ret [[owner]] (); // { dg-error "owner\[^\n\]*but its first declaration was not" }

// Parameter [[owner]] added on redeclaration (named and unnamed):
void f_owner_p (int *p);
void f_owner_p (int *p [[owner]]); // { dg-error "not specified for parameter" }

void f_owner_u (int *);
void f_owner_u ([[owner]] int *); // { dg-error "not specified for parameter" }

// Member function parameter [[owner]] added on out-of-line definition:
void S::m3 (int *p [[owner]]) { delete p; } // { dg-error "not specified for parameter" }

// Plain non-pointer/non-reference scalar parameter still rejected:
void bad_scalar (int x [[not_invalidating]]); // { dg-error "only supported on a parameter of pointer, reference, or class type" }
