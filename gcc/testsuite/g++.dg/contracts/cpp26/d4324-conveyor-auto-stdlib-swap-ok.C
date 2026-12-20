// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -D_GLIBCXX_CONVEYOR_ASSERTIONS" }

#include <utility>
#include <concepts>
#include <tuple>
#include <string_view>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <valarray>
#include <forward_list>
#include <mdspan>

bool
test_int (int a, int b) conveyor
{
  if (a > b)
    std::swap (a, b);
  return a <= b;
}

void
test_c_array (int (&a)[4], int (&b)[4]) conveyor
{
  std::swap (a, b);
}

void
test_ranges_swap (int a, int b) conveyor
{
  std::ranges::swap (a, b);
}

void
test_ranges_swap_array (int (&a)[4], int (&b)[4]) conveyor
{
  std::ranges::swap (a, b);
}

void
test_pair (std::pair<int, double> &a, std::pair<int, double> &b) conveyor
{
  std::swap (a, b);
  a.swap (b);
}

void
test_tuple (std::tuple<int, double, char> &a,
	    std::tuple<int, double, char> &b) conveyor
{
  std::swap (a, b);
  a.swap (b);
}

void
test_tuple0 (std::tuple<> &a, std::tuple<> &b) conveyor
{
  std::swap (a, b);
  a.swap (b);
}

void
test_tuple2 (std::tuple<int, double> &a, std::tuple<int, double> &b) conveyor
{
  std::swap (a, b);
  a.swap (b);
}

void
test_string_view (std::string_view &a, std::string_view &b) conveyor
{
  a.swap (b);
  std::swap (a, b);
}

void
test_unique_ptr (std::unique_ptr<int> &a, std::unique_ptr<int> &b) conveyor
{
  std::swap (a, b);
  a.swap (b);
}

void
test_shared_weak_ptr (std::shared_ptr<int> &a, std::shared_ptr<int> &b,
		      std::weak_ptr<int> &wa, std::weak_ptr<int> &wb) conveyor
{
  std::swap (a, b);
  a.swap (b);
  std::swap (wa, wb);
  wa.swap (wb);
}

void
test_locks (std::unique_lock<std::mutex> &a, std::unique_lock<std::mutex> &b,
	    std::shared_lock<std::shared_mutex> &sa,
	    std::shared_lock<std::shared_mutex> &sb) conveyor
{
  std::swap (a, b);
  a.swap (b);
  std::swap (sa, sb);
  sa.swap (sb);
}

void
test_valarray (std::valarray<int> &a, std::valarray<int> &b) conveyor
{
  a.swap (b);
}

void
test_forward_list (std::forward_list<int> &a,
		   std::forward_list<int> &b) conveyor
{
  std::swap (a, b);
  a.swap (b);
}

void
test_mdspan (std::mdspan<int, std::dextents<int, 1>> &a,
	     std::mdspan<int, std::dextents<int, 1>> &b) conveyor
{
  using std::swap;
  swap (a, b);
}

struct NonConveyor
{
  int v;
  NonConveyor (NonConveyor &&o) : v (o.v) { extern void side (); side (); }
  NonConveyor &operator= (NonConveyor &&o)
  {
    extern void side ();
    side ();
    v = o.v;
    return *this;
  }
};

void
test_non_conveyor_ordinary (NonConveyor &a, NonConveyor &b)
{
  std::swap (a, b);
  std::ranges::swap (a, b);
}
