// D4324: a side_effect_free function may call side_effect_free and
// conveyor functions; a conveyor function may call only conveyor
// ones, side_effect_free carrying no guarantee against UB.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

int sef (int x) side_effect_free;
int conv (int x) conveyor;
int plain (int x); // { dg-message "declared here" }

int a1 (int x) side_effect_free { return sef (x) + conv (x); }
int a3 (int x) side_effect_free { return plain (x); } // { dg-error "call to 'int plain\\(int\\)', which is not declared 'side_effect_free' or 'conveyor', not permitted in a side_effect_free function or predicate" }

int c1 (int x) conveyor { return sef (x); } // { dg-error "call to 'int sef\\(int\\)', which is not declared 'conveyor', not permitted in a conveyor function or predicate" }
// { dg-message "'int sef\\(int\\)' declared here" "" { target *-*-* } 7 }
// { dg-message "a 'side_effect_free' function carries no guarantee that it is free of undefined behavior" "" { target *-*-* } 7 }

int a4 (int (*fp) (int), int x) side_effect_free { return fp (x); } // { dg-error "call through a function pointer or pointer to member function not permitted in a side_effect_free function or predicate" }

// Ordinary code may call side_effect_free functions.
int o (int x) { return sef (x) + a1 (x); }
