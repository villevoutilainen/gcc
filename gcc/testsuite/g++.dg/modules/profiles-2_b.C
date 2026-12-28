// { dg-additional-options "-fmodules-ts" }
// Requiring a profile the imported module did not enforce must error.

import profiles_2 [[profiles::require(std::invalidation)]]; // { dg-error "does not enforce profile 'std::invalidation'" }

int g () { return f (); }
