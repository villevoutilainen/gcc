// std::invalidation: the mutated-since dataflow must reach a fixpoint
// when different mutations reach a loop.  A value bound in a loop by a
// non-const member call (a mutation of 'this') is followed by mutations
// of several different members; the per-block witness (which mutated
// decl broke the proof) used to flip between 'this' and a member every
// round, and the compiler never finished.  Reduced from qtbase's
// QDBusMetaObjectGenerator::parseMethods.  The warnings themselves are
// right: findType may change 'args' while the loop iterates over it.
// { dg-do compile { target c++17 } }
// { dg-options "-O2 -fprofiles-warning=std::invalidation" }

[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <vector>

struct Type { int id; std::vector<char> name; };

struct Method
{
  std::vector<int> inputTypes, outputTypes;
  std::vector<std::vector<char>> parameterNames;
};

struct Gen
{
  std::vector<std::vector<int>> args;
  std::vector<Method> methods;

  Type findType (int a, int i);

  void parseMethods ()
  {
    for (const std::vector<int> &m : args) // { dg-warning "potentially invalidated" }
      {
	Method mm;
	std::vector<char> prototype;
	bool ok = true;
	for (unsigned i = 0; i < m.size (); ++i)
	  {
	    Type type = findType (m[i], i);
	    if (type.id == 0)
	      {
		ok = false;
		break;
	      }
	    mm.inputTypes.push_back (type.id);
	    mm.parameterNames.push_back (type.name); // { dg-warning "storing a pointer or object" }
	    prototype.push_back (',');
	  }
	if (!ok)
	  continue;
	for (unsigned i = 0; i < m.size (); ++i)
	  {
	    Type type = findType (m[i], i);
	    if (type.id == 0)
	      {
		ok = false;
		break;
	      }
	    mm.outputTypes.push_back (type.id);
	    if (i != 0)
	      {
		mm.parameterNames.push_back (type.name); // { dg-warning "storing a pointer or object" }
		prototype.push_back ('&');
	      }
	  }
	if (!ok)
	  continue;
	methods.push_back (mm); // { dg-warning "storing a pointer or object" }
      }
  }
};
