// D4324: a default member initializer or default argument is built once
// and spliced into its users.  One that violates only a rule against
// undefined behavior may be used by a side_effect_free function, not by
// a conveyor one; one that violates a rule against side effects by
// neither.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

struct B { int i; };
struct D : B { int j; };

struct U { D *d = static_cast<D *> ((B *) nullptr); };	// a downcast: UB rule only
struct S { int *p = new int; };				// a new-expression: side effect

int ud (D *d = static_cast<D *> ((B *) nullptr)) side_effect_free;
int sd (int *p = new int) side_effect_free;

int a1 () side_effect_free { U u {}; return ud (); }
int a2 () side_effect_free { S s {}; return 0; } // { dg-error "default member initializer for 'S::p', which violates the 'side_effect_free' rules, not permitted in a side_effect_free function or predicate" }
int a3 () side_effect_free { return sd (); } // { dg-error "default argument for 'p' of 'int sd\\(int\\*\\)', which violates the 'side_effect_free' rules, not permitted in a side_effect_free function or predicate" }

int c1 () conveyor { U u {}; return 0; } // { dg-error "default member initializer for 'U::d', which violates the 'conveyor' rules, not permitted in a conveyor function or predicate" }
int c2 () conveyor { return ud (); } // { dg-error "default argument for 'd' of 'int ud\\(D\\*\\)', which violates the 'conveyor' rules" }
int c3 () conveyor { S s {}; return 0; } // { dg-error "default member initializer for 'S::p', which violates the 'conveyor' rules" }
