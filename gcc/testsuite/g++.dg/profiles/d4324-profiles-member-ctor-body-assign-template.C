// P4222 Initialization profile, S5.1: a class template's constructor is
// checked per instantiation.  Its own definition never reaches the
// front-end check -- finish_mem_initializers stores a CTOR_INITIALIZER
// in the body while the template is parsed, and emit_mem_initializers
// runs when the constructor is instantiated, which is where the check
// is deferred and answered (ip_check_deferred_member_initialization).
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

template <class T> struct AssignedInTemplateBody {
  int *p;
  AssignedInTemplateBody () { p = nullptr; }
};

template <class T> struct AssignedInTemplateLoop {
  int *p;
  AssignedInTemplateLoop () { for (int i = 0; i != 1; ++i) p = nullptr; }
};

template <class T> struct NeverAssigned {
  int *p;
  NeverAssigned () {}	// { dg-error "does not initialize member" }
};

template <class T> struct OneBranchOnly {
  int *p;
  OneBranchOnly (bool b) { if (b) p = nullptr; }	// { dg-error "does not initialize member" }
};

template <class T> struct MemberTemplate {
  template <class U> struct Inner {
    int *q;
    Inner () {}		// { dg-error "does not initialize member" }
  };
};

void instantiate (bool b)
{
  AssignedInTemplateBody<int> a;
  AssignedInTemplateLoop<int> c;
  NeverAssigned<int> d;
  OneBranchOnly<int> e (b);
  MemberTemplate<int>::Inner<int> f;
}
