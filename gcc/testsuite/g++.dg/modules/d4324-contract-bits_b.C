// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
#include <contracts>
import contract_bits;

int local_same (int x) conveyor { return same (x); }	// same is conveyor
int misuse (int x) { return sym (x); }	// { dg-error "declared 'symbolic', may only be used in the condition of a symbolic contract" }
