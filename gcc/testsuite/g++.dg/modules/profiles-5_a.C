// { dg-additional-options "-fmodules-ts" }
// Standalone [[profiles::enforce(...)]]; immediately after export module M;
// (even after a global module fragment) also records enforcement in the BMI.

module;
#include "profiles-gmf.h"
export module profiles_5;
// { dg-module-cmi "profiles_5" }
[[profiles::enforce(std::invalidation)]];

export int ok5 (int x) { return x; }
