// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Elem {};

struct List
{
  Elem **d = nullptr;
  Elem *const &at (long i) const noexcept { return d[i]; }
};

struct Rect
{
  int x, y, w, h;
};

struct BaseLayout
{
  void *opaque = nullptr;
  void setGeometry (const Rect &r);
};

struct Holder : BaseLayout
{
  List m_engines;
  Holder *d = nullptr;

  // 1. Returning pointer read via const T& accessor on member of *this.
  Elem *engine (int i) const { return m_engines.at (i); }

  // 2. Returning pointer read via const T& accessor through pointer member d->.
  Elem *indirect_engine (int i) const { return d->m_engines.at (i); }

  // 3. Storing pointer read via list.at(i) in a loop.
  void loop (int n)
  {
    for (int i = 0; i < n; ++i)
      {
	Elem *box = m_engines.at (i);
	(void) box;
      }
  }

  // 4. Forwarding a pointer-free const T& parameter to a void mutating call.
  void setGeometry (const Rect &r) { BaseLayout::setGeometry (r); }
};

// 5. Accessor on plain non-const reference parameter.
Elem *
ok_from_ref_param (List &list, int i)
{
  return list.at (i);
}
