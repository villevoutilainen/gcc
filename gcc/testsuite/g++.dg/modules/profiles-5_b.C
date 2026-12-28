// { dg-additional-options "-fmodules-ts" }

import profiles_5 [[profiles::require(std::invalidation)]];
import profiles_5 [[profiles::enforce(std::init)]]; // { dg-error "cannot appear on a module import" }

int use5 () { return ok5 (1); }
