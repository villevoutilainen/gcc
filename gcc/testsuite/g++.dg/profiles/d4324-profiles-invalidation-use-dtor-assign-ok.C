// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <memory>

struct DT
{
  int *p = nullptr;
  ~DT ();
  DT add (int n) const;
  DT &operator= (DT &&other);
  DT &operator+= (int n)
  {
    // Destroying the temporary returned by add(n) after operator= mutates
    // *this is not a use of that temporary (P4417R0 [profiles.inval.use] p1.4).
    *this = std::no_escape (add (n));
    return *this;
  }
};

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
ok_nontriv_iter_reassign_after_mutation (Box &b)
{
  NonTrivIter it = b.begin ();
  b.push_back (1);
  // Assigning a fresh iterator to an invalidated iterator is allowed.
  it = b.begin ();
  *it = 2;
}

void
ok_nontriv_iter_erase_loop ()
{
  Box b;
  NonTrivIter it = b.begin ();
  while (it != b.end ())
    {
      if (*it == 0)
	it = b.erase (it);
      else
	++it;
    }
}
