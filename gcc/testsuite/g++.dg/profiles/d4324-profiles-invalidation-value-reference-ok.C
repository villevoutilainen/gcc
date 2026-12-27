// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

class [[value]] MyString
{
  char *buf = nullptr;
public:
  MyString ();
  MyString (const char *);
  ~MyString ();
  MyString (const MyString &);
  MyString &operator= (const MyString &);
  MyString &operator= (MyString &&);
  const char *data () const;
};

template <typename T>
class [[value]] MyList
{
  T *buf = nullptr;
public:
  MyList ();
  ~MyList ();
  void append (const T &);
  T &operator[] [[not_invalidating]] (int);
};

class [[reference]] MyStringView
{
  const char *p = nullptr;
public:
  MyStringView (const MyString &);
  MyStringView (const char *);
};

// Unannotated struct containing only [[value]] fields inherits value semantics.
struct Person
{
  MyString name;
  MyList<int> scores;
};

void
ok_value_assign_and_return (MyString &out, MyList<MyString> &list,
			    const MyString &in)
{
  MyString loc ("hi");
  out = in;
  out = loc;
  out = MyString ("tmp");
  list.append (in);
  list.append (loc);
}

MyString
ok_return_value (const char *s)
{
  MyString r (s);
  return r;
}

Person
ok_return_composed_value (const MyString &n)
{
  Person p;
  p.name = n;
  return p;
}
