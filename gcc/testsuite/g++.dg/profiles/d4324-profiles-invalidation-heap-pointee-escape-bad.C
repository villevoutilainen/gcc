// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Edit {};

struct Label
{
  Edit *b = nullptr;
  Label () = default;
  explicit Label (Edit *e) : b (e) {}
  void setBuddy (Edit *e) { b = e; }
};

Label *g_label [[owner]] = nullptr;

// 1. Mutating member call storing &local into heap Label, then returning it.
[[owner]] Label *
bad_return_raw_method ()
{
  Label *l [[owner]] = new Label;
  Edit e;
  l->setBuddy (&e);
  return l; // { dg-error "returning a pointer or container" }
}

// 2. Direct field store of &local into heap Label, then returning it.
[[owner]] Label *
bad_return_raw_field ()
{
  Label *l [[owner]] = new Label;
  Edit e;
  l->b = &e;
  return l; // { dg-error "returning a pointer or container" }
}

// 3. Constructor taking &local in new-expression, then returning it.
[[owner]] Label *
bad_return_new_ctor_arg ()
{
  Edit e;
  Label *l [[owner]] = new Label (&e);
  return l; // { dg-error "returning a pointer or container" }
}

// 4. Heap pointer-to-pointer storing &local, then returning it.
[[owner]] int **
bad_return_ptr_to_ptr ()
{
  int x = 1;
  int **pp [[owner]] = new int *;
  *pp = &x;
  return pp; // { dg-error "returning a pointer or container" }
}

// 5. Storing tainted heap Label into a global pointer.
void
bad_store_global ()
{
  Label *l [[owner]] = new Label;
  Edit e;
  l->setBuddy (&e);
  g_label = l; // { dg-error "storing a pointer or object" }
}
