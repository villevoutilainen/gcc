// { dg-do compile { target c++14 } }

[[profiles::enforce(std::init)]];

struct AnonUnionMissingBranch
{
  union
  {
    int a;
    float b;
  };
  AnonUnionMissingBranch (bool c) // { dg-error "constructor does not initialize member" }
  {
    if (c)
      a = 1;
  }
};

struct AnonUnionReadBeforeInit
{
  union
  {
    int a;
    float b;
  };
  int copy;
  AnonUnionReadBeforeInit () // { dg-error "constructor does not initialize member" }
  {
    copy = a;
    a = 0;
  }
};

struct Pair { int x; int y; };

struct UnionPartialStructField
{
  union
  {
    Pair p;
    int z;
  };
  // Writing only p.x leaves p.y uninitialized — must NOT cure the union.
  UnionPartialStructField () // { dg-error "constructor does not initialize member" }
  {
    p.x = 1;
  }
};
