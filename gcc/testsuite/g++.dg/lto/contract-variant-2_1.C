// { dg-options "-D_GLIBCXX_NO_ASSERTIONS" }
#include "contract-variant-2.h"
int via_plain (std::vector<int> &v, unsigned i) { return element (v, i); }
