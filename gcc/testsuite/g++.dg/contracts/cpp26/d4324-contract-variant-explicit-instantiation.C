// D4324, QoI: with -fcontract-variant-mangling and non-default contract
// options, a function of an explicit instantiation definition whose code
// depends on them is a variant, and keeps its plain symbol too, as an alias
// of the variant: other translation units' explicit instantiation
// declarations refer to it by that name.  So does the virtual table of an
// explicitly instantiated class referring to variants.  A function whose
// code does not depend on the options keeps just its plain symbol.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O0" }

template<class T> struct X
{
  int m (T t) { contract_assert (t > 0); return t; }
  int plain (T t) { return t + 1; }
  virtual int v (T t) { contract_assert (t > 0); return t; }
};
template struct X<int>;

// { dg-final { scan-assembler {_ZN1XIiE1mEi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {\.set\s+_ZN1XIiE1mEi,\s*_ZN1XIiE1mEi\.contract_[0-9a-f]{16}} } }
// { dg-final { scan-assembler {\.set\s+_ZTV1XIiE,\s*_ZTV1XIiE\.contract_[0-9a-f]{16}} } }
// { dg-final { scan-assembler {_ZN1XIiE5plainEi:} } }
// { dg-final { scan-assembler-not {_ZN1XIiE5plainEi\.contract_} } }
