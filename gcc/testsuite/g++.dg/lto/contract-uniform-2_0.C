// D4324: plain non-uniform pre(x > 0) hashes only its CCO type and normalized
// predicate AST, so valid C++26 mixed-mode builds (enforce vs ignore) link
// cleanly under -fcontract-uniform-check=full.
// { dg-lto-do run }
// { dg-lto-options {{-O2 -std=c++26 -fcontracts -fcontract-uniform-check=full} {-O2 -flto -std=c++26 -fcontracts -fcontract-uniform-check=full}} }
// { dg-require-effective-target hostedlib }

inline int
plain_f (int x) pre (x > 0)
{
  return x + 1;
}

int via_ignore (int);

int
main ()
{
  return plain_f (2) + via_ignore (1) - 5;
}
