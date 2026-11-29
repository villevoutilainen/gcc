// { dg-options "-fcontract-evaluation-semantic=observe" }
#include "contract-variant-1.h"
int via_observe (int x) { return all (x); }
