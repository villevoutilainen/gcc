// { dg-do compile { target c++14 } }

[[profiles::enforce(std::init)]];

int *alloc1 [[ref_to_uninit]] ();
int *alloc1 () { return nullptr; }

int *alloc2 [[ref_to_uninit]] ();
int *alloc2 [[ref_to_uninit]] () { return nullptr; }

void fill1 (int *p [[must_init]]);
void fill1 (int *p) { *p = 1; }

void fill2 ([[must_init]] int *);
void fill2 ([[must_init]] int *p) { *p = 2; }

void pass1 (int *p [[ref_to_uninit]]);
void pass1 (int *p) { fill1 (p); }
