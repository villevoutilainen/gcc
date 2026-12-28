// { dg-additional-options "-fmodules-ts" }
// Importer requiring std::invalidation succeeds against profiles_1.

import profiles_1 [[profiles::require(std::invalidation)]];

int *
use_it (int *p)
{
  return safe_id (p);
}
