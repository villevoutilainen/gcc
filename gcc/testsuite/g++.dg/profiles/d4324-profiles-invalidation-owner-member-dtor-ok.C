// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

void sink (int *p [[owner]]);

struct PolyBase
{
  virtual ~PolyBase () = default;
};

struct OkSimple
{
  int *p [[owner]];
  ~OkSimple () { delete p; }
};

struct OkVirtual
{
  int *p [[owner]];
  virtual ~OkVirtual () { delete p; }
};

struct OkVirtualPointee
{
  PolyBase *b [[owner]];
  ~OkVirtualPointee () { delete b; }
};

struct OkNullCheck
{
  int *p [[owner]];
  ~OkNullCheck ()
  {
    if (p)
      delete p;
  }
};

struct OkEarlyRet
{
  int *p [[owner]];
  ~OkEarlyRet ()
  {
    if (!p)
      return;
    delete p;
  }
};

struct OkDelThenNull
{
  int *p [[owner]];
  ~OkDelThenNull ()
  {
    delete p;
    p = nullptr;
  }
};

struct OkSink
{
  int *p [[owner]];
  ~OkSink () { sink (p); }
};

struct OkTransfer
{
  int *p [[owner]];
  ~OkTransfer ()
  {
    int *q [[owner]] = p;
    delete q;
  }
};

struct OkDerived : OkSimple
{
  ~OkDerived () {}
};

struct OkArray
{
  int *arr [[owner]];
  ~OkArray () { delete[] arr; }
};
