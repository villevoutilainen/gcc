// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <memory>

struct Edit {};

struct Label
{
  Edit *b = nullptr;
  ~Label ();
  void setBuddy (Edit *e) { b = e; }
};

// 1. Buggy order: Label declared BEFORE Edit -> ~Edit() runs BEFORE ~Label()!
void
bad_order_value_method ()
{
  Label l;
  Edit e;
  l.setBuddy (&e); // { dg-error "storing a pointer or object" }
}

// 2. Buggy order: direct field write into non-trivial-dtor Label declared before Edit.
void
bad_order_value_field ()
{
  Label l;
  Edit e;
  l.b = &e; // { dg-error "storing a pointer or object" }
}

// 3. Buggy order: unique_ptr<Label> declared BEFORE Edit -> ~Edit() runs BEFORE ~unique_ptr()!
void
bad_order_uptr_method ()
{
  auto l = std::make_unique<Label> ();
  Edit e;
  l->setBuddy (&e); // { dg-error "storing a pointer or object" }
}

// 4. Buggy order: direct field write through unique_ptr<Label> declared before Edit.
void
bad_order_uptr_field ()
{
  auto l = std::make_unique<Label> ();
  Edit e;
  l->b = &e; // { dg-error "storing a pointer or object" }
}
