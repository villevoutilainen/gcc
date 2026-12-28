// { dg-additional-options "-fmodules-ts -fprofiles-enforce=std::invalidation" }
// Global module fragment + module-decl [[profiles::enforce(std::init)]] + CLI
// -fprofiles-enforce=std::invalidation all stream into the BMI.

module;
struct GmfType { int v; };
export module profiles_3 [[profiles::enforce(std::init)]];
// { dg-module-cmi "profiles_3" }

export int make_v () { int x = 7; return x; }
