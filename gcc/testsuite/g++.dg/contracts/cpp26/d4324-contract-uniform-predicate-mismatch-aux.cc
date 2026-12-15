#include <contracts>

inline int f (int x) pre<std::contracts::mandatory_v> (x > 1) { return x; }

int
other (int x)
{
  return f (x);
}
