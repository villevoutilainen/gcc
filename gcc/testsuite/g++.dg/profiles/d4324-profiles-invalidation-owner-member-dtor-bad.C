// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

struct LeakEmpty
{
  int *p [[owner]];
  ~LeakEmpty () {} // { dg-error "member.*never deleted or passed on" }
};

struct LeakVirtual
{
  int *p [[owner]];
  virtual ~LeakVirtual () {} // { dg-error "member.*never deleted or passed on" }
};

struct LeakBranch
{
  int *p [[owner]];
  bool flag;
  ~LeakBranch () // { dg-error "member.*never deleted or passed on" }
  {
    if (flag)
      delete p;
  }
};

struct DoubleDel
{
  int *p [[owner]];
  ~DoubleDel ()
  {
    delete p;
    delete p; // { dg-error "consumed again here" }
  }
};

struct ReadAfterDel
{
  int *p [[owner]];
  ~ReadAfterDel ()
  {
    delete p;
    *p = 1; // { dg-error "is read here, after possibly already being consumed" }
  }
};

struct OverwriteNull
{
  int *p [[owner]];
  ~OverwriteNull ()
  {
    p = nullptr; // { dg-error "reassigned here, discarding a not-yet-consumed" }
  }
};

struct TransferLeak
{
  int *p [[owner]];
  ~TransferLeak ()
  {
    int *q [[owner]] = p; // { dg-error "pointer.*never deleted or passed on" }
    (void) q;
  }
};

struct SelfStore
{
  int *p [[owner]];
  ~SelfStore () // { dg-error "member.*never deleted or passed on" }
  {
    p = p; // { dg-error "reassigned here, discarding a not-yet-consumed" }
  }
};

struct TwoMembers
{
  int *a [[owner]];
  int *b [[owner]];
  ~TwoMembers () // { dg-error "member.*TwoMembers::b.*never deleted or passed on" }
  {
    delete a;
  }
};
