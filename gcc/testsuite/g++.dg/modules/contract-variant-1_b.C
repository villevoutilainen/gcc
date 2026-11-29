// { dg-additional-options "-fmodules -fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=ignore -O1" }
// { dg-require-effective-target c++26 }
// D4324, QoI: f and g, defined in M (built with observe), get M's suffix
// (the one d4324-contract-variant-same-options.C shows for observe); h,
// defined here, and t<int>, instantiated here, are compiled with ignore
// and get its suffix.
import M;

[[gnu::noinline]] inline int h (int x) { return f (x); }
int use (int x) { return f (x) + g (x) + t (x) + h (x); }

// { dg-final { scan-assembler {_ZW1M1fi\.contract_0cdd4360460aa121:} } }
// { dg-final { scan-assembler {_ZW1M1gi\.contract_0cdd4360460aa121:} } }
// { dg-final { scan-assembler {_Z1hi\.contract_0087898c2416ade4:} } }
// { dg-final { scan-assembler {_ZW1M1tIiET_S1_\.contract_0087898c2416ade4:} } }
