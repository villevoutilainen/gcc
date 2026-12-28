// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Edit {};

struct Label
{
  Edit *b = nullptr;
  Label () = default;
  explicit Label (Edit *e) : b (e) {}
  void setBuddy (Edit *e) { b = e; }
  void inspect (Edit *e) const { (void) e; }
};

// 1. Dynamic Label holding &local but deleted before local dies — safe!
void
ok_local_delete ()
{
  Label *l [[owner]] = new Label;
  Edit e;
  l->setBuddy (&e);
  delete l;
}

// 2. Clean heap allocation returned with no local pointer stored.
[[owner]] Label *
ok_return_clean ()
{
  Label *l [[owner]] = new Label;
  l->b = nullptr;
  return l;
}

// 3. Const call passing &local does not mutate *l.
[[owner]] Label *
ok_const_call_with_local ()
{
  Label *l [[owner]] = new Label;
  Edit e;
  l->inspect (&e);
  return l;
}

// 4. Scalar heap allocation with local int stored is safe.
[[owner]] int *
ok_scalar_heap ()
{
  int x = 42;
  int *p [[owner]] = new int;
  *p = x;
  return p;
}

// 5. Rebinding l to a fresh allocation after deleting the tainted one.
[[owner]] Label *
ok_rebind_after_delete ()
{
  Label *l [[owner]] = new Label;
  Edit e;
  l->setBuddy (&e);
  delete l;
  l = new Label;
  return l;
}
