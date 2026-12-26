// { dg-do compile { target c++14 } }

// Mutual exclusion of [[must_init]] and [[ref_to_uninit]] (both orders):
void both1 (int *p [[must_init]] [[ref_to_uninit]]); // { dg-error "cannot both appertain to the same parameter" }
void both2 (int *p [[ref_to_uninit]] [[must_init]]); // { dg-error "cannot both appertain to the same parameter" }

// First-declaration-in-TU for [[ref_to_uninit]] on function return:
int *f_ret ();
int *f_ret [[ref_to_uninit]] (); // { dg-error "ref_to_uninit\[^\n\]*but its first declaration was not" }

// First-declaration-in-TU for [[ref_to_uninit]] on named & unnamed param:
void f_ru (int *p);
void f_ru (int *p [[ref_to_uninit]]); // { dg-error "not specified for parameter" }

void f_ru_u (int *);
void f_ru_u ([[ref_to_uninit]] int *); // { dg-error "not specified for parameter" }

// First-declaration-in-TU for [[must_init]] on named & unnamed param:
void f_mi (int *p);
void f_mi (int *p [[must_init]]); // { dg-error "not specified for parameter" }

void f_mi_u (int *);
void f_mi_u ([[must_init]] int *); // { dg-error "not specified for parameter" }

// Switching from [[ref_to_uninit]] to [[must_init]] on redeclaration:
void f_switch (int *p [[ref_to_uninit]]);
void f_switch (int *p [[must_init]]); // { dg-error "not specified for parameter" }
