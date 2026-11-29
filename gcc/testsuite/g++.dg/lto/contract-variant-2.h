// Shared by contract-variant-2_*.C: an inline function calling
// std::vector's operator[], both emitted out of line at -O0.
#include <vector>
inline int element (std::vector<int> &v, unsigned i) { return v[i]; }
int via_plain (std::vector<int> &v, unsigned i);
int via_hardened (std::vector<int> &v, unsigned i);
