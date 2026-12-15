// D4324: mandatory_v opts into require_uniform_semantics and always computes
// enforce, so two TUs with different global evaluation semantics and renamed
// parameter / postcondition-result identifiers share the same COMDAT guard
// hash and link and run cleanly at both -O2 and -O2 -flto.
// { dg-lto-do run }
// { dg-lto-options {{-O2 -std=c++26 -fcontracts -fcontract-control-objects} {-O2 -flto -std=c++26 -fcontracts -fcontract-control-objects}} }
// { dg-require-effective-target hostedlib }

#include <contracts>

inline int
f (const int x)
  pre<std::contracts::mandatory_v> (x > 0)
  post<std::contracts::mandatory_v> (r: r > x)
{
  contract_assert<std::contracts::mandatory_v> (x < 100);
  return x + 1;
}

int via_ignore (int);

int
main ()
{
  return f (3) + via_ignore (4) - 9;
}
