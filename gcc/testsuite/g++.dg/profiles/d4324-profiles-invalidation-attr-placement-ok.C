// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

struct C
{
  int x = 0;
  void m_repeat [[not_invalidating]] ();
  void m_omit [[not_invalidating]] ();
};

void C::m_repeat [[not_invalidating]] () {}
void C::m_omit () {}

// [[not_invalidating]] on pointer, reference, and class parameters (named & unnamed):
void p_ptr (int *p [[not_invalidating]]);
void p_ptr (int *p) { (void) p; }

void p_ptr2 ([[not_invalidating]] int **);
void p_ptr2 ([[not_invalidating]] int **pp) { (void) pp; }

void p_ref (int &r [[not_invalidating]]);
void p_ref (int &r) { (void) r; }

void p_cls (C c [[not_invalidating]]);
void p_cls (C c) { (void) c; }

// [[owner]] on first declaration, omitted or repeated on definition:
int *make1 [[owner]] ();
int *make1 () { return new int (1); }

int *make2 [[owner]] ();
int *make2 [[owner]] () { return new int (2); }

void take1 (int *p [[owner]]);
void take1 (int *p) { delete p; }

void take2 ([[owner]] int *);
void take2 ([[owner]] int *p) { delete p; }
