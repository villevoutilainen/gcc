// { dg-additional-options "-fmodules-ts" }

import profiles_3 [[profiles::require(std::init), profiles::require(std::invalidation)]];

int run_v () { return make_v (); }
