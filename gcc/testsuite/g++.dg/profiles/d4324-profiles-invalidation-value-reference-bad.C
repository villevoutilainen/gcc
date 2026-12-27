// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

class [[value]] MyString
{
  char *buf = nullptr;
public:
  MyString ();
  MyString (const char *);
  ~MyString ();
  void append (const char *);
  char *data [[not_invalidating]] ();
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
};

// 1. Mutual exclusion & non-class rejection:
struct [[value, reference]] BadBoth { int x; }; // { dg-error "cannot be combined" }
int bad_var [[value]]; // { dg-error "only supported on a class type" }

// 2. [[value]] class cannot contain a [[reference]] member:
struct [[value]] BadContainsRef
{
  MyStringView sv; // { dg-error "cannot contain.*reference.*member" }
};

// 3. Borrowing a temporary [[value]] owning type into a [[reference]] view must
//    STILL be caught:
MyStringView
bad_view_from_temp_value ()
{
  return MyStringView (MyString ("hi")); // { dg-error "returning a pointer or container" }
}

void
bad_store_view_from_local_value (MyStringView &out)
{
  MyString loc ("hi");
  out = MyStringView (loc); // { dg-error "storing a pointer or object" }
}

// 4. [[value]] template instantiated with a pointer or [[reference]] type must
//    STILL be checked for escapes:
void
bad_list_of_pointers (MyList<int *> &out)
{
  int local = 1;
  out.append (&local); // { dg-error "storing a pointer or object" }
}

void
bad_list_of_views (MyList<MyStringView> &out)
{
  MyString loc ("hi");
  out.append (MyStringView (loc)); // { dg-error "storing a pointer or object" }
}

// 5. Cat 1 invalidation on [[value]] containers must STILL be caught:
char
bad_invalidation_on_value_container ()
{
  MyString s ("abc");
  char *p = s.data ();
  s.append ("def");
  return *p; // { dg-error "potentially invalidated" }
}
