// P3446R0/P4296R0 Invalidation profile: returning a member or parameter
// pointer where a local variable address was stored MUST be caught as escaping.
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::invalidation)]];

struct QArrayDataPointer {
  int *ptr;
  int *bad () {
    int local = 42;
    ptr = &local; // { dg-error "storing a pointer or object" }
    return ptr; // { dg-error "returning a pointer or container" }
  }
  int *bad_copy () {
    int local = 42;
    ptr = &local; // { dg-error "storing a pointer or object" }
    int *p = ptr;
    return p; // { dg-error "returning a pointer or container" }
  }
};

struct Foo {
  int *ptr;
};

int *bad_param (Foo *f) {
  int local = 42;
  f->ptr = &local; // { dg-error "storing a pointer or object" }
  return f->ptr; // { dg-error "returning a pointer or container" }
}

int *bad_param_copy (Foo *f) {
  int local = 42;
  f->ptr = &local; // { dg-error "storing a pointer or object" }
  int *p = f->ptr;
  return p; // { dg-error "returning a pointer or container" }
}
