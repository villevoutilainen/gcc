// { dg-additional-options "-fmodules-ts -fprofiles-warning=std::invalidation" }
// Warning mode (-fprofiles-warning=) is NOT enforcement and must not satisfy
// [[profiles::require(std::invalidation)]] in importers.

export module profiles_4;
// { dg-module-cmi "profiles_4" }

export int w () { return 1; }
