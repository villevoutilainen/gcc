// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct NonTrivIter
{
  int *p = nullptr;
  NonTrivIter () = default;
  ~NonTrivIter ();
  NonTrivIter (const NonTrivIter &);
  NonTrivIter &operator= (const NonTrivIter &);
  NonTrivIter &operator= (NonTrivIter &&);
  int &operator* () const;
  bool operator!= (const NonTrivIter &) const;
  void operator++ ();
};

struct Box
{
  int *buf = nullptr;
  NonTrivIter begin [[not_invalidating]] ();
  NonTrivIter end [[not_invalidating]] ();
  NonTrivIter erase (NonTrivIter);
  void push_back (int);
};

void
bad_copy_from_invalidated_rhs (Box &b)
{
  NonTrivIter it1 = b.begin ();
  NonTrivIter it2 = b.begin ();
  b.push_back (1);
  // Assigning TO it2 is fine, but reading invalidated it1 on the RHS is not!
  it2 = it1; // { dg-error "potentially invalidated" }
}

void
bad_second_iter_across_erase_loop ()
{
  Box b;
  NonTrivIter other = b.begin ();
  NonTrivIter it = b.begin ();
  while (it != b.end ())
    {
      if (*it == 0)
	it = b.erase (it);
      else
	++it;
    }
  *other = 5; // { dg-error "potentially invalidated" }
}

void
bad_mutate_after_rebind (Box &b1, Box &b2)
{
  NonTrivIter it2 = b2.begin ();
  NonTrivIter it = b1.begin ();
  it = it2; // it is now bound to b2
  b2.push_back (1);
  *it = 9; // { dg-error "potentially invalidated" }
}
