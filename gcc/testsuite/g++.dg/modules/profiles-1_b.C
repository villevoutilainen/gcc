// { dg-additional-options "-fmodules-ts -Wno-return-local-addr" }
// Module implementation unit automatically inherits [[profiles::enforce(std::invalidation)]]
// from profiles_1's primary module interface BMI.

module profiles_1;

int *
impl_bad ()
{
  int x = 1;
  return &x; // { dg-error "returning a pointer or reference to a local" }
}
