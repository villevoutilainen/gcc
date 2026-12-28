// { dg-additional-options "-fmodules-ts" }

import profiles_4 [[profiles::require(std::invalidation)]]; // { dg-error "does not enforce profile 'std::invalidation'" }

int use_w () { return w (); }
