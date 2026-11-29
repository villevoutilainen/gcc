// { dg-options "-D_GLIBCXX_ASSERTIONS" }
#include "contract-variant-2.h"
int via_hardened (std::vector<int> &v, unsigned i) { return element (v, i); }
