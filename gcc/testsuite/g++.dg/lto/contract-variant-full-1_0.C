// D4324: with -fcontract-variant-mangling=full, two TUs built with the SAME
// contract options but DIFFERENT predicates on inline functions (and virtual
// methods) get distinct per-function Merkle variant symbols -- including for
// callers (g) and COMDAT virtual tables (B) -- so each TU runs its own
// predicate without link-order lottery.  Functions with identical normalized
// predicates (renamed parameter x -> y) still share the exact same symbol.
// { dg-lto-do run }
// { dg-lto-options {{-O1 -std=c++26 -fcontracts -fcontract-variant-mangling=full -fcontract-evaluation-semantic=observe} {-O1 -flto -std=c++26 -fcontracts -fcontract-variant-mangling=full -fcontract-evaluation-semantic=observe}} }
// { dg-require-effective-target hostedlib }

#include <contracts>
#include <cstdlib>

int observed;

void
handle_contract_violation (const std::contracts::contract_violation &)
{
  ++observed;
}

[[gnu::noinline]] inline int
f (int x) pre (x > 0)
{
  return x;
}

[[gnu::noinline]] inline int
g (int x)
{
  return f (x) + 1;
}

[[gnu::noinline]] inline int
same_f (int x) pre (x > 0)
{
  return x + 2;
}

struct B
{
  [[gnu::noinline]] virtual int v (int x) { contract_assert (x > 0); return x; }
  virtual ~B () = default;
};

int via_other (int);
int (*other_same_f_addr ()) (int);

int
main ()
{
  B b;
  B *bp = &b;
  if (g (5) != 6 || bp->v (5) != 5)
    std::abort ();
  // In this TU, 5 > 0 holds: zero violations.
  if (observed != 0)
    std::abort ();

  // In the other TU, predicate is x > 10: both g(5)->f(5) and B::v(5) violate.
  if (via_other (5) != 11)
    std::abort ();
  if (observed != 2)
    std::abort ();

  // Parameter rename (x -> y) produces the same normalized AST hash, so both
  // TUs share the same variant symbol and function address.
  if (&same_f != other_same_f_addr ())
    std::abort ();
  return 0;
}
