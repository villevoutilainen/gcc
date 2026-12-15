#include <contracts>

struct cco_b : std::contracts::mandatory {};
inline constexpr cco_b b_v{};

inline int f (int x) pre<b_v> (x > 0) { return x; }

int
other (int x)
{
  return f (x);
}
