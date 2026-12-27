// { dg-do compile { target c++17 } }

[[profiles::enforce(std::init)]];

union UninitUnion
{
  int a;
  double b;
  UninitUnion () {} // { dg-error "constructor does not initialize member" }
};

struct HasUninitUnion
{
  HasUninitUnion () = default; // { dg-error "constructor does not initialize member" }
  union
  {
    int x;
    double y;
  };
  int count = 0;
};

void
bad_new_with_uninit_union ()
{
  // Neither x nor y has an NSDMI, so new yields [[ref_to_uninit]].
  HasUninitUnion *p = new HasUninitUnion; // { dg-error "ref_to_uninit" }
  (void) p;
}
