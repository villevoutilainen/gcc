// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];

#include <memory>

struct AnonUnionOk
{
  union
  {
    int a;
    float b;
  };
  AnonUnionOk () { a = 0; }
  AnonUnionOk (bool c)
  {
    if (c)
      a = 1;
    else
      b = 2.0f;
  }
};

struct NamedUnionOk
{
  union U
  {
    int x;
    double y;
  } u;
  NamedUnionOk () { u.x = 42; }
};

struct NestedAnonUnionOk
{
  union
  {
    union
    {
      int a;
      short s;
    };
    long l;
  };
  NestedAnonUnionOk () { a = 7; }
};

struct Pair { int x; int y; };

struct UnionWholeStructOk
{
  union
  {
    Pair p;
    int z;
  };
  UnionWholeStructOk (Pair q) { p = q; }
  UnionWholeStructOk (int) { std::construct_at (&p, Pair{ 3, 4 }); }
};
