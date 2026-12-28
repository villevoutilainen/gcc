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

// 1. Safe order: Edit declared BEFORE Label -> ~Label() runs before ~Edit().
void
ok_safe_order_value ()
{
  Edit e;
  Label l;
  l.setBuddy (&e);
}

// 2. Safe order: Edit declared BEFORE unique_ptr<Label> -> ~unique_ptr() runs before ~Edit().
void
ok_safe_order_uptr ()
{
  Edit e;
  auto l = std::make_unique<Label> ();
  l->setBuddy (&e);
}

// 3. Trivial-destructor pointer declared before x -> no destructor runs after ~x.
void
ok_trivial_ptr_before_local ()
{
  int *p = nullptr;
  int x = 42;
  p = &x;
  (void) p;
}
