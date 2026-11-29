// D4324, QoI: with non-default contract options, a constructor whose code
// depends on them is a variant, and so is its complete-object constructor
// alias, renamed with it (and still emitted as an alias of the renamed base
// constructor).  An implicit alias must survive the renaming
// (d4324-contracts-control-object-print-run.C once crashed on one).
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O0" }

template<class T> struct It { T *p; It (T *q) { contract_assert (q != nullptr); p = q; } };
int use (int *q) { It<int> i (q); return *i.p; }

// { dg-final { scan-assembler {_ZN2ItIiEC2EPi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {\.set\s+_ZN2ItIiEC1EPi\.contract_[0-9a-f]{16},\s*_ZN2ItIiEC2EPi\.contract_[0-9a-f]{16}} } }
