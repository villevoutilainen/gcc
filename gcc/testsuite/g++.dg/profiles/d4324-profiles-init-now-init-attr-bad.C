// { dg-do compile { target c++14 } }

[[profiles::enforce(std::init)]];

// [[now_init]] on non-function:
int x [[now_init]] = 0; // { dg-error "only supported on a function declaration" }

// [[now_init]] on function with no [[ref_to_uninit]] / [[must_init]] parameter:
void no_parms [[now_init]] (); // { dg-error "requires at least one parameter" }
void plain_parm [[now_init]] (int *p); // { dg-error "requires at least one parameter" }

// [[now_init]] not on first declaration:
void late_fn (int *p [[ref_to_uninit]]);
void late_fn [[now_init]] (int *p [[ref_to_uninit]]); // { dg-error "now_init\[^\n\]*but its first declaration was not" }

// Caller passing an ALREADY initialized variable to [[now_init]]'s [[ref_to_uninit]] param:
void fill [[now_init]] (int *p [[ref_to_uninit]]);
void
bad_caller ()
{
  int x = 1;
  fill (&x); // { dg-error "must refer to" }
}
