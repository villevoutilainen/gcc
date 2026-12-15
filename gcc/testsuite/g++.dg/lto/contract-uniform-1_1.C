// { dg-options "-fcontract-evaluation-semantic=ignore" }

#include <contracts>

inline int
f (const int y)
  pre<std::contracts::mandatory_v> (y > 0)
  post<std::contracts::mandatory_v> (res: res > y)
{
  contract_assert<std::contracts::mandatory_v> (y < 100);
  return y + 1;
}

int
via_ignore (int x)
{
  return f (x);
}
