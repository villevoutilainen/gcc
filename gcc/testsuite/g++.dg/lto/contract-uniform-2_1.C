// { dg-options "-fcontract-evaluation-semantic=ignore" }

inline int
plain_f (int y) pre (y > 0)
{
  return y + 1;
}

int
via_ignore (int x)
{
  return plain_f (x);
}
