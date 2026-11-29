// D4324, QoI: with -fcontract-variant-mangling and non-default contract
// options, an explicit instantiation declaration is honoured where that
// makes no difference: a specialization whose code does not depend on the
// options keeps referring to the explicit instantiation definition
// elsewhere, under its plain name, and is not emitted here.  One whose code
// does is emitted here after all, as a variant with vague linkage (the
// definition elsewhere may have been built with other options): its body
// is instantiated to find out.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O0" }

template<class T> struct X
{
  int m (T t) { contract_assert (t > 0); return t; }
  int plain (T t) { return t + 1; }
  X (T t) : v (t) { contract_assert (t > 0); }
  T v;
};
extern template struct X<int>;
template<class T> int fm (T t) { contract_assert (t > 0); return t; }
template<class T> int fplain (T t) { return t + 2; }
extern template int fm<int> (int);
extern template int fplain<int> (int);
int use (int i) { X<int> x (i); return x.m (1) + x.plain (1) + fm (1) + fplain (1); }

// Dependent: emitted here, renamed, in a COMDAT group.
// { dg-final { scan-assembler {_ZN1XIiE1mEi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z2fmIiEiT_\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZN1XIiEC2Ei\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {comdat} } }
// Independent: called by its plain name, not emitted.
// { dg-final { scan-assembler {call\s+_ZN1XIiE5plainEi\n} } }
// { dg-final { scan-assembler {call\s+_Z6fplainIiEiT_\n} } }
// { dg-final { scan-assembler-not {_ZN1XIiE5plainEi:} } }
// { dg-final { scan-assembler-not {_Z6fplainIiEiT_:} } }
// { dg-final { scan-assembler-not {_ZN1XIiE5plainEi\.contract_} } }
