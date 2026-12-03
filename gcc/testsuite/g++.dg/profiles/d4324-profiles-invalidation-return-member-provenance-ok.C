// P3446R0/P4296R0 Invalidation profile: returning a member pointer or
// parameter pointer value is recognized as coming from the caller / object,
// not escaping from the local stack frame.
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::invalidation)]];

struct QArrayDataPointer {
  int *ptr;
  int *data () {
    int *p = ptr;
    return p;
  }
};

struct Foo {
  int *ptr;
};

int *get_ptr (Foo *f) {
  return f->ptr;
}

int *get_ptr_copy (Foo *f) {
  int *p = f->ptr;
  return p;
}

int *reassigned_from_param (Foo *f, int *q) {
  f->ptr = q;
  return f->ptr;
}
