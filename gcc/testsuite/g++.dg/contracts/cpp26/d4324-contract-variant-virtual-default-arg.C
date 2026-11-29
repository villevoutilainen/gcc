// D4324, QoI: with -fcontract-variant-mangling, a virtual call of a
// function with contracts, spliced into an inline function from a default
// argument or a default member initializer, makes that function a variant:
// translation units with other options may check the contracts at that
// call.  This translation unit's ignore checks nothing there, so only the
// call itself shows the dependence.  A virtual call of a function without
// contracts does not.  Contracts on virtual functions need control
// objects.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-variant-mangling -fcontract-evaluation-semantic=ignore -O1" }

#include <contracts>

struct V
{
  virtual int v (int x) pre (x > 0) { return x; }
  virtual int w (int x) { return x; }
};
extern V &gv;

[[gnu::noinline]] inline int k (int y = gv.v (1)) { return y; }
[[gnu::noinline]] inline int kk () { return k (); }

[[gnu::noinline]] inline int kw (int y = gv.w (1)) { return y; }
[[gnu::noinline]] inline int kkw () { return kw (); }

struct S { int m = gv.v (1); [[gnu::noinline]] S () {} };

int use () { S s; return kk () + kkw () + s.m; }

// { dg-final { scan-assembler {_Z2kkv\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZN1SC2Ev\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z1ki:} } }
// { dg-final { scan-assembler {_Z3kkwv:} } }
// { dg-final { scan-assembler-not {_Z3kkwv\.contract_} } }
