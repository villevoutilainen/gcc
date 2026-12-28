/* P3446R0 Invalidation profile, refined by P4296R0's "Default-Deny +
   Provable-Whitelist" strategy -- GIMPLE-level checker for Phase 7b's
   Positive Rules #0 and #1.

   Copyright (C) 2026 Free Software Foundation, Inc.

This file is part of GCC.

GCC is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 3, or (at your option)
any later version.

GCC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with GCC; see the file COPYING3.  If not see
<http://www.gnu.org/licenses/>.  */

/* Phase 7a (decl2.cc/init.cc/call.cc/decl.cc/typeck.cc) already
   implements P4296R0's own "Negative Baseline" for the constructs it
   scoped there (delete of a non-owning pointer, placement new,
   explicit destructor calls, user-defined allocators, reinterpret_cast
   to pointer, and an unconditional ban on every pointer dereference).
   This file adds the OTHER half of the Negative Baseline P4296R0
   describes -- "ANY pointer is invalidated by mutation of ANY
   container" -- together with the first two "Positive Rules" (S7.6)
   that narrow it back down, since shipping the Negative Baseline half
   here without any Positive Rule at all would make every container
   iterator use flag, which is not a useful increment on its own.

   Rule #0 ("Unrelated Types don't Interact", S7.6.1): mutating an
   object of one class can never invalidate a value belonging to a
   class from a genuinely different, unrelated family.  Implemented in
   ip_types_provably_unrelated_p below via each type's underlying class
   TEMPLATE (not the literal field-layout recursion the paper's own
   S7.6.1 describes) -- a deliberately narrower, but easier to verify
   and equally sound, stand-in: two different class templates (or two
   unrelated, non-template classes) can be proven not to alias.  Two
   DIFFERENT specializations of the SAME template (e.g. vector<int> and
   vector<double>) can ALSO be proven unrelated, via ip_type_
   structurally_nests_p's own recursive template-argument walk --
   PROVIDED neither specialization's own template arguments structurally
   nest the other (vector<vector<int>> genuinely contains vector<int> as
   its own element type, at any nesting depth, and must stay
   conservative).  This is still a deliberately narrower stand-in than
   the paper's own general field-recursion or origin/cset machinery --
   e.g. it has nothing to say about two genuinely DIFFERENT, unrelated
   templates where one happens to hold the other as an ordinary
   non-template field member (a struct Wrapper { vector<int> data; }
   does not "nest" vector<int> by this file's own definition, since
   Wrapper isn't even a specialization of the SAME template "vector" to
   begin with) -- a known, documented, pre-existing scope limit, not a
   soundness gap introduced here (the answer for that case is simply
   "not provably unrelated" via the different-template-family branch
   above, the same conservative default as before this file existed).
   The one case this file's own nesting check is NOT asked to tell
   apart at all is two PARM_DECLs of the exact SAME specialization
   (e.g. two 'vector<int>&' parameters) -- declined by the earlier,
   simpler TYPE_MAIN_VARIANT equality test instead, since that case can
   obviously always alias regardless of nesting.

   Rule #1 ("Patently Independent Containers don't Interact", S7.6.2):
   needs a "proven binding" step first -- establishing that a given
   iterator/handle value is, at a given use, reached from one single
   defining statement whose own effect associates it with one
   container declaration -- before Rule #0 even has two concrete types
   to compare.

   IMPORTANT, discovered while implementing this (not assumed): a
   class-typed local like an iterator is NEVER represented as an
   SSA_NAME in this compiler -- is_gimple_reg (gimple-expr.cc) is
   explicitly "true if T is a NON-AGGREGATE register variable", so an
   iterator stays a plain memory-resident VAR_DECL through this early
   point in the pipeline (confirmed via a direct -fdump-tree-ssa-
   details reading, not guessed) even when never address-taken and
   never split by SRA.  An earlier draft of this file assumed the
   contracts-gimple.cc-style SSA/PHI proof shape (AND-across-all-
   incoming-arms for a GIMPLE_PHI def) could be reused as-is the way
   init-profile-gimple.cc's own scalar DAA proof kernel does; that
   draft found precisely zero RECORD_TYPE SSA names in any test
   function and was abandoned before being relied on. What follows
   instead is ip_nearest_write_before/ip_binding_established_by: a
   dominance-based "nearest reaching write" query directly over the
   VAR_DECL (same-block backward scan, then a walk up the immediate-
   dominator chain), mirroring the CFG-dominance technique init-
   profile-gimple.cc's own address-taken-variable proof kernel
   (ip_read_dominated_by_init_p) already uses for exactly this reason
   -- a variable that is not is_gimple_reg needs CFG/dominance
   reasoning, not SSA/PHI reasoning.  Known, deliberate scope limit:
   this walks the *immediate-dominator chain* for the nearest ancestor
   block containing a write, which is not full reaching-definitions
   dataflow -- a diamond-shaped reassignment (two different branches
   each writing the tracked variable with a different binding, merging
   before the use) is not soundly resolved by this technique and would
   be treated as "no reaching write visible via a single dominator-
   chain walk" rather than correctly recognized as "provably
   conflicting" or "provably identical" -- P4296R0's own explicitly-
   stated preference for local, not fully general, flow analysis is
   the standing justification for not building a complete reaching-
   definitions solver here.

   "Container-returning member call" is itself resolved structurally,
   not via any hardcoded standard-library name: ip_shares_template_
   argument_p checks whether the call's return type and its receiver
   type are both specializations of some class template sharing at
   least one common type template argument -- modeled directly on how
   every standard container actually declares its iterator types (e.g.
   libstdc++'s bits/stl_list.h: "typedef _List_iterator<_Tp> iterator;"
   -- _List_iterator<_Tp> shares _Tp with list<_Tp> itself, confirmed
   by reading that header, not assumed; an earlier design draft tried
   testing the return type's TYPE_CONTEXT for being a literal nested
   class of the receiver, which does NOT hold for libstdc++'s actual
   iterator classes and was abandoned before being relied on).

   "Mutating call" is resolved structurally too, gated on P3446R0's own
   annotation for this exact question: [[not_invalidating]] (tree.cc's
   handle_not_invalidating_attribute) marks a non-const member function
   as NOT invalidating -- the default, absent that annotation, is
   "assumed invalidating" for any non-const member call whatsoever
   (P3446R0 S4's own stated default), which is why an accessor like
   begin()/end() needs the annotation to avoid being treated as
   mutating merely because its non-const overload exists to return a
   mutable iterator.  ip_collect_mutations also classifies a plain
   (non-member) function call as mutating any argument bound to a
   reference-to-non-const or pointer-to-non-const class-typed
   parameter, not marked [[not_invalidating]] AT THAT PARAMETER
   POSITION (the CppCon 2026 "Profiles" talk's own slide 53:
   "a function is assumed to invalidate a non-const argument")
   -- a distinct annotation position from the member-function case
   above, tracked via a synthesized "profiles_not_invalidating_flavor"
   marker (decl.cc's grokfndecl, profiles.cc's own profiles_not_
   invalidating_at_position_p), the same reason [[must_init]]/
   [[ref_to_uninit]] need their own analogous marker.  A virtual
   (indirectly-dispatched) call IS classified, exactly as a directly-
   resolved one is: gimple_call_fndecl returns NULL_TREE for these
   (there is no single, statically-known callee), but the call's own
   OBJ_TYPE_REF still names the receiver's static type and the vtable
   slot being dispatched through, which is enough on its own --
   [class.virtual]'s own override rules require every valid override
   at a given slot to share the exact same cv-qualification as the
   function that first introduced it, so the DECLARED constness at
   that fixed, statically-known slot is invariant across every
   possible dynamic target, and is all this checker needs: it never
   looks at a callee's definition for a direct call either, only its
   declaration.  See ip_virtual_call_declared_target.

   Diagnostic ordering ("did this mutation happen before this read")
   uses plain CFG dominance plus a same-block statement scan, the same
   ip_read_dominated_by_init_p technique init-profile-gimple.cc already
   uses for its own DAA proof.  */

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "target.h"
#include "function.h"
#include "basic-block.h"
#include "cp-tree.h"
#include "profiles.h"
#include "gimple.h"
#include "gimple-iterator.h"
#include "gimple-expr.h"
#include "internal-fn.h"
#include "is-a.h"
#include "ssa.h"
#include "tree-dfa.h"
#include "tree-pass.h"
#include "context.h"
#include "diagnostic.h"
#include "attribs.h"
#include "cfg.h"
#include "dominance.h"
#include "hash-set.h"
#include "sbitmap.h"

/* True if VAR (an operand of USE_STMT) is a class/union-typed,
   raw-pointer-typed, or reference-typed VAR_DECL or PARM_DECL worth
   checking at all -- excludes the LHS of USE_STMT's own definition
   (that is a write, not a read) and anything not RECORD_TYPE/
   UNION_TYPE/POINTER_TYPE/REFERENCE_TYPE.  POINTER_TYPE was added
   alongside RECORD_TYPE/UNION_TYPE once Phase 7a's own blanket
   dereference ban (typeck.cc's cp_build_indirect_ref_1) was removed
   in favor of this file's own mutation tracking covering a raw
   pointer the same way it already covers a class-typed iterator/
   handle.  REFERENCE_TYPE was missing entirely until confirmed a real
   gap (not deliberate): a local reference bound to a container
   element ('int const& x = v[0];') reaches the identical MEM_REF-
   shaped dereference GIMPLE a local raw pointer's own '*p' already
   does -- nothing structurally distinguishes them at this level, so
   there was no reason references alone should have been invisible to
   this checker.  */

static bool
ip_trackable_operand_p (tree var)
{
  if (TREE_CODE (var) != VAR_DECL && TREE_CODE (var) != PARM_DECL)
    return false;
  tree type = TREE_TYPE (var);
  return TREE_CODE (type) == RECORD_TYPE || TREE_CODE (type) == UNION_TYPE
	 || TREE_CODE (type) == POINTER_TYPE
	 || TREE_CODE (type) == REFERENCE_TYPE;
}

/* If T is, or (through SSA_NAME_VAR) resolves to, a trackable
   VAR_DECL/PARM_DECL (ip_trackable_operand_p), return that decl; else
   NULL_TREE.  Needed because a raw pointer local, unlike a class-typed
   one, almost always IS an SSA_NAME by this point (is_gimple_reg is
   true for any non-aggregate register variable, see this file's own
   top comment) -- every place below that used to compare a GIMPLE
   operand directly against a plain VAR_DECL/PARM_DECL now goes through
   this first, so a pointer's own SSA versioning doesn't hide it from
   that comparison.  */

static tree
ip_trackable_decl (tree t)
{
  if (!t)
    return NULL_TREE;
  if (TREE_CODE (t) == SSA_NAME)
    t = SSA_NAME_VAR (t);
  return (t && ip_trackable_operand_p (t)) ? t : NULL_TREE;
}

/* Rule #0.  Returns the TEMPLATE_DECL TYPE is a specialization of, or
   TYPE itself if it is not a class-template specialization -- the
   structural stand-in this checker uses for "which family of
   container/handle does this type belong to".  */

static tree
ip_class_template_decl (tree type)
{
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type))
    return type;
  tree info = CLASSTYPE_TEMPLATE_INFO (type);
  return info ? TI_TEMPLATE (info) : type;
}

/* True if NEEDLE could be reached by recursively walking HAYSTACK's own
   template arguments -- the structural mechanism by which mutating one
   container can genuinely invalidate a reference into an object of a
   DIFFERENT specialization of the SAME template family (confirmed via
   a throwaway instrumented build, not assumed: vector<vector<int>>'s
   own first template argument is exactly vector<int>; vector<vector<
   vector<int>>>'s is vector<vector<int>>, NOT vector<int> directly --
   genuine recursion is required, a one-level-only check would wrongly
   clear that 3-deep case).

   Deliberately recurses only into template arguments that are
   themselves CLASS TYPES, taken BY VALUE -- not through a POINTER or
   REFERENCE template argument's own pointee/referent. A container
   parameterized on a pointer type (vector<Foo*>) holds raw Foo*
   values; mutating/reallocating the vector moves those POINTER VALUES
   around, not the Foo objects they happen to point to (which have
   independent, external lifetime) -- so chasing into a pointer
   argument's pointee here would be reasoning about a different,
   unrelated kind of relationship, not containment.

   No cycle guard needed (unlike ip_type_may_hold_pointer_p's own
   field-walk, which does need one): a type's own template-argument
   list is a concrete, already-fully-instantiated, finite AST -- there
   is no way for a real, well-formed type to have itself as its own
   template argument (that would describe an infinitely-sized type),
   so this recursion is naturally bounded by the nesting depth actually
   written in the program.  */

static bool
ip_type_structurally_nests_p (tree haystack, tree needle)
{
  haystack = TYPE_MAIN_VARIANT (haystack);
  if (haystack == needle)
    return true;
  if (!CLASS_TYPE_P (haystack) || !CLASSTYPE_TEMPLATE_INFO (haystack))
    return false;
  tree args = INNERMOST_TEMPLATE_ARGS (CLASSTYPE_TI_ARGS (haystack));
  for (int i = 0; i < TREE_VEC_LENGTH (args); ++i)
    {
      tree arg = TREE_VEC_ELT (args, i);
      if (CLASS_TYPE_P (arg) && ip_type_structurally_nests_p (arg, needle))
	return true;
    }
  return false;
}

/* Rule #0 (P4296R0 S7.6.1): true if this checker can find no
   relationship between TYPE_A and TYPE_B that could make mutating an
   object of one possibly affect an object of the other.  Same type and
   inheritance are both treated as "related" (declined to the
   conservative "not provably unrelated" answer, per this file's own
   top comment); two class types from genuinely different templates,
   with neither derived from the other, are proven safe here, and so
   are two DIFFERENT specializations of the SAME template family
   PROVIDED neither one's own template-argument tree structurally
   nests the other (ip_type_structurally_nests_p above) -- e.g.
   vector<int> and vector<double> are provably unrelated siblings, but
   vector<vector<int>> and vector<int> are not (the former genuinely
   contains the latter as its own element type, however deep the
   nesting goes), and the exact same specialization twice over (e.g.
   two PARM_DECLs both of type vector<int>&) is never reached by this
   nesting check at all -- the early TYPE_MAIN_VARIANT equality test
   below already declines that case first.  */

/* True if DECL_A and DECL_B (already confirmed != each other) are
   provably distinct OBJECTS, independent of what type they happen to
   share -- true whenever BOTH are ordinary local/static/global
   variables (VAR_DECL, never PARM_DECL): each such declaration gets
   its own storage, entirely independent of every other declaration,
   so two DIFFERENT VAR_DECLs can never be the same object regardless
   of type (barring non-standard linker-level aliasing tricks this
   checker, like the rest of this project, does not attempt to defend
   against).  This is a DIFFERENT, and strictly more direct, question
   than ip_types_provably_unrelated_p's own template-family comparison
   answers: that one exists specifically because a REFERENCE/POINTER
   PARAMETER's own underlying object identity is supplied by the
   CALLER and so genuinely could be the same object behind two
   different parameter names in the SAME call (e.g.
   'f(vector<int> &a, vector<int> &b)' called as 'f(vi, vi)') -- a
   concern that simply does not apply to two locals this function
   itself declared, which can never alias each other purely by being
   declared.  ip_receiver_decl only ever returns a PARM_DECL directly,
   or (via its own ADDR_EXPR branch) the VAR_DECL an address-of
   expression names -- always the ultimate object itself, never a
   reference variable -- so no separate REFERENCE_TYPE exclusion is
   needed on top of VAR_P here.  A PARM_DECL against a static or
   global keeps the conservative "not proven" default from ip_types_
   provably_unrelated_p alone, since what the parameter refers to is
   the caller's choice; but an automatic local of this call is created
   after every argument was, so no parameter (nor 'this') can refer to
   it.  */

static bool
ip_automatic_local_p (tree decl)
{
  return (VAR_P (decl) && !TREE_STATIC (decl) && !DECL_EXTERNAL (decl)
	  && !DECL_HAS_VALUE_EXPR_P (decl)
	  && DECL_CONTEXT (decl) == current_function_decl);
}

static bool
ip_decls_provably_distinct_objects_p (tree decl_a, tree decl_b)
{
  if (VAR_P (decl_a) && VAR_P (decl_b))
    return true;
  return ((TREE_CODE (decl_a) == PARM_DECL && ip_automatic_local_p (decl_b))
	  || (TREE_CODE (decl_b) == PARM_DECL && ip_automatic_local_p (decl_a)));
}

static bool
ip_types_provably_unrelated_p (tree type_a, tree type_b)
{
  if (TREE_CODE (type_a) == REFERENCE_TYPE)
    type_a = TREE_TYPE (type_a);
  if (TREE_CODE (type_b) == REFERENCE_TYPE)
    type_b = TREE_TYPE (type_b);
  type_a = TYPE_MAIN_VARIANT (type_a);
  type_b = TYPE_MAIN_VARIANT (type_b);
  if (type_a == type_b)
    return false;
  if (!CLASS_TYPE_P (type_a) || !CLASS_TYPE_P (type_b))
    return false;
  if (DERIVED_FROM_P (type_a, type_b) || DERIVED_FROM_P (type_b, type_a))
    return false;
  if (ip_class_template_decl (type_a) != ip_class_template_decl (type_b))
    return true;
  return !ip_type_structurally_nests_p (type_a, type_b)
	 && !ip_type_structurally_nests_p (type_b, type_a);
}

/* Rule #1 support: true if RETURN_TYPE is a shape that could possibly
   reference/alias its receiver's own state -- a pointer, a reference,
   or an object of class type (RECORD_TYPE/UNION_TYPE).  This is
   deliberately NOT trying to structurally prove "this really is an
   iterator/handle associated with its receiver" (an earlier version of
   this function attempted exactly that, via template-argument-sharing
   comparisons -- abandoned after direct testing showed it fails for
   libstdc++'s own real iterators: __normal_iterator<_Iterator,
   _Container>, e.g. vector<int>::iterator = __normal_iterator<int*,
   vector<int>>, is parameterized on the CONTAINER TYPE ITSELF as its
   second argument, not a shared element type the way the toy
   iterator<T>/ToyListIterator<T> templates used elsewhere in this
   project's own tests are -- silently failing to establish ANY binding
   for real standard-library iterators is a far worse failure mode than
   over-approximating).  The general, deliberately broad assumption
   this checker takes instead: ANY pointer, reference, or class-typed
   return value from a non-const-receiver member call is assumed
   POSSIBLY bound to the receiver, the same "default deny" stance
   P4296R0 already takes everywhere else in this file -- a scalar
   return (int, bool, an enum, ...) cannot reference anything and is
   the only shape excluded.  Provably narrowing this back down for
   specific, structurally-recognizable safe shapes (the same way Rule
   #0/#1 already narrow the blanket "assumed invalidating" default back
   down elsewhere) is future work, not attempted here.  */

static bool ip_type_may_hold_non_owning_pointer_p (tree type,
						   hash_set<tree> *visited);

static bool
ip_call_result_may_reference_receiver_p (tree return_type)
{
  hash_set<tree> visited;
  return ip_type_may_hold_non_owning_pointer_p (return_type, &visited);
}

/* Resolve RECEIVER -- a call's "this" argument at the GIMPLE level --
   back to the single DECL it addresses: a direct address of a
   VAR_DECL/PARM_DECL, or (for a reference parameter, already a
   pointer at this level) the parameter itself, read directly (no
   SSA_NAME wrapper, per this file's own top comment) or via its
   default-def SSA name.  Anything else (a computed address, a heap
   pointer, a field access) resolves to NULL_TREE -- this checker only
   tracks bindings to a single, nameable declaration, the safe default
   under this profile's own "default deny" stance.  */

static tree
ip_receiver_decl (tree receiver)
{
  if (TREE_CODE (receiver) == PARM_DECL)
    return receiver;
  if (TREE_CODE (receiver) == SSA_NAME)
    {
      if (!SSA_NAME_IS_DEFAULT_DEF (receiver))
	return NULL_TREE;
      tree var = SSA_NAME_VAR (receiver);
      return var && TREE_CODE (var) == PARM_DECL ? var : NULL_TREE;
    }
  if (TREE_CODE (receiver) == ADDR_EXPR)
    {
      tree base = TREE_OPERAND (receiver, 0);
      return (VAR_P (base) || TREE_CODE (base) == PARM_DECL) ? base : NULL_TREE;
    }
  return NULL_TREE;
}

/* A member of a tracked object, as one interned COMPONENT_REF per
   (parent, field): 'this->m' is COMPONENT_REF (this, m), the root
   being the declaration (for a pointer or reference parameter, the
   object it points to), so two accesses to the same member are the
   same tree.  Valid for one function; see ip_check_function.  */

static vec<tree> ip_member_accesses;

static tree
ip_intern_member (tree parent, tree field)
{
  for (tree a : ip_member_accesses)
    if (TREE_OPERAND (a, 0) == parent && TREE_OPERAND (a, 1) == field)
      return a;
  tree a = build3 (COMPONENT_REF, TREE_TYPE (field), parent, field,
		   NULL_TREE);
  ip_member_accesses.safe_push (a);
  return a;
}

/* The tracked object REF names: a declaration, '*P' for a parameter P
   (as P), or a member of one of those (interned).  NULL_TREE if it is
   none of those.  */

static tree
ip_tracked_object (tree ref)
{
  if (VAR_P (ref) || TREE_CODE (ref) == PARM_DECL)
    return ref;
  if (TREE_CODE (ref) == MEM_REF && integer_zerop (TREE_OPERAND (ref, 1)))
    return ip_receiver_decl (TREE_OPERAND (ref, 0));
  if (TREE_CODE (ref) == COMPONENT_REF
      && TREE_CODE (TREE_OPERAND (ref, 1)) == FIELD_DECL)
    if (tree parent = ip_tracked_object (TREE_OPERAND (ref, 0)))
      return ip_intern_member (parent, TREE_OPERAND (ref, 1));
  return NULL_TREE;
}

/* What RECEIVER, a call's 'this' or another pointer argument, points
   to: ip_receiver_decl's declaration, or a member of a tracked object
   ('&this->m', '&s.m', '&r->a.b').  */

static tree
ip_receiver_object (tree receiver)
{
  if (tree decl = ip_receiver_decl (receiver))
    return decl;
  /* '_1 = &this->m;', the address computed first.  */
  if (TREE_CODE (receiver) == SSA_NAME && !SSA_NAME_IS_DEFAULT_DEF (receiver))
    if (gassign *def = safe_dyn_cast <gassign *> (SSA_NAME_DEF_STMT (receiver)))
      if (gimple_assign_single_p (def)
	  && TREE_CODE (gimple_assign_rhs1 (def)) == ADDR_EXPR)
	receiver = gimple_assign_rhs1 (def);
  if (TREE_CODE (receiver) == ADDR_EXPR
      && TREE_CODE (TREE_OPERAND (receiver, 0)) == COMPONENT_REF)
    return ip_tracked_object (TREE_OPERAND (receiver, 0));
  return NULL_TREE;
}

/* The declaration a tracked object OBJ is a member of (or OBJ).  */

static tree
ip_object_root (tree obj)
{
  while (TREE_CODE (obj) == COMPONENT_REF)
    obj = TREE_OPERAND (obj, 0);
  return obj;
}

/* True if A and B, tracked objects with the same root, may overlap:
   one contains the other, or they are members of a union.  Members
   that part at different fields of a class are disjoint.  */

static bool
ip_members_may_overlap_p (tree a, tree b)
{
  auto_vec<tree, 8> pa, pb;
  for (; TREE_CODE (a) == COMPONENT_REF; a = TREE_OPERAND (a, 0))
    pa.safe_push (TREE_OPERAND (a, 1));
  for (; TREE_CODE (b) == COMPONENT_REF; b = TREE_OPERAND (b, 0))
    pb.safe_push (TREE_OPERAND (b, 1));
  for (unsigned i = 1; i <= pa.length () && i <= pb.length (); ++i)
    {
      tree fa = pa[pa.length () - i], fb = pb[pb.length () - i];
      if (fa != fb)
	return TREE_CODE (DECL_CONTEXT (fa)) == UNION_TYPE;
    }
  return true;
}

/* Tracked object OBJ as the source spells it, for a diagnostic.  */

static tree
ip_object_display (tree obj)
{
  if (TREE_CODE (obj) != COMPONENT_REF)
    return obj;
  tree parent = TREE_OPERAND (obj, 0);
  tree base = ip_object_display (parent);
  if (TREE_CODE (parent) == PARM_DECL && TYPE_PTR_P (TREE_TYPE (parent)))
    base = build1 (INDIRECT_REF, TREE_TYPE (TREE_TYPE (parent)), base);
  else if (TREE_CODE (parent) == PARM_DECL)
    base = convert_from_reference (base);
  return build3 (COMPONENT_REF, TREE_TYPE (obj), base,
		 TREE_OPERAND (obj, 1), NULL_TREE);
}

/* True if CALL is a call to a std::-namespace function named NAME --
   shared name-based recognition for this profile's manual escape
   hatches (std::no_dangling, std::now_valid), which have no distinct
   attribute of their own to key off (unlike std::init's [[must_init]]/
   [[ref_to_uninit]]-parameter-attribute pair) since what they assert
   isn't associated with any one parameter position.  */

static bool
ip_std_call_named_p (gcall *call, const char *name)
{
  tree fndecl = gimple_call_fndecl (call);
  if (!fndecl || !decl_in_std_namespace_p (fndecl))
    return false;
  tree id = DECL_NAME (fndecl);
  return id && id_equal (id, name);
}

/* True if CALL is a call to std::now_valid -- the invalidation
   profile's manual "forcibly (re)validate this object" assertion (see
   <utility>'s own definition): recognized by ip_defines_var_p below as
   a fresh (re-)establishment of its own argument's binding, and by
   ip_binding_established_by further down as inheriting whatever that
   argument was already bound to as of just before this call.  */

static bool
ip_now_valid_call_p (gcall *call)
{
  return ip_std_call_named_p (call, "now_valid");
}

/* True if a call to FNDECL is assumed to mutate its own receiver --
   "a non-const function is assumed to invalidate" (CppCon 2026
   "Profiles" talk, slide 53), the exact condition ip_collect_mutations
   further down applies for Rule #0/#1, factored out here so both that
   use and ip_defines_var_p's own new branch just below share one
   definition instead of two that could drift apart. VIA_VIRTUAL_
   DISPATCH mirrors ip_collect_mutations's own reasoning for why
   [[not_invalidating]] must not be trusted when FNDECL was only found
   via ip_virtual_call_declared_target (a declared, not necessarily
   executed, override) -- ip_defines_var_p's own caller below never
   resolves virtual dispatch at all, so it always passes false.  */

static bool
ip_call_assumed_mutating_p (tree fndecl, bool via_virtual_dispatch)
{
  return DECL_IOBJ_MEMBER_FUNCTION_P (fndecl) && !DECL_CONSTRUCTOR_P (fndecl)
	 && !DECL_CONST_MEMFUNC_P (fndecl)
	 && (via_virtual_dispatch || !profiles_not_invalidating_p (fndecl));
}

/* True if STMT is a definition (write) of VAR -- a GIMPLE_CALL or
   GIMPLE_ASSIGN whose own LHS is exactly VAR (through ip_trackable_
   decl's own SSA_NAME_VAR unwrap, since a raw pointer's LHS is
   normally an SSA name, not VAR itself, post-SSA), a constructor
   call whose own "this" (first) argument is &VAR (a constructor
   returns void and writes through its first argument instead of an
   ordinary LHS), an ordinary (non-const, non-constructor) member call
   assumed to mutate its own receiver -- e.g. 'v.push_back(p)' -- the
   same assumption Rule #0/#1's own ip_collect_mutations already makes
   (ip_call_assumed_mutating_p, just above), needed so the return-
   escape checker's own reaching-write walk (ip_nearest_write_before,
   via ip_var_contents_escape_locally_p further down) can see what was
   actually inserted into a container rather than stopping at its
   construction -- or a std::now_valid call whose own argument is VAR
   (recognized via its ARGUMENT, not its call-LHS: a reference-
   returning call's LHS, if any, is a temporary holding the returned
   reference, never VAR itself -- confirmed this is the only shape
   that lets a manual revalidation of VAR register as a fresh write to
   VAR without also needing 'VAR = std::now_valid (VAR);' at every call
   site, since ip_check_operand_uses only ever asks "what is the
   nearest write to VAR", never "what did this specific statement
   assign to its LHS").  */

static bool
ip_defines_var_p (gimple *stmt, tree var)
{
  /* VAR here is an anonymous SSA temporary (ip_use_decl's own fallback
     for one -- see its comment) rather than the usual VAR_DECL/
     PARM_DECL: by SSA's own single-assignment invariant it has exactly
     one definition, SSA_NAME_DEF_STMT, which dominates (and so
     "reaches", trivially and unconditionally) every one of its uses.
     No dataflow needed, unlike the general VAR_DECL case below.  */
  if (TREE_CODE (var) == SSA_NAME)
    return stmt == SSA_NAME_DEF_STMT (var);
  if (gimple_code (stmt) == GIMPLE_CALL)
    {
      gcall *call = as_a<gcall *> (stmt);
      if (ip_trackable_decl (gimple_call_lhs (call)) == var
	  || (TREE_CODE (var) == RESULT_DECL && gimple_call_lhs (call) == var))
	return true;
      tree fndecl = gimple_call_fndecl (call);
      if (fndecl && DECL_CONSTRUCTOR_P (fndecl) && gimple_call_num_args (call) >= 1)
	{
	  tree this_arg = gimple_call_arg (call, 0);
	  return TREE_CODE (this_arg) == ADDR_EXPR
		 && TREE_OPERAND (this_arg, 0) == var;
	}
      if (fndecl && ip_call_assumed_mutating_p (fndecl, false)
	  && gimple_call_num_args (call) >= 1)
	return ip_receiver_decl (gimple_call_arg (call, 0)) == var;
      if (ip_now_valid_call_p (call) && gimple_call_num_args (call) >= 1)
	return ip_receiver_decl (gimple_call_arg (call, 0)) == var;
      return false;
    }
  if (is_gimple_assign (stmt))
    /* A clobber ('VAR ={v} {CLOBBER(eos)};') is a GIMPLE_ASSIGN whose
       RHS is an empty CONSTRUCTOR, synthesized by the compiler to mark
       VAR's storage dead at a scope-exit edge -- not a real write of
       any value, so it must not count as a definition.  Confirmed via
       gdb this shows up on ordinary [[owner]] locals whenever an
       inlined callee's own cleanup scaffolding introduces a scope-exit
       edge inside the enclosing function (e.g. push_back's inlined
       construct call), misfiring "reassigned here" otherwise.  */
    return (!gimple_clobber_p (stmt)
	    && (ip_trackable_decl (gimple_assign_lhs (stmt)) == var
		/* A class returned in memory, built in place.  */
		|| (TREE_CODE (var) == RESULT_DECL
		    && gimple_assign_lhs (stmt) == var)));
  return false;
}

/* Forward "reaching definitions" dataflow for VAR alone -- which of
   VAR's own defining statements (ip_defines_var_p) could still be the
   value VAR holds at a given program point.  The classical technique
   Definite Assignment Analysis is itself built from, scoped to one
   tracked variable at a time (the same granularity every other query
   in this file already operates at).  Replaces this file's former
   single-answer ip_nearest_write_before (a same-block scan, then an
   immediate-dominator-chain walk) -- confirmed, not assumed, to be a
   genuine false negative on a diamond (two branches each establishing
   a different binding, merging before a use): neither arm block is an
   ancestor of the merge block in the dominator tree, so that walk
   found nothing there and silently gave up, rather than correctly
   reporting BOTH arms' definitions as simultaneously live.  This
   dataflow reports exactly that set, however large, the same way
   init-profile-gimple.cc's own block-level fixed-point DAA (added to
   fix the identical dominance-only bug for [[uninit]] locals) already
   does for its own, simpler single-boolean question -- see this
   project's own invalidation-profile-spec.html for the full account
   of why the single-answer technique was unsound here specifically,
   not merely less precise.

   Each of VAR's own defining statements is given a small integer
   index (DEFS, discovered by one linear walk before the fixed-point
   loop runs) and tracked as one bit of a small, per-block sbitmap --
   ordinary reaching-definitions machinery, the same representation
   GCC's own optimizer passes use for this exact kind of problem.
   Monotonic and guaranteed to terminate for the same reason
   ip_compute_owner_reach_info's own comment already gives for its
   analogous loop: a finite, fixed number of blocks and definitions,
   with each block's own "does it define VAR, and which definition is
   its own last one" fact fixed for the whole computation -- only the
   incoming (unioned) set can still change, and it can only grow.  */

struct ip_var_reach_info
{
  /* DEFS[i] is VAR's i-th own defining statement.  block_in[bb]/
     block_out[bb] are DEFS.length()-bit sets: bit i set means DEFS[i]
     could still be the value VAR holds at the start/end of that
     block.  Owns its own per-block sbitmaps (freed in the
     destructor); DEFS itself is just a lookup table, not owned
     resources.  */
  auto_vec<gimple *> defs;
  auto_vec<sbitmap> block_in;
  auto_vec<sbitmap> block_out;

  ~ip_var_reach_info ()
  {
    for (unsigned i = 0; i < block_in.length (); ++i)
      sbitmap_free (block_in[i]);
    for (unsigned i = 0; i < block_out.length (); ++i)
      sbitmap_free (block_out[i]);
  }
};

static void
ip_compute_var_reach_info (function *fun, tree var, ip_var_reach_info *info)
{
  unsigned n = last_basic_block_for_fn (fun);
  auto_vec<int> own_def_index;
  own_def_index.safe_grow (n);

  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    {
      own_def_index[bb->index] = -1;
      for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	   gsi_next (&gsi))
	if (ip_defines_var_p (gsi_stmt (gsi), var))
	  {
	    gimple *stmt = gsi_stmt (gsi);
	    int idx = -1;
	    for (unsigned i = 0; i < info->defs.length (); ++i)
	      if (info->defs[i] == stmt)
		{
		  idx = (int) i;
		  break;
		}
	    if (idx < 0)
	      {
		idx = (int) info->defs.length ();
		info->defs.safe_push (stmt);
	      }
	    own_def_index[bb->index] = idx;
	  }
    }

  unsigned k = info->defs.length ();
  info->block_in.safe_grow (n);
  info->block_out.safe_grow (n);
  for (unsigned i = 0; i < n; ++i)
    {
      info->block_in[i] = sbitmap_alloc (MAX (k, 1u));
      info->block_out[i] = sbitmap_alloc (MAX (k, 1u));
      bitmap_clear (info->block_in[i]);
      bitmap_clear (info->block_out[i]);
    }
  if (k == 0)
    return;

  bool changed = true;
  while (changed)
    {
      changed = false;
      FOR_EACH_BB_FN (bb, fun)
	{
	  auto_sbitmap in (k);
	  bitmap_clear (in);
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    bitmap_ior (in, in, info->block_out[e->src->index]);
	  if (!bitmap_equal_p (in, info->block_in[bb->index]))
	    {
	      bitmap_copy (info->block_in[bb->index], in);
	      changed = true;
	    }

	  auto_sbitmap out (k);
	  if (own_def_index[bb->index] >= 0)
	    {
	      bitmap_clear (out);
	      bitmap_set_bit (out, own_def_index[bb->index]);
	    }
	  else
	    bitmap_copy (out, info->block_in[bb->index]);
	  if (!bitmap_equal_p (out, info->block_out[bb->index]))
	    {
	      bitmap_copy (info->block_out[bb->index], out);
	      changed = true;
	    }
	}
    }
}

/* The set of VAR's own defining statements that could still be live
   immediately before STMT -- same-block backward scan first (a
   single basic block never has an internal diamond, so this is
   always exact and unambiguous when it finds anything), falling back
   to INFO's own block_in set for STMT's block otherwise.  Pushes each
   live definition's own gimple* onto *OUT (cleared first).  An empty
   *OUT means "no definition reaches here at all" (the same meaning
   the former ip_nearest_write_before's own NULL had); more than one
   element means a diamond -- multiple, genuinely different
   definitions are simultaneously live, which the former technique
   could not represent.  */

static void
ip_var_reaching_defs_before_stmt (ip_var_reach_info *info, tree var,
				   gimple *stmt, auto_vec<gimple *> *out)
{
  out->truncate (0);
  basic_block bb = gimple_bb (stmt);
  for (gimple_stmt_iterator gsi = gsi_for_stmt (stmt); !gsi_end_p (gsi);)
    {
      gsi_prev (&gsi);
      if (gsi_end_p (gsi))
	break;
      gimple *s = gsi_stmt (gsi);
      if (ip_defines_var_p (s, var))
	{
	  out->safe_push (s);
	  return;
	}
    }
  if ((unsigned) bb->index >= info->block_in.length ())
    return;
  sbitmap in = info->block_in[bb->index];
  unsigned bit;
  sbitmap_iterator sbi;
  EXECUTE_IF_SET_IN_BITMAP (in, 0, bit, sbi)
    out->safe_push (info->defs[bit]);
}

/* Resolve DECL's own reaching definition(s) immediately before POINT
   via ip_var_reach_info, computed fresh here for DECL (a lightweight,
   on-demand computation -- this is only ever called from a handful of
   shallow, depth-guarded recursive hops, never from a hot loop).
   Returns the unique reaching definition when there is exactly one
   (full precision, matching every case the former technique already
   handled correctly); returns NULL when there are zero, OR when there
   is more than one -- a diamond reached while resolving an internal
   copy/pointer-arithmetic hop, not at the top-level use itself.  That
   second case is a deliberate, narrower residual scope limit, not a
   silent regression: it conservatively declines to establish a
   binding at all, the same safe fallback this file already takes
   whenever it can't prove something, one hop deeper than this
   change's primary target (see this project's own plan notes for why
   full precision through an arbitrarily deep alias chain is left as
   a possible, separate follow-up).

   Deliberately keeps its own original two-argument signature (no
   FUNCTION * parameter) and consults the global cfun instead: this is
   called from several places, including deep inside the mutually
   recursive pointer/container escape-analysis group
   (ip_var_contents_escape_locally_p and friends, further down), none
   of which otherwise need a FUNCTION * of their own -- threading one
   through that whole group just for this one leaf call would be a
   much larger, unrelated-looking diff for no real benefit.  cfun is
   safe to rely on here specifically: profiles_eager_check_function_1
   (profiles.cc) brackets this entire pass's execution, this function
   included, in push_cfun (DECL_STRUCT_FUNCTION (fndecl)) / pop_cfun
   (), so cfun is always the exact same function this whole checker is
   currently examining -- confirmed by reading that bracketing, not
   assumed.  */

static gimple *
ip_nearest_write_before (tree decl, gimple *point)
{
  ip_var_reach_info info;
  ip_compute_var_reach_info (cfun, decl, &info);
  auto_vec<gimple *> reaching;
  ip_var_reaching_defs_before_stmt (&info, decl, point, &reaching);
  return reaching.length () == 1 ? reaching[0] : NULL;
}

/* ---- Pointer/container escape-from-scope analysis (CppCon 2026
   "Profiles" talk, slides 45-49) ----

   A function must not return a pointer to one of its own locals, nor
   a container (a class/struct that might hold pointers) built from
   one -- and, since this checker never reads a callee's own body
   (the same standing rule the rest of this project follows), a
   method call on a container that was itself built from a pointer to
   a local is conservatively flagged too, even though the specific
   field the call's result depends on is unknown (the WidgetFactory/
   Logger example, slides 47-48) -- unless wrapped in
   std::no_dangling(), a manual, unproven assertion (<utility>'s own
   definition) exactly analogous to std::now_init() for the
   initialization profile.

   ip_escapes_locally_p/ip_call_escapes_locally_p/ip_var_contents_
   escape_locally_p are mutually recursive over: (a) SSA copies/PHIs,
   handled the ordinary way; (b) a class-typed local's own nearest
   reaching write (ip_nearest_write_before, the same technique Rule #1
   above uses); (c) a call's own arguments -- with one necessary
   special case: the RECEIVER of an ordinary (non-constructor) member
   call is not itself flagged merely for being a local variable's
   address (calling a method on a local object is completely
   ordinary), but its own CONTENTS are recursed into instead, since
   those are what could actually hold a risky pointer.  A constructor
   call's own "this" argument is skipped outright (it names the
   object being initialized, not an incoming value).  Anything this
   analysis cannot trace at all is conservatively treated as
   escaping -- default-deny, the same stance as every other check in
   this file.  */

static bool ip_escapes_locally_p (tree expr, gimple *point, int depth);
static bool ip_var_contents_escape_locally_p (tree var, gimple *point,
					       int depth);
static gcall *ip_resolve_nrv_call (tree retval, gimple *point);
static tree ip_resolve_nrv_var (tree retval, gimple *point);
static bool ip_type_may_hold_pointer_p (tree type, hash_set<tree> *visited);
static bool ip_type_may_hold_non_owning_pointer_p (tree type,
						   hash_set<tree> *visited);
static bool ip_hidden_retslot_contents_escape_locally_p (tree v_ptr,
							  gimple *point,
							  int depth);

/* True if DECL has automatic storage duration in the CURRENT
   function -- the only kind of variable whose address cannot safely
   escape it (CppCon 2026 talk, slide 38: "for an object on the stack
   or for a static object, the owner is itself" -- but stack self-
   ownership ends when the function returns).  is_global_var already
   answers true for a function-local 'static', which is exactly the
   "static object" case that must NOT be treated as escaping.

   A PARM_DECL has automatic storage duration too, exactly like a
   VAR_DECL -- confirmed a real gap (not a deliberate restriction) via
   'View f(int x) { return View(&x); }' compiling clean despite '&x'
   obviously dangling once f returns.  Two shapes, both real:

   - An ordinary, non-reference-typed parameter (TYPE_REF_P false: a
     plain scalar/pointer/small-class by-value parameter) -- its own
     storage slot is exclusively local to this function no matter what
     its own value points to, same as any VAR_DECL.

   - A REFERENCE_TYPE parameter that is ALSO DECL_BY_REFERENCE: GCC's
     invisible-reference ABI convention for an otherwise pass-by-value,
     non-trivially-copyable parameter (confirmed via gdb on
     'std::string_view f(std::string x) { return x; }': x's own
     PARM_DECL has REFERENCE_TYPE *and* DECL_BY_REFERENCE, and TYPE_REF_P
     alone cannot distinguish this from a genuine reference parameter --
     both have REFERENCE_TYPE). Such a parameter is exclusively owned by
     this one call, semantically identical to a local for lifetime
     purposes, even though physically passed as a reference -- the same
     distinction contracts-gimple.cc's own oa_provable_p-equivalent
     reasoning already relies on DECL_BY_REFERENCE for (see its own
     comment contrasting it against "a genuine reference parameter").

   An ordinary REFERENCE_TYPE parameter that is NOT DECL_BY_REFERENCE
   (a genuine 'T&'/'T&&') mostly falls through to false: its referent
   belongs to the caller, not to this function -- EXCEPT 'const T&' and
   'T&&' may themselves be bound to a temporary the CALLER materialized
   for this call, whose lifetime ends by the time this function returns
   at the latest (coherent-lifetime-rules-for-dangling.md, cases 4/6);
   an ordinary 'T&' cannot bind an rvalue at all, so it alone is exempt
   from this.  */

static bool ip_type_may_own_storage_p (tree type);

static hash_map<tree, tree> *ip_active_var_blocks = NULL;
static tree ip_active_target_block = NULL_TREE;
static tree ip_active_target_decl = NULL_TREE;

static bool
ip_block_strictly_inside_p (tree inner_blk, tree outer_blk)
{
  if (!inner_blk || !outer_blk || inner_blk == outer_blk)
    return false;
  for (tree b = BLOCK_SUPERCONTEXT (inner_blk);
       b && TREE_CODE (b) == BLOCK;
       b = BLOCK_SUPERCONTEXT (b))
    if (b == outer_blk)
      return true;
  return false;
}

static void
ip_collect_var_blocks (tree blk, hash_map<tree, tree> *map)
{
  if (!blk || TREE_CODE (blk) != BLOCK)
    return;
  for (tree v = BLOCK_VARS (blk); v; v = DECL_CHAIN (v))
    if (VAR_P (v) && !is_global_var (v))
      map->put (v, blk);
  for (tree sub = BLOCK_SUBBLOCKS (blk); sub; sub = BLOCK_CHAIN (sub))
    ip_collect_var_blocks (sub, map);
}

static bool
ip_local_var_p (tree decl)
{
  if (ip_active_target_block)
    {
      if (!VAR_P (decl) || is_global_var (decl))
	return false;
      if (DECL_ARTIFICIAL (decl) && !DECL_NAME (decl)
	  && BLOCK_SUBBLOCKS (ip_active_target_block)
	  && ip_type_may_own_storage_p (TREE_TYPE (decl)))
	return true;
      if (tree *bp = ip_active_var_blocks->get (decl))
	{
	  if (ip_block_strictly_inside_p (*bp, ip_active_target_block))
	    return true;
	  /* Same-block reverse destruction order: if the destination local has
	     a non-trivial destructor and was declared strictly before DECL in
	     the same block, ~DECL runs before ~dst, leaving ~dst with a
	     dangling pointer.  */
	  if (*bp == ip_active_target_block
	      && ip_active_target_decl && decl != ip_active_target_decl
	      && !DECL_ARTIFICIAL (decl)
	      && TYPE_HAS_NONTRIVIAL_DESTRUCTOR
		   (TREE_TYPE (ip_active_target_decl)))
	    {
	      location_t dst_loc = DECL_SOURCE_LOCATION (ip_active_target_decl);
	      location_t src_loc = DECL_SOURCE_LOCATION (decl);
	      if (dst_loc != UNKNOWN_LOCATION && src_loc != UNKNOWN_LOCATION
		  && linemap_compare_locations (line_table, dst_loc, src_loc) > 0)
		return true;
	    }
	}
      return false;
    }
  if (VAR_P (decl))
    return !is_global_var (decl);
  if (TREE_CODE (decl) == PARM_DECL)
    {
      if (DECL_BY_REFERENCE (decl) || !TYPE_REF_P (TREE_TYPE (decl)))
	return true;
      tree reftype = TREE_TYPE (decl);
      return TYPE_REF_IS_RVALUE (reftype)
	     || CP_TYPE_CONST_P (TREE_TYPE (reftype));
    }
  return false;
}

/* True if CALL is a call to std::no_dangling -- the invalidation
   profile's manual, unproven "this doesn't dangle" assertion (see
   <utility>'s own definition).  */

static bool
ip_no_dangling_call_p (gcall *call)
{
  return ip_std_call_named_p (call, "no_dangling");
}

/* True if CALL is a call to std::no_escape -- the invalidation
   profile's manual, unproven "the reference formed to bind this
   argument is not retained past this call" assertion (see
   <utility>'s own definition) -- distinct from ip_no_dangling_call_p,
   which asserts the VALUE itself doesn't dangle, not merely that a
   reference to it isn't kept.  */

static bool
ip_no_escape_call_p (gcall *call)
{
  return ip_std_call_named_p (call, "no_escape");
}

/* ARG is one of CALL's own arguments; PARAM_TYPE is its declared
   parameter type (NULL if unknown -- a variadic tail, or an
   indirectly-dispatched call with no visible declaration).  Delegates
   to the ordinary ip_escapes_locally_p UNLESS PARAM_TYPE is itself a
   REFERENCE_TYPE *and* either const-qualified or an rvalue reference
   (same gate ip_local_var_p's own const-ref/rvalue-ref extension
   uses: TYPE_REF_IS_RVALUE || CP_TYPE_CONST_P) and ARG, stripped, is
   directly an ADDR_EXPR of a VAR_DECL or PARM_DECL -- confirmed via
   gdb this exact shape is structurally IDENTICAL whether the compiler
   inserted the ADDR_EXPR purely to bind a reference parameter
   ('push_back(p)', p already int*-typed, exactly matching push_back's
   own value_type) or the user explicitly wrote it to pass an
   ordinary, BY-VALUE pointer argument ('sink(&x)', sink's own
   parameter a plain int*, not a reference) -- PARAM_TYPE is the only
   way to tell these apart, since the GIMPLE argument expression
   itself is bitwise identical either way.

   The const-or-rvalue restriction is NOT optional: confirmed via a
   real regression caught by d4324-profiles-invalidation-escape-
   container-bad.C (the CppCon talk's own WidgetFactory/Logger
   example) that a PLAIN, mutable lvalue reference parameter
   ('WidgetFactory(Window &w, Logger &l)') must stay OUTSIDE this
   trust entirely -- the whole premise below ("rare for a function
   taking a reference-to-const/rvalue-reference parameter to
   incorrectly retain it") explicitly excludes a plain 'T&', which
   commonly exists precisely to let a callee retain or write through
   it (an output parameter, a stored back-reference) -- retaining
   '&l' into 'logger_' there is the exact bug this whole file exists
   to catch, not a rare misuse to trust past.

   When it IS a reference-binding artifact (const-ref/rvalue-ref
   only), the trust already extended to anonymous materialization
   temps elsewhere in this file (see ip_escapes_locally_p's own
   ADDR_EXPR branch) now extends here too, symmetrically: the
   callee's own reference parameter cannot itself tell, at runtime,
   whether it's bound to a temporary or a persistent, named object --
   there is no principled reason to trust one and not the other for
   the question of whether the callee retains the reference itself.
   See through this one layer (the address taken purely to bind the
   reference) by recursing on the BASE directly, not the ADDR_EXPR --
   ip_escapes_locally_p's own existing dispatch already answers the
   right, narrower question for a bare decl (does ITS OWN VALUE
   dangle) correctly for both VAR_DECL and PARM_DECL, without needing
   ip_var_contents_escape_locally_p to be called explicitly here
   (confirmed via gdb, not assumed: a bare PARM_DECL that's never
   reassigned has no explicit reaching write at all, so that
   function's own "nothing found" fallback would wrongly default-deny
   it; ip_escapes_locally_p's own bare-PARM_DECL check already,
   unconditionally, correctly answers false instead).

   Deliberately NOT recursive past this one layer: a NESTED ADDR_EXPR
   (e.g. '&local' found one level inside an anonymous temp's own
   reaching write, not as a call's own direct argument) is a genuine,
   explicit computation, not a binding artifact, and must keep going
   through ip_escapes_locally_p's own, unmodified, conservative
   ADDR_EXPR branch -- confirmed via gdb this is necessary: a naive,
   uniform "see through" would wrongly clear push_back(&local), since
   the real risk there is that &local itself (not local's own trivial
   int value) is what's being stored.  */

static bool
ip_type_may_own_storage_p (tree type)
{
  if (!TYPE_HAS_NONTRIVIAL_DESTRUCTOR (type))
    return false;
  hash_set<tree> visited;
  return ip_type_may_hold_pointer_p (type, &visited);
}

static bool
ip_call_argument_escapes_locally_p (tree arg, tree param_type,
				     gimple *call, int depth)
{
  if (param_type)
    {
      hash_set<tree> visited;
      if (!ip_type_may_hold_non_owning_pointer_p (param_type, &visited))
	return false;
    }
  if (param_type && TREE_CODE (param_type) == REFERENCE_TYPE
      && (TYPE_REF_IS_RVALUE (param_type)
	  || CP_TYPE_CONST_P (TREE_TYPE (param_type))))
    {
      tree stripped = arg;
      STRIP_NOPS (stripped);
      tree callee = call ? gimple_call_fndecl (call) : NULL_TREE;
      tree ret_type = callee ? TREE_TYPE (TREE_TYPE (callee)) : NULL_TREE;
      bool callee_returns_non_ptr = false;
      if (callee && !DECL_CONSTRUCTOR_P (callee) && ret_type)
	{
	  hash_set<tree> rvis;
	  callee_returns_non_ptr
	    = !ip_type_may_hold_non_owning_pointer_p (ret_type, &rvis);
	}
      if (TREE_CODE (stripped) == ADDR_EXPR)
	{
	  tree base = TREE_OPERAND (stripped, 0);
	  if ((VAR_P (base) || TREE_CODE (base) == PARM_DECL)
	      && !ip_type_may_own_storage_p (TREE_TYPE (base)))
	    return ip_escapes_locally_p (base, call, depth + 1);
	  if (callee_returns_non_ptr
	      && (TREE_CODE (base) == COMPONENT_REF
		  || TREE_CODE (base) == ARRAY_REF)
	      && !ip_type_may_own_storage_p (TREE_TYPE (base)))
	    {
	      hash_set<tree> bvis;
	      if (!ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (base),
							  &bvis))
		return false;
	    }
	}
      /* Forwarding a const T& / T&& PARM_DECL (e.g. 'void f(const QRect &r)
	 { base.setGeometry(r); }') where T is pointer-free and non-owning and
	 CALL is not a constructor and returns no pointer or reference.  */
      if (callee_returns_non_ptr
	  && TREE_CODE (stripped) == SSA_NAME
	  && SSA_NAME_IS_DEFAULT_DEF (stripped))
	{
	  tree v = SSA_NAME_VAR (stripped);
	  if (v && TREE_CODE (v) == PARM_DECL && !DECL_BY_REFERENCE (v)
	      && TYPE_REF_P (TREE_TYPE (v)))
	    {
	      tree referent = TREE_TYPE (TREE_TYPE (v));
	      hash_set<tree> visited;
	      if (!ip_type_may_own_storage_p (referent)
		  && !ip_type_may_hold_non_owning_pointer_p (referent,
							     &visited))
		return false;
	    }
	}
    }
  return ip_escapes_locally_p (arg, call, depth + 1);
}

/* True if any of CALL's arguments resolves to something that would
   dangle if a value derived from it escaped the current function --
   shared by both "is this call's own return value unsafe" and "was
   this local variable's contents built from anything unsafe" (see
   this section's own top comment for the receiver/constructor special
   cases).  FNDECL is CALL's callee, already known non-NULL by every
   caller.  */

static bool
ip_call_args_escape_locally_p (gcall *call, tree fndecl, int depth)
{
  bool is_ctor = DECL_CONSTRUCTOR_P (fndecl);
  bool is_member = DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
		   && gimple_call_num_args (call) >= 1;

  /* No pre-loop skip here, UNLIKE ip_collect_mutations's own second
     loop (which starts at first_arg == 1 for a member call, having
     already handled the receiver entirely separately, before its own
     loop even begins) -- THIS loop starts at i == 0 and processes the
     receiver's own position WITHIN this same loop (via the special
     case just below), so TYPE_ARG_TYPES's own position 0 must stay
     aligned with i == 0 from the very first iteration -- confirmed,
     not assumed, a pre-loop skip here double-advances arg_type by the
     time i == 1 runs (once from the skip itself, once more from this
     loop's own i == 0 -> i == 1 increment, which fires regardless of
     the 'continue's below), silently misaligning every subsequent
     argument's own param_type by one position.  */
  tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fndecl));

  for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
       arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
    {
      if (i == 0 && is_ctor)
	continue; /* The object being initialized, not an incoming value.  */

      tree arg = gimple_call_arg (call, i);
      if (i == 0 && is_member && !is_ctor)
	{
	  tree stripped = arg;
	  STRIP_NOPS (stripped);
	  if (TREE_CODE (stripped) == ADDR_EXPR
	      && (VAR_P (TREE_OPERAND (stripped, 0))
		  || TREE_CODE (TREE_OPERAND (stripped, 0)) == PARM_DECL))
	    {
	      tree base = TREE_OPERAND (stripped, 0);
	      if (ip_local_var_p (base)
		  && ip_type_may_own_storage_p (TREE_TYPE (base)))
		return true;
	      if (TREE_CODE (base) == PARM_DECL)
		{
		  hash_set<tree> visited;
		  if (!ip_type_may_hold_pointer_p (TREE_TYPE (base), &visited))
		    return true;
		}
	      if (ip_var_contents_escape_locally_p (base, call, depth + 1))
		return true;
	      continue;
	    }
	  /* Falls through for a receiver that ISN'T '&var' (e.g. a bare
	     reference-typed SSA value, or '&parm_decl' not yet handled
	     above) -- deliberately still goes through the ORIGINAL,
	     unmodified ip_escapes_locally_p directly, not ip_call_
	     argument_escapes_locally_p's own widened-trust check, even
	     though arg_type is now correctly aligned with i == 0 here
	     (TYPE_ARG_TYPES's own position 0 IS the receiver's "this"
	     type): the receiver is handled by its own, separate,
	     already-established rules (this whole special-case block),
	     not the ordinary reference-bound-argument trust the rest of
	     this loop applies from i == 1 onward -- kept explicit rather
	     than relying on "this" always happening to be a POINTER_TYPE
	     (never REFERENCE_TYPE) for ip_call_argument_escapes_locally_p
	     's own gate to naturally no-op here.  */
	  if (ip_escapes_locally_p (arg, call, depth + 1))
	    return true;
	  continue;
	}
      tree param_type
	= (arg_type && TREE_VALUE (arg_type) != void_type_node)
	  ? TREE_VALUE (arg_type) : NULL_TREE;
      if (ip_call_argument_escapes_locally_p (arg, param_type, call, depth + 1))
	return true;
    }
  return false;
}

/* True if CALL's own return value would dangle if returned/stored
   past the current function's end.  */

static bool
ip_call_escapes_locally_p (gcall *call, int depth)
{
  if (depth > 16)
    return true; /* Defensive recursion guard; never expected to trigger.  */
  if (ip_no_dangling_call_p (call) || ip_no_escape_call_p (call))
    return false;
  tree fndecl = gimple_call_fndecl (call);
  if (!fndecl)
    return true; /* Indirectly-dispatched call: can't see its arguments
		    at all -- conservative default-deny, the same known,
		    documented scope limit as Rule #0/#1's own.  */
  {
    /* CALL's own declared return type structurally cannot hold a
       pointer anywhere -- nothing for its arguments' escape-ness to
       matter to, exactly like ip_var_contents_escape_locally_p's own,
       identical gate on the var-materialized path (confirmed missing
       here directly: an empty struct return elides its return-slot
       local entirely, routing through this function instead of that
       one, and without this gate 'X f(int const& m);' got flagged
       merely for taking a local's address as an argument, even though
       X itself can never carry it out).  */
    hash_set<tree> visited;
    if (!ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (TREE_TYPE (fndecl)),
						&visited))
      return false;
  }
  return ip_call_args_escape_locally_p (call, fndecl, depth);
}



/* True if TYPE could, structurally, hold a pointer/reference
   anywhere within it -- P3446R0's own definition of "container"
   (S6.2: "any class/struct with a raw pointer or another container
   within"), checked recursively through embedded class-typed fields,
   with VISITED guarding against infinite recursion through a
   self-referential or mutually-recursive type.  A class with no such
   field at all (VISITED's own base case, and the common case for a
   small "handle" class in this checker's own worked examples) simply
   cannot leak a dangling pointer no matter how it was built, so there
   is nothing for ip_var_contents_escape_locally_p to trace -- this is
   what actually distinguishes "provably fine, nothing to check" from
   "unprovable, conservatively dangles".  */

static bool
ip_type_may_hold_pointer_p (tree type, hash_set<tree> *visited)
{
  type = TYPE_MAIN_VARIANT (type);
  if (TREE_CODE (type) == POINTER_TYPE || TREE_CODE (type) == REFERENCE_TYPE)
    return true;
  if (TREE_CODE (type) == ARRAY_TYPE)
    return ip_type_may_hold_pointer_p (TREE_TYPE (type), visited);
  if (TREE_CODE (type) != RECORD_TYPE && TREE_CODE (type) != UNION_TYPE)
    return false;
  if (visited->add (type))
    return false; /* Already visited (or currently being visited): no NEW
		      pointer-shaped field found via this cycle.  */
  for (tree f = TYPE_FIELDS (type); f; f = TREE_CHAIN (f))
    if (TREE_CODE (f) == FIELD_DECL
	&& ip_type_may_hold_pointer_p (TREE_TYPE (f), visited))
      return true;
  return false;
}

/* True if the pointee of an [[owner]] pointer field (which under P4417R0 can
   only hold heap storage or nullptr, never &local) could itself hold a
   non-owning pointer to a local.  Conservatively true for void*, pointer/ref
   pointees, and non-final class types (since a derived class holding &local
   can upcast into Base* [[owner]]).  */

static bool
ip_owning_pointee_may_hold_non_owning_pointer_p (tree pointee,
						 hash_set<tree> *visited)
{
  pointee = TYPE_MAIN_VARIANT (pointee);
  while (TREE_CODE (pointee) == ARRAY_TYPE)
    pointee = TYPE_MAIN_VARIANT (TREE_TYPE (pointee));
  if (VOID_TYPE_P (pointee) || TREE_CODE (pointee) == POINTER_TYPE
      || TREE_CODE (pointee) == REFERENCE_TYPE)
    return true;
  if (TREE_CODE (pointee) == RECORD_TYPE || TREE_CODE (pointee) == UNION_TYPE)
    {
      if (!CLASSTYPE_FINAL (pointee))
	return true;
      return ip_type_may_hold_non_owning_pointer_p (pointee, visited);
    }
  return false;
}

/* Escape-specific counterpart of ip_type_may_hold_pointer_p: an [[owner]]
   pointer field whose pointee cannot hold a non-owning pointer (scalar/enum
   or final pointer-free class) cannot point to a stack local.  */

static bool
ip_type_may_hold_non_owning_pointer_p (tree type, hash_set<tree> *visited)
{
  type = TYPE_MAIN_VARIANT (type);
  if (TREE_CODE (type) == POINTER_TYPE || TREE_CODE (type) == REFERENCE_TYPE)
    return true;
  if (TREE_CODE (type) == ARRAY_TYPE)
    return ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (type), visited);
  if (TREE_CODE (type) != RECORD_TYPE && TREE_CODE (type) != UNION_TYPE)
    return false;
  if (visited->add (type))
    return false;
  for (tree f = TYPE_FIELDS (type); f; f = TREE_CHAIN (f))
    if (TREE_CODE (f) == FIELD_DECL)
      {
	if (TREE_CODE (TREE_TYPE (f)) == POINTER_TYPE
	    && profiles_owning_ptr_p (f))
	  {
	    if (ip_owning_pointee_may_hold_non_owning_pointer_p
		  (TREE_TYPE (TREE_TYPE (f)), visited))
	      return true;
	  }
	else if (ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (f), visited))
	  return true;
      }
  return false;
}

/* True if VAR (a class-typed local, or an anonymous compiler-
   synthesized VAR_DECL materializing a value/reference to bind some
   call's own reference parameter -- never itself an SSA name, see
   this file's own top comment) was, as of its nearest reaching write
   before POINT, built from anything that would dangle if it escaped.
   Nothing in this function's own logic actually requires a class
   type -- its one type-specific gate, ip_type_may_hold_pointer_p,
   already returns true unconditionally for a POINTER_TYPE, so a
   pointer/reference-typed anonymous temp (see ip_escapes_locally_p's
   own ADDR_EXPR branch, which routes such a temp here) falls through
   to the exact same reaching-write recursion as a class-typed local
   always has.  */

/* Whether write W to VAR (a whole-object assignment or call, a field or
   element store, or a call given VAR's address) stores something that
   would dangle if VAR escaped.  */

static bool
ip_var_write_escapes_locally_p (gimple *w, int depth)
{
  if (gcall *call = dyn_cast<gcall *> (w))
    {
      if (ip_no_dangling_call_p (call) || ip_no_escape_call_p (call))
	return false;
      tree fndecl = gimple_call_fndecl (call);
      if (!fndecl)
	return true;
      return ip_call_args_escape_locally_p (call, fndecl, depth + 1);
    }
  if (is_gimple_assign (w) && gimple_assign_single_p (w))
    return ip_escapes_locally_p (gimple_assign_rhs1 (w), w, depth + 1);
  return true;
}

/* OBJ is an object whose contents a return carries: a variable (a named
   local, a RESULT_DECL), or the pointer to one (a hidden return slot's,
   an SSA default-def).  Whether REF ('var.f', '*v', 'v->a[i].g', '*q'
   with Q pointing into it) may be part of it, and whether pointer PTR may
   point into it -- '&var.f', OBJ itself, through copies, offsets and
   merges ('_1 = &t_5(D)->p', a loop's '# _4 = PHI <&x->_M_elems, _4 +
   32>'), or the result of a call given such a pointer ('int **q =
   slot_of (t)'), which may be derived from it.  May, not must: a store
   that could be into the returned object is one to check.  A pointer
   into OBJ obtained otherwise -- stashed by one call, returned by
   another -- isn't recognized.  */

static bool ip_ptr_into_object_1 (tree, tree, hash_set<gimple *> *);

static bool
ip_ref_in_object_1 (tree ref, tree obj, hash_set<gimple *> *seen)
{
  while (handled_component_p (ref))
    ref = TREE_OPERAND (ref, 0);
  if (ref == obj)
    return true;
  if (TREE_CODE (ref) == MEM_REF || TREE_CODE (ref) == INDIRECT_REF)
    return ip_ptr_into_object_1 (TREE_OPERAND (ref, 0), obj, seen);
  return false;
}

static bool
ip_ptr_into_object_1 (tree ptr, tree obj, hash_set<gimple *> *seen)
{
  if (ptr == obj && TREE_CODE (obj) == SSA_NAME)
    return true;
  if (TREE_CODE (ptr) == SSA_NAME && SSA_NAME_VAR (ptr) == obj)
    return true;
  if (TREE_CODE (ptr) == ADDR_EXPR)
    return ip_ref_in_object_1 (TREE_OPERAND (ptr, 0), obj, seen);
  if (TREE_CODE (ptr) != SSA_NAME)
    return false;
  gimple *def = SSA_NAME_DEF_STMT (ptr);
  if (seen->add (def))
    return false;
  if (gphi *phi = dyn_cast<gphi *> (def))
    {
      for (unsigned i = 0; i < gimple_phi_num_args (phi); ++i)
	if (ip_ptr_into_object_1 (gimple_phi_arg_def (phi, i), obj, seen))
	  return true;
      return false;
    }
  if (is_gimple_assign (def)
      && (gimple_assign_single_p (def)
	  || gimple_assign_rhs_code (def) == POINTER_PLUS_EXPR))
    return ip_ptr_into_object_1 (gimple_assign_rhs1 (def), obj, seen);
  if (gcall *call = dyn_cast<gcall *> (def))
    for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
      if (ip_ptr_into_object_1 (gimple_call_arg (call, i), obj, seen))
	return true;
  return false;
}

static bool
ip_ref_in_object_p (tree ref, tree obj)
{
  hash_set<gimple *> seen;
  return ip_ref_in_object_1 (ref, obj, &seen);
}

static bool
ip_ptr_into_object_p (tree ptr, tree obj)
{
  hash_set<gimple *> seen;
  return ip_ptr_into_object_1 (ptr, obj, &seen);
}

/* Whether statement W may execute before POINT on some path to it:
   earlier in POINT's own block, or in a block from which POINT's is
   reachable (through a loop, from later in the same block too).  */

static bool
ip_stmt_may_reach_p (gimple *w, gimple *point)
{
  basic_block wb = gimple_bb (w), pb = gimple_bb (point);
  if (!wb || !pb)
    return true;
  if (wb == pb)
    for (gimple_stmt_iterator gsi = gsi_for_stmt (w); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      if (gsi_stmt (gsi) == point)
	return true;
  auto_bitmap seen;
  auto_vec<basic_block> work;
  edge e;
  edge_iterator ei;
  FOR_EACH_EDGE (e, ei, wb->succs)
    work.safe_push (e->dest);
  while (!work.is_empty ())
    {
      basic_block b = work.pop ();
      if (b == pb)
	return true;
      if (!bitmap_set_bit (seen, b->index))
	continue;
      FOR_EACH_EDGE (e, ei, b->succs)
	work.safe_push (e->dest);
    }
  return false;
}

/* True if CALL passes a pointer into OBJ in a position that may mutate OBJ
   (i.e. non-const, non-[[not_invalidating]] receiver or parameter).  */

static bool
ip_call_may_mutate_object_p (gcall *call, tree fndecl, tree obj)
{
  bool is_member = fndecl && DECL_IOBJ_MEMBER_FUNCTION_P (fndecl);
  tree arg_type = fndecl ? TYPE_ARG_TYPES (TREE_TYPE (fndecl)) : NULL_TREE;
  for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
       arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
    {
      tree arg = gimple_call_arg (call, i);
      if (!ip_ptr_into_object_p (arg, obj))
	continue;
      if (!fndecl)
	return true;
      if (i == 0 && is_member)
	{
	  if (!DECL_CONST_MEMFUNC_P (fndecl)
	      && !profiles_not_invalidating_p (fndecl))
	    return true;
	  continue;
	}
      unsigned pos = is_member ? (i - 1) : i;
      if (profiles_not_invalidating_at_position_p (fndecl, pos))
	continue;
      tree param_type
	= (arg_type && TREE_VALUE (arg_type) != void_type_node)
	  ? TREE_VALUE (arg_type) : NULL_TREE;
      if (param_type)
	{
	  if ((POINTER_TYPE_P (param_type)
	       || TREE_CODE (param_type) == REFERENCE_TYPE)
	      && !CP_TYPE_CONST_P (TREE_TYPE (param_type)))
	    return true;
	}
      else if (!POINTER_TYPE_P (TREE_TYPE (arg))
	       || !CP_TYPE_CONST_P (TREE_TYPE (TREE_TYPE (arg))))
	return true;
    }
  return false;
}

static bool
ip_var_contents_escape_locally_p (tree var, gimple *point, int depth)
{
  if (depth > 16)
    return true;
  {
    hash_set<tree> visited;
    if (!ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (var), &visited))
      return false; /* Structurally cannot hold a pointer -- nothing to trace.  */
  }
  static hash_set<tree> *in_progress;
  if (!in_progress)
    in_progress = new hash_set<tree>;
  if (in_progress->add (var))
    return false;
  struct guard_t
  {
    hash_set<tree> *s;
    tree v;
    ~guard_t () { s->remove (v); }
  } guard { in_progress, var };
  /* Every whole-object write that may reach POINT ...  */
  ip_var_reach_info info;
  ip_compute_var_reach_info (cfun, var, &info);
  auto_vec<gimple *> reaching;
  ip_var_reaching_defs_before_stmt (&info, var, point, &reaching);
  for (gimple *w : reaching)
    if (ip_var_write_escapes_locally_p (w, depth))
      return true;
  /* ... and every store into part of VAR that may come before POINT
     ('t.z = &c' after 't = {}', 't.a[0].p = q') and every call given
     VAR's address or part of it ('fill (&t, &c)'): the last
     whole-object write alone says nothing about what was stored into
     VAR after it.  */
  bool partial_writes = false;
  basic_block bb;
  FOR_EACH_BB_FN (bb, cfun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *s = gsi_stmt (gsi);
	if (s == point || reaching.contains (s) || gimple_clobber_p (s)
	    || !ip_stmt_may_reach_p (s, point))
	  continue;
	bool writes = false;
	if (is_gimple_assign (s) && gimple_assign_single_p (s))
	  {
	    tree lhs = gimple_assign_lhs (s);
	    writes = lhs != var && ip_ref_in_object_p (lhs, var);
	  }
	else if (gcall *call = dyn_cast<gcall *> (s))
	  {
	    tree lhs = gimple_call_lhs (call);
	    if (lhs && lhs != var && ip_ref_in_object_p (lhs, var))
	      {
		partial_writes = true;
		if (ip_var_write_escapes_locally_p (s, depth))
		  return true;
		continue;
	      }
	    /* Given VAR's address ('fill (&t, &c)'): what it could store
	       into VAR is one of its other arguments.  Not a destructor,
	       which ends VAR rather than storing into it, nor a call
	       already among VAR's own defining statements.  */
	    tree fndecl = gimple_call_fndecl (call);
	    if (ip_defines_var_p (call, var)
		|| (fndecl && DECL_DESTRUCTOR_P (fndecl)))
	      continue;
	    if (!ip_call_may_mutate_object_p (call, fndecl, var))
	      continue;
	    partial_writes = true;
	    if (ip_no_dangling_call_p (call) || ip_no_escape_call_p (call))
	      continue;
	    if (!fndecl)
	      return true;
	    bool is_member = DECL_IOBJ_MEMBER_FUNCTION_P (fndecl);
	    tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fndecl));
	    for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
		 arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	      {
		tree arg = gimple_call_arg (call, i);
		if (ip_ptr_into_object_p (arg, var))
		  continue;
		if (i == 0 && is_member)
		  {
		    if (ip_escapes_locally_p (arg, call, depth + 1))
		      return true;
		    continue;
		  }
		tree param_type
		  = (arg_type && TREE_VALUE (arg_type) != void_type_node)
		    ? TREE_VALUE (arg_type) : NULL_TREE;
		if (ip_call_argument_escapes_locally_p (arg, param_type,
							call, depth + 1))
		  return true;
	      }
	    continue;
	  }
	if (!writes)
	  continue;
	partial_writes = true;
	if (ip_var_write_escapes_locally_p (s, depth))
	  return true;
      }
  /* A parameter's initial value is supplied by the caller and cannot
     contain the address of any local variable on this stack frame; if
     no writes inside this function stored a local address into it, it
     does not escape.  */
  if (TREE_CODE (var) == PARM_DECL)
    return false;
  /* Truly nothing found -- conservative default-deny.  */
  return reaching.is_empty () && !partial_writes;
}

/* Returns 1 if STMT writes through V_PTR with contents that escape, 0
   if it writes through V_PTR safely, -1 if STMT isn't a write through
   V_PTR at all.  A write is to the whole object or to any part of it
   ('v->f = &c', '<retval>->__p = make_unique ()'), as a value
   initialization or a constructor folded into member stores leaves
   it -- or a call given V_PTR or the address of part of it, in any
   position ('push_back (v, &p)', 'string::string (&v->a[0])',
   'fill (&c, v)'), which may store its other arguments there:

   - The call's own return value elided into (part of) *V_PTR:
     '*ret_6(D) = g (ref_5); [return slot optimization]' --
     ip_call_escapes_locally_p, which applies the return type's own
     capacity gate and checks the call's arguments.

   - Given V_PTR or part of it: every OTHER argument, against its own
     parameter type (ip_call_argument_escapes_locally_p) -- never the
     ones naming V_PTR, which are the object being computed.  Not a
     destructor, which ends the object rather than storing into it.  */

static int
ip_hidden_retslot_write_safe_p (gimple *stmt, tree v_ptr, int depth)
{
  if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
    {
      if (gimple_clobber_p (stmt)
	  || !ip_ref_in_object_p (gimple_assign_lhs (stmt), v_ptr))
	return -1;
      return ip_escapes_locally_p (gimple_assign_rhs1 (stmt), stmt,
				   depth + 1) ? 1 : 0;
    }
  gcall *call = dyn_cast<gcall *> (stmt);
  if (!call)
    return -1;
  tree lhs = gimple_call_lhs (call);
  if (lhs && ip_ref_in_object_p (lhs, v_ptr))
    return ip_call_escapes_locally_p (call, depth + 1) ? 1 : 0;
  tree fndecl = gimple_call_fndecl (call);
  if (fndecl && DECL_DESTRUCTOR_P (fndecl))
    return -1;
  if (!ip_call_may_mutate_object_p (call, fndecl, v_ptr))
    return -1;
  if (ip_no_dangling_call_p (call) || ip_no_escape_call_p (call))
    return 0;
  if (!fndecl)
    return 1; /* Indirect call: can't see its parameters -- default-deny.  */
  tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fndecl));
  for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
       arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
    {
      tree arg = gimple_call_arg (call, i);
      if (ip_ptr_into_object_p (arg, v_ptr))
	continue;
      tree param_type
	= (arg_type && TREE_VALUE (arg_type) != void_type_node)
	  ? TREE_VALUE (arg_type) : NULL_TREE;
      if (ip_call_argument_escapes_locally_p (arg, param_type, call,
					       depth + 1))
	return 1;
    }
  return 0;
}

/* V_PTR is the hidden "where to construct the return value" pointer
   (confirmed by the caller: an SSA default-def whose SSA_NAME_VAR is
   this function's own RESULT_DECL, DECL_BY_REFERENCE set). Unlike
   ip_resolve_nrv_var/ip_resolve_nrv_call (for a RESULT_DECL reached as
   a bare, SSA-less node, a different ABI shape), there is no
   separately-named NRV-elided local to resolve here at all --
   construction and every subsequent mutating call write directly
   through V_PTR itself, in place, from the first statement.  Every
   write through V_PTR that may come before POINT (ip_stmt_may_reach_p,
   so one on either arm of a branch too) is checked, as ip_var_contents_
   escape_locally_p does for a named local.

   Default-deny applies here too, same as everywhere else in this file:
   finding at least one recognized write and confirming IT is safe is
   what justifies returning false; finding NOTHING recognizable at all
   means we simply don't know how V_PTR's contents were established,
   and must default to true -- exactly what ip_result_decl_escapes_
   locally_p's own final 'return true;' already does when neither of
   ITS resolution attempts finds anything.  */

static bool
ip_hidden_retslot_contents_escape_locally_p (tree v_ptr, gimple *point,
					      int depth)
{
  if (depth > 16)
    return true;
  bool found_any = false;
  basic_block bb;
  FOR_EACH_BB_FN (bb, cfun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *s = gsi_stmt (gsi);
	if (s == point || !ip_stmt_may_reach_p (s, point))
	  continue;
	int r = ip_hidden_retslot_write_safe_p (s, v_ptr, depth);
	if (r == 1)
	  return true;
	if (r == 0)
	  found_any = true;
      }
  return !found_any; /* Nothing recognizable found at all -- default-deny.  */
}

/* RESULT_DECL is this function's own return-value slot, reached
   either directly (a bare '<retval>' GIMPLE_RETURN operand) or via an
   SSA-name wrapper: a chained "return callee(...);" for a non-
   trivially-copyable return type (e.g. std::vector<T>) routes
   guaranteed copy elision through an invisible reference-to-return-
   slot parameter instead of materializing a plain value, confirmed
   directly via gdb inspection of the exact eager, pre-CFG GIMPLE this
   pass itself walks: 'struct vector & _3(D); ... *_3(D) = f2 (&tmp);
   return _3(D);' for a std::vector<int> return, unlike a plain-value
   type's 'D.3006 = f1 (&tmp); return D.3006;'. Same two-step
   resolution ip_check_return_escape's own top-level normalization
   already applies to the bare case: try ip_resolve_nrv_var first (a
   real named substitute may still exist), else ip_resolve_nrv_call
   (the nearest call actually producing this value), else the safe,
   honestly-inconclusive default-deny.  */

static bool
ip_result_decl_escapes_locally_p (tree result_decl, gimple *point, int depth)
{
  if (tree nrv_var = ip_resolve_nrv_var (result_decl, point))
    return ip_escapes_locally_p (nrv_var, point, depth);
  if (gcall *call = ip_resolve_nrv_call (result_decl, point))
    return ip_call_escapes_locally_p (call, depth);
  /* Built in place, in the return slot ('<retval> = {};', '<retval> =
     g;', then '<retval>.f = v;'), as a class returned in memory is
     ('std::tm t{}; t.tm_year = 126; return t;'): what was written
     there.  */
  if (TREE_CODE (result_decl) == RESULT_DECL
      && !TYPE_REF_P (TREE_TYPE (result_decl)))
    return ip_var_contents_escape_locally_p (result_decl, point, depth + 1);
  return true;
}

/* True if CALL is a fresh heap allocation (operator new, [[owner]] factory,
   or C malloc/calloc/realloc/aligned_alloc).  */

static bool
ip_heap_alloc_call_p (gcall *call)
{
  tree callee = gimple_call_fndecl (call);
  if (!callee)
    return false;
  if (DECL_IS_OPERATOR_NEW_P (callee) || profiles_owning_ptr_p (callee))
    return true;
  if (tree name = DECL_NAME (callee))
    {
      const char *id = IDENTIFIER_POINTER (name);
      return strcmp (id, "malloc") == 0 || strcmp (id, "calloc") == 0
	     || strcmp (id, "realloc") == 0 || strcmp (id, "aligned_alloc") == 0;
    }
  return false;
}

/* True if the pointee of fresh heap allocation ALLOC_SSA had a pointer to a
   local stored into it (via a direct MEM_REF store or a mutating call) before
   POINT.  */

static bool
ip_alloc_pointee_escapes_locally_p (tree alloc_ssa, gimple *point, int depth)
{
  if (depth > 16 || TREE_CODE (alloc_ssa) != SSA_NAME
      || !POINTER_TYPE_P (TREE_TYPE (alloc_ssa)))
    return false;
  gimple *def = SSA_NAME_DEF_STMT (alloc_ssa);
  gcall *alloc_call = dyn_cast<gcall *> (def);
  if (!alloc_call || !ip_heap_alloc_call_p (alloc_call))
    return false;

  static hash_set<tree> *in_progress;
  if (!in_progress)
    in_progress = new hash_set<tree>;
  if (in_progress->add (alloc_ssa))
    return false;
  struct guard_t
  {
    hash_set<tree> *s;
    tree v;
    ~guard_t () { s->remove (v); }
  } guard { in_progress, alloc_ssa };

  /* Collect SSA/local-var aliases derived from ALLOC_SSA.  */
  hash_set<tree> aliases;
  aliases.add (alloc_ssa);
  bool grew = true;
  basic_block bb;
  while (grew)
    {
      grew = false;
      FOR_EACH_BB_FN (bb, cfun)
	{
	  for (gphi_iterator gpi = gsi_start_phis (bb); !gsi_end_p (gpi);
	       gsi_next (&gpi))
	    {
	      gphi *phi = gpi.phi ();
	      for (unsigned i = 0; i < gimple_phi_num_args (phi); ++i)
		if (aliases.contains (gimple_phi_arg_def (phi, i)))
		  {
		    if (!aliases.add (gimple_phi_result (phi)))
		      grew = true;
		    break;
		  }
	    }
	  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	       gsi_next (&gsi))
	    {
	      gimple *s = gsi_stmt (gsi);
	      if (!is_gimple_assign (s) || gimple_clobber_p (s))
		continue;
	      tree_code code = gimple_assign_rhs_code (s);
	      if (gimple_assign_single_p (s) || CONVERT_EXPR_CODE_P (code)
		  || code == POINTER_PLUS_EXPR)
		{
		  tree rhs = gimple_assign_rhs1 (s);
		  tree lhs = gimple_assign_lhs (s);
		  if (aliases.contains (rhs)
		      && (TREE_CODE (lhs) == SSA_NAME
			  || (VAR_P (lhs) && !is_global_var (lhs))))
		    if (!aliases.add (lhs))
		      grew = true;
		}
	    }
	}
    }

  /* Check stores and mutating calls through any alias reaching POINT.  */
  FOR_EACH_BB_FN (bb, cfun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *s = gsi_stmt (gsi);
	if (s == point || s == def || gimple_clobber_p (s)
	    || !ip_stmt_may_reach_p (s, point))
	  continue;
	if (is_gimple_assign (s) && gimple_assign_single_p (s))
	  {
	    tree lhs = gimple_assign_lhs (s);
	    tree root = lhs;
	    while (TREE_CODE (root) == COMPONENT_REF
		   || TREE_CODE (root) == ARRAY_REF
		   || TREE_CODE (root) == BIT_FIELD_REF
		   || TREE_CODE (root) == VIEW_CONVERT_EXPR)
	      root = TREE_OPERAND (root, 0);
	    if ((TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
		&& aliases.contains (TREE_OPERAND (root, 0)))
	      {
		hash_set<tree> visited;
		if (ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (lhs),
							   &visited)
		    && ip_escapes_locally_p (gimple_assign_rhs1 (s), s,
					     depth + 1))
		  return true;
	      }
	    continue;
	  }
	gcall *call = dyn_cast<gcall *> (s);
	if (!call || ip_no_dangling_call_p (call) || ip_no_escape_call_p (call))
	  continue;
	if (tree lhs = gimple_call_lhs (call))
	  {
	    tree root = lhs;
	    while (TREE_CODE (root) == COMPONENT_REF
		   || TREE_CODE (root) == ARRAY_REF
		   || TREE_CODE (root) == BIT_FIELD_REF
		   || TREE_CODE (root) == VIEW_CONVERT_EXPR)
	      root = TREE_OPERAND (root, 0);
	    if ((TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
		&& aliases.contains (TREE_OPERAND (root, 0)))
	      {
		hash_set<tree> visited;
		if (ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (lhs),
							   &visited)
		    && ip_call_escapes_locally_p (call, depth + 1))
		  return true;
	      }
	  }
	tree fndecl = gimple_call_fndecl (call);
	if (fndecl && DECL_DESTRUCTOR_P (fndecl))
	  continue;
	bool is_member = fndecl && DECL_IOBJ_MEMBER_FUNCTION_P (fndecl);
	tree fn_arg_types
	  = fndecl ? TYPE_ARG_TYPES (TREE_TYPE (fndecl)) : NULL_TREE;
	bool mutates = false;
	{
	  tree arg_type = fn_arg_types;
	  for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
	       arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	    {
	      tree arg = gimple_call_arg (call, i);
	      if (!aliases.contains (arg))
		continue;
	      if (!fndecl)
		{
		  mutates = true;
		  break;
		}
	      if (i == 0 && is_member)
		{
		  if (!DECL_CONST_MEMFUNC_P (fndecl)
		      && !profiles_not_invalidating_p (fndecl))
		    {
		      tree ctx = DECL_CONTEXT (fndecl);
		      hash_set<tree> visited;
		      if (!ctx || !TYPE_P (ctx)
			  || ip_type_may_hold_non_owning_pointer_p (ctx,
								    &visited))
			mutates = true;
		    }
		  continue;
		}
	      unsigned pos = is_member ? (i - 1) : i;
	      if (profiles_not_invalidating_at_position_p (fndecl, pos))
		continue;
	      tree param_type
		= (arg_type && TREE_VALUE (arg_type) != void_type_node)
		  ? TREE_VALUE (arg_type) : NULL_TREE;
	      if (param_type && POINTER_TYPE_P (param_type)
		  && !CP_TYPE_CONST_P (TREE_TYPE (param_type)))
		{
		  tree ptee = TREE_TYPE (param_type);
		  hash_set<tree> visited;
		  if (VOID_TYPE_P (ptee)
		      || ip_type_may_hold_non_owning_pointer_p (ptee, &visited))
		    mutates = true;
		}
	      else if (!param_type)
		mutates = true;
	    }
	}
	if (!mutates)
	  continue;
	if (!fndecl)
	  return true;
	tree arg_type = fn_arg_types;
	for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
	     arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	  {
	    tree arg = gimple_call_arg (call, i);
	    if (aliases.contains (arg))
	      continue;
	    if (i == 0 && is_member)
	      {
		if (ip_escapes_locally_p (arg, call, depth + 1))
		  return true;
		continue;
	      }
	    tree param_type
	      = (arg_type && TREE_VALUE (arg_type) != void_type_node)
		? TREE_VALUE (arg_type) : NULL_TREE;
	    if (ip_call_argument_escapes_locally_p (arg, param_type,
						    call, depth + 1))
	      return true;
	  }
      }
  return false;
}

/* True if EXPR, evaluated at POINT, would dangle if it (or a value
   derived from it) escaped the current function by being returned.  */

static bool
ip_escapes_locally_p (tree expr, gimple *point, int depth)
{
  if (depth > 16)
    return true;
  STRIP_NOPS (expr);

  if (CONSTANT_CLASS_P (expr))
    return false; /* A literal (e.g. a null-pointer constant) never dangles.  */

  if (TREE_CODE (expr) == CONSTRUCTOR)
    {
      /* Whole-object zero/aggregate initialization ("Widget{}"): check
	 each initialized element's own value (an empty CONSTRUCTOR, the
	 common case, trivially has none).  */
      unsigned HOST_WIDE_INT i;
      tree val;
      FOR_EACH_CONSTRUCTOR_VALUE (CONSTRUCTOR_ELTS (expr), i, val)
	if (val && ip_escapes_locally_p (val, point, depth + 1))
	  return true;
      return false;
    }

  if (TREE_CODE (expr) == ADDR_EXPR)
    {
      tree base = TREE_OPERAND (expr, 0);
      /* An anonymous, compiler-synthesized temporary (DECL_ARTIFICIAL,
	 no user-given name) that exists solely to give some call's own
	 reference parameter an addressable value to bind to -- e.g.
	 'auto& ref = v[0]; container.push_back(&ref);' lowers to 'D.xxx
	 = ref_7; push_back(&D.xxx);', or a literal/rvalue argument
	 ('f(7)' binding 'const int&') materializes the same shape.
	 Asking "is D.xxx's own slot local" (the fallback below) is
	 always, uselessly, true for any VAR_DECL -- recurse into what
	 was actually computed and stored into it instead, via the
	 exact same reaching-write recursion ip_var_contents_escape_
	 locally_p already performs for class-typed locals (confirmed
	 via gdb this function's own logic never actually required a
	 class type -- its one type gate, ip_type_may_hold_pointer_p,
	 already returns true unconditionally for a POINTER_TYPE, and
	 false for a type that structurally cannot hold one at all,
	 e.g. a plain int or a stateless std::allocator).

	 This recursion resolves two genuinely different questions, only
	 one of which it actually proves:

	 - "Does what was stored into the temp itself dangle" (e.g. does
	   ref_7 trace to a local) -- this IS soundly proven, via the
	   existing, unmodified escape logic (confirmed via gdb: false
	   for a plain T& container parameter, true for const T&/T&&,
	   fix C's own logic, reached one layer deeper through operator[]
	   's own receiver-argument check). A literal, or a value whose
	   type structurally cannot hold a pointer (TYPE gate above),
	   trivially also answers false here.

	 - "Does the CALLEE retain the reference's own address (the
	   temp's transient storage itself), rather than reading through
	   it once" -- this is NOT provable from the call site at all
	   (the callee's body is never inspected, by this project's own
	   standing rule) and is NOT what this recursion checks. Passing
	   it is a deliberate, explicit trust decision, confirmed with
	   the user: it should be rare for a function taking a reference-
	   to-const/rvalue-reference parameter to incorrectly retain that
	   reference (or its address) rather than just reading through
	   it, and if it does, and that function is itself compiled under
	   the invalidation profile, ITS OWN return-escape check (e.g.
	   the direct-parameter-value fix just above this one in the
	   file's own history) would independently catch it there. This
	   trust applies uniformly to any callee bound this way -- a
	   standard-library operation like push_back, or a wholly
	   arbitrary, separately-declared opaque function alike (see the
	   nonempty-return-type-bad.C/nontrivial-return-escape-bad.C
	   tests' own comments for the deliberately-NOT-covered contrast:
	   a GENUINELY-NAMED argument, not a temporary, gets none of this
	   trust).

	 A GENUINELY-NAMED decl (an ordinary parameter or local,
	 DECL_ARTIFICIAL false) is deliberately excluded from the above
	 and keeps falling through to ip_local_var_p unchanged -- this
	 one, by contrast, IS still just as conservative as ever:
	 confirmed via gdb 'push_back(p)'/'push_back(&local)' have no
	 intermediate temp to see through at all (p/local are themselves
	 already addressable lvalues, so their own address binds the
	 reference parameter directly, with no anonymous VAR_DECL in
	 between) -- p/local's own lifetime independently extends beyond
	 this one call, so neither of the two questions above is even
	 the right one to ask; there is nothing here for the trust
	 premise above to apply to.  */
      if (VAR_P (base) && DECL_ARTIFICIAL (base) && !DECL_NAME (base)
	  && !ip_type_may_own_storage_p (TREE_TYPE (base)))
	return ip_var_contents_escape_locally_p (base, point, depth + 1);
      tree root = ip_object_root (base);
      if (TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
	return ip_escapes_locally_p (TREE_OPERAND (root, 0), point, depth + 1);
      return (VAR_P (root) || TREE_CODE (root) == PARM_DECL)
	     && ip_local_var_p (root);
    }
  if (TREE_CODE (expr) == POINTER_PLUS_EXPR)
    /* Pointer arithmetic ('result + n', the common
       '++result'-in-a-loop shape libstdc++'s own
       __uninitialized_copy_a returns -- confirmed directly by reading
       its source, bits/stl_uninitialized.h) never changes WHETHER the
       pointer traces back to a local, only where within the same
       storage it points -- so this inherits its base operand's own
       answer exactly, ignoring the offset (operand 1) entirely.  */
    return ip_escapes_locally_p (TREE_OPERAND (expr, 0), point, depth + 1);
  if (TREE_CODE (expr) == PARM_DECL)
    return false;
  if (TREE_CODE (expr) == SSA_NAME)
    {
      {
	/* The chained-elision shape ip_result_decl_escapes_locally_p's
	   own comment documents -- a default-def SSA name whose
	   SSA_NAME_VAR is this function's own RESULT_DECL, not an
	   ordinary parameter. Confirmed via gdb this is genuinely a
	   default-def (SSA_NAME_IS_DEFAULT_DEF true, def_stmt
	   GIMPLE_NOP) for a non-trivially-copyable return type, so it
	   must be checked BEFORE the blanket default-def rule just
	   below -- that rule is correct only for an actual incoming
	   parameter ("never &local"), and was, before this check
	   existed, silently and wrongly applied to this shape too,
	   treating ANY "return callee(...);" of such a type as
	   automatically safe with zero analysis of callee's own
	   arguments at all.  */
	tree ssa_var = SSA_NAME_VAR (expr);
	/* The invisible-reference-return ABI shape specifically (DECL_BY_
	   REFERENCE set): construction and every subsequent mutating call
	   write directly through EXPR itself, in place, from the first
	   statement -- no separately-named NRV-elided local to resolve at
	   all, unlike the plain-RESULT_DECL case just below, so it needs
	   its own, more specific resolution (ip_hidden_retslot_contents_
	   escape_locally_p's own comment has the full story).  Checked
	   first since the plain RESULT_DECL check below doesn't care about
	   DECL_BY_REFERENCE at all and would otherwise always win.  */
	if (ssa_var && TREE_CODE (ssa_var) == RESULT_DECL
	    && DECL_BY_REFERENCE (ssa_var))
	  return ip_hidden_retslot_contents_escape_locally_p (expr, point, depth);
	if (ssa_var && TREE_CODE (ssa_var) == RESULT_DECL)
	  return ip_result_decl_escapes_locally_p (ssa_var, point, depth);
	/* Any REFERENCE-SHAPED parameter's own default-def SSA_NAME,
	   read directly with no ADDR_EXPR at all, already IS
	   effectively "an address" -- not an ordinary value flowing in
	   the way the blanket default-def rule just below assumes.
	   TYPE_REF_P is true for BOTH shapes this covers: a DECL_BY_
	   REFERENCE parameter (confirmed via gdb this is genuinely how
	   'std::string_view f(std::string x) { return x; }' reaches
	   this function: no ADDR_EXPR at all, x's own default-def
	   passed directly as the conversion operator's 'this'
	   argument, since x's own type is already reference-shaped),
	   and a GENUINE reference parameter read directly -- confirmed
	   via gdb this is ALSO exactly how 'const int* f(const int& x)
	   { return &x; }' reaches this function: since x is already
	   reference-typed, '&x' lowers to simply reading x's own SSA
	   value (a reference already holds its referent's address
	   natively), producing no ADDR_EXPR to catch this via the
	   ADDR_EXPR branch above at all.  This second shape was a
	   genuine, previously-untested gap in ip_local_var_p's own
	   const-ref/rvalue-ref extension: that extension was only ever
	   reached via an ADDR_EXPR of a LOCAL reference variable
	   needing a second materialization to bind yet another
	   function's own reference parameter (e.g. 'ret.push_back
	   (&ref)'), never via a reference PARAMETER's own value read
	   directly, with nothing else involved.

	   ip_local_var_p itself already has the right logic for every
	   sub-case reached here (DECL_BY_REFERENCE; genuine const T&/
	   T&&; genuine plain T&, which it correctly still reports as
	   NOT local) -- so, unlike the old DECL_BY_REFERENCE-only gate,
	   an ordinary, NON-reference-typed parameter's own value
	   ('int* f(int* p) { return p; }') is the only shape excluded
	   from this check now, correctly left to keep falling through
	   to the blanket default-def rule below -- its own value
	   genuinely doesn't dangle, same as always.  */
	if (ssa_var && TREE_CODE (ssa_var) == PARM_DECL
	    && TYPE_REF_P (TREE_TYPE (ssa_var)))
	  return ip_local_var_p (ssa_var);
      }
      if (SSA_NAME_IS_DEFAULT_DEF (expr))
	return false; /* A parameter's own default-def; never &local.  */
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (gimple_code (def) == GIMPLE_PHI)
	{
	  /* A loop makes PHIs reach themselves ('p = p;' in a loop is
	     '# p_1 = PHI <p_2(D), p_1>'), which used to recurse to the
	     depth limit and deny.  A value going around such a cycle
	     comes from some PHI's other argument, which the frame that
	     first reached that PHI checks; a PHI met again adds nothing.  */
	  static hash_set<gimple *> *in_progress;
	  if (!in_progress)
	    in_progress = new hash_set<gimple *>;
	  gphi *phi = as_a<gphi *> (def);
	  if (in_progress->add (phi))
	    return false;
	  bool escapes = false;
	  for (unsigned i = 0; i < gimple_phi_num_args (phi) && !escapes; ++i)
	    escapes = ip_escapes_locally_p (gimple_phi_arg_def (phi, i), point,
					    depth + 1);
	  in_progress->remove (phi);
	  return escapes;
	}
      if (is_gimple_assign (def)
	  && (gimple_assign_single_p (def)
	      || (POINTER_TYPE_P (TREE_TYPE (expr))
		  && CONVERT_EXPR_CODE_P (gimple_assign_rhs_code (def)))))
	return ip_escapes_locally_p (gimple_assign_rhs1 (def), point, depth + 1);
      if (gimple_code (def) == GIMPLE_CALL)
	{
	  if (ip_call_escapes_locally_p (as_a<gcall *> (def), depth + 1))
	    return true;
	  return ip_alloc_pointee_escapes_locally_p (expr, point, depth + 1);
	}
      return false; /* Some other computed value -- not itself a pointer.  */
    }
  if (VAR_P (expr))
    {
      if (is_global_var (expr))
	return false;
      return ip_var_contents_escape_locally_p (expr, point, depth + 1);
    }
  if (TREE_CODE (expr) == RESULT_DECL)
    /* Typically (though no longer exclusively, see the SSA_NAME case
       above) reached once ip_check_return_escape's own call to
       ip_resolve_nrv_var has already failed to find a named
       substitute -- i.e. EXPR's contents were never separately
       written to any VAR_DECL at all, constructed instead via
       guaranteed copy elision straight through a chain of aggregate-
       returning calls. ip_result_decl_escapes_locally_p tries that
       same resolution fresh (a redundant, quick, always-failing
       lookup in that common case, but the one genuinely needed for a
       RESULT_DECL reached some other way) before falling back to
       ip_resolve_nrv_call exactly as before.  */
    return ip_result_decl_escapes_locally_p (expr, point, depth + 1);
  if (TREE_CODE (expr) == COMPONENT_REF)
    {
      /* A data member read directly ('this->value'/'obj.value'), with
	 no ADDR_EXPR at all -- confirmed via gdb this is exactly how
	 'struct Handle { int &value; }; int& Handle::get() const {
	 return value; }' reaches this function: the SSA_NAME dispatch
	 above recurses into its own def_stmt's rhs1, landing here on a
	 bare COMPONENT_REF.

	 ANY FIELD_DECL that is itself REFERENCE_TYPE -- plain 'T&' OR
	 'const T&'/'T&&' alike -- is trusted here, deliberately NOT
	 mirroring the const-ref/rvalue-ref restriction this file
	 applies to a PARM_DECL (ip_local_var_p) or to a reference-bound
	 CALL ARGUMENT elsewhere in this file.  The reasoning for THOSE
	 restrictions doesn't carry over to a member read: a PARAMETER's
	 const-ref/rvalue-ref binding to a caller-supplied temporary has
	 a lifetime scoped to roughly THIS SAME call, so returning it
	 directly could manufacture a NEW dangling reference local to
	 THIS activation. A member's binding, by contrast, happened in
	 an entirely separate, already-finished EARLIER activation (the
	 object's own construction) -- by the time this function reads
	 it, whether it's valid was already, irrevocably settled one way
	 or the other, and nothing this read does can be what newly
	 breaks it. Confirmed via gdb/direct testing: a plain-ref
	 member's own too-short-lived binding ('Handle make() { int x =
	 5; return Handle{x}; }') is independently, already flagged at
	 ITS OWN construction site, not here -- re-flagging an already-
	 settled member's every subsequent read, the same way this file
	 never re-validates an ordinary parameter's own value at each of
	 its uses, would be pure redundancy, not soundness.  Whether
	 CONST-ref/rvalue-ref member construction is equally well
	 covered at ITS OWN site is a separate, open question (aggregate
	 reference-member lifetime extension is one of the more
	 esoteric corners of the standard, distinct per aggregate vs.
	 non-aggregate enclosing class) -- genuinely out of scope here,
	 since it does not change the answer to the question THIS read
	 site is actually being asked.  */
      tree field = TREE_OPERAND (expr, 1);
      if (TREE_CODE (field) == FIELD_DECL)
	{
	  if (TREE_CODE (TREE_TYPE (field)) == REFERENCE_TYPE)
	    return false;
	  if (TREE_CODE (TREE_TYPE (field)) == POINTER_TYPE)
	    {
	      tree base = ip_object_root (expr);
	      if (TREE_CODE (base) == MEM_REF)
		base = TREE_OPERAND (base, 0);
	      tree decl = ip_trackable_decl (base);
	      if (decl && (VAR_P (decl) || TREE_CODE (decl) == PARM_DECL))
		return ip_var_contents_escape_locally_p (decl, point, depth + 1);
	      if (decl && is_global_var (decl))
		return false;
	    }
	}
    }
  if (TREE_CODE (expr) == MEM_REF)
    {
      tree base = TREE_OPERAND (expr, 0);
      tree decl = ip_trackable_decl (base);
      if (decl && (VAR_P (decl) || TREE_CODE (decl) == PARM_DECL))
	return ip_var_contents_escape_locally_p (decl, point, depth + 1);
      if (decl && is_global_var (decl))
	return false;
      return ip_escapes_locally_p (base, point, depth + 1);
    }
  return true; /* Unrecognized shape: conservative default-deny.  */
}

/* True if S is a "VAR ={v} {CLOBBER(...)}" end-of-storage marker for
   a local VAR_DECL of TYPE (ignoring top-level qualifiers).  */

static bool
ip_clobber_of_type_p (gimple *s, tree type)
{
  if (!is_gimple_assign (s) || !gimple_clobber_p (s))
    return false;
  tree lhs = gimple_assign_lhs (s);
  return VAR_P (lhs)
	 && same_type_ignoring_top_level_qualifiers_p (TREE_TYPE (lhs), type);
}

/* RETVAL is a bare RESULT_DECL ("<retval>") -- Named Return Value
   optimization has elided the copy from some local variable entirely
   (there is no "<retval> = result;" statement anywhere to trace via
   ip_nearest_write_before, confirmed via a direct -fdump-tree-ssa-
   details reading, not assumed).  NRV requires there be exactly one
   eligible local candidate, so the local VAR_DECL whose own end-of-
   storage clobber is the nearest one preceding POINT is, in practice,
   that variable: every local's storage ends with exactly such a
   clobber at scope exit, and it is the last thing to happen before
   the return for the one NRV actually elided.  Returns NULL_TREE if
   no such clobber can be found at all (the safe, honestly-inconclusive
   answer -- ip_escapes_locally_p's own final "unrecognized shape"
   fallback still applies to the bare RESULT_DECL in that case).  */

static tree
ip_resolve_nrv_var (tree retval, gimple *point)
{
  /* Its premise: nothing writes RETVAL itself.  Where something does
     ('<retval> = std::no_dangling<tm> (t);', '<retval> = {};'), that
     write is what's returned, and a local of the same type that
     happens to end nearby ('t') isn't.  */
  {
    basic_block wb;
    FOR_EACH_BB_FN (wb, cfun)
      for (gimple_stmt_iterator gsi = gsi_start_bb (wb); !gsi_end_p (gsi);
	   gsi_next (&gsi))
	{
	  gimple *s = gsi_stmt (gsi);
	  tree lhs = (is_gimple_assign (s) && !gimple_clobber_p (s)
		      ? gimple_assign_lhs (s)
		      : is_gimple_call (s) ? gimple_call_lhs (s) : NULL_TREE);
	  if (lhs && lhs == retval)
	    return NULL_TREE;
	}
  }
  basic_block bb = gimple_bb (point);
  for (gimple_stmt_iterator gsi = gsi_for_stmt (point); !gsi_end_p (gsi);)
    {
      gsi_prev (&gsi);
      if (gsi_end_p (gsi))
	break;
      gimple *s = gsi_stmt (gsi);
      if (ip_clobber_of_type_p (s, TREE_TYPE (retval)))
	return gimple_assign_lhs (s);
    }
  for (basic_block d = get_immediate_dominator (CDI_DOMINATORS, bb); d;
       d = get_immediate_dominator (CDI_DOMINATORS, d))
    for (gimple_stmt_iterator gsi = gsi_start_bb (d); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      if (ip_clobber_of_type_p (gsi_stmt (gsi), TREE_TYPE (retval)))
	return gimple_assign_lhs (gsi_stmt (gsi));
  return NULL_TREE;
}

/* True if CALL is an elided aggregate-returning call -- its own
   result never captured by an ordinary NAMED-local assignment --
   whose callee's own return type matches TYPE. Two distinct shapes
   both count, both confirmed directly via -fdump-tree-gimple-raw and
   live debugger inspection of the exact, eager GIMPLE this pass
   itself walks:

   - gimple_call_lhs genuinely NULL: guaranteed copy elision
     constructing a class prvalue straight into its ultimate
     destination with no return-slot argument at all (a trivially-
     constructible/destructible, elided-entirely return, e.g. an empty
     struct's "X f(); ... return f();").

   - gimple_call_lhs a dereference of THIS function's own RESULT_DECL
     (directly, or via the SSA-name wrapper a non-trivially-copyable
     return type gets -- see ip_result_decl_escapes_locally_p's own
     comment): return-slot optimization writing straight into the
     CALLER's own result slot, chaining copy elision one level further
     than the plain NULL-lhs case. Since this pass only ever scans
     statements within the one function currently being compiled, any
     RESULT_DECL appearing as an lhs here can only be that function's
     own -- no identity check against a specific expected RESULT_DECL
     is needed. TYPE may itself be a reference to the callee's real
     return type in this shape (the RESULT_DECL's own declared type is
     a reference under this convention, confirmed via gdb: 'struct
     vector & _3(D);' for a std::vector<int> return) -- stripped
     before comparing.  */

static bool
ip_call_returns_type_p (gcall *call, tree type)
{
  tree lhs = gimple_call_lhs (call);
  if (lhs)
    {
      if (TREE_CODE (lhs) == MEM_REF || TREE_CODE (lhs) == INDIRECT_REF)
	lhs = TREE_OPERAND (lhs, 0);
      tree var = (TREE_CODE (lhs) == SSA_NAME) ? SSA_NAME_VAR (lhs) : lhs;
      if (!var || TREE_CODE (var) != RESULT_DECL)
	return false;
    }
  tree fndecl = gimple_call_fndecl (call);
  if (!fndecl)
    return false; /* Indirect call: can't see its return type either. */
  tree ret_type = TREE_TYPE (TREE_TYPE (fndecl));
  if (TREE_CODE (type) == REFERENCE_TYPE)
    type = TREE_TYPE (type);
  return same_type_ignoring_top_level_qualifiers_p (ret_type, type);
}

/* ip_resolve_nrv_var's own counterpart for the case IT cannot handle:
   RETVAL's contents were never separately named by any VAR_DECL at
   all, because the value reaching it was constructed via guaranteed
   copy elision straight through a CHAIN of aggregate-returning calls
   (e.g. a member function's own "return Widget{...};" whose own
   result is itself passed straight into "return
   std::no_dangling(...);") -- ip_clobber_of_type_p never finds a
   matching clobber in this shape because no separate local ever
   exists to be clobbered at all. The nearest such call (scanning the
   identical same-block-then-immediate-dominator-chain way
   ip_resolve_nrv_var does just above -- a no_dangling wrapper call
   commonly lands in an earlier block than the return statement
   itself, confirmed directly, so the dominator-chain walk is not
   optional here) whose own return type matches RETVAL's is, by
   construction, the one actually producing RETVAL's contents: nothing
   else could possibly consume an elided call's result, since it was
   never given anywhere else to go. Returns NULL if no such call is
   found (the safe, honestly-inconclusive answer -- ip_escapes_
   locally_p's own final "unrecognized shape" fallback still applies
   to the bare RESULT_DECL in that case, exactly as it already does
   when ip_resolve_nrv_var itself comes up empty).  */

static gcall *
ip_resolve_nrv_call (tree retval, gimple *point)
{
  basic_block bb = gimple_bb (point);
  for (gimple_stmt_iterator gsi = gsi_for_stmt (point); !gsi_end_p (gsi);)
    {
      gsi_prev (&gsi);
      if (gsi_end_p (gsi))
	break;
      gimple *s = gsi_stmt (gsi);
      if (is_gimple_call (s))
	{
	  gcall *call = as_a<gcall *> (s);
	  if (ip_call_returns_type_p (call, TREE_TYPE (retval)))
	    return call;
	}
    }
  for (basic_block d = get_immediate_dominator (CDI_DOMINATORS, bb); d;
       d = get_immediate_dominator (CDI_DOMINATORS, d))
    for (gimple_stmt_iterator gsi = gsi_start_bb (d); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      if (is_gimple_call (gsi_stmt (gsi)))
	{
	  gcall *call = as_a<gcall *> (gsi_stmt (gsi));
	  if (ip_call_returns_type_p (call, TREE_TYPE (retval)))
	    return call;
	}
  return NULL;
}

/* Check a single RETURN_STMT (a GIMPLE_RETURN whose return type this
   file's caller has already confirmed is worth checking): emit a
   diagnostic, unless header-exempted, if the returned value would
   dangle per ip_escapes_locally_p.

   Known, discovered (not assumed) limitation: a return statement that
   directly and unconditionally returns "&local" with no other use is
   already replaced with a null-pointer constant during
   gimplification itself, well before any GIMPLE pass -- including
   this one -- ever runs; that exact shape is already diagnosed by
   GCC's own pre-existing -Wreturn-local-addr warning instead
   (confirmed via a direct -fdump-tree-ssa-details reading, not
   assumed: the SSA dump for such a function already shows "_N = 0B;"
   at the very first GIMPLE dump point).  Every other shape this
   checker cares about -- a conditional return, a pointer threaded
   through an intermediate variable/call, and critically the
   container-escape case (ip_var_contents_escape_locally_p) -- is
   unaffected and still reaches this function with the real
   expression intact.  */

static void
ip_check_return_escape (gimple *return_stmt, tree enclosing_fndecl)
{
  tree retval = gimple_return_retval (as_a<greturn *> (return_stmt));
  if (!retval)
    return;
  {
    hash_set<tree> visited;
    if (!ip_type_may_hold_non_owning_pointer_p
	   (TREE_TYPE (TREE_TYPE (enclosing_fndecl)), &visited))
      return;
  }
  if (TREE_CODE (retval) == RESULT_DECL)
    if (tree nrv_var = ip_resolve_nrv_var (retval, return_stmt))
      retval = nrv_var;
  if (!ip_escapes_locally_p (retval, return_stmt, 0))
    return;
  auto report = [enclosing_fndecl] (location_t loc)
    {
      if (profiles_diagnostic_exempt_p (loc, enclosing_fndecl,
					"std::invalidation"))
	return;
      profiles_diagnostic_at (loc, "std::invalidation",
	    "returning a pointer or container that may hold a pointer "
	    "to a local, not permitted under the %<std::invalidation%> "
	    "profile (wrap in %<std::no_dangling%> if this is provably "
	    "safe)");
    };
  location_t loc = gimple_location (return_stmt);
  if (loc != UNKNOWN_LOCATION)
    {
      report (loc);
      return;
    }
  /* Several 'return's merged into one, which has no location of its
     own ('D.1 = t; return D.1;' from each): report each original
     return whose value would dangle, at the statement setting it.  */
  bool reported = false;
  if (VAR_P (retval))
    {
      ip_var_reach_info info;
      ip_compute_var_reach_info (cfun, retval, &info);
      auto_vec<gimple *> reaching;
      ip_var_reaching_defs_before_stmt (&info, retval, return_stmt,
					&reaching);
      for (gimple *w : reaching)
	if (gimple_location (w) != UNKNOWN_LOCATION
	    && ip_var_write_escapes_locally_p (w, 0))
	  {
	    report (gimple_location (w));
	    reported = true;
	  }
    }
  if (!reported)
    report (DECL_SOURCE_LOCATION (enclosing_fndecl));
}

/* If STMT is "this->FIELD = rhs"-shaped, where FIELD is a POINTER_TYPE
   or REFERENCE_TYPE member of the class FNDECL constructs and "this"
   is FNDECL's own receiver parameter, return FIELD; else NULL_TREE.

   Deliberately scoped to EXACTLY these two type shapes, not every
   type ip_type_may_hold_pointer_p would recognize as pointer-capable
   (a class-typed member with its own non-trivial constructor, e.g. a
   std::vector member copy-constructed from an argument): initializing
   such a member is a GIMPLE_CALL (a constructor invocation), never
   this single-assignment shape at all, so it already falls outside
   this check naturally -- but relying on that as an accident of
   codegen would be the wrong boundary to design around. A POINTER_TYPE/
   REFERENCE_TYPE member's own slot being plainly assigned is the only
   shape this function is actually answering a sound question about;
   anything structurally bigger needs the existing, proper whole-object
   recursion (ip_var_contents_escape_locally_p/ip_type_may_hold_
   pointer_p, reached via ip_check_return_escape's own CONSTRUCTOR-node
   handling), not this narrow statement matcher.

   Confirmed via gdb these are the two GIMPLE shapes a member's own
   one-time*-binding takes: 'struct X { const int& ohnoes; X(const
   int& r) : ohnoes(r) {} };' lowers 'ohnoes(r)' to 'this_2(D)->ohnoes
   = r_3(D);'; 'struct Z { const int* p; Z(const int& r) : p(&r) {} };'
   lowers 'p(&r)' to 'this_2(D)->p = &r_3(D);' -- both a direct
   COMPONENT_REF write into the field's own storage slot (base a
   MEM_REF/INDIRECT_REF of "this"), not a write THROUGH an
   already-bound reference or an already-stored pointer (which would
   instead dereference the field's own LOADED value -- a completely
   different, unrelated shape).

   *For a REFERENCE_TYPE field this shape is reachable ONLY from a
   constructor: the language provides no syntax to rebind a reference
   member afterward at all. A POINTER_TYPE field has no such
   guarantee -- it CAN legitimately be reassigned later, in an
   ordinary method -- so gating on DECL_CONSTRUCTOR_P below is load-
   bearing for POINTER_TYPE specifically, not merely self-documenting:
   it deliberately leaves a pointer member's own LATER reassignment
   (outside construction) unchecked here, same as today, rather than
   taking on a second, much harder problem (which of possibly several
   writes across a class's whole lifetime is the "live" one by the
   time some other function reads the member) this file has no
   existing machinery for.  */

static tree
ip_member_init_target (gimple *stmt, tree fndecl)
{
  if (!DECL_CONSTRUCTOR_P (fndecl))
    return NULL_TREE;
  if (!is_gimple_assign (stmt) || !gimple_assign_single_p (stmt))
    return NULL_TREE;
  tree lhs = gimple_assign_lhs (stmt);
  if (TREE_CODE (lhs) != COMPONENT_REF)
    return NULL_TREE;
  tree field = TREE_OPERAND (lhs, 1);
  if (TREE_CODE (field) != FIELD_DECL
      || (TREE_CODE (TREE_TYPE (field)) != REFERENCE_TYPE
	  && TREE_CODE (TREE_TYPE (field)) != POINTER_TYPE))
    return NULL_TREE;
  tree base = TREE_OPERAND (lhs, 0);
  if (TREE_CODE (base) != MEM_REF && TREE_CODE (base) != INDIRECT_REF)
    return NULL_TREE;
  tree ptr = TREE_OPERAND (base, 0);
  tree this_parm = DECL_ARGUMENTS (fndecl);
  if (!this_parm)
    return NULL_TREE;
  if (TREE_CODE (ptr) == SSA_NAME)
    {
      if (!SSA_NAME_IS_DEFAULT_DEF (ptr) || SSA_NAME_VAR (ptr) != this_parm)
	return NULL_TREE;
    }
  else if (ptr != this_parm)
    return NULL_TREE;
  return field;
}

/* STMT initializes data member FIELD directly, within its own
   constructor (see ip_member_init_target's own comment) -- the member
   persists for the constructed object's own lifetime, which is
   guaranteed to extend past THIS constructor call, so the exact same
   question ip_check_return_escape asks of a return value applies
   here too: does what's being stored escape the current function's
   own activation?  This is the real, missing counterpart to the
   reference-binding trust this file extends at call sites (see
   ip_call_argument_escapes_locally_p's own comment) and to trusting a
   reference member's later READ (see ip_escapes_locally_p's own
   COMPONENT_REF branch): that read-site trust is sound only because a
   too-short-lived binding is independently caught HERE, at the
   binding's own construction site -- confirmed this was a real,
   missing check, not a redundant one, via a genuine false negative
   (https://godbolt.org/z/PPGWa13fM): 'struct X { const int& ohnoes;
   X(const int& r) : ohnoes(r) {} const int& g() { return ohnoes; } };
   const int& h() { int local = 7; X x(local); return x.g(); }' used
   to compile clean end-to-end, structurally identical to the already-
   caught WidgetFactory/Logger example, except nothing ever checked
   'ohnoes(r)' itself -- a constructor has no return value for
   ip_check_return_escape's own mechanism to examine, so the binding
   went completely unchecked, and the read-site trust (correctly
   assuming aggregate-init's own whole-object check already covers
   this for 'struct Handle { int& value; }; Handle make() { int x = 5;
   return Handle{x}; }') had nothing to lean on for a constructor-
   bound member instead.

   Also confirmed, separately, this same gap exists for a POINTER_TYPE
   member storing an address taken from a reference parameter ('struct
   Z { const int* p; Z(const int& r) : p(&r) {} };') when the whole
   object, not just one member, is later returned directly ('Z make()
   { int local = 7; return Z(local); }') -- that path checks the
   CONSTRUCTOR CALL's own arguments (trusted, same reference-binding
   trust as above) rather than reading any member at all, so a
   pointer member's usual safety net (an ordinary member read staying
   conservative, untouched by either of today's two read-site trusts)
   never even came into play; this check covers that path too, by the
   same reasoning, uniformly for both field type shapes.  */

static void
ip_check_member_init (gimple *stmt, tree field, tree enclosing_fndecl)
{
  tree rhs = gimple_assign_rhs1 (stmt);
  if (!ip_escapes_locally_p (rhs, stmt, 0))
    return;
  if (profiles_diagnostic_exempt_p (gimple_location (stmt),
				     enclosing_fndecl, "std::invalidation"))
    return;
  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	    "initializing member %qD with a value that may not outlive "
	    "this object, not permitted under the %<std::invalidation%> "
	    "profile (wrap in %<std::no_dangling%> if this is provably "
	    "safe)", field);
}

/* If STMT is a GIMPLE_CALL to a constructor whose own receiver
   argument (argument 0) is "&this->FIELD" -- FNDECL's own receiver
   parameter, dereferenced and addressed into some FIELD of the class
   it constructs -- return FIELD; else NULL_TREE.  This is the GIMPLE
   shape a class-typed member's own constructor-call initialization
   takes (as opposed to ip_member_init_target's plain-assignment shape,
   which only a POINTER_TYPE/REFERENCE_TYPE field's own direct binding
   ever produces).

   Confirmed via -fdump-tree-gimple the receiver is NOT necessarily a
   literal ADDR_EXPR inline in the call's own argument list: 'struct X
   { SomeWrapper w; X(const int& r) : w(&r) {} };' lowers 'w(&r)' to
   '_1 = &this->w; SomeWrapper::SomeWrapper(_1, r);' -- the address is
   computed into its own SSA temp first, so a bare ADDR_EXPR check on
   gimple_call_arg(call, 0) directly would never match at all; this
   resolves one step through the SSA_NAME's own def_stmt first.  */

static tree
ip_member_init_call_target (gimple *stmt, tree fndecl)
{
  if (!DECL_CONSTRUCTOR_P (fndecl))
    return NULL_TREE;
  gcall *call = dyn_cast<gcall *> (stmt);
  if (!call || gimple_call_num_args (call) < 1)
    return NULL_TREE;
  tree callee = gimple_call_fndecl (call);
  if (!callee || !DECL_CONSTRUCTOR_P (callee))
    return NULL_TREE;
  tree receiver = gimple_call_arg (call, 0);
  if (TREE_CODE (receiver) == SSA_NAME)
    {
      gimple *def = SSA_NAME_DEF_STMT (receiver);
      if (!is_gimple_assign (def) || !gimple_assign_single_p (def))
	return NULL_TREE;
      receiver = gimple_assign_rhs1 (def);
    }
  if (TREE_CODE (receiver) != ADDR_EXPR)
    return NULL_TREE;
  tree lhs = TREE_OPERAND (receiver, 0);
  if (TREE_CODE (lhs) != COMPONENT_REF)
    return NULL_TREE;
  tree field = TREE_OPERAND (lhs, 1);
  if (TREE_CODE (field) != FIELD_DECL)
    return NULL_TREE;
  tree base = TREE_OPERAND (lhs, 0);
  if (TREE_CODE (base) != MEM_REF && TREE_CODE (base) != INDIRECT_REF)
    return NULL_TREE;
  tree ptr = TREE_OPERAND (base, 0);
  tree this_parm = DECL_ARGUMENTS (fndecl);
  if (!this_parm)
    return NULL_TREE;
  if (TREE_CODE (ptr) == SSA_NAME)
    {
      if (!SSA_NAME_IS_DEFAULT_DEF (ptr) || SSA_NAME_VAR (ptr) != this_parm)
	return NULL_TREE;
    }
  else if (ptr != this_parm)
    return NULL_TREE;
  return field;
}

/* STMT is a member-initializer CALL into FIELD (see
   ip_member_init_call_target's own comment) -- e.g. 'struct X {
   SomeWrapper w; X(const int& r) : w(&r) {} };'.  Unlike
   ip_check_member_init (a direct POINTER_TYPE/REFERENCE_TYPE field
   write), this cannot generally know what SomeWrapper's own
   constructor does with its argument -- that's the acknowledged
   "reference->anythingwrapping" case, undecidable from the call site
   alone, and no more resolvable here than anywhere else in this file
   (SomeWrapper might copy a value, safe; might bind its own reference
   member to it, where the existing self-trust story already applies).

   What IS decidable, and exactly as suspect as the already-caught
   'p(&r)' direct case: the caller EXPLICITLY computed '&r' and handed
   that address to some constructor, regardless of what that
   constructor's own parameter type or body looks like.  The moment
   '&r' appears literally in the source, that is the same deliberate
   "I formed a pointer here" signal that already makes
   'push_back(&local)'/'sink(&x)' conservative everywhere else in this
   file; there is no principled reason 'struct Z { const int* p;
   Z(const int& r) : p(&r) {} };' (already caught) should be flagged
   while 'struct X { SomeWrapper w; X(const int& r) : w(&r) {} };' (an
   identical act by the same programmer, just wrapped one level
   differently) gets a free pass.

   Confirmed via -fdump-tree-gimple this does NOT mean looking for a
   literal ADDR_EXPR among the call's own arguments: when R is already
   reference-typed, '&r' produces no ADDR_EXPR at all -- R's own SSA
   value already IS the address natively (same fact this file's own
   SSA_NAME dispatch above already documents for a direct 'return
   &x;'), so 'w(&r)' and 'w(r)' (passed to a reference-typed SomeWrapper
   parameter instead) would be BITWISE IDENTICAL at this point even
   though the user's INTENT differs ('&r' only even type-checks at all
   when SomeWrapper's own parameter is POINTER_TYPE, never REFERENCE_
   TYPE). So the only way to tell "the explicit &r shape" apart from
   "a bare reference passed along" is the SAME signal this file already
   relies on elsewhere for this exact ambiguity (see ip_call_argument_
   escapes_locally_p's own comment): the CALLEE's OWN DECLARED
   PARAMETER TYPE at that position. A POINTER_TYPE parameter means the
   source had to write '&something' to satisfy the type system; this
   check answers that position's own escape question (does what's
   addressed outlive this object) exactly like ip_check_member_init
   already does for a direct pointer-field write. A REFERENCE_TYPE (or
   any other) parameter at that position is the "Wrapper(ref)" shape,
   deliberately out of scope, for the same reason a bare 'w(r)' passed
   to a reference-typed SomeWrapper parameter is: this checker cannot
   know, and must not guess, whether SomeWrapper's own constructor
   copies the value (safe) or retains the reference (where the
   existing self-trust story, not this check, already applies).

   This also delivers the "const-ref/rvalue-ref only" restriction for
   free, with no separate gate needed: ip_local_var_p on a plain 'T&'
   parameter already, correctly, returns false (can't have been bound
   to a temporary), so 'w(&r)' for a plain-ref 'r' stays clean, exactly
   mirroring how 'p(&r)' already does in ip_check_member_init.  */

static void
ip_check_member_init_call (gimple *stmt, tree field, tree enclosing_fndecl)
{
  gcall *call = as_a<gcall *> (stmt);
  tree callee = gimple_call_fndecl (call);
  tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (callee));
  if (arg_type)
    arg_type = TREE_CHAIN (arg_type); /* Skip the receiver's own type.  */
  for (unsigned i = 1; i < gimple_call_num_args (call); ++i,
       arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
    {
      tree param_type
	= (arg_type && TREE_VALUE (arg_type) != void_type_node)
	  ? TREE_VALUE (arg_type) : NULL_TREE;
      if (!param_type || TREE_CODE (param_type) != POINTER_TYPE)
	continue;
      tree arg = gimple_call_arg (call, i);
      if (!ip_escapes_locally_p (arg, call, 0))
	continue;
      if (profiles_diagnostic_exempt_p (gimple_location (stmt),
					 enclosing_fndecl, "std::invalidation"))
	return;
      profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
		"initializing member %qD with a value that may not outlive "
		"this object, not permitted under the %<std::invalidation%> "
		"profile (wrap in %<std::no_dangling%> if this is provably "
		"safe)", field);
      return;
    }
}

static bool ip_escaping_lvalue_p (tree lhs, int depth);

static bool
ip_cxa_alloc_exc_ptr_p (tree ptr, int depth = 0)
{
  if (!ptr || depth > 8)
    return false;
  STRIP_NOPS (ptr);
  if (TREE_CODE (ptr) != SSA_NAME || SSA_NAME_IS_DEFAULT_DEF (ptr))
    return false;
  gimple *def = SSA_NAME_DEF_STMT (ptr);
  if (gcall *call = dyn_cast<gcall *> (def))
    {
      tree fn = gimple_call_fndecl (call);
      return fn && DECL_NAME (fn)
	     && strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)),
			"__cxa_allocate_exception") == 0;
    }
  if (is_gimple_assign (def) && gimple_assign_single_p (def))
    return ip_cxa_alloc_exc_ptr_p (gimple_assign_rhs1 (def), depth + 1);
  return false;
}

static bool
ip_escaping_ptr_p (tree ptr, int depth = 0)
{
  if (!ptr || depth > 12)
    return false;
  STRIP_NOPS (ptr);
  if (TREE_CODE (ptr) == POINTER_PLUS_EXPR)
    return ip_escaping_ptr_p (TREE_OPERAND (ptr, 0), depth + 1);
  if (TREE_CODE (ptr) == ADDR_EXPR)
    return ip_escaping_lvalue_p (TREE_OPERAND (ptr, 0), depth + 1);
  if (VAR_P (ptr))
    return is_global_var (ptr);
  if (TREE_CODE (ptr) == PARM_DECL)
    return !DECL_BY_REFERENCE (ptr);
  if (TREE_CODE (ptr) == SSA_NAME)
    {
      if (SSA_NAME_IS_DEFAULT_DEF (ptr))
	{
	  tree v = SSA_NAME_VAR (ptr);
	  return v && TREE_CODE (v) == PARM_DECL && !DECL_BY_REFERENCE (v);
	}
      gimple *def = SSA_NAME_DEF_STMT (ptr);
      if (is_gimple_assign (def) && gimple_assign_single_p (def))
	{
	  tree rhs = gimple_assign_rhs1 (def);
	  return ip_escaping_ptr_p (rhs, depth + 1)
		 || ip_escaping_lvalue_p (rhs, depth + 1);
	}
      if (gimple_code (def) == GIMPLE_PHI)
	{
	  static hash_set<gimple *> *in_progress;
	  if (!in_progress)
	    in_progress = new hash_set<gimple *>;
	  gphi *phi = as_a<gphi *> (def);
	  if (in_progress->add (phi))
	    return false;
	  bool esc = false;
	  for (unsigned i = 0; i < gimple_phi_num_args (phi) && !esc; ++i)
	    esc = ip_escaping_ptr_p (gimple_phi_arg_def (phi, i), depth + 1);
	  in_progress->remove (phi);
	  return esc;
	}
      if (gcall *call = dyn_cast<gcall *> (def))
	{
	  tree fn = gimple_call_fndecl (call);
	  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
	      && !DECL_CONSTRUCTOR_P (fn)
	      && gimple_call_num_args (call) >= 1)
	    return ip_escaping_ptr_p (gimple_call_arg (call, 0), depth + 1);
	}
    }
  return false;
}

static bool
ip_escaping_lvalue_p (tree lhs, int depth = 0)
{
  if (!lhs || depth > 12)
    return false;
  tree root = lhs;
  while (TREE_CODE (root) == COMPONENT_REF
	 || TREE_CODE (root) == ARRAY_REF
	 || TREE_CODE (root) == BIT_FIELD_REF
	 || TREE_CODE (root) == VIEW_CONVERT_EXPR)
    root = TREE_OPERAND (root, 0);
  if (VAR_P (root))
    return is_global_var (root);
  if (TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
    return ip_escaping_ptr_p (TREE_OPERAND (root, 0), depth + 1);
  return false;
}

static bool
ip_lhs_is_throw_slot_p (tree lhs)
{
  tree root = lhs;
  while (TREE_CODE (root) == COMPONENT_REF
	 || TREE_CODE (root) == ARRAY_REF
	 || TREE_CODE (root) == BIT_FIELD_REF
	 || TREE_CODE (root) == VIEW_CONVERT_EXPR)
    root = TREE_OPERAND (root, 0);
  return (TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
	 && ip_cxa_alloc_exc_ptr_p (TREE_OPERAND (root, 0));
}

static tree ip_local_ptr_block (tree ptr, hash_map<tree, tree> &var_blocks,
				tree *decl_out = NULL, int depth = 0);

static tree
ip_local_lvalue_block (tree lhs, hash_map<tree, tree> &var_blocks,
		       tree *decl_out = NULL)
{
  if (!lhs)
    return NULL_TREE;
  tree root = lhs;
  while (TREE_CODE (root) == COMPONENT_REF
	 || TREE_CODE (root) == ARRAY_REF
	 || TREE_CODE (root) == BIT_FIELD_REF
	 || TREE_CODE (root) == VIEW_CONVERT_EXPR)
    root = TREE_OPERAND (root, 0);
  if (TREE_CODE (root) == SSA_NAME)
    root = SSA_NAME_VAR (root);
  if (!root)
    return NULL_TREE;
  if (VAR_P (root) && !is_global_var (root) && !DECL_ARTIFICIAL (root))
    if (tree *bp = var_blocks.get (root))
      if (BLOCK_SUBBLOCKS (*bp)
	  || TYPE_HAS_NONTRIVIAL_DESTRUCTOR (TREE_TYPE (root)))
	{
	  if (decl_out)
	    *decl_out = root;
	  return *bp;
	}
  if (TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
    return ip_local_ptr_block (TREE_OPERAND (root, 0), var_blocks, decl_out);
  return NULL_TREE;
}

static tree
ip_local_ptr_block (tree ptr, hash_map<tree, tree> &var_blocks,
		    tree *decl_out, int depth)
{
  if (!ptr || depth > 8)
    return NULL_TREE;
  STRIP_NOPS (ptr);
  if (TREE_CODE (ptr) == ADDR_EXPR)
    return ip_local_lvalue_block (TREE_OPERAND (ptr, 0), var_blocks, decl_out);
  if (TREE_CODE (ptr) == SSA_NAME && !SSA_NAME_IS_DEFAULT_DEF (ptr))
    {
      gimple *def = SSA_NAME_DEF_STMT (ptr);
      if (is_gimple_assign (def)
	  && (gimple_assign_single_p (def)
	      || CONVERT_EXPR_CODE_P (gimple_assign_rhs_code (def))))
	return ip_local_ptr_block (gimple_assign_rhs1 (def), var_blocks,
				   decl_out, depth + 1);
      if (gcall *call = dyn_cast<gcall *> (def))
	{
	  tree fn = gimple_call_fndecl (call);
	  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
	      && !DECL_CONSTRUCTOR_P (fn)
	      && gimple_call_num_args (call) >= 1)
	    return ip_local_ptr_block (gimple_call_arg (call, 0), var_blocks,
				       decl_out, depth + 1);
	}
    }
  return NULL_TREE;
}

struct ip_target_block_guard
{
  hash_map<tree, tree> *saved_map;
  tree saved_blk;
  tree saved_decl;
  ip_target_block_guard (hash_map<tree, tree> *m, tree b, tree d = NULL_TREE)
    : saved_map (ip_active_var_blocks), saved_blk (ip_active_target_block),
      saved_decl (ip_active_target_decl)
  {
    ip_active_var_blocks = m;
    ip_active_target_block = b;
    ip_active_target_decl = d;
  }
  ~ip_target_block_guard ()
  {
    ip_active_var_blocks = saved_map;
    ip_active_target_block = saved_blk;
    ip_active_target_decl = saved_decl;
  }
};

static void
ip_check_non_return_escapes (function *fun,
			     const vec<gimple *> &member_init_stmts,
			     const vec<gimple *> &member_init_call_stmts)
{
  hash_map<tree, tree> var_blocks;
  tree top_blk = DECL_INITIAL (fun->decl);
  bool has_blocks = top_blk && TREE_CODE (top_blk) == BLOCK;
  if (has_blocks)
    ip_collect_var_blocks (top_blk, &var_blocks);

  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (gimple_clobber_p (stmt))
	  continue;
	if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
	  {
	    if (member_init_stmts.contains (stmt))
	      continue;
	    tree lhs = gimple_assign_lhs (stmt);
	    tree rhs = gimple_assign_rhs1 (stmt);
	    bool is_throw = ip_lhs_is_throw_slot_p (lhs);
	    bool is_fn_esc = !is_throw && ip_escaping_lvalue_p (lhs);
	    tree dst_decl = NULL_TREE;
	    tree dst_blk = (!is_throw && !is_fn_esc && has_blocks)
			   ? ip_local_lvalue_block (lhs, var_blocks, &dst_decl)
			   : NULL_TREE;
	    if (!is_throw && !is_fn_esc && !dst_blk)
	      continue;
	    hash_set<tree> visited;
	    if (!ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (lhs), &visited))
	      continue;
	    {
	      ip_target_block_guard guard (dst_blk ? &var_blocks : NULL,
					   dst_blk, dst_decl);
	      if (!ip_escapes_locally_p (rhs, stmt, 0))
		continue;
	    }
	    if (profiles_diagnostic_exempt_p (gimple_location (stmt),
					      fun->decl, "std::invalidation"))
	      continue;
	    if (is_throw)
	      profiles_diagnostic_at (gimple_location (stmt),
		"std::invalidation",
		"throwing a pointer or object that may hold a pointer to a "
		"local, not permitted under the %<std::invalidation%> profile "
		"(wrap in %<std::no_dangling%> if this is provably safe)");
	    else
	      profiles_diagnostic_at (gimple_location (stmt),
		"std::invalidation",
		"storing a pointer or object that may hold a pointer to a "
		"local into an object that outlives this scope, not permitted "
		"under the %<std::invalidation%> profile (wrap in "
		"%<std::no_dangling%> if this is provably safe)");
	    continue;
	  }
	gcall *call = dyn_cast<gcall *> (stmt);
	if (!call || gimple_call_internal_p (call))
	  continue;
	if (ip_no_dangling_call_p (call) || ip_no_escape_call_p (call)
	    || ip_now_valid_call_p (call))
	  continue;
	tree lhs = gimple_call_lhs (call);
	if (lhs)
	  {
	    bool is_throw = ip_lhs_is_throw_slot_p (lhs);
	    bool is_fn_esc = !is_throw && ip_escaping_lvalue_p (lhs);
	    tree dst_decl = NULL_TREE;
	    tree dst_blk = (!is_throw && !is_fn_esc && has_blocks)
			   ? ip_local_lvalue_block (lhs, var_blocks, &dst_decl)
			   : NULL_TREE;
	    if (is_throw || is_fn_esc || dst_blk)
	      {
		hash_set<tree> visited;
		if (ip_type_may_hold_non_owning_pointer_p (TREE_TYPE (lhs), &visited))
		  {
		    bool esc;
		    {
		      ip_target_block_guard guard (dst_blk ? &var_blocks : NULL,
						   dst_blk, dst_decl);
		      esc = ip_call_escapes_locally_p (call, 0);
		    }
		    if (esc && !profiles_diagnostic_exempt_p
				  (gimple_location (stmt), fun->decl,
				   "std::invalidation"))
		      {
			if (is_throw)
			  profiles_diagnostic_at (gimple_location (stmt),
			    "std::invalidation",
			    "throwing a pointer or object that may hold a "
			    "pointer to a local, not permitted under the "
			    "%<std::invalidation%> profile (wrap in "
			    "%<std::no_dangling%> if this is provably safe)");
			else
			  profiles_diagnostic_at (gimple_location (stmt),
			    "std::invalidation",
			    "storing a pointer or object that may hold a "
			    "pointer to a local into an object that outlives "
			    "this scope, not permitted under the "
			    "%<std::invalidation%> profile (wrap in "
			    "%<std::no_dangling%> if this is provably safe)");
		      }
		  }
		continue;
	      }
	  }
	if (member_init_call_stmts.contains (stmt))
	  continue;
	tree fndecl = gimple_call_fndecl (call);
	if (!fndecl || DECL_DESTRUCTOR_P (fndecl)
	    || gimple_call_num_args (call) < 2)
	  continue;
	tree recv = gimple_call_arg (call, 0);
	bool is_throw_ctor
	  = DECL_CONSTRUCTOR_P (fndecl) && ip_cxa_alloc_exc_ptr_p (recv);
	bool is_esc_member
	  = !is_throw_ctor && DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
	    && !DECL_CONST_MEMFUNC_P (fndecl)
	    && !profiles_not_invalidating_p (fndecl)
	    && ip_escaping_ptr_p (recv);
	tree dst_decl = NULL_TREE;
	tree dst_blk
	  = (!is_throw_ctor && !is_esc_member && has_blocks
	     && DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
	     && !DECL_CONST_MEMFUNC_P (fndecl)
	     && !profiles_not_invalidating_p (fndecl))
	    ? ip_local_ptr_block (recv, var_blocks, &dst_decl)
	    : NULL_TREE;
	if (!is_throw_ctor && !is_esc_member && !dst_blk)
	  continue;
	tree recv_class = DECL_CONTEXT (fndecl);
	if (!recv_class || !TYPE_P (recv_class))
	  continue;
	{
	  hash_set<tree> visited;
	  if (!ip_type_may_hold_non_owning_pointer_p (recv_class, &visited))
	    continue;
	}
	tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fndecl));
	if (arg_type)
	  arg_type = TREE_CHAIN (arg_type);
	bool escapes = false;
	{
	  ip_target_block_guard guard (dst_blk ? &var_blocks : NULL,
				       dst_blk, dst_decl);
	  for (unsigned i = 1; i < gimple_call_num_args (call); ++i,
	       arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	    {
	      tree param_type
		= (arg_type && TREE_VALUE (arg_type) != void_type_node)
		  ? TREE_VALUE (arg_type) : NULL_TREE;
	      if (ip_call_argument_escapes_locally_p (gimple_call_arg (call, i),
						      param_type, call, 0))
		{
		  escapes = true;
		  break;
		}
	    }
	}
	if (!escapes)
	  continue;
	if (profiles_diagnostic_exempt_p (gimple_location (stmt),
					  fun->decl, "std::invalidation"))
	  continue;
	if (is_throw_ctor)
	  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	    "throwing a pointer or object that may hold a pointer to a local, "
	    "not permitted under the %<std::invalidation%> profile (wrap in "
	    "%<std::no_dangling%> if this is provably safe)");
	else
	  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	    "storing a pointer or object that may hold a pointer to a local "
	    "into an object that outlives this scope, not permitted under the "
	    "%<std::invalidation%> profile (wrap in %<std::no_dangling%> if "
	    "this is provably safe)");
      }
}

/* Resolve RHS -- either the whole RHS of a single-copy assignment, or
   a POINTER_PLUS_EXPR's own base operand (the offset itself never
   matters: 'base + n' traces back to whatever 'base' does, just at a
   different position within the same storage) -- to whichever
   statement actually defines it, or NULL if that can't be done: a
   pure anonymous SSA temporary (no home VAR_DECL at all -- e.g. a raw
   pointer's own 'begin()'/'data()' return value, confirmed via direct
   -fdump-tree-ssa reading: unlike a class-typed return, which
   mandatory copy elision constructs directly into the named local, a
   POINTER return's value commonly lives in a plain SSA temporary the
   gimplifier never names) resolves directly via its own SSA_NAME_
   DEF_STMT, since SSA form already gives the unique reaching
   definition with no CFG walk needed or even possible; anything else
   ip_trackable_decl resolves to a real VAR_DECL/PARM_DECL (through its
   own SSA_NAME_VAR unwrap) is looked up via ip_nearest_write_before
   instead, since a real declaration needs the same CFG-dominance walk
   every other tracked binding does.  Used by ip_binding_established_
   by below.  */

static gimple *
ip_resolve_defining_stmt (tree rhs, gimple *point)
{
  if (TREE_CODE (rhs) == SSA_NAME && !SSA_NAME_VAR (rhs))
    return SSA_NAME_DEF_STMT (rhs);
  tree decl = ip_trackable_decl (rhs);
  return decl ? ip_nearest_write_before (decl, point) : NULL;
}

/* The container declaration DEF_STMT's own effect binds its LHS to
   (P4296R0 S7.6.2's "proven binding"), or NULL_TREE if this checker
   cannot establish one: a std::now_valid call inherits whatever
   binding its own argument was ALREADY bound to, as of the nearest
   write to that argument strictly before this call (deliberately
   re-deriving the SAME, unchanged binding -- the point of this branch
   isn't to change what the argument is bound to, only to let
   ip_check_operand_uses's own caller-side ip_nearest_write_before see
   THIS call as the argument's own current establishing statement, so
   only a mutation strictly after it counts against future uses); a
   member call whose return value could possibly reference its
   receiver's own state (ip_call_result_may_reference_receiver_p) binds
   to that receiver (ip_receiver_decl) -- including a virtually-
   dispatched accessor (e.g. a polymorphic 'data()'), resolved via
   ip_virtual_call_declared_target the same way ip_collect_mutations
   resolves a virtual mutating call, since a covariant-return override
   cannot change whether the return type has this pointer/reference/
   class shape, only how derived the pointee is; a plain copy, or pointer
   arithmetic on one ('base + n', the common 'vec.data() + n' shape --
   confirmed directly: without this, the pointer-arithmetic assignment
   this lowers to is neither a GIMPLE_CALL nor a single-operand copy, so
   binding establishment gave up immediately and never even recursed
   into 'vec.data()' itself), inherits whatever binding the nearest
   reaching write to the base declaration, as of DEF_STMT's own
   position, itself establishes -- recursing via ip_resolve_defining_
   stmt/ip_nearest_write_before.  The write reaching DEF_STMT can be
   DEF_STMT itself, around a loop ('++first' on a parameter is
   'first = first + 4', and the only write of FIRST reaching it is
   itself); such a cycle never reaches a binding statement, so a walk
   that comes back to a statement it has seen establishes none, like
   the parameter's own value.  */

/* If CALL is an indirect (OBJ_TYPE_REF) dispatch through a class-typed
   receiver, return the FUNCTION_DECL declared, in the receiver's own
   STATIC type, at the vtable slot the call's own token names -- or
   NULL_TREE if CALL is not such a dispatch, or the slot can't be
   resolved this way (no BINFO, e.g. an incomplete type).

   Used by both ip_binding_established_by (a virtually-dispatched
   accessor, e.g. a polymorphic 'data()', must still be able to
   establish a binding to its receiver) and ip_collect_mutations (a
   virtually-dispatched non-const call must still be classified as
   mutating) -- the same underlying gap, closed once, here.

   Reuses the exact same OBJ_TYPE_REF_OBJECT/OBJ_TYPE_REF_TOKEN
   extraction ip_owner_deleting_dtor_dispatch_p already established for
   the unrelated owner-consumption checker, generalized from "match one
   specific known candidate function's own DECL_VINDEX" to "search the
   static type's own BINFO_VIRTUALS for whichever entry's DECL_VINDEX
   matches" -- needed here because, unlike that destructor-specific
   caller, the candidate function isn't known in advance.

   The result is safe to use only for reading a DECLARED, override-
   invariant property off it, never for reasoning about what the call's
   own definition does.  [class.virtual] requires every valid override
   at a given vtable slot to share the identical parameter-type-list
   and cv-qualification of the function that first introduced that slot
   (a mismatch there means a DIFFERENT, hiding function with its own
   separate slot, not an override reachable via this token at all) --
   so the constness of whichever declaration this function returns is
   guaranteed identical to whatever the call actually dispatches to at
   runtime, regardless of dynamic type; likewise its return type's
   POINTER_TYPE/REFERENCE_TYPE/RECORD_TYPE/UNION_TYPE shape, since a
   covariant-return override may narrow to a more-derived pointee but
   cannot change that shape.  [[not_invalidating]], by contrast, is a
   library-only marker with no such language-enforced override
   consistency -- callers must not trust it when FNDECL was found this
   way (see ip_collect_mutations's own comment for how it avoids doing
   so).  */

static tree
ip_virtual_call_declared_target (gcall *call)
{
  tree fn = gimple_call_fn (call);
  if (!fn || TREE_CODE (fn) != OBJ_TYPE_REF)
    return NULL_TREE;
  tree token = OBJ_TYPE_REF_TOKEN (fn);
  if (!token || TREE_CODE (token) != INTEGER_CST)
    return NULL_TREE;
  tree obj = OBJ_TYPE_REF_OBJECT (fn);
  if (!obj
      || (TREE_CODE (TREE_TYPE (obj)) != POINTER_TYPE
	  && TREE_CODE (TREE_TYPE (obj)) != REFERENCE_TYPE))
    return NULL_TREE;
  tree type = TREE_TYPE (TREE_TYPE (obj));
  if (!CLASS_TYPE_P (type) || !TYPE_BINFO (type))
    return NULL_TREE;
  for (tree bv = BINFO_VIRTUALS (TYPE_BINFO (type)); bv; bv = TREE_CHAIN (bv))
    {
      tree bv_fn = BV_FN (bv);
      if (bv_fn && DECL_VINDEX (bv_fn)
	  && TREE_CODE (DECL_VINDEX (bv_fn)) == INTEGER_CST
	  && tree_int_cst_equal (DECL_VINDEX (bv_fn), token))
	return bv_fn;
    }
  return NULL_TREE;
}

static tree
ip_binding_established_by_1 (gimple *def_stmt, hash_set<gimple *> *seen)
{
  if (seen->add (def_stmt))
    return NULL_TREE;
  if (gimple_code (def_stmt) == GIMPLE_CALL)
    {
      gcall *call = as_a<gcall *> (def_stmt);
      if (ip_now_valid_call_p (call) && gimple_call_num_args (call) >= 1)
	{
	  tree var = ip_receiver_decl (gimple_call_arg (call, 0));
	  if (!var)
	    return NULL_TREE;
	  gimple *reaching = ip_nearest_write_before (var, def_stmt);
	  return (reaching ? ip_binding_established_by_1 (reaching, seen)
		  : NULL_TREE);
	}
      tree fndecl = gimple_call_fndecl (call);
      if (!fndecl)
	fndecl = ip_virtual_call_declared_target (call);
      if (fndecl && DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
	  && DECL_NAME (fndecl) == assign_op_identifier
	  && gimple_call_num_args (call) == 2)
	{
	  /* Copy/move assignment 'operator=(&var, rhs)' rebinds VAR to
	     whatever RHS is bound to (not to VAR itself).  */
	  tree rhs = gimple_call_arg (call, 1);
	  STRIP_NOPS (rhs);
	  if (TREE_CODE (rhs) == ADDR_EXPR)
	    rhs = TREE_OPERAND (rhs, 0);
	  if (gimple *reaching = ip_resolve_defining_stmt (rhs, def_stmt))
	    return ip_binding_established_by_1 (reaching, seen);
	  return NULL_TREE;
	}
      tree lhs = gimple_call_lhs (call);
      if (!fndecl || !lhs || !DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
	  || gimple_call_num_args (call) < 1)
	return NULL_TREE;
      if (!ip_call_result_may_reference_receiver_p (TREE_TYPE (lhs)))
	return NULL_TREE;
      return ip_receiver_object (gimple_call_arg (call, 0));
    }
  if (is_gimple_assign (def_stmt)
      && gimple_assign_rhs_code (def_stmt) == POINTER_PLUS_EXPR)
    {
      gimple *reaching = ip_resolve_defining_stmt (gimple_assign_rhs1 (def_stmt),
						    def_stmt);
      return (reaching ? ip_binding_established_by_1 (reaching, seen)
	      : NULL_TREE);
    }
  if (is_gimple_assign (def_stmt) && gimple_assign_single_p (def_stmt))
    {
      tree rhs = gimple_assign_rhs1 (def_stmt);
      if (TREE_CODE (rhs) == COMPONENT_REF)
	{
	  if (!ip_call_result_may_reference_receiver_p (TREE_TYPE (rhs)))
	    return NULL_TREE;
	  tree obj = TREE_OPERAND (rhs, 0);
	  if (TREE_CODE (obj) == MEM_REF)
	    obj = TREE_OPERAND (obj, 0);
	  if (tree rec = ip_receiver_object (obj))
	    return rec;
	  if (tree decl = ip_trackable_decl (obj))
	    return decl;
	}
      gimple *reaching = ip_resolve_defining_stmt (rhs, def_stmt);
      return (reaching ? ip_binding_established_by_1 (reaching, seen)
	      : NULL_TREE);
    }
  return NULL_TREE;
}

static tree
ip_binding_established_by (gimple *def_stmt)
{
  hash_set<gimple *> seen;
  return ip_binding_established_by_1 (def_stmt, &seen);
}

/* One (DECL, TYPE) pair CALL is judged to mutate -- see
   ip_collect_mutations's own comment for how these are found.  */

struct ip_mutation
{
  tree decl;
  tree type;
};

/* Collect into *OUT every (decl, type) pair CALL is a "mutating
   operation" for -- capable of invalidating other values bound to
   that decl.  Two independent sources, per the CppCon 2026 "Profiles"
   talk's own slide 53 ("Invalidation profile summary"):

   - A non-const member-function call, not marked [[not_invalidating]]
     on the function itself, whose receiver resolves to a single,
     nameable DECL ("A non-const function is assumed to invalidate").
     A constructor call is excluded from this source specifically
     (DECL_CONSTRUCTOR_P): it cannot invalidate anything bound to its
     own receiver, since nothing could have been bound to an object
     before that object is even constructed -- ip_defines_var_p
     already treats a constructor call as a WRITE/definition of its
     receiver for exactly this reason, not an ordinary mutating call.

   - Any function (member or free) call with an argument bound to a
     parameter of reference-to-non-const or pointer-to-non-const class
     type, not marked [[not_invalidating]] AT THAT PARAMETER POSITION,
     whose argument itself resolves to a single, nameable DECL ("A
     function is assumed to invalidate a non-const argument" -- the
     free-function half slide 43's own vector<int>& arg2 example
     shows, distinct from the member-function case above, which is
     checked on the function itself, not per-parameter).  A single
     call can mutate more than one such argument, hence a vector of
     results rather than a single pair.

   A directly-unresolvable (virtual/indirect) CALL is handled too:
   gimple_call_fndecl returns NULL_TREE for those, so FNDECL below
   falls back to ip_virtual_call_declared_target.  When that fallback
   is what found FNDECL (VIA_VIRTUAL_DISPATCH), [[not_invalidating]] is
   deliberately NOT honored, on either source above, even if the
   resolved declaration carries it: unlike constness, nothing enforces
   that every override of a [[not_invalidating]]-marked virtual
   function is itself [[not_invalidating]], so trusting a marking found
   only via the receiver's STATIC type -- which may not be the type
   whose override actually executes -- would be unsound, not merely
   imprecise.  Every other property this function reads off FNDECL
   (constness, parameter types) is override-invariant by
   [class.virtual] itself and is trusted unconditionally either way.  */

static bool
ip_in_std_ranges_ns_p (tree ctx)
{
  while (ctx && TREE_CODE (ctx) == NAMESPACE_DECL
	 && DECL_NAMESPACE_INLINE_P (ctx))
    ctx = CP_DECL_CONTEXT (ctx);
  if (!ctx || TREE_CODE (ctx) != NAMESPACE_DECL || !DECL_NAME (ctx)
      || !id_equal (DECL_NAME (ctx), "ranges"))
    return false;
  ctx = CP_DECL_CONTEXT (ctx);
  while (ctx && TREE_CODE (ctx) == NAMESPACE_DECL
	 && DECL_NAMESPACE_INLINE_P (ctx))
    ctx = CP_DECL_CONTEXT (ctx);
  return ctx == std_node;
}

static bool
ip_std_ranges_functor_call_p (gcall *call, const char *functor_name)
{
  tree fn = gimple_call_fndecl (call);
  if (!fn || !DECL_IOBJ_MEMBER_FUNCTION_P (fn)
      || DECL_NAME (fn) != call_op_identifier)
    return false;
  tree cls = DECL_CONTEXT (fn);
  if (!cls || !CLASS_TYPE_P (cls) || !TYPE_NAME (cls)
      || !DECL_P (TYPE_NAME (cls)) || !DECL_NAME (TYPE_NAME (cls))
      || !id_equal (DECL_NAME (TYPE_NAME (cls)), functor_name))
    return false;
  return ip_in_std_ranges_ns_p (CP_TYPE_CONTEXT (cls));
}

static tree
ip_destroy_call_target_arg (gcall *call)
{
  unsigned nargs = gimple_call_num_args (call);
  if (ip_std_call_named_p (call, "destroy_at") && nargs >= 1)
    return gimple_call_arg (call, 0);
  if ((ip_std_call_named_p (call, "destroy")
       || ip_std_call_named_p (call, "destroy_n"))
      && nargs >= 2)
    return gimple_call_arg (call, nargs == 3 ? 1 : 0);
  if (nargs >= 2
      && (ip_std_ranges_functor_call_p (call, "__destroy_at_fn")
	  || ip_std_ranges_functor_call_p (call, "__destroy_fn")
	  || ip_std_ranges_functor_call_p (call, "__destroy_n_fn")))
    return gimple_call_arg (call, 1);
  return NULL_TREE;
}

static tree
ip_construct_at_target_arg (gcall *call)
{
  unsigned nargs = gimple_call_num_args (call);
  if (ip_std_call_named_p (call, "construct_at") && nargs >= 1)
    return gimple_call_arg (call, 0);
  if (nargs >= 2 && ip_std_ranges_functor_call_p (call, "__construct_at_fn"))
    return gimple_call_arg (call, 1);
  return NULL_TREE;
}

static tree
ip_destroy_base_decl (tree expr, gimple *point, int depth = 0)
{
  if (!expr || depth > 10)
    return NULL_TREE;
  STRIP_NOPS (expr);
  if (TREE_CODE (expr) == POINTER_PLUS_EXPR)
    return ip_destroy_base_decl (TREE_OPERAND (expr, 0), point, depth + 1);
  if (TREE_CODE (expr) == ADDR_EXPR)
    {
      tree root = TREE_OPERAND (expr, 0);
      while (TREE_CODE (root) == COMPONENT_REF
	     || TREE_CODE (root) == ARRAY_REF
	     || TREE_CODE (root) == BIT_FIELD_REF
	     || TREE_CODE (root) == VIEW_CONVERT_EXPR)
	root = TREE_OPERAND (root, 0);
      if (VAR_P (root) || TREE_CODE (root) == PARM_DECL)
	return root;
      if (TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
	return ip_destroy_base_decl (TREE_OPERAND (root, 0), point, depth + 1);
      return NULL_TREE;
    }
  if (TREE_CODE (expr) == SSA_NAME)
    {
      if (SSA_NAME_IS_DEFAULT_DEF (expr))
	{
	  tree v = SSA_NAME_VAR (expr);
	  return (v && (VAR_P (v) || TREE_CODE (v) == PARM_DECL))
		 ? v : NULL_TREE;
	}
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (is_gimple_assign (def))
	{
	  tree_code code = gimple_assign_rhs_code (def);
	  if (gimple_assign_single_p (def) || code == POINTER_PLUS_EXPR
	      || CONVERT_EXPR_CODE_P (code))
	    if (tree b = ip_destroy_base_decl (gimple_assign_rhs1 (def), def,
					       depth + 1))
	      return b;
	}
      else if (gcall *call = dyn_cast<gcall *> (def))
	{
	  tree fn = gimple_call_fndecl (call);
	  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
	      && !DECL_CONSTRUCTOR_P (fn)
	      && gimple_call_num_args (call) >= 1)
	    if (tree b = ip_destroy_base_decl (gimple_call_arg (call, 0), call,
					       depth + 1))
	      return b;
	}
      tree v = SSA_NAME_VAR (expr);
      return (v && (VAR_P (v) || TREE_CODE (v) == PARM_DECL)) ? v : NULL_TREE;
    }
  if (VAR_P (expr))
    {
      if (gimple *w = ip_nearest_write_before (expr, point))
	{
	  if (is_gimple_assign (w) && gimple_assign_single_p (w))
	    if (tree b = ip_destroy_base_decl (gimple_assign_rhs1 (w), w,
					       depth + 1))
	      if (b != expr)
		return b;
	  if (gcall *call = dyn_cast<gcall *> (w))
	    {
	      tree fn = gimple_call_fndecl (call);
	      if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
		  && !DECL_CONSTRUCTOR_P (fn)
		  && gimple_call_num_args (call) >= 1)
		if (tree b = ip_destroy_base_decl (gimple_call_arg (call, 0),
						   call, depth + 1))
		  if (b != expr)
		    return b;
	    }
	}
      return expr;
    }
  if (TREE_CODE (expr) == PARM_DECL)
    return expr;
  return NULL_TREE;
}

static bool
ip_destroy_stmt_kills_p (gimple *stmt, tree target)
{
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      if (tree carg = ip_construct_at_target_arg (call))
	if (ip_destroy_base_decl (carg, call) == target)
	  return true;
      if (ip_now_valid_call_p (call) && gimple_call_num_args (call) >= 1)
	if (ip_destroy_base_decl (gimple_call_arg (call, 0), call) == target)
	  return true;
      return false;
    }
  if (TREE_CODE (TREE_TYPE (target)) == POINTER_TYPE
      && ip_defines_var_p (stmt, target))
    return true;
  return false;
}

static bool
ip_destroy_stmt_uses_target_p (gimple *stmt, tree target)
{
  if (gimple_clobber_p (stmt))
    return false;
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      if (gimple_call_internal_p (call) || ip_no_dangling_call_p (call)
	  || ip_no_escape_call_p (call) || ip_now_valid_call_p (call)
	  || ip_construct_at_target_arg (call) != NULL_TREE)
	return false;
      tree fn = gimple_call_fndecl (call);
      if (fn && DECL_DESTRUCTOR_P (fn))
	return false;
      for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
	{
	  tree arg = gimple_call_arg (call, i);
	  if (ip_destroy_base_decl (arg, call) == target)
	    return true;
	  if (ip_object_root (arg) == target)
	    return true;
	}
      return false;
    }
  if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
    {
      tree rhs = gimple_assign_rhs1 (stmt);
      tree lhs = gimple_assign_lhs (stmt);
      if (TREE_CODE (rhs) != ADDR_EXPR)
	{
	  if (ip_object_root (rhs) == target)
	    return true;
	  tree rroot = rhs;
	  while (TREE_CODE (rroot) == COMPONENT_REF
		 || TREE_CODE (rroot) == ARRAY_REF
		 || TREE_CODE (rroot) == BIT_FIELD_REF
		 || TREE_CODE (rroot) == VIEW_CONVERT_EXPR)
	    rroot = TREE_OPERAND (rroot, 0);
	  if ((TREE_CODE (rroot) == MEM_REF
	       || TREE_CODE (rroot) == INDIRECT_REF)
	      && ip_destroy_base_decl (TREE_OPERAND (rroot, 0), stmt) == target)
	    return true;
	}
      tree lroot = lhs;
      while (TREE_CODE (lroot) == COMPONENT_REF
	     || TREE_CODE (lroot) == ARRAY_REF
	     || TREE_CODE (lroot) == BIT_FIELD_REF
	     || TREE_CODE (lroot) == VIEW_CONVERT_EXPR)
	lroot = TREE_OPERAND (lroot, 0);
      if ((TREE_CODE (lroot) == MEM_REF || TREE_CODE (lroot) == INDIRECT_REF)
	  && ip_destroy_base_decl (TREE_OPERAND (lroot, 0), stmt) == target)
	return true;
      if (lhs != target && ip_object_root (lhs) == target)
	return true;
      return false;
    }
  if (gimple_code (stmt) == GIMPLE_RETURN)
    {
      tree rv = gimple_return_retval (as_a<greturn *> (stmt));
      return rv && TREE_CODE (rv) != ADDR_EXPR
	     && (ip_object_root (rv) == target
		 || ip_destroy_base_decl (rv, stmt) == target);
    }
  return false;
}

static void
ip_check_destroy_calls (function *fun)
{
  auto_vec<tree> targets;
  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      if (gcall *call = dyn_cast<gcall *> (gsi_stmt (gsi)))
	if (tree targ = ip_destroy_call_target_arg (call))
	  if (tree decl = ip_destroy_base_decl (targ, call))
	    if (!targets.contains (decl))
	      targets.safe_push (decl);

  if (targets.is_empty ())
    return;

  unsigned n = last_basic_block_for_fn (fun);
  for (unsigned ti = 0; ti < targets.length (); ++ti)
    {
      tree target = targets[ti];
      auto_vec<bool> block_in, block_out;
      block_in.safe_grow_cleared (n);
      block_out.safe_grow_cleared (n);

      bool changed = true;
      while (changed)
	{
	  changed = false;
	  FOR_EACH_BB_FN (bb, fun)
	    {
	      bool in = false;
	      edge e;
	      edge_iterator ei;
	      FOR_EACH_EDGE (e, ei, bb->preds)
		if (block_out[e->src->index])
		  {
		    in = true;
		    break;
		  }
	      if (in != block_in[bb->index])
		{
		  block_in[bb->index] = in;
		  changed = true;
		}
	      bool state = in;
	      for (gimple_stmt_iterator gsi = gsi_start_bb (bb);
		   !gsi_end_p (gsi); gsi_next (&gsi))
		{
		  gimple *s = gsi_stmt (gsi);
		  if (ip_destroy_stmt_kills_p (s, target))
		    state = false;
		  if (gcall *c = dyn_cast<gcall *> (s))
		    if (tree targ = ip_destroy_call_target_arg (c))
		      if (ip_destroy_base_decl (targ, c) == target)
			state = true;
		}
	      if (state != block_out[bb->index])
		{
		  block_out[bb->index] = state;
		  changed = true;
		}
	    }
	}

      FOR_EACH_BB_FN (bb, fun)
	{
	  bool state = block_in[bb->index];
	  for (gimple_stmt_iterator gsi = gsi_start_bb (bb);
	       !gsi_end_p (gsi); gsi_next (&gsi))
	    {
	      gimple *s = gsi_stmt (gsi);
	      if (state && ip_destroy_stmt_uses_target_p (s, target)
		  && !profiles_diagnostic_exempt_p (gimple_location (s),
						    fun->decl,
						    "std::invalidation"))
		profiles_diagnostic_at (gimple_location (s),
		  "std::invalidation",
		  "use of %qD after destruction, not permitted under the "
		  "%<std::invalidation%> profile", target);
	      if (ip_destroy_stmt_kills_p (s, target))
		state = false;
	      if (gcall *c = dyn_cast<gcall *> (s))
		if (tree targ = ip_destroy_call_target_arg (c))
		  if (ip_destroy_base_decl (targ, c) == target)
		    state = true;
	    }
	}
    }
}

static bool
ip_expr_refers_to_param_p (tree expr, tree parm, gimple *point, int depth = 0)
{
  if (!expr || depth > 12)
    return false;
  STRIP_NOPS (expr);
  if (expr == parm)
    return true;
  if (TREE_CODE (expr) == POINTER_PLUS_EXPR)
    return ip_expr_refers_to_param_p (TREE_OPERAND (expr, 0), parm, point,
				      depth + 1);
  if (TREE_CODE (expr) == ADDR_EXPR
      || TREE_CODE (expr) == COMPONENT_REF
      || TREE_CODE (expr) == ARRAY_REF
      || TREE_CODE (expr) == BIT_FIELD_REF
      || TREE_CODE (expr) == VIEW_CONVERT_EXPR
      || TREE_CODE (expr) == MEM_REF
      || TREE_CODE (expr) == INDIRECT_REF)
    return ip_expr_refers_to_param_p (TREE_OPERAND (expr, 0), parm, point,
				      depth + 1);
  if (TREE_CODE (expr) == SSA_NAME)
    {
      if (SSA_NAME_IS_DEFAULT_DEF (expr))
	return SSA_NAME_VAR (expr) == parm;
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (is_gimple_assign (def))
	{
	  tree_code code = gimple_assign_rhs_code (def);
	  if (gimple_assign_single_p (def) || code == POINTER_PLUS_EXPR
	      || CONVERT_EXPR_CODE_P (code))
	    return ip_expr_refers_to_param_p (gimple_assign_rhs1 (def), parm,
					      def, depth + 1);
	}
      else if (gimple_code (def) == GIMPLE_PHI)
	{
	  static hash_set<gimple *> *in_progress;
	  if (!in_progress)
	    in_progress = new hash_set<gimple *>;
	  gphi *phi = as_a<gphi *> (def);
	  if (in_progress->add (phi))
	    return false;
	  bool hit = false;
	  for (unsigned i = 0; i < gimple_phi_num_args (phi) && !hit; ++i)
	    hit = ip_expr_refers_to_param_p (gimple_phi_arg_def (phi, i),
					     parm, point, depth + 1);
	  in_progress->remove (phi);
	  return hit;
	}
      else if (gcall *call = dyn_cast<gcall *> (def))
	{
	  tree fn = gimple_call_fndecl (call);
	  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
	      && !DECL_CONSTRUCTOR_P (fn)
	      && gimple_call_num_args (call) >= 1)
	    return ip_expr_refers_to_param_p (gimple_call_arg (call, 0), parm,
					      call, depth + 1);
	}
      return false;
    }
  if (VAR_P (expr) && !is_global_var (expr))
    {
      if (gimple *w = ip_nearest_write_before (expr, point))
	{
	  if (is_gimple_assign (w) && gimple_assign_single_p (w))
	    return ip_expr_refers_to_param_p (gimple_assign_rhs1 (w), parm, w,
					      depth + 1);
	  if (gcall *call = dyn_cast<gcall *> (w))
	    {
	      tree fn = gimple_call_fndecl (call);
	      if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
		  && !DECL_CONSTRUCTOR_P (fn)
		  && gimple_call_num_args (call) >= 1)
		return ip_expr_refers_to_param_p (gimple_call_arg (call, 0),
						  parm, call, depth + 1);
	    }
	}
    }
  return false;
}

static bool
ip_lhs_writes_through_param_p (tree lhs, tree parm, gimple *point)
{
  if (!lhs || lhs == parm)
    return false;
  if (TREE_CODE (lhs) == SSA_NAME)
    return false;
  return ip_expr_refers_to_param_p (lhs, parm, point);
}

static void
ip_diagnose_not_invalidating_violation (gimple *stmt, function *fun,
					tree parm, bool is_this)
{
  if (profiles_diagnostic_exempt_p (gimple_location (stmt), fun->decl,
				    "std::invalidation"))
    return;
  if (is_this)
    profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
      "invalidating operation on %<*this%> in %<[[not_invalidating]]%> "
      "member function %qD, not permitted under the %<std::invalidation%> "
      "profile", fun->decl);
  else
    profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
      "invalidating operation on %<[[not_invalidating]]%> parameter %qD, "
      "not permitted under the %<std::invalidation%> profile", parm);
}

static bool ip_owner_delete_call_shape_p (gcall *call);

static void
ip_check_not_invalidating_param (function *fun, tree parm, bool is_this)
{
  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (gimple_clobber_p (stmt))
	  continue;
	if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
	  {
	    tree lhs = gimple_assign_lhs (stmt);
	    tree rhs = gimple_assign_rhs1 (stmt);
	    if (ip_lhs_writes_through_param_p (lhs, parm, stmt))
	      {
		hash_set<tree> visited;
		if (ip_type_may_hold_pointer_p (TREE_TYPE (lhs), &visited))
		  {
		    ip_diagnose_not_invalidating_violation (stmt, fun, parm,
							    is_this);
		    continue;
		  }
	      }
	    if (profiles_owning_ptr_p (lhs)
		&& ip_expr_refers_to_param_p (rhs, parm, stmt))
	      {
		ip_diagnose_not_invalidating_violation (stmt, fun, parm,
							is_this);
		continue;
	      }
	    continue;
	  }
	gcall *call = dyn_cast<gcall *> (stmt);
	if (!call || gimple_call_internal_p (call)
	    || ip_no_dangling_call_p (call) || ip_no_escape_call_p (call)
	    || ip_now_valid_call_p (call))
	  continue;

	if (ip_owner_delete_call_shape_p (call)
	    && gimple_call_num_args (call) >= 1
	    && ip_expr_refers_to_param_p (gimple_call_arg (call, 0), parm, call))
	  {
	    ip_diagnose_not_invalidating_violation (stmt, fun, parm, is_this);
	    continue;
	  }
	if (tree dtarg = ip_destroy_call_target_arg (call))
	  {
	    if (ip_expr_refers_to_param_p (dtarg, parm, call))
	      ip_diagnose_not_invalidating_violation (stmt, fun, parm, is_this);
	    continue;
	  }

	bool via_virtual = false;
	tree fndecl = gimple_call_fndecl (call);
	if (!fndecl)
	  {
	    fndecl = ip_virtual_call_declared_target (call);
	    via_virtual = fndecl != NULL_TREE;
	  }
	if (!fndecl)
	  {
	    tree fntype = gimple_call_fntype (call);
	    tree arg_type = fntype ? TYPE_ARG_TYPES (fntype) : NULL_TREE;
	    bool bad = false;
	    for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
		 arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	      {
		tree pt = (arg_type && TREE_VALUE (arg_type) != void_type_node)
			  ? TREE_VALUE (arg_type) : NULL_TREE;
		bool is_const_ref_or_ptr
		  = pt && (TREE_CODE (pt) == POINTER_TYPE
			   || TREE_CODE (pt) == REFERENCE_TYPE)
		    && TYPE_READONLY (TREE_TYPE (pt));
		if (is_const_ref_or_ptr)
		  continue;
		if (pt && TREE_CODE (pt) != POINTER_TYPE
		    && TREE_CODE (pt) != REFERENCE_TYPE)
		  {
		    hash_set<tree> visited;
		    if (!ip_type_may_hold_pointer_p (pt, &visited))
		      continue;
		  }
		if (ip_expr_refers_to_param_p (gimple_call_arg (call, i),
					       parm, call))
		  {
		    bad = true;
		    break;
		  }
	      }
	    if (bad)
	      ip_diagnose_not_invalidating_violation (stmt, fun, parm, is_this);
	    continue;
	  }

	bool bad = false;
	if (ip_call_assumed_mutating_p (fndecl, via_virtual)
	    && gimple_call_num_args (call) >= 1
	    && ip_expr_refers_to_param_p (gimple_call_arg (call, 0), parm, call))
	  bad = true;

	if (!bad)
	  {
	    tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fndecl));
	    unsigned first_arg = 0;
	    if (DECL_IOBJ_MEMBER_FUNCTION_P (fndecl))
	      {
		first_arg = 1;
		if (arg_type)
		  arg_type = TREE_CHAIN (arg_type);
	      }
	    for (unsigned i = first_arg;
		 i < gimple_call_num_args (call) && arg_type
		 && TREE_VALUE (arg_type) != void_type_node;
		 ++i, arg_type = TREE_CHAIN (arg_type))
	      {
		tree pt = TREE_VALUE (arg_type);
		bool is_owner_sink
		  = !via_virtual
		    && profiles_owning_ptr_at_position_p (fndecl, i + 1);
		bool is_mut_param
		  = (TREE_CODE (pt) == POINTER_TYPE
		     || TREE_CODE (pt) == REFERENCE_TYPE)
		    && !TYPE_READONLY (TREE_TYPE (pt))
		    && (via_virtual
			|| !profiles_not_invalidating_at_position_p (fndecl,
								     i + 1));
		if (!is_owner_sink && !is_mut_param)
		  continue;
		if (ip_expr_refers_to_param_p (gimple_call_arg (call, i),
					       parm, call))
		  {
		    bad = true;
		    break;
		  }
	      }
	  }
	if (bad)
	  ip_diagnose_not_invalidating_violation (stmt, fun, parm, is_this);
      }
}

static void
ip_check_not_invalidating_body (function *fun)
{
  tree fndecl = fun->decl;
  if (DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
      && profiles_not_invalidating_p (fndecl)
      && DECL_ARGUMENTS (fndecl))
    ip_check_not_invalidating_param (fun, DECL_ARGUMENTS (fndecl),
				     /*is_this=*/true);

  tree parm = DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
	      ? DECL_CHAIN (DECL_ARGUMENTS (fndecl))
	      : DECL_ARGUMENTS (fndecl);
  for (; parm; parm = DECL_CHAIN (parm))
    if (lookup_attribute ("not_invalidating", DECL_ATTRIBUTES (parm)))
      ip_check_not_invalidating_param (fun, parm, /*is_this=*/false);
}

static void
ip_collect_mutations (gcall *call, vec<ip_mutation> *out)
{
  if (tree dtarg = ip_destroy_call_target_arg (call))
    {
      tree decl = ip_destroy_base_decl (dtarg, call);
      if (decl && CLASS_TYPE_P (TREE_TYPE (decl)))
	{
	  hash_set<tree> visited;
	  if (ip_type_may_hold_pointer_p (TREE_TYPE (decl), &visited))
	    out->safe_push ({ decl, TREE_TYPE (decl) });
	}
      return;
    }
  bool via_virtual_dispatch = false;
  tree fndecl = gimple_call_fndecl (call);
  if (!fndecl)
    {
      fndecl = ip_virtual_call_declared_target (call);
      via_virtual_dispatch = fndecl != NULL_TREE;
    }
  if (!fndecl)
    return;

  if (ip_call_assumed_mutating_p (fndecl, via_virtual_dispatch)
      && gimple_call_num_args (call) >= 1)
    if (tree decl = ip_receiver_object (gimple_call_arg (call, 0)))
      {
	tree this_ptr_type = TREE_VALUE (TYPE_ARG_TYPES (TREE_TYPE (fndecl)));
	out->safe_push ({ decl, TREE_TYPE (this_ptr_type) });
      }

  tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fndecl));
  if (DECL_IOBJ_MEMBER_FUNCTION_P (fndecl) && arg_type)
    arg_type = TREE_CHAIN (arg_type); /* Skip the already-handled 'this'.  */
  unsigned first_arg = DECL_IOBJ_MEMBER_FUNCTION_P (fndecl) ? 1 : 0;
  for (unsigned i = first_arg;
       i < gimple_call_num_args (call) && arg_type
       && TREE_VALUE (arg_type) != void_type_node;
       ++i, arg_type = TREE_CHAIN (arg_type))
    {
      tree param_type = TREE_VALUE (arg_type);
      tree pointee = (TREE_CODE (param_type) == REFERENCE_TYPE
		      || TREE_CODE (param_type) == POINTER_TYPE)
		     ? TREE_TYPE (param_type) : NULL_TREE;
      if (!pointee || !CLASS_TYPE_P (pointee) || TYPE_READONLY (pointee))
	continue;
      if (!via_virtual_dispatch
	  && profiles_not_invalidating_at_position_p (fndecl, i + 1))
	continue;
      if (tree decl = ip_receiver_object (gimple_call_arg (call, i)))
	out->safe_push ({ decl, pointee });
    }
}

/* One trackable operand read, recorded during the initial statement
   walk in ip_check_function and checked afterward by ip_check_var_
   uses, one distinct tracked variable at a time.  */

struct ip_use
{
  gimple *stmt;
  tree var;
};

/* If STMT is one of MUTATING_CALLS whose own recorded (decl, type)
   pair (MUTATED_DECLS/MUTATED_TYPES, same index) isn't provably
   distinct from/unrelated to BOUND_DECL, return that mutated decl;
   else NULL_TREE.  The exact safety test Rule #0/#1 has always used,
   factored out so both the block-transfer function and the query
   function below share one definition instead of two copies that
   could drift apart.  */

static tree
ip_first_relevant_mutation (gimple *stmt, tree bound_decl,
			     const vec<gimple *> &mutating_calls,
			     const vec<tree> &mutated_decls,
			     const vec<tree> &mutated_types)
{
  for (unsigned i = 0; i < mutating_calls.length (); ++i)
    if (mutating_calls[i] == stmt)
      {
	tree mutated_decl = mutated_decls[i];
	tree mutated_root = ip_object_root (mutated_decl);
	tree bound_root = ip_object_root (bound_decl);
	bool safe;
	if (mutated_root == bound_root)
	  safe = !ip_members_may_overlap_p (mutated_decl, bound_decl);
	else
	  safe = (ip_decls_provably_distinct_objects_p (mutated_root,
							 bound_root)
		  || ip_types_provably_unrelated_p (mutated_types[i],
						     TREE_TYPE (bound_decl)));
	if (!safe)
	  return mutated_decl;
      }
  return NULL_TREE;
}

/* Forward, OR-across-predecessors dataflow (once possibly mutated
   since this specific binding, stays possibly mutated for the rest of
   its relevance; the only kill is a statement rebinding VAR, see
   ip_mutated_since_block_transfer): "may BOUND_DECL have been
   mutated since BINDING_STMT, on some path reaching this point".
   Replaces this file's former ip_use_after_mutation_p, which used
   dominated_by_p -- a UNIVERSAL "happens on every path" test -- to
   answer what should be an EXISTENTIAL "could this happen on some
   path" question: backwards for a default-deny profile, and a second,
   independent diamond defect from ip_nearest_write_before's own (a
   mutation present on only one arm between a binding and a use used
   to fail that universal dominance test and be silently treated as
   irrelevant).  Seeding at BINDING_STMT rather than function entry is
   the one difference from ip_owner_block_transfer's own shape; see
   ip_mutated_since_block_transfer's own ACTIVE gate below for how a
   specific mid-block starting statement is handled without needing a
   separate same-block special case (mirrors how ip_owner_block_
   transfer's own per-statement GEN scan already handles "becomes true
   starting at a specific statement, not before" for its own ordinary,
   non-parameter case).  */

/* A second, simpler, purely monotonic dataflow (boolean OR-forward,
   GEN-only, no kill): "is this program point definitely reachable via
   a path that has already passed through BINDING_STMT".  Needed
   because a plain per-block "bb == binding_stmt's own block" test is
   NOT the same question and gets it wrong for any block that is a
   sibling of, or otherwise unrelated to, binding_stmt's own block --
   confirmed directly (not assumed) via a real diamond: with a two-arm
   branch, one arm establishing a binding for VAR and the other
   mutating a COMPLETELY UNRELATED container, an earlier draft of this
   file's own ip_mutated_since_block_transfer treated the unrelated
   arm as unconditionally "already past the binding" (since it isn't
   binding_stmt's own block) and scanned it for mutations regardless
   of whether it is even reachable from the binding at all -- which,
   for a container genuinely unrelated to the tracked binding, still
   produced the right answer by luck (ip_decls_provably_distinct_
   objects_p correctly ruled it out), but for a PREDECESSOR block of
   binding_stmt's own block containing a mutation of THE SAME decl
   BEFORE the binding (e.g. 'v1.push_back(...); p = v1.data();' as two
   separate statements in two separate blocks) it wrongly counted a
   mutation that had already happened before the binding even started
   as if it happened after -- a real, confirmed false positive this
   dataflow exists specifically to close.  Every block other than
   binding_stmt's own is a plain OR-passthrough (its own "reached"
   state is exactly whatever reaches it from its predecessors, no GEN
   of its own); binding_stmt's own block is the one and only place
   reachability can newly become true, from function-internal flow
   alone, partway through processing that one block.  */

struct ip_reached_from_info
{
  auto_vec<bool> block_in;
  auto_vec<bool> block_out;
};

static void
ip_compute_reached_from_info (function *fun, gimple *binding_stmt,
			       ip_reached_from_info *info)
{
  unsigned n = last_basic_block_for_fn (fun);
  info->block_in.safe_grow_cleared (n);
  info->block_out.safe_grow_cleared (n);
  basic_block binding_bb = gimple_bb (binding_stmt);

  bool changed = true;
  while (changed)
    {
      changed = false;
      basic_block bb;
      FOR_EACH_BB_FN (bb, fun)
	{
	  bool in = false;
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    if (info->block_out[e->src->index])
	      {
		in = true;
		break;
	      }
	  if (in != info->block_in[bb->index])
	    {
	      info->block_in[bb->index] = in;
	      changed = true;
	    }
	  /* Reachability becomes true somewhere inside binding_bb itself
	     regardless of IN (that block's own exit is always reached,
	     since it contains binding_stmt), and simply propagates
	     forward (OR) everywhere else -- the exact statement-level
	     position within binding_bb is handled separately, by the
	     ACTIVE gates in ip_mutated_since_block_transfer/ip_mutated_
	     since_before_stmt_p below, which both already know to treat
	     binding_bb as special.  */
	  bool out = info->block_in[bb->index] || (bb == binding_bb);
	  if (out != info->block_out[bb->index])
	    {
	      info->block_out[bb->index] = out;
	      changed = true;
	    }
	}
    }
}

/* Forward, OR-across-predecessors dataflow (once possibly mutated
   since this specific binding, stays possibly mutated for the rest of
   its relevance; the only kill is a statement rebinding VAR, see
   ip_mutated_since_block_transfer): "may BOUND_DECL have been
   mutated since BINDING_STMT, on some path reaching this point, given
   that point is actually reachable from the binding at all"
   (ip_reached_from_info above is what answers that last, necessary
   qualifier).  Replaces this file's former ip_use_after_mutation_p,
   which used dominated_by_p -- a UNIVERSAL "happens on every path"
   test -- to answer what should be an EXISTENTIAL "could this happen
   on some path" question: backwards for a default-deny profile, and a
   second, independent diamond defect from ip_nearest_write_before's
   own (a mutation present on only one arm between a binding and a use
   used to fail that universal dominance test and be silently treated
   as irrelevant).  */

struct ip_mutated_since_info
{
  /* Indexed by basic_block->index.  NULL_TREE = provably not yet
     mutated on any path reaching this point; otherwise, one concrete
     mutated decl that broke the proof (arbitrary but stable choice
     when more than one candidate exists -- soundness only needs SOME
     witness for the diagnostic, not the first one in program order).  */
  auto_vec<tree> block_in;
  auto_vec<tree> block_out;
};

/* REACHED_AT_ENTRY is ip_reached_from_info's own block_in for BB --
   whether BB's own start is already known-reachable from BINDING_STMT
   (true for every block strictly downstream of binding_stmt's own
   block, false for binding_stmt's own block itself on the common,
   non-looping path, and for any block not reachable from the binding
   at all).  Statements before ACTIVE becomes true are always
   irrelevant, whether that's because they textually precede
   BINDING_STMT within its own block, or because BB isn't reachable
   from the binding yet at all -- both cases collapse to the same
   ACTIVE-starts-false handling here.  */

/* Whether STMT gives VAR a whole new value -- an assignment to it, a
   call's result, or its construction -- rather than mutating the value
   it has ('++it').  From there on, VAR holds no value bound by an
   earlier statement: STMT itself when it is the binding being tracked
   (run again, as in a loop), or another binding.  */

static bool
ip_rebinds_var_p (gimple *stmt, tree var)
{
  if (TREE_CODE (var) == SSA_NAME)
    return false;
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      tree lhs = gimple_call_lhs (call);
      if (lhs && ip_trackable_decl (lhs) == var)
	return true;
      tree fndecl = gimple_call_fndecl (call);
      if (fndecl
	  && (DECL_CONSTRUCTOR_P (fndecl)
	      || (DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
		  && DECL_NAME (fndecl) == assign_op_identifier))
	  && gimple_call_num_args (call) >= 1)
	{
	  tree this_arg = gimple_call_arg (call, 0);
	  return (TREE_CODE (this_arg) == ADDR_EXPR
		  && TREE_OPERAND (this_arg, 0) == var);
	}
      return false;
    }
  return (is_gimple_assign (stmt) && !gimple_clobber_p (stmt)
	  && ip_trackable_decl (gimple_assign_lhs (stmt)) == var);
}

/* The mutated-since state of a binding at a program point: NULL_TREE, it
   holds and nothing since it may have invalidated it; a mutated decl
   (the witness), it may have been invalidated; or IP_BINDING_DEAD, VAR
   has been bound again since by another statement, so on this path the
   binding doesn't reach here at all and nothing more is charged to it.
   Merging takes the strongest (a witness, then NULL_TREE, then dead).  */

#define IP_BINDING_DEAD error_mark_node

/* Whether the fixpoint must record NEW_STATE in place of OLD_STATE.  Only
   the level counts (dead, live, mutated): two different witnesses are
   the same level, and the first one found stays.  Replacing one witness
   with another would never settle when different mutations reach a loop
   from different sides (the witness flips each round).  */

static bool
ip_mutated_since_state_changes_p (tree old_state, tree new_state)
{
  bool old_mutated = old_state && old_state != IP_BINDING_DEAD;
  bool new_mutated = new_state && new_state != IP_BINDING_DEAD;
  if (old_mutated && new_mutated)
    return false;
  return old_state != new_state;
}

/* STATE after STMT: a relevant mutation of a live binding is its witness;
   then a statement rebinding VAR starts it over if it is BINDING_STMT
   itself (again, as in a loop) and ends it otherwise.  */

static tree
ip_mutated_since_step (gimple *stmt, tree state, gimple *binding_stmt,
		       tree bound_decl, tree var,
		       const vec<gimple *> &mutating_calls,
		       const vec<tree> &mutated_decls,
		       const vec<tree> &mutated_types)
{
  if (!state)
    state = ip_first_relevant_mutation (stmt, bound_decl, mutating_calls,
					 mutated_decls, mutated_types);
  if (ip_rebinds_var_p (stmt, var))
    state = stmt == binding_stmt ? NULL_TREE : IP_BINDING_DEAD;
  return state;
}

/* VAR is the variable holding the bound value.  A statement rebinding
   it (ip_rebinds_var_p) ends what BINDING_STMT bound, so mutations
   before it no longer matter on that path ('it = v.begin ();' run again
   each loop iteration, or after the mutation on one branch).  Checked
   after STMT's own mutation, which comes first ('it = v.insert (...)'
   is a fresh binding).  */

static tree
ip_mutated_since_block_transfer (basic_block bb, tree in, gimple *binding_stmt,
				  bool reached_at_entry, tree bound_decl,
				  tree var,
				  const vec<gimple *> &mutating_calls,
				  const vec<tree> &mutated_decls,
				  const vec<tree> &mutated_types)
{
  tree state = in;
  bool active = reached_at_entry;
  bool own_block = (gimple_bb (binding_stmt) == bb);
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (!active)
	{
	  if (own_block && stmt == binding_stmt)
	    {
	      active = true;
	      state = NULL_TREE;
	    }
	  continue;
	}
      state = ip_mutated_since_step (stmt, state, binding_stmt, bound_decl,
				     var, mutating_calls, mutated_decls,
				     mutated_types);
    }
  return state;
}

static void
ip_compute_mutated_since_info (function *fun, gimple *binding_stmt,
				tree bound_decl, tree var,
				const vec<gimple *> &mutating_calls,
				const vec<tree> &mutated_decls,
				const vec<tree> &mutated_types,
				ip_mutated_since_info *info)
{
  ip_reached_from_info reached;
  ip_compute_reached_from_info (fun, binding_stmt, &reached);

  unsigned n = last_basic_block_for_fn (fun);
  info->block_in.safe_grow_cleared (n);
  info->block_out.safe_grow_cleared (n);
  /* Nothing reached from the binding yet.  */
  for (unsigned i = 0; i < n; ++i)
    info->block_in[i] = info->block_out[i] = IP_BINDING_DEAD;

  bool changed = true;
  while (changed)
    {
      changed = false;
      basic_block bb;
      FOR_EACH_BB_FN (bb, fun)
	{
	  tree in = IP_BINDING_DEAD;
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    {
	      tree out = info->block_out[e->src->index];
	      if (out && out != IP_BINDING_DEAD)
		{
		  in = out;
		  break;
		}
	      if (!out)
		in = NULL_TREE;
	    }
	  if (ip_mutated_since_state_changes_p (info->block_in[bb->index], in))
	    {
	      info->block_in[bb->index] = in;
	      changed = true;
	    }

	  tree out = ip_mutated_since_block_transfer (bb, info->block_in[bb->index],
						       binding_stmt,
						       reached.block_in[bb->index],
						       bound_decl, var, mutating_calls,
						       mutated_decls,
						       mutated_types);
	  if (ip_mutated_since_state_changes_p (info->block_out[bb->index], out))
	    {
	      info->block_out[bb->index] = out;
	      changed = true;
	    }
	}
    }
}

/* Same shape as ip_owner_unconsumed_before_stmt_p's own query
   function: start from INFO's own block-level fact for POINT's block,
   then re-run the identical per-statement scan ip_mutated_since_
   block_transfer already uses, but stopping at POINT instead of
   running to the block's end.  Returns the same "witness" mutated
   decl ip_mutated_since_block_transfer would (or NULL_TREE if none),
   directly usable in the caller's own diagnostic.  Recomputes ip_
   reached_from_info fresh (cheap, and this is only ever called a
   handful of times per binding, not from a hot loop) rather than
   threading it through from ip_compute_mutated_since_info -- keeps
   this function's own signature matching its former shape.  */

static tree
ip_mutated_since_before_stmt_p (function *fun, ip_mutated_since_info *info,
				 gimple *binding_stmt, tree bound_decl, tree var,
				 const vec<gimple *> &mutating_calls,
				 const vec<tree> &mutated_decls,
				 const vec<tree> &mutated_types,
				 gimple *point)
{
  basic_block bb = gimple_bb (point);
  ip_reached_from_info reached;
  ip_compute_reached_from_info (fun, binding_stmt, &reached);

  tree state = info->block_in[bb->index];
  bool active = reached.block_in[bb->index];
  bool own_block = (gimple_bb (binding_stmt) == bb);
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (stmt == point)
	break;
      if (!active)
	{
	  if (own_block && stmt == binding_stmt)
	    {
	      active = true;
	      state = NULL_TREE;
	    }
	  continue;
	}
      state = ip_mutated_since_step (stmt, state, binding_stmt, bound_decl,
				     var, mutating_calls, mutated_decls,
				     mutated_types);
    }
  /* Not reaching here on any path: nothing to charge it with.  */
  return state == IP_BINDING_DEAD ? NULL_TREE : state;
}

/* Rule #0/#1's own top-level driver for one tracked variable VAR:
   USES holds every collected read of VAR (and any other variable --
   filtered to VAR's own entries here) against MUTATING_CALLS/
   MUTATED_DECLS/MUTATED_TYPES, the whole function's own flat list of
   candidate mutations.

   Computed once per VAR, not once per (use, mutation) pair the way
   this file used to: a reaching-definitions dataflow for VAR itself
   (ip_compute_var_reach_info) finds every statement that could still
   be defining VAR at each use -- possibly more than one at a genuine
   diamond -- and, for each such candidate binding, a fresh "may have
   been mutated since" dataflow (ip_compute_mutated_since_info) is
   computed once and then simply queried at every use it could reach.
   A binding whose own ip_binding_established_by can't resolve a
   container at all is skipped (nothing to check it against), the
   same as before.  */

static void
ip_check_var_uses (function *fun, tree var, const vec<ip_use> &uses,
		    const vec<gimple *> &mutating_calls,
		    const vec<tree> &mutated_decls,
		    const vec<tree> &mutated_types, tree enclosing_fndecl)
{
  ip_var_reach_info reach;
  ip_compute_var_reach_info (fun, var, &reach);

  unsigned k = reach.defs.length ();
  auto_vec<tree> bound_decls;
  auto_vec<ip_mutated_since_info *> mutated_infos;
  bound_decls.safe_grow (k);
  mutated_infos.safe_grow (k);
  for (unsigned d = 0; d < k; ++d)
    {
      tree bound_decl = ip_binding_established_by (reach.defs[d]);
      /* A container is always trivially "bound to itself" whenever one
	 of its own non-const member calls (correctly, per this file's
	 own "a non-const call is assumed to mutate/may reference its
	 receiver" stance) is VAR's own reaching definition -- e.g. VAR's
	 reach includes 'std::vector<int>::data (&vi)' when checking VAR
	 == vi directly (not some separate pointer bound to vi). That is
	 degenerate, not a real binding: using vi IS using vi, never "a
	 stale reference into vi" -- there is no such thing as vi itself
	 dangling relative to vi itself. Confirmed via gdb this produced a
	 genuine duplicate false positive once gap B started recognizing
	 ordinary mutating calls (like 'data()') as reaching definitions
	 at all: vi's own two destructor calls (GCC's normal-path and EH-
	 cleanup-path copies) each independently counted as a "use" of
	 this self-binding, each firing the same diagnostic once.  */
      if (bound_decl == var)
	bound_decl = NULL_TREE;
      bound_decls[d] = bound_decl;
      if (!bound_decl)
	{
	  mutated_infos[d] = NULL;
	  continue;
	}
      mutated_infos[d] = new ip_mutated_since_info ();
      ip_compute_mutated_since_info (fun, reach.defs[d], bound_decl, var,
				      mutating_calls, mutated_decls,
				      mutated_types, mutated_infos[d]);
    }

  for (unsigned u = 0; u < uses.length (); ++u)
    {
      if (uses[u].var != var)
	continue;
      gimple *use_stmt = uses[u].stmt;
      auto_vec<gimple *> reaching;
      ip_var_reaching_defs_before_stmt (&reach, var, use_stmt, &reaching);
      for (unsigned r = 0; r < reaching.length (); ++r)
	{
	  unsigned idx = k;
	  for (unsigned d = 0; d < k; ++d)
	    if (reach.defs[d] == reaching[r])
	      {
		idx = d;
		break;
	      }
	  if (idx == k || !bound_decls[idx] || use_stmt == reaching[r])
	    continue;

	  tree culprit
	    = ip_mutated_since_before_stmt_p (fun, mutated_infos[idx],
					       reach.defs[idx],
					       bound_decls[idx], var, mutating_calls,
					       mutated_decls, mutated_types,
					       use_stmt);
	  if (!culprit)
	    continue;
	  if (!profiles_diagnostic_exempt_p (gimple_location (use_stmt),
					      enclosing_fndecl, "std::invalidation"))
	    profiles_diagnostic_at (gimple_location (use_stmt), "std::invalidation",
		      "use of a value bound to %qE, potentially invalidated "
		      "by an earlier mutation of %qE, not permitted under the "
		      "%<std::invalidation%> profile",
		      ip_object_display (bound_decls[idx]),
		      ip_object_display (culprit));
	  break;
	}
    }

  for (unsigned d = 0; d < k; ++d)
    delete mutated_infos[d];
}

/* If T is a MEM_REF/INDIRECT_REF/ARRAY_REF based on a trackable raw
   pointer or reference -- a raw pointer's own built-in dereference
   ('*p'/'p->m'/'p[i]'), or a reference's own implicit one (reading
   'x' itself, for a reference-typed x, reaches this identical
   GIMPLE shape) -- return that pointer/reference's decl; else
   NULL_TREE.  A POINTER_PLUS_EXPR base (the common '_1 = p_2 + i_3;
   MEM[_1]' shape a computed-index 'p[i]' lowers to) is unwrapped one
   level first.  Split out from ip_use_decl below so an assignment's
   own LHS can be checked with JUST this, not that function's full
   set of shapes: writing through a dereference ('*p = ...;') still
   reads p's own value (to know where to write), but the bare
   trackable variable itself, as a plain assignment's LHS ('q =
   ...;'), is being WRITTEN, not read, and must not be treated as a
   use of q.  */

static tree
ip_deref_base_decl (tree t)
{
  if (TREE_CODE (t) != MEM_REF && TREE_CODE (t) != INDIRECT_REF
      && TREE_CODE (t) != ARRAY_REF)
    return NULL_TREE;
  tree base = TREE_OPERAND (t, 0);
  if (TREE_CODE (base) == POINTER_PLUS_EXPR)
    base = TREE_OPERAND (base, 0);
  tree decl = ip_trackable_decl (base);
  return (decl && (TREE_CODE (TREE_TYPE (decl)) == POINTER_TYPE
		   || TREE_CODE (TREE_TYPE (decl)) == REFERENCE_TYPE))
	 ? decl : NULL_TREE;
}

/* If T (a call argument, or an assignment's RHS) is a "read" of some
   trackable VAR_DECL/PARM_DECL (ip_trackable_operand_p), in one of
   three shapes this checker recognizes as such a read, return that
   decl; else NULL_TREE.

     - T itself (through ip_trackable_decl's own SSA_NAME unwrap):
       passed by value/reference to another function, e.g.
       'can_process (iter)'.

     - ADDR_EXPR of one: the implicit "this" a class-typed value's own
       member-function call takes its receiver by -- '*p'/'p.operator*
       ()', 'p->m'/'p.operator-> ()->m', '++p'/'p.operator++ ()' are
       all, at the GIMPLE level, a call whose first argument is &p,
       not p directly.  This is ip_receiver_decl's own resolution
       (already used for a MUTATING call's receiver) applied to an
       ordinary, non-mutating USE of the same shape instead -- this is
       exactly the gap that let a class-typed iterator's own
       dereference through unchecked before this was added.

     - MEM_REF/INDIRECT_REF/ARRAY_REF based on one (ip_deref_base_decl):
       a raw pointer's own built-in dereference, which (unlike a
       class-typed value's operator overloads above) never goes
       through a function call at all.  Not used for an assignment's
       own LHS -- see ip_deref_base_decl's own comment for why.  */

static tree
ip_use_decl (tree t)
{
  tree direct = ip_trackable_decl (t);
  if (direct)
    return direct;
  if (TREE_CODE (t) == ADDR_EXPR)
    return ip_trackable_decl (TREE_OPERAND (t, 0));
  if (tree base = ip_deref_base_decl (t))
    return base;
  /* An anonymous SSA temporary (no SSA_NAME_VAR at all) that was never
     bound to a named local -- e.g. 'container.at(0).push_back(...)',
     where at()'s own return value flows straight into push_back's own
     receiver argument with nothing named in between. ip_trackable_
     decl's own SSA_NAME_VAR requirement makes such a temporary
     otherwise completely invisible here, even though it's exactly as
     real a bound reference as a named 'auto &ref = container.at(0);'
     would be.  Return T ITSELF (not whatever it's bound to) -- the
     caller tracks this exactly like a named variable, one "var" at a
     time, and ip_binding_established_by is applied to *its own*
     reaching definition by ip_check_var_uses, same as for a named
     variable; resolving straight through to the container here would
     make ip_compute_var_reach_info compute the *container's own*
     reaching defs instead (its constructor, etc.), which
     ip_binding_established_by can't resolve a binding from at all, so
     the check would silently find nothing to flag.  ip_defines_var_p
     below has the matching SSA_NAME special case that makes this
     work: an SSA name has exactly one definition, trivially "reaching"
     every use it dominates by construction.  */
  if (TREE_CODE (t) == SSA_NAME && !SSA_NAME_VAR (t))
    return t;
  return NULL_TREE;
}

/* Main per-function check.  Collects every mutating call (as defined
   by ip_collect_mutations) once, then walks every statement's
   operands looking for a trackable read (ip_use_decl) of a class-
   typed or raw-pointer-typed VAR_DECL/PARM_DECL (ip_check_operand_
   uses does the actual Rule #0/#1 work per use).  */

/* True if TYPE is worth running the escape-from-scope check
   (ip_check_return_escape) against at all: a pointer/reference, or a
   class/union that might itself hold one ("container", P3446R0's own
   broad sense) -- a plain scalar return can never dangle, nor can a
   class with no pointer or reference anywhere in it ('std::nothrow_t',
   returned as 'return std::nothrow;').  Such a class's copy can leave
   no trace in GIMPLE at all ('return <retval>;' for an empty class),
   which the check would otherwise take for an unrecognized, possibly
   dangling value.  */

static bool
ip_escape_checkable_type_p (tree type)
{
  switch (TREE_CODE (type))
    {
    case POINTER_TYPE:
    case REFERENCE_TYPE:
      return true;
    case RECORD_TYPE:
    case UNION_TYPE:
      {
	hash_set<tree> visited;
	return ip_type_may_hold_pointer_p (type, &visited);
      }
    default:
      return false;
    }
}

/* -------------------------------------------------------------------
   P3446R0/P4296R0 Phase 7a: owner-consumption checking.

   Two independent layers, both keyed off [[owning_ptr]]/[[owner]]
   (profiles_owning_ptr_p, profiles_owning_ptr_at_position_p --
   profiles.cc), added alongside this file's existing Rule #0/#1
   dangling-pointer machinery, which they share no state with:

   1. Flavor consistency (bidirectional mismatch checks: assignment,
      call argument/parameter, return) -- a direct structural port of
      init-profile-gimple.cc's own three [[ref_to_uninit]] consistency
      checks (ip_check_call/assign/return_flavor_consistency), same
      pattern, substituting the owner flavor throughout. No shared
      header exists between the two GIMPLE-checker files, so this is a
      genuine from-scratch port, not a call-through.

   2. Definite-consumption dataflow (ip_check_owner_consumption and its
      helpers, further below): the actual leak checker -- an
      [[owner]] parameter, or the captured result of a call to an
      owner-returning function, must be deleted, passed to another
      owner-accepting sink (parameter, return, or field), or handed to
      std::owner_consumed, on EVERY path before the function exits or
      the binding is reassigned.
   ------------------------------------------------------------------- */

/* True if ARG (a call-argument or plain-assignment RHS expression) is,
   provably, a null pointer constant -- same technique and same
   rationale as init-profile-gimple.cc's own ip_arg_null_pointer_p (a
   null pointer refers to no object, so it is compatible with either
   owner-flavor, in either direction).  */

static bool
ip_owner_arg_null_pointer_p (tree arg)
{
  if (TREE_CODE (arg) == INTEGER_CST)
    return integer_zerop (arg);
  if (TREE_CODE (arg) == SSA_NAME)
    {
      gimple *def = SSA_NAME_DEF_STMT (arg);
      if (def && is_gimple_assign (def) && gimple_assign_single_p (def))
	return ip_owner_arg_null_pointer_p (gimple_assign_rhs1 (def));
    }
  return false;
}

static bool ip_arg_owner_flavored_p_1 (tree arg, int depth);

static bool
ip_arg_owner_flavored_p (tree arg)
{
  return ip_arg_owner_flavored_p_1 (arg, 0);
}

/* True if CALL is itself a fresh owner-flavored source: a 'new T'
   allocation, a call to a function whose own return is marked
   [[owning_ptr]]/[[owner]], or a call to std::as_owner (the manual
   escape hatch letting a function that only received a plain,
   non-owner-marked pointer -- typically because it must be callable
   indirectly, see this file's own top comment on indirect-call
   blindness -- assert, without proof, that the value is genuinely
   owner-worthy; profiles_as_owner_call_p, profiles.cc, is this same
   recognition's AST-level counterpart, consulted at delete_sanity's
   own Negative-Baseline gate, decl2.cc, before GIMPLE exists).
   Deliberately unconditional for std::as_owner: unlike a plain copy
   this function's own caller (ip_owner_resolve_origin) chases through
   elsewhere, std::as_owner's whole purpose is to assert genuineness
   the checker could not itself derive from its own argument's
   history, so it is never itself chased into.  Factored out so
   ip_arg_owner_flavored_p_1 (RHS-flavor recognition for local binding
   establishment, P3446R0 S7.6.2) and ip_owner_resolve_origin
   (multi-hop value-provenance resolution, further down) test the
   exact same thing and can't drift apart.  */

static bool
ip_owner_fresh_source_call_p (gcall *call)
{
  tree callee = gimple_call_fndecl (call);
  if (!callee)
    return false;
  /* DECL_IS_OPERATOR_NEW_P is a plain FUNCTION_DECL property (a
     distinct field, unrelated to the CALL_FROM_NEW_OR_DELETE_P
     call-site flag that aliases CALL_FROM_THUNK_P/CALL_ALLOCA_FOR_
     VAR_P elsewhere -- see this project's own note on that), so no
     risk of misreading an unrelated call here.  */
  return profiles_owning_ptr_p (callee) || DECL_IS_OPERATOR_NEW_P (callee)
	 || ip_std_call_named_p (call, "as_owner");
}

/* True if ARG (a call-argument, plain-assignment RHS, or return-value
   expression) is, provably, a FRESH owner-flavored source: a
   'new T' allocation, or a call to an owner-returning function --
   never a bare reference to some OTHER, already-established owner
   declaration (see ip_owner_resolve_origin below for why a plain copy
   of an existing owner value must NOT, by itself, start a second,
   independent tracked binding on its destination).

   Deliberately stops the chase the instant it reaches an SSA_NAME
   with a home variable (SSA_NAME_VAR), rather than continuing to
   chase THROUGH that variable's own reaching definition the way
   ip_owner_resolve_origin's multi-hop walk deliberately does: in SSA
   form, every version of a NAMED variable has its own well-defined
   SSA_NAME_DEF_STMT too, exactly like a pure anonymous temp does, so
   naively chasing through it here (as an earlier version of this
   function did) would keep walking straight through an existing,
   already-tracked variable's OWN history and misclassify a plain
   'y = x;' (x already owner-marked and already tracked) as ALSO
   being a fresh capture for y -- confirmed as a real, reproducible
   false positive, not a hypothetical one.  Only a genuinely anonymous
   SSA temp (no home var -- the shape a 'new'-expression's own result,
   or an owner-returning call's own result, is held in before being
   copied into a named destination, including any number of
   compiler-introduced anonymous-to-anonymous copies an EH cleanup
   region's own lowering may insert along the way) is chased through
   at all.

   Direct structural port of init-profile-gimple.cc's own
   ip_arg_uninit_flavored_p_1 for the SSA-copy/PHI-chasing shape only;
   see that function's own comment for the full rationale.  Drops the
   ADDR_EXPR branch entirely: [[ref_to_uninit]] tracks a POINTEE's
   state reached through '&var', but [[owning_ptr]]/[[owner]] tracks
   the pointer VALUE itself, which is never itself accessed via
   '&owner_var' in the relevant sense here.  */

static bool
ip_arg_owner_flavored_p_1 (tree arg, int depth)
{
  if (depth > 16)
    return false; /* Defensive recursion guard, as in the uninit
		      checker's own identical guard -- only a loop-carried
		      PHI (below) could even threaten to cycle.  */
  if (TREE_CODE (arg) != SSA_NAME)
    return false; /* A bare VAR_DECL/PARM_DECL (memory-resident, not
		      SSA-registered): reading a named variable's
		      current value is never itself a fresh source.  */
  if (SSA_NAME_VAR (arg))
    return false; /* A NAMED variable's own current value -- a read
		      of an existing, already-established binding,
		      never itself a fresh capture, regardless of how
		      THAT variable's own value first came to be (its
		      own freshness was already evaluated, once, at the
		      point IT was established).  */
  {
    gimple *def = SSA_NAME_DEF_STMT (arg); /* Only reached for a pure
						anonymous temp now.  */
    if (def && is_gimple_assign (def) && gimple_assign_single_p (def))
      return ip_arg_owner_flavored_p_1 (gimple_assign_rhs1 (def), depth + 1);
    if (def && gimple_code (def) == GIMPLE_CALL)
      return ip_owner_fresh_source_call_p (as_a<gcall *> (def));
    if (def && gimple_code (def) == GIMPLE_PHI)
      {
	gphi *phi = as_a<gphi *> (def);
	for (unsigned i = 0; i < gimple_phi_num_args (phi); ++i)
	  {
	    tree phi_arg = gimple_phi_arg_def (phi, i);
	    if (ip_owner_arg_null_pointer_p (phi_arg))
	      continue;
	    if (!ip_arg_owner_flavored_p_1 (phi_arg, depth + 1))
	      return false;
	  }
	return true;
      }
    return false;
  }
}

/* One shared classification of what a value's provenance resolves to
   -- see ip_owner_resolve_origin below.  */

struct ip_owner_origin
{
  /* The canonical VAR_DECL/PARM_DECL this value's provenance traces
     back to, through any number of plain, single-operand copies --
     NULL_TREE if unresolvable.  */
  tree decl;
  /* True iff DECL is itself a genuine owner origin: an [[owner]]
     -marked PARM_DECL (owned unconditionally from function entry), or
     a local whose own establishing statement is a fresh new-
     expression or owner-returning call.  False for anything else (an
     unmarked parameter, a local with no further resolvable
     establishing write, or DECL == NULL_TREE).  */
  bool genuine;
};

/* Resolve T (a call-argument, assignment RHS, return-value, or
   similar operand expression) back to the canonical declaration its
   value provenance ultimately traces to, chasing through as many
   plain, single-operand copy assignments as needed -- not just the
   first named variable found, the way an earlier, one-hop-only
   version of this function did.  POINT is the statement T is being
   read at (needed by ip_resolve_defining_stmt's own CFG-position-
   aware reaching-write lookup, used uniformly here for both a pure
   anonymous SSA temporary and a real, memory-resident named
   variable).

   Reuses ip_resolve_defining_stmt, this file's own general-purpose
   "find the statement that most recently wrote this value" utility
   (built for, and already proven correct by, the Rule #0/#1 diamond-
   reassignment DAA fix -- a stateless utility, safe to reuse here
   without coupling owner-consumption's own state to Rule #0/#1's,
   matching this file's existing precedent of sharing ip_use_decl/
   ip_deref_base_decl across both subsystems).

   Deliberately does not resolve through a PHI merge (a pure-anonymous
   SSA temp whose own def is a GIMPLE_PHI is not itself a plain,
   single-operand assignment, so the walk stops there rather than
   descending into each incoming arm) -- the same "documented,
   permitted incompleteness" this file's own mechanical spec already
   accepts for pointer-arithmetic chain resolution (S5.4): resolve
   precisely through an unambiguous, straight-line chain of copies,
   and conservatively give up at a genuine merge, rather than
   attempting general points-to reasoning.  ip_nearest_write_before's
   own single-reaching-definition contract gives the same treatment to
   a diamond reached while resolving a NAMED variable's own nearest
   write.

   Also deliberately does not chase PAST a hop whose own destination
   is itself [[owner]]-declared -- that destination is a genuine hand-
   off boundary, paired exactly with ip_owner_reassigned_into_owner_
   var_p/CE5's own identical gate and with ip_owner_gen_lhs_decl's own
   matching GEN condition (both keyed on profiles_owning_ptr_p of the
   assignment's LHS): the value's tracked IDENTITY changes there, from
   whatever it traced back to before, to this destination's own new,
   independent binding.  Confirmed as a real, reproducible regression
   when this stop was missing: with the walk chasing straight through
   an owner-declared intermediate the same way it chases through an
   unmarked one, '[[owner]] int *y = x; f (y);' resolved 'y' in 'f
   (y)' all the way back to x's own (already CE5-consumed) binding
   instead of stopping at y's own, separately GEN'd one -- reporting x
   as "consumed again" for what CE5 and ip_owner_gen_lhs_decl already
   correctly modeled as one single, paired hand-off.  */

static tree
ip_this_owner_field_p (tree expr)
{
  if (!expr || !cfun || !DECL_IOBJ_MEMBER_FUNCTION_P (cfun->decl))
    return NULL_TREE;
  if (TREE_CODE (expr) != COMPONENT_REF)
    return NULL_TREE;
  tree field = TREE_OPERAND (expr, 1);
  if (TREE_CODE (field) != FIELD_DECL
      || TREE_CODE (TREE_TYPE (field)) != POINTER_TYPE
      || !profiles_owning_ptr_p (field))
    return NULL_TREE;
  tree base = TREE_OPERAND (expr, 0);
  if (TREE_CODE (base) != MEM_REF && TREE_CODE (base) != INDIRECT_REF)
    return NULL_TREE;
  tree ptr = TREE_OPERAND (base, 0);
  tree this_parm = DECL_ARGUMENTS (cfun->decl);
  if (!this_parm)
    return NULL_TREE;
  if (TREE_CODE (ptr) == SSA_NAME)
    {
      if (!SSA_NAME_IS_DEFAULT_DEF (ptr) || SSA_NAME_VAR (ptr) != this_parm)
	return NULL_TREE;
    }
  else if (ptr != this_parm)
    return NULL_TREE;
  return field;
}

static bool
ip_owner_defines_decl_p (gimple *stmt, tree decl)
{
  if (TREE_CODE (decl) == FIELD_DECL)
    {
      if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
	return ip_this_owner_field_p (gimple_assign_lhs (stmt)) == decl;
      if (gcall *call = dyn_cast<gcall *> (stmt))
	return gimple_call_lhs (call)
	       && ip_this_owner_field_p (gimple_call_lhs (call)) == decl;
      return false;
    }
  return ip_defines_var_p (stmt, decl);
}

static tree
ip_owner_addr_of_deref_base (tree t)
{
  if (!t)
    return NULL_TREE;
  STRIP_NOPS (t);
  if (TREE_CODE (t) != ADDR_EXPR)
    return NULL_TREE;
  tree inner = TREE_OPERAND (t, 0);
  while (TREE_CODE (inner) == COMPONENT_REF
	 || TREE_CODE (inner) == ARRAY_REF
	 || TREE_CODE (inner) == BIT_FIELD_REF
	 || TREE_CODE (inner) == VIEW_CONVERT_EXPR)
    inner = TREE_OPERAND (inner, 0);
  if (TREE_CODE (inner) == MEM_REF || TREE_CODE (inner) == INDIRECT_REF)
    return TREE_OPERAND (inner, 0);
  return NULL_TREE;
}

static ip_owner_origin
ip_owner_resolve_origin (tree t, gimple *point, int depth = 0)
{
  if (depth > 16)
    return { NULL_TREE, false };

  if (tree deref_base = ip_owner_addr_of_deref_base (t))
    return ip_owner_resolve_origin (deref_base, point, depth + 1);

  gimple *def_stmt = ip_resolve_defining_stmt (t, point);

  if (def_stmt && is_gimple_assign (def_stmt))
    {
      tree_code code = gimple_assign_rhs_code (def_stmt);
      if (code == POINTER_PLUS_EXPR || CONVERT_EXPR_CODE_P (code))
	return ip_owner_resolve_origin (gimple_assign_rhs1 (def_stmt),
					def_stmt, depth + 1);
      if (gimple_assign_single_p (def_stmt))
	{
	  tree hop_lhs = ip_trackable_decl (gimple_assign_lhs (def_stmt));
	  if (hop_lhs && profiles_owning_ptr_p (hop_lhs))
	    return { hop_lhs, true };
	  ip_owner_origin inner
	    = ip_owner_resolve_origin (gimple_assign_rhs1 (def_stmt), def_stmt,
				       depth + 1);
	  if (inner.decl)
	    return inner;
	  if (!inner.genuine)
	    return { NULL_TREE, false };
	  tree var = ip_trackable_decl (t);
	  return { var, true };
	}
    }

  if (def_stmt && gimple_code (def_stmt) == GIMPLE_CALL)
    {
      gcall *call = as_a<gcall *> (def_stmt);
      /* std::as_owner gets special handling BEFORE the general
	 fresh-source check just below: unlike a genuine 'new'-
	 expression or owner-returning call, its own argument may
	 itself already be (or trace back to) a real, existing
	 tracked binding -- e.g. wrapping an already [[owner]]-marked
	 pointer's own delete in std::as_owner (harmless, if
	 unnecessary, and confirmed to occur).  Try resolving THAT
	 argument first; only fall back to treating the as_owner call
	 itself as an independent fresh source (ip_owner_fresh_
	 source_call_p's own unconditional treatment, still used
	 as-is by ip_arg_owner_flavored_p_1 for binding
	 establishment) when the argument does NOT itself resolve
	 genuinely -- the actual, intended use: a plain, untracked
	 parameter with no reaching fresh-source write of its own,
	 typically because it can only be reached through an indirect
	 call (see this file's own top comment).  Getting this
	 backwards -- treating std::as_owner as unconditionally its
	 OWN fresh source regardless of its argument -- was tried
	 first and confirmed, empirically, to regress exactly the
	 "wrap an existing binding" case: 'delete std::as_owner (p);'
	 (p already [[owner]]-tracked via its own 'new'-capture)
	 resolved to a nameless, disconnected source instead of p's
	 own real binding, so CE1 never matched it and p was falsely
	 reported as never deleted.  */
      if (ip_std_call_named_p (call, "as_owner")
	  && gimple_call_num_args (call) >= 1)
	{
	  ip_owner_origin arg_origin
	    = ip_owner_resolve_origin (gimple_call_arg (call, 0), call,
					depth + 1);
	  if (arg_origin.decl && arg_origin.genuine)
	    return arg_origin;
	  tree var = ip_trackable_decl (t);
	  return { var, true };
	}
      if (ip_owner_fresh_source_call_p (call))
	{
	  tree var = ip_trackable_decl (t);
	  return { var, true }; /* VAR may be NULL_TREE for a pure
				    anonymous temp -- correctly "genuine,
				    but not yet named"; the caller one
				    level up (if any) is what names it.  */
	}
    }

  if (tree field = ip_this_owner_field_p (t))
    return { field, true };

  tree var = ip_trackable_decl (t);
  if (!var)
    return { NULL_TREE, false };
  if (TREE_CODE (var) == PARM_DECL)
    return { var, profiles_owning_ptr_p (var) }; /* Owned from entry
						      iff marked -- an
						      unmarked parameter
						      is not a valid
						      owner origin.  */
  return { var, false }; /* A named local with no further resolvable
			     reaching write that's fresh -- not
			     genuine (DEF_STMT may be NULL entirely,
			     e.g. an address-taken var with no reaching
			     write found at all, or some other,
			     non-owner-related statement).  */
}

/* The DECL-only view of ip_owner_resolve_origin, used throughout
   CE1-CE6 consuming-event recognition, LP3's double-consumption
   check, LP4's read-after-consumption check, and same-call-arg-
   aliasing -- genuineness doesn't matter at any of those call sites,
   since a consuming/read check only ever compares the resolved decl
   against a V that ip_check_owner_binding's own driver is ALREADY
   iterating because it is a genuinely established binding; a
   resolution landing on anything else is simply never matched by any
   live driver iteration and has no effect.  The .genuine bit is used
   only by the three reverse-direction flavor checks further down.  */

static tree
ip_owner_resolve_underlying_decl (tree t, gimple *point)
{
  return ip_owner_resolve_origin (t, point).decl;
}

/* P3446R0/P4296R0 Phase 7a: for a direct call, check every argument at
   an owner-*accepting* parameter position -- ownership genuinely
   claimed by the callee.  Deliberately one-directional: an owner-
   flavored value handed to a plain, non-owner-accepting parameter is
   an ordinary, harmless "peek" (the destination isn't claiming
   ownership, so there's nothing to be inconsistent about -- the
   original binding stays responsible and stays checked by the
   definite-consumption layer below), not checked here at all.  The
   direction that DOES matter: the argument's own value provenance
   (ip_owner_resolve_origin, the same multi-hop chase every consuming-
   event check here already uses) must trace to a GENUINE owner
   origin -- an [[owner]]-marked parameter, or a fresh 'new'/owner-
   returning-call capture, however many plain, unmarked copies it
   passed through on the way here.  If it doesn't, the callee will
   eventually try to delete something this checker never saw allocated
   -- unsound, regardless of how many hops away the actual allocation
   (if any) might be.  */

static bool ip_owner_delete_call_shape_p (gcall *call);

static void
ip_check_owner_call_flavor_consistency (gimple *stmt, tree enclosing_fndecl)
{
  if (gimple_code (stmt) != GIMPLE_CALL)
    return;
  tree callee = gimple_call_fndecl (stmt);
  if (!callee)
    return;
  /* A destructor's own "this" is never a real ownership-transfer
     parameter, regardless of whether the object happens to be reached
     through an [[owner]] pointer -- confirmed empirically (-fdump-
     tree-ssa) that EVEN a non-virtual delete-expression's own lowering
     calls the destructor directly, 'S::~S (_3); operator delete (_3,
     size);', with the SAME traced pointer as the destructor's own
     first ("this") argument; without this exemption, deleting any
     [[owner]] pointer to a class with a non-trivial destructor would
     falsely report "this" itself as flavor-mismatched.  */
  if (DECL_DESTRUCTOR_P (callee))
    return;
  /* operator delete's own real declaration is an ordinary, unattributed
     system function -- deleting an [[owner]] pointer is the entire
     point of the attribute, not a flavor mismatch to report against
     operator delete's own (necessarily unflavored) parameter.  See
     ip_owner_delete_call_shape_p's own comment further down.  Likewise
     std::owner_consumed's own real signature has no [[owner]] of its
     own to match (same reasoning as construct_at's identical exemption
     in the sibling init-profile-gimple.cc: it's a generic, never-
     attributed identity template meant to accept exactly this kind of
     argument, matching no_dangling/now_uninit's own shape) -- ip_check_
     owner_binding's own consuming-event scan is what recognizes this
     call as consuming its argument; this check must not separately,
     incorrectly reject the very call that's meant to make the leak
     checker happy.  */
  if (ip_owner_delete_call_shape_p (as_a<gcall *> (stmt))
      || ip_std_call_named_p (as_a<gcall *> (stmt), "owner_consumed"))
    return;

  unsigned nargs = gimple_call_num_args (stmt);
  for (unsigned i = 0; i < nargs; ++i)
    {
      if (!profiles_owning_ptr_at_position_p (callee, i + 1))
	continue;
      tree arg = gimple_call_arg (stmt, i);
      if (ip_owner_arg_null_pointer_p (arg))
	continue;
      if (ip_owner_resolve_origin (arg, stmt).genuine)
	continue;
      if (profiles_diagnostic_exempt_p (gimple_location (stmt),
					enclosing_fndecl, "std::invalidation"))
	continue;
      profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
		"argument %u to %qD must be marked %<[[owner]]%>, matching "
		"its %<[[owner]]%> parameter, under the "
		"%<std::invalidation%> profile", i + 1, callee);
    }

  /* The RETURN-value counterpart, for a call whose result is assigned
     DIRECTLY into a named pointer (a GCC-recognized builtin's own
     lowering, or any other callee GCC chooses not to route through an
     anonymous SSA temporary) -- see init-profile-gimple.cc's own
     identical block for why this shape, though rare, is real and not
     dead code.  No multi-hop resolution needed here: the call's own
     result IS the value, with nothing yet to chase through -- just
     ip_owner_fresh_source_call_p's own genuineness test directly,
     the SAME test ip_owner_resolve_origin itself uses one level up
     (NOT a bare profiles_owning_ptr_p (callee) check: that alone
     would misclassify a direct-LHS 'new T' allocation, since operator
     new is never itself [[owner]]-marked).  */
  tree lhs = gimple_call_lhs (stmt);
  tree lhs_var = lhs ? ip_trackable_decl (lhs) : NULL_TREE;
  if (lhs_var && TREE_CODE (TREE_TYPE (lhs_var)) == POINTER_TYPE
      && profiles_owning_ptr_p (lhs_var)
      && !ip_owner_fresh_source_call_p (as_a<gcall *> (stmt))
      && !profiles_diagnostic_exempt_p (gimple_location (stmt),
					 enclosing_fndecl, "std::invalidation"))
    profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	      "assigning a pointer not marked %<[[owner]]%> into a "
	      "pointer marked %<[[owner]]%>, under the "
	      "%<std::invalidation%> profile");
}

/* The RETURN-statement counterpart (P3446R0/P4296R0 Phase 7a): a
   function declared [[owner]] on its own return must only ever return
   a value whose provenance traces to a genuine owner origin -- same
   one-directional reasoning as the call-argument check above, applied
   to the return position.  Subsumes what used to be a special "trust
   a direct pass-through of an already-owner-declared parameter"
   exemption: ip_owner_resolve_origin already recognizes that shape
   (and any number of plain, unmarked hops in front of it) as genuine,
   with no separate carve-out needed.  NOTE this check's own
   interaction with the definite-consumption checker further below:
   'T* f([[owner]] T* p) { return p; }' with f's own return NOT
   [[owner]]-marked isn't reached by this function at all (the forward
   direction isn't checked here), but must still be flagged by the
   consumption checker as a genuine leak -- the caller now silently
   owns p with no marker saying so.  */

static void
ip_check_owner_return_flavor_consistency (gimple *stmt, tree enclosing_fndecl)
{
  if (gimple_code (stmt) != GIMPLE_RETURN)
    return;
  if (!profiles_owning_ptr_p (enclosing_fndecl))
    return;
  tree retval = gimple_return_retval (as_a<greturn *> (stmt));
  if (!retval || ip_owner_arg_null_pointer_p (retval))
    return;
  if (ip_owner_resolve_origin (retval, stmt).genuine)
    return;
  if (profiles_diagnostic_exempt_p (gimple_location (stmt),
				     enclosing_fndecl, "std::invalidation"))
    return;
  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	    "returning a pointer not marked %<[[owner]]%> from a function "
	    "marked %<[[owner]]%>, under the %<std::invalidation%> "
	    "profile");
}

/* The opposite-direction counterpart of ip_check_owner_return_flavor_
   consistency just above: a function NOT declared [[owner]] on its own
   return must not return a value that is PROVABLY a fresh owner source
   (a 'new T' allocation, a call to an [[owner]]-returning function, or
   std::as_owner) -- doing so silently launders ownership through an
   undeclared return type, with no way for any caller to ever recover
   that the returned pointer needs to be owned/deleted (this engine
   never reads a callee's body, and ip_owner_fresh_source_call_p's own
   caller-side recognition requires the CALLEE's declared return to be
   [[owner]]-marked -- so an unmarked function's internal 'new' stays
   invisible unconditionally, no matter what any caller does with the
   result: confirmed a real gap, 'int* f(){ return new int{9}; }'
   compiled clean with no diagnostic anywhere, caller included).
   Reuses ip_owner_resolve_origin, the exact same genuineness test
   ip_check_owner_assign_flavor_consistency and the definite-
   consumption checker already rely on for this question elsewhere.  */

static void
ip_check_owner_return_omission (gimple *stmt, tree enclosing_fndecl)
{
  if (gimple_code (stmt) != GIMPLE_RETURN)
    return;
  if (profiles_owning_ptr_p (enclosing_fndecl))
    return; /* Already covered by ip_check_owner_return_flavor_consistency.  */
  tree retval = gimple_return_retval (as_a<greturn *> (stmt));
  if (!retval || TREE_CODE (TREE_TYPE (retval)) != POINTER_TYPE
      || ip_owner_arg_null_pointer_p (retval))
    return;
  ip_owner_origin origin = ip_owner_resolve_origin (retval, stmt);
  if (!origin.genuine || origin.decl)
    /* A NAMED decl (a PARM_DECL, whether or not it's itself
       [[owner]]-marked, or a local VAR_DECL) is already, separately
       tracked as its own binding by the definite-consumption checker
       below regardless of this function's own return marking -- see
       d4324-profiles-invalidation-owner-returned-unflavored-bad.C's
       own comment (CE3 requires the function's own return to be
       [[owner]]-marked for a 'return' to count as consuming it, so an
       unconsumed named binding is flagged there either way). Confirmed
       empirically: reverting this check entirely still correctly
       flags 'int* f(){ int* q = new int(9); return q; }' -- adding
       this function's own diagnostic on top would just duplicate it.
       Only a value that never got a named, trackable binding at all
       (a bare 'return new int{9};'/'return helper();', ORIGIN.decl
       NULL_TREE) has no other mechanism watching it.  */
    return;
  if (profiles_diagnostic_exempt_p (gimple_location (stmt),
				     enclosing_fndecl, "std::invalidation"))
    return;
  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	    "returning a freshly-allocated pointer from a function not "
	    "marked %<[[owner]]%>, under the %<std::invalidation%> "
	    "profile");
}

/* The plain-assignment counterpart -- same one-directional reasoning
   as the two checks above, applied to an ordinary 'dst = src;'
   between a named pointer variable/parameter and any source
   expression.  Covers a declaration's own initializer and a cast for
   free, with no special-casing: 'T* q = p;' written as an initializer
   and 'q = p;' written as a later, separate assignment produce the
   identical GIMPLE_ASSIGN statement shape (confirmed via direct
   -fdump-tree-gimple reading), so there is no "is this an initializer"
   distinction to make at this level in the first place; a cast
   ('(T*) src') is handled the same way, since gimple_assign_rhs1
   returns the actual operand regardless of whether the assignment's
   own rhs_code is a bare copy or a NOP_EXPR/CONVERT_EXPR wrapping
   it.  */

static void
ip_check_owner_assign_flavor_consistency (gimple *stmt, tree enclosing_fndecl)
{
  if (!is_gimple_assign (stmt) || !gimple_assign_single_p (stmt)
      || gimple_clobber_p (stmt))
    /* A clobber's RHS is an empty CONSTRUCTOR marking VAR's storage
       dead at a scope-exit edge, not a real write -- see the identical
       exclusion and its rationale in ip_defines_var_p above.  */
    return;
  tree lhs = gimple_assign_lhs (stmt);
  if (TREE_CODE (TREE_TYPE (lhs)) != POINTER_TYPE)
    return;
  tree lhs_var = ip_trackable_decl (lhs);
  if (!lhs_var || !profiles_owning_ptr_p (lhs_var))
    return;
  tree rhs = gimple_assign_rhs1 (stmt);
  if (ip_owner_arg_null_pointer_p (rhs))
    return;
  if (TREE_CODE (rhs) == SSA_NAME
      && gimple_call_internal_p (SSA_NAME_DEF_STMT (rhs), IFN_DEFERRED_INIT))
    /* Newer dialects' erroneous-behavior-for-uninitialized-reads
       lowering can split a declaration's own initializer into an
       initial '.DEFERRED_INIT' placeholder assignment (confirmed via
       gdb: 'p = _1;' with '_1 = .DEFERRED_INIT (...);') ahead of the
       real value -- this placeholder carries no genuine value at all,
       so treating it as a non-owner value flowing in would misfire on
       the declaration's own initialization rather than a real
       reassignment.  */
    return;
  if (ip_owner_resolve_origin (rhs, stmt).genuine)
    return;
  if (profiles_diagnostic_exempt_p (gimple_location (stmt),
				     enclosing_fndecl, "std::invalidation"))
    return;
  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
	    "assigning a pointer not marked %<[[owner]]%> into a pointer "
	    "marked %<[[owner]]%>, under the %<std::invalidation%> "
	    "profile");
}

/* P3446R0/P4296R0 Phase 7a: a single call passing the SAME [[owner]]
   value to two DIFFERENT owner-accepting parameters is a real hazard
   the definite-consumption layer alone can't see: 'void f (T *p
   [[owner]], T *q [[owner]]);' declares two INDEPENDENT ownership
   obligations, so a callee that (reasonably) assumes p and q never
   alias and deletes each separately double-frees when called as 'f
   (ptr, ptr)' -- and the consumption checker itself would see nothing
   wrong, since ptr genuinely DOES reach an owner-sink argument
   position (whichever ip_owner_passed_to_sink_p's own loop happens to
   find first) and gets marked consumed, with no separate check that
   OTHER owner-sink positions in that same call aren't the identical
   value.  Checked by resolving (ip_owner_resolve_underlying_decl,
   the same plain-copy-chain trace every other check here already
   uses) every owner-marked argument position and comparing for exact,
   syntactic identity -- deliberately NOT the more speculative "could
   these alias" reasoning ip_decls_provably_distinct_objects_p answers
   elsewhere in this file (a different question, about two syntactically
   DIFFERENT decls); here the two arguments resolve to the literal SAME
   decl, no speculation needed.  A null argument at multiple owner-sink
   positions is exempt, same as everywhere else in this checker: null
   represents no object at all, so aliasing is moot.  */

static void
ip_check_owner_call_arg_aliasing (gimple *stmt, tree enclosing_fndecl)
{
  if (gimple_code (stmt) != GIMPLE_CALL)
    return;
  gcall *call = as_a<gcall *> (stmt);
  tree callee = gimple_call_fndecl (call);
  if (!callee)
    return;

  unsigned nargs = gimple_call_num_args (call);
  for (unsigned i = 0; i < nargs; ++i)
    {
      if (!profiles_owning_ptr_at_position_p (callee, i + 1))
	continue;
      tree arg_i = gimple_call_arg (call, i);
      if (ip_owner_arg_null_pointer_p (arg_i))
	continue;
      tree decl_i = ip_owner_resolve_underlying_decl (arg_i, call);
      if (!decl_i)
	continue;

      for (unsigned j = i + 1; j < nargs; ++j)
	{
	  if (!profiles_owning_ptr_at_position_p (callee, j + 1))
	    continue;
	  tree arg_j = gimple_call_arg (call, j);
	  if (ip_owner_arg_null_pointer_p (arg_j))
	    continue;
	  if (ip_owner_resolve_underlying_decl (arg_j, call) != decl_i)
	    continue;
	  if (profiles_diagnostic_exempt_p (gimple_location (stmt),
					     enclosing_fndecl,
					     "std::invalidation"))
	    continue;
	  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
		    "the same %<[[owner]]%> pointer %qD passed to two "
		    "different owner-accepting parameters (%u and %u) of "
		    "%qD, under the %<std::invalidation%> profile",
		    decl_i, i + 1, j + 1, callee);
	}
    }
}

/* -------------------------------------------------------------------
   Definite-consumption dataflow: the actual leak checker.  An
   [[owner]]/[[owning_ptr]] PARM_DECL, or a local VAR_DECL that
   receives an owner-flavored value somewhere in the function, must be
   DELETED, or handed to another owner-accepting sink -- a call
   argument at an owner-marked parameter position, this function's own
   [[owner]]-marked return, an [[owner]]-marked field, or std::owner_
   consumed (the manual "handed to something this checker can't see
   into, e.g. a std::unique_ptr's constructor" escape hatch) -- on
   EVERY path before the function exits or the binding is reassigned.

   For a delete-expression on a POLYMORPHIC type, the actual
   deallocation happens inside the deleting destructor's own
   synthesized clone (a separate function), reached here via an
   indirect/virtual call -- confirmed via -fdump-tree-ssa: 'delete p;'
   lowers to a null check followed by an indirect OBJ_TYPE_REF call to
   the destructor, with NO directly-visible operator-delete call at
   this call site at all (that call happens inside the deleting
   destructor's own body instead).  Rather than trying to look inside
   that separate function -- which would violate this project's
   "never read a callee's definition" boundary (see e.g. handle_must_
   init_attribute's own comment, tree.cc) -- ip_owner_deleting_dtor_
   dispatch_p further down recognizes this shape directly, resolved
   entirely from V's own known static type (no shared-infrastructure
   changes needed; see that function's own comment for why an earlier
   attempt to thread a new flag through gimplification was reverted).  */

static bool
ip_owner_delete_call_shape_p (gcall *call)
{
  if (!gimple_call_from_new_or_delete (call))
    return false;
  tree fndecl = gimple_call_fndecl (call);
  return fndecl && DECL_IS_OPERATOR_DELETE_P (fndecl);
}

/* True if CALL is a lowered 'delete V;' specifically -- ip_owner_
   delete_call_shape_p above, plus tracing the deleted argument back
   to V through the same plain-copy chain every other flavor check
   here already chases.  */

static bool
ip_owner_delete_call_p (gcall *call, tree v)
{
  if (!ip_owner_delete_call_shape_p (call))
    return false;
  if (gimple_call_num_args (call) < 1)
    return false;
  return ip_owner_resolve_underlying_decl (gimple_call_arg (call, 0), call) == v;
}

/* True if CALL is an indirect (vtable) dispatch to V's own DELETING
   destructor, for V's known STATIC type -- the shape a delete-
   expression on a POLYMORPHIC type lowers to (confirmed via -fdump-
   tree-ssa: no directly-resolvable operator-delete call is visible at
   the delete-expression's own call site at all; the real deallocation
   happens inside the deleting destructor's own body, a separate
   function this checker does not, and per this project's "never read
   a callee's definition" boundary should not, look inside).

   Resolved entirely from already-known, already-resolved front-end
   data -- V's own static pointee type -- with NO need to touch shared
   compiler infrastructure (an earlier attempt to thread a new flag
   through gimplification, marking build_delete's own deleting-
   destructor call the same way build_op_delete_call marks a direct
   operator-delete call, was reverted: CALL_FROM_NEW_OR_DELETE_P,
   CALL_FROM_THUNK_P, and CALL_ALLOCA_FOR_VAR_P all alias the exact
   same tree_base bit (tree.h), disambiguated only by the ORIGINAL
   code's own fndecl-based dispatch -- setting it unconditionally
   corrupted THUNK call information for unrelated non-trivial-
   parameter-passing thunks, an ICE confirmed via the full contracts
   suite, not a hypothetical risk).

   Instead: CALL's own callee, if an OBJ_TYPE_REF, carries the
   dispatched-through object (OBJ_TYPE_REF_OBJECT, traced back to V
   the same way every other argument here is) and the vtable slot
   TOKEN being dispatched (OBJ_TYPE_REF_TOKEN). V's own static pointee
   type's destructor (CLASSTYPE_DESTRUCTOR) has a "deleting destructor"
   clone (DECL_DELETING_DESTRUCTOR_P, found via FOR_EACH_CLONE -- the
   same clone build_delete, init.cc, asks build_dtor_call for when
   deleting a polymorphic object) whose own DECL_VINDEX is exactly the
   vtable slot IT occupies. If CALL's own token matches THAT slot, this
   call provably invokes -- for whatever V's DYNAMIC type turns out to
   be at runtime, since virtual dispatch preserves "which special
   member this slot is" across every override, not just V's own static
   type -- the deleting destructor, i.e. this delete-expression's own
   complete deallocation, exactly like a directly-visible operator-
   delete call would.  */

static bool
ip_owner_deleting_dtor_dispatch_p (gcall *call, tree v)
{
  tree fn = gimple_call_fn (call);
  if (!fn || TREE_CODE (fn) != OBJ_TYPE_REF)
    return false;
  if (ip_owner_resolve_underlying_decl (OBJ_TYPE_REF_OBJECT (fn), call) != v)
    return false;
  tree token = OBJ_TYPE_REF_TOKEN (fn);
  if (!token || TREE_CODE (token) != INTEGER_CST)
    return false;

  tree ptr_type = TREE_TYPE (v);
  if (TREE_CODE (ptr_type) != POINTER_TYPE)
    return false;
  tree type = TREE_TYPE (ptr_type);
  if (!CLASS_TYPE_P (type))
    return false;
  tree dtor = CLASSTYPE_DESTRUCTOR (type);
  if (!dtor)
    return false;

  tree clone;
  FOR_EACH_CLONE (clone, dtor)
    {
      if (!DECL_DELETING_DESTRUCTOR_P (clone))
	continue;
      tree vindex = DECL_VINDEX (clone);
      return vindex && TREE_CODE (vindex) == INTEGER_CST
	     && tree_int_cst_equal (vindex, token);
    }
  return false;
}

/* True if CALL is a DIRECT (non-virtual, statically-resolved) call to
   V's own destructor, with V as the "this" argument -- the shape
   EVERY delete-expression's own lowering produces for a non-
   polymorphic type (confirmed via -fdump-tree-gimple: 'delete p;'
   always lowers to 'S::~S (p); operator delete (p, size);', in that
   order, exactly like ip_owner_deleting_dtor_dispatch_p's own comment
   already documents for the polymorphic case).  This destructor call
   is part of the SAME delete-expression as the operator-delete call
   that follows it -- it is the consuming event's own internal
   machinery, not a separate, later use of V -- so it needs the exact
   same exemption ip_owner_delete_call_p already gets from its own
   caller below, and for the same reason: without it, the multi-hop
   resolver (ip_owner_resolve_underlying_decl) correctly tracing V's
   "this" argument back through whatever anonymous SSA copy the
   destructor call's own argument-evaluation happens to introduce
   would see V as already spent by the time this statement runs (the
   guard condition ip_owner_delete_guard_cond_p recognizes ALREADY
   killed MAYBE-UNCONSUMED one statement earlier, in the predecessor
   block) and leak point 4 would misfire on the destructor call
   itself -- confirmed as a real, reproducible false positive against
   d4324-profiles-invalidation-implicit-dtor-ok.C, not a hypothetical
   one.  Unconditional, matching ip_check_owner_call_flavor_
   consistency's own DECL_DESTRUCTOR_P exemption: the Negative
   Baseline already unconditionally bans every OTHER (explicit,
   user-written) destructor call, so any destructor call this checker
   ever sees is necessarily one of GCC's own implicitly-generated
   end-of-lifetime calls, never a user-observable "read."  */

static bool
ip_owner_direct_dtor_call_p (gcall *call, tree v)
{
  tree callee = gimple_call_fndecl (call);
  if (!callee || !DECL_DESTRUCTOR_P (callee))
    return false;
  if (gimple_call_num_args (call) < 1)
    return false;
  return ip_owner_resolve_underlying_decl (gimple_call_arg (call, 0), call) == v;
}

/* True if CALL passes V as an argument at a position the callee's own
   corresponding parameter marks [[owner]]/[[owning_ptr]] -- ownership
   transferred to the callee.  */

static bool
ip_owner_passed_to_sink_p (gcall *call, tree v)
{
  tree callee = gimple_call_fndecl (call);
  if (!callee)
    return false;
  unsigned nargs = gimple_call_num_args (call);
  for (unsigned i = 0; i < nargs; ++i)
    if (profiles_owning_ptr_at_position_p (callee, i + 1)
	&& ip_owner_resolve_underlying_decl (gimple_call_arg (call, i), call) == v)
      return true;
  return false;
}

/* True if STMT stores V into an [[owner]]-marked field ('obj.field =
   V;'/'obj->field = V;') -- ownership transferred to the containing
   object.  Deliberately does NOT itself track that field's own
   eventual destruction (a separate, harder, whole-class-lifetime
   question) -- a field is a consuming SINK only, never itself a
   tracked source.  */

static bool
ip_owner_stored_into_field_p (gimple *stmt, tree v)
{
  if (!is_gimple_assign (stmt) || !gimple_assign_single_p (stmt))
    return false;
  tree lhs = gimple_assign_lhs (stmt);
  if (TREE_CODE (lhs) != COMPONENT_REF || !profiles_owning_ptr_p (lhs))
    return false;
  if (ip_this_owner_field_p (lhs) == v)
    return false;
  return ip_owner_resolve_underlying_decl (gimple_assign_rhs1 (stmt), stmt) == v;
}

/* True if STMT hands V's ownership off to ANOTHER, independently
   tracked, owner-marked local/parameter via a plain copy -- e.g.
   '[[owner]] int *y = x;' -- exactly like storing into an owner-
   marked field (ip_owner_stored_into_field_p just above), just
   var-to-var instead of var-to-field: the pointer's value is now
   y's to consume, so this counts as consuming V just as much as any
   other recognized hand-off does, IMMEDIATELY at this statement --
   not merely "eventually, if y is itself later consumed somewhere."

   This is NOT redundant with ip_owner_resolve_origin's own multi-hop
   walk, despite both existing to solve "does a value handed to
   another name stay tracked": the multi-hop walk resolves a LATER
   consuming/reading event BACKWARD to whichever binding it ultimately
   traces to (so a later 'delete y;' correctly consumes x's own
   binding even without this function existing at all) -- but it says
   nothing about V's OWN state in the WINDOW between the hand-off and
   that later event.  Confirmed as a real, reproducible regression
   when this function was removed on the theory that the multi-hop
   walk alone was sufficient: 'y = x; int v = *x; delete y;' (x AND y
   both [[owner]]-declared) must flag the read of x, immediately after
   the hand-off and well before 'delete y;' ever runs -- without this
   function, x's own dataflow has nothing to GEN a "consumed" state
   from until 'delete y;' itself, so the read at 'int v = *x;' is
   missed entirely.  Required so a KNOWN ALIAS of V is tracked from
   the exact point of hand-off: without this, 'y = x; delete y; delete
   x;' (both marked [[owner]]) would also read as two independent,
   both-satisfied obligations -- a real double-free that would
   otherwise slip past every check (not a flavor mismatch, since that
   layer is now one-directional and unconcerned with this shape; not
   an unmarked delete, since y IS owner-marked; and not a same-decl
   double-consumption, since x and y are different decls) -- rather
   than x being correctly seen as already spent by the time 'delete
   x;' is reached.  Copying V into a NON-owner-marked local is a
   separate case, handled entirely by the multi-hop walk instead (no
   immediate hand-off happens there -- the destination isn't claiming
   ownership at all, so nothing should be GEN'd at that statement; see
   ip_arg_owner_flavored_p_1's own comment).  */

static bool
ip_owner_reassigned_into_owner_var_p (gimple *stmt, tree v)
{
  if (!is_gimple_assign (stmt) || !gimple_assign_single_p (stmt))
    return false;
  tree lhs = ip_trackable_decl (gimple_assign_lhs (stmt));
  if (!lhs || lhs == v || TREE_CODE (TREE_TYPE (lhs)) != POINTER_TYPE
      || !profiles_owning_ptr_p (lhs))
    return false;
  return ip_owner_resolve_underlying_decl (gimple_assign_rhs1 (stmt), stmt) == v;
}

/* True if CALL is a call to std::owner_consumed -- the invalidation
   profile's manual, unproven "this owner value has been properly
   handed off for cleanup by some means this checker cannot itself
   see (e.g. construction of a std::unique_ptr from it)" assertion
   (see <utility>'s own definition), recognized the same way ip_now_
   valid_call_p/ip_no_dangling_call_p recognize their own escape
   hatches.  */

static bool
ip_owner_consumed_call_p (gcall *call)
{
  return ip_std_call_named_p (call, "owner_consumed");
}

/* True if STMT is a delete-expression's own implicit null-guard --
   'if (V != 0) goto ...; else goto ...;' -- where the edge taken when
   V is NOT null leads (the exact shape build_delete's own lowering
   always produces, confirmed via -fdump-tree-ssa: deleting a null
   pointer is defined to be a no-op, so a delete-expression is ALWAYS
   preceded by exactly this null check) to a block that itself deletes
   V.  Recognized as a consuming event IN ITS OWN RIGHT, not just via
   the delete call buried in the guarded block: without this, the
   OTHER edge out of this same COND (the "V was null" path, which
   never reaches the delete call at all) would be misread as "V is
   still owned and unconsumed" and wrongly flagged as a leak -- a null
   [[owner]] value represents nothing owned, not an owned value that
   escaped consumption, so BOTH outcomes of this check must count as
   settling V's fate, not just the one that happens to reach the
   actual operator-delete call.  */

static bool
ip_owner_delete_guard_cond_p (gimple *stmt, tree v)
{
  if (gimple_code (stmt) != GIMPLE_COND)
    return false;
  gcond *cond = as_a<gcond *> (stmt);
  tree_code code = gimple_cond_code (cond);
  if (code != NE_EXPR && code != EQ_EXPR)
    return false;
  tree lhs = gimple_cond_lhs (cond);
  tree rhs = gimple_cond_rhs (cond);
  tree ptr_operand;
  if (integer_zerop (rhs))
    ptr_operand = lhs;
  else if (integer_zerop (lhs))
    ptr_operand = rhs;
  else
    return false;
  if (ip_owner_resolve_underlying_decl (ptr_operand, stmt) != v)
    return false;

  basic_block bb = gimple_bb (stmt);
  edge e;
  edge_iterator ei;
  FOR_EACH_EDGE (e, ei, bb->succs)
    {
      bool non_null_edge = (code == NE_EXPR)
	? (e->flags & EDGE_TRUE_VALUE) != 0
	: (e->flags & EDGE_FALSE_VALUE) != 0;
      if (!non_null_edge)
	continue;
      for (gimple_stmt_iterator gsi = gsi_start_bb (e->dest);
	   !gsi_end_p (gsi); gsi_next (&gsi))
	if (gcall *call = dyn_cast<gcall *> (gsi_stmt (gsi)))
	  if (ip_owner_delete_call_p (call, v)
	      || ip_owner_deleting_dtor_dispatch_p (call, v))
	    return true;
    }
  return false;
}

/* True if STMT is a consuming event for the tracked owner value V, in
   the function whose own return-flavor is FN_RETURN_IS_OWNER
   (profiles_owning_ptr_p (fun->decl), passed in rather than
   recomputed per statement).  A std::owner_consumed (V) call only
   counts here when its own result is actually captured (gimple_call_
   lhs != NULL) -- a discarded 'std::owner_consumed (x);' statement
   asserts nothing was really done with the value, so it must NOT be
   trusted as a real hand-off (confirmed via -fdump-tree-gimple: a
   discarded call's return value is never materialized into an LHS
   at all, so this is a precise, not approximate, test).  */

static bool
ip_owner_consuming_stmt_p (gimple *stmt, tree v, bool fn_return_is_owner)
{
  if (ip_owner_delete_guard_cond_p (stmt, v))
    return true;
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      if (ip_owner_delete_call_p (call, v))
	return true;
      if (ip_owner_deleting_dtor_dispatch_p (call, v))
	return true;
      if (ip_owner_passed_to_sink_p (call, v))
	return true;
      if (ip_owner_consumed_call_p (call) && gimple_call_num_args (call) >= 1
	  && gimple_call_lhs (call) != NULL_TREE
	  && (ip_owner_resolve_underlying_decl (gimple_call_arg (call, 0), call)
	      == v))
	return true;
      return false;
    }
  if (gimple_code (stmt) == GIMPLE_RETURN)
    {
      if (!fn_return_is_owner)
	return false;
      tree retval = gimple_return_retval (as_a<greturn *> (stmt));
      return retval && ip_owner_resolve_underlying_decl (retval, stmt) == v;
    }
  return ip_owner_stored_into_field_p (stmt, v)
	 || ip_owner_reassigned_into_owner_var_p (stmt, v);
}

/* True if STMT reads V in a way this checker treats as dangerous once
   V has already been consumed -- either a genuine dereference of V
   (reads the POINTEE directly: '*v', 'v->m', 'v[i]', or a write
   THROUGH it, '*v = ...;', which needs V to be valid just as much),
   or handing V's own value to a call (any argument position, or a
   RETURN in a non-owner-marked function) -- both lose this checker's
   own visibility into what happens to the value next (the callee, or
   the caller after return, might dereference it; "never read a
   callee's definition" means we cannot know).  Deliberately NOT
   flagged: a plain, same-function value-copy of V into another
   ordinary variable ('tmp = v;', no dereference).  Copying a pointer
   BIT PATTERN around is not itself unsafe -- only dereferencing it,
   or losing visibility into it, is -- and treating a bare copy as
   "a read" was tried first and produces a real false positive: a
   delete-expression's own implicit null-guard temp-load ('D.1 = v;'
   feeding 'if (D.1 != 0) ...') is exactly this shape, confirmed via
   the mandatory suite catching it immediately.

   The dereference base and the call-argument/return operand are both
   resolved through ip_owner_resolve_underlying_decl's own multi-hop
   chase, not just a single SSA_NAME_VAR unwrap -- so a LATER
   dereference through an untracked plain copy ('tmp = v; ... *tmp;')
   IS caught here, resolving 'tmp' back to V, exactly like every
   consuming-event check (CE1-CE6) already does.  This used to be a
   documented, narrower residual gap (a plain copy was only tracked
   through when its destination also happened to be owner-marked);
   generalizing the shared resolver closes it for reads the same way
   it closes it for consuming events.

   Callers are expected to check ip_owner_consuming_stmt_p FIRST and
   skip this entirely when it's true (checked at whole-statement
   granularity, matching ip_owner_consuming_stmt_p's own granularity
   -- a single statement that both consumes V via one argument and
   reads it via a different, aliased argument is classified as
   consuming only; a documented, narrower residual scope limit, not
   fixed here).  GIMPLE_COND operands are not scanned, matching Rule
   #0/#1's own use-collection, which likewise never inspects a
   condition's own operands.  */

static bool
ip_owner_expr_may_alias_decl_p (tree t, tree v, gimple *point, int depth = 0)
{
  if (!t || depth > 12)
    return false;
  if (ip_owner_resolve_underlying_decl (t, point) == v)
    return true;
  if (tree deref_base = ip_owner_addr_of_deref_base (t))
    return ip_owner_expr_may_alias_decl_p (deref_base, v, point, depth + 1);

  STRIP_NOPS (t);
  if (TREE_CODE (t) == COMPONENT_REF || TREE_CODE (t) == ADDR_EXPR)
    {
      tree obj = (TREE_CODE (t) == ADDR_EXPR) ? TREE_OPERAND (t, 0) : t;
      tree target_field = (TREE_CODE (t) == COMPONENT_REF)
			  ? TREE_OPERAND (t, 1) : NULL_TREE;
      if (target_field && profiles_owning_ptr_p (target_field))
	return false;
      tree root = obj;
      while (TREE_CODE (root) == COMPONENT_REF
	     || TREE_CODE (root) == ARRAY_REF
	     || TREE_CODE (root) == BIT_FIELD_REF
	     || TREE_CODE (root) == VIEW_CONVERT_EXPR)
	root = TREE_OPERAND (root, 0);
      if (VAR_P (root) && !is_global_var (root)
	  && CLASS_TYPE_P (TREE_TYPE (root)))
	{
	  basic_block bb;
	  FOR_EACH_BB_FN (bb, cfun)
	    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
		 gsi_next (&gsi))
	      {
		gimple *s = gsi_stmt (gsi);
		if (s == point || gimple_clobber_p (s)
		    || !ip_stmt_may_reach_p (s, point))
		  continue;
		if (!is_gimple_assign (s) || !gimple_assign_single_p (s))
		  continue;
		tree slhs = gimple_assign_lhs (s);
		if (TREE_CODE (slhs) != COMPONENT_REF)
		  continue;
		if (ip_object_root (slhs) != root)
		  continue;
		tree f = TREE_OPERAND (slhs, 1);
		if (profiles_owning_ptr_p (f))
		  continue;
		if (target_field && f != target_field)
		  continue;
		if (ip_owner_expr_may_alias_decl_p (gimple_assign_rhs1 (s),
						    v, s, depth + 1))
		  return true;
	      }
	}
      return false;
    }

  if (TREE_CODE (t) == SSA_NAME && !SSA_NAME_IS_DEFAULT_DEF (t))
    {
      gimple *def = SSA_NAME_DEF_STMT (t);
      if (gimple_code (def) == GIMPLE_PHI)
	{
	  static hash_set<gimple *> *in_progress;
	  if (!in_progress)
	    in_progress = new hash_set<gimple *>;
	  gphi *phi = as_a<gphi *> (def);
	  if (in_progress->add (phi))
	    return false;
	  bool aliased = false;
	  for (unsigned i = 0; i < gimple_phi_num_args (phi) && !aliased; ++i)
	    aliased = ip_owner_expr_may_alias_decl_p (gimple_phi_arg_def (phi, i),
						      v, point, depth + 1);
	  in_progress->remove (phi);
	  return aliased;
	}
      if (is_gimple_assign (def))
	{
	  tree_code code = gimple_assign_rhs_code (def);
	  if (gimple_assign_single_p (def) || code == POINTER_PLUS_EXPR
	      || CONVERT_EXPR_CODE_P (code))
	    {
	      tree hop_lhs = ip_trackable_decl (gimple_assign_lhs (def));
	      if (hop_lhs && hop_lhs != v && profiles_owning_ptr_p (hop_lhs))
		return false;
	      return ip_owner_expr_may_alias_decl_p (gimple_assign_rhs1 (def),
						     v, def, depth + 1);
	    }
	}
    }
  return false;
}

static tree
ip_deref_mem_base (tree expr)
{
  if (!expr)
    return NULL_TREE;
  tree root = expr;
  while (TREE_CODE (root) == COMPONENT_REF
	 || TREE_CODE (root) == ARRAY_REF
	 || TREE_CODE (root) == BIT_FIELD_REF
	 || TREE_CODE (root) == VIEW_CONVERT_EXPR)
    root = TREE_OPERAND (root, 0);
  if (TREE_CODE (root) == MEM_REF || TREE_CODE (root) == INDIRECT_REF)
    return TREE_OPERAND (root, 0);
  return NULL_TREE;
}

static bool
ip_owner_stmt_reads_decl_p (gimple *stmt, tree v)
{
  if (gimple_clobber_p (stmt))
    return false;
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
	if (ip_owner_expr_may_alias_decl_p (gimple_call_arg (call, i), v, call))
	  return true;
      return false;
    }
  if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
    {
      tree rhs = gimple_assign_rhs1 (stmt);
      tree lhs = gimple_assign_lhs (stmt);
      if (TREE_CODE (rhs) == COMPONENT_REF
	  && DECL_VIRTUAL_P (TREE_OPERAND (rhs, 1)))
	return false;
      tree rhs_base = ip_deref_base_decl (rhs);
      if (rhs_base && ip_owner_expr_may_alias_decl_p (rhs_base, v, stmt))
	return true;
      if (tree mb = ip_deref_mem_base (rhs))
	if (ip_owner_expr_may_alias_decl_p (mb, v, stmt))
	  return true;
      tree lhs_base = ip_deref_base_decl (lhs);
      if (lhs_base && ip_owner_expr_may_alias_decl_p (lhs_base, v, stmt))
	return true;
      if (tree mb = ip_deref_mem_base (lhs))
	if (ip_owner_expr_may_alias_decl_p (mb, v, stmt))
	  return true;
      return false;
    }
  if (gimple_code (stmt) == GIMPLE_RETURN)
    {
      tree retval = gimple_return_retval (as_a<greturn *> (stmt));
      return retval && ip_owner_expr_may_alias_decl_p (retval, v, stmt);
    }
  return false;
}

/* If STMT establishes a fresh, independently-tracked binding for some
   trackable local VAR_DECL, return that VAR_DECL; else NULL_TREE.
   This is how a local variable "becomes owned" -- distinct from a
   PARM_DECL, which is owned unconditionally from function entry
   instead.  Two, independent reasons a plain assignment establishes
   one:

   - The RHS is itself a FRESH owner-flavored source (ip_arg_owner_
     flavored_p: a 'new'-expression, or a call to an owner-returning
     function) -- a genuinely new obligation with nowhere else to
     attach, so it starts tracking on whatever LOCAL variable first
     captures it, regardless of that variable's own [[owner]] marking
     (P3446R0/P4296R0's own point: 'int *q = new int (42);' must be
     tracked and flagged if forgotten, even though 'q' itself carries
     no attribute at all).

   - The DESTINATION is itself explicitly [[owner]]-declared, and the
     RHS traces to SOME already-tracked value ('[[owner]] int *y =
     x;') -- a genuine hand-off, paired exactly with ip_owner_
     reassigned_into_owner_var_p/CE5's own identical gate
     (profiles_owning_ptr_p on the destination): CE5 recognizes this
     same statement as consuming the SOURCE's binding immediately, and
     this is what starts tracking the DESTINATION's own, independent
     replacement binding, so a further use under y's own name (e.g. a
     later 'f (y);') is checked against y, not incorrectly re-resolved
     all the way back to x's already-spent binding by the multi-hop
     walk (ip_owner_resolve_origin) and double-counted as consuming x
     a second time -- confirmed as a real, reproducible regression
     when this half was missing: with only the "fresh source" half of
     this function, 'y = x; f (y);' saw 'f (y)' resolve straight
     through to x's own binding (since y had no binding of its own to
     stop at), reporting x as "consumed again" for what is really one
     single, correctly-paired hand-off.

     Deliberately NOT triggered by a plain copy into a destination
     that is NOT itself [[owner]]-declared ('int *q = p;', p already
     tracked) -- see ip_arg_owner_flavored_p_1's own comment for why:
     that shape is an ordinary, harmless "peek", not a hand-off, and
     must not start any tracking of its own.

   A direct-LHS call ('lhs = owner_returning_fn (...);' -- the same
   rare but real GCC-recognized-builtin-shaped direct-assignment case
   ip_check_owner_call_flavor_consistency's own direct-LHS block
   exists for) is handled by the second branch below, fresh-source
   only (a call's own direct-LHS shape has no destination-owner-
   declared counterpart to pair with here, since CE5 only ever
   recognizes a plain, single-operand copy).  */

static tree
ip_owner_gen_lhs_decl (gimple *stmt)
{
  if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
    {
      tree d = ip_trackable_decl (gimple_assign_lhs (stmt));
      if (!d || TREE_CODE (TREE_TYPE (d)) != POINTER_TYPE)
	return NULL_TREE;
      tree rhs = gimple_assign_rhs1 (stmt);
      if (ip_arg_owner_flavored_p (rhs))
	return d;
      /* The destination-owner-declared half (see this function's own
	 comment) additionally requires RHS to resolve to SOME decl at
	 all -- excludes 'p = nullptr;' and similar (a reassignment
	 discarding ownership, or clearing an already-consumed
	 parameter, is not a hand-off of anything and must not start a
	 second, spurious tracked instance of P as if it were a fresh
	 local; confirmed as a real regression otherwise, against
	 d4324-profiles-invalidation-owner-reassigned-after-consume-
	 ok.C's own 'delete p; p = nullptr;').  Genuineness itself is
	 NOT required here (an ungenuine-but-resolvable RHS, e.g. an
	 arbitrary untracked parameter, still starts tracking on D --
	 ip_check_owner_assign_flavor_consistency's own reverse-
	 direction check is what separately flags the assignment itself
	 as invalid; this function only decides whether a binding
	 exists to check at all).  */
      if (profiles_owning_ptr_p (d) && !ip_owner_arg_null_pointer_p (rhs)
	  && ip_owner_resolve_underlying_decl (rhs, stmt) != NULL_TREE)
	return d;
      return NULL_TREE;
    }
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      tree d = ip_trackable_decl (gimple_call_lhs (call));
      tree callee = gimple_call_fndecl (call);
      if (d && TREE_CODE (TREE_TYPE (d)) == POINTER_TYPE
	  && callee && profiles_owning_ptr_p (callee))
	return d;
    }
  return NULL_TREE;
}

/* Forward "may still be owned and unconsumed" dataflow -- the dual of
   init-profile-gimple.cc's own "must be initialized" ip_compute_
   reach_info/ip_read_dominated_by_init_p (see that function's own
   comment for the textbook diamond-merge motivation shared by both):
   there, a MUST-property (AND-across-predecessors, monotonic GEN
   only, since a write is never "undone"); here, a MAY-property
   (OR-across-predecessors, GEN *and* KILL, since a consuming event
   really does retire the obligation -- "must eventually consume" is
   the logical negation of "may still reach exit unconsumed").  Still
   a standard monotone dataflow framework despite the kill: each
   block's own transfer function, for fixed GEN/KILL statements, is
   provably monotonic in its own input (either passthrough, or
   constant-true, or constant-false depending on the block's own
   trailing gen/kill event) -- the same reasoning "reaching
   definitions"/"available expressions" rely on everywhere in GCC's
   own optimizers -- so plain iterate-to-fixed-point over a finite
   number of boolean block states still terminates at the correct
   (least) fixed point.  */

struct ip_owner_reach_info
{
  /* Indexed by basic_block->index.  TRUE if some path from the
     binding's own start (function entry, for a parameter; DECL's
     first owner-flavored assignment, for a local) to the START
     (block_in) or END (block_out) of that block still carries an
     owned, not-yet-consumed value.  */
  auto_vec<bool> block_in;
  auto_vec<bool> block_out;
};

/* BB's own transfer function: given IN (may some predecessor path
   still be carrying an unconsumed value into this block), scan BB's
   statements in order, applying DECL's own gen (ip_owner_gen_lhs_decl)
   and consume (ip_owner_consuming_stmt_p) events as they occur, and
   return the resulting state at BB's end.  IS_PARAMETER means DECL is
   owned unconditionally from function entry -- an implicit gen event
   before ENTRY_SUCC's own first statement, rather than at any specific
   statement of DECL's own.  */

static bool
ip_owner_block_transfer (basic_block bb, bool in, tree decl,
			  bool is_parameter, bool fn_return_is_owner,
			  basic_block entry_succ)
{
  bool state = in || (is_parameter && bb == entry_succ);
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (!is_parameter && ip_owner_gen_lhs_decl (stmt) == decl)
	state = true;
      else if (TREE_CODE (decl) == FIELD_DECL
	       && ip_owner_defines_decl_p (stmt, decl)
	       && is_gimple_assign (stmt) && gimple_assign_single_p (stmt)
	       && ip_owner_arg_null_pointer_p (gimple_assign_rhs1 (stmt)))
	state = false;
      if (state && ip_owner_consuming_stmt_p (stmt, decl, fn_return_is_owner))
	state = false;
    }
  return state;
}

/* If *OP is an SSA_NAME whose def is 'BIT_NOT_EXPR' on an operand with
   1-bit precision (the exact shape '!b' for a genuine bool b lowers
   to -- bitwise NOT on a single bit IS logical NOT, exactly, unlike
   for any wider integer type), unwrap it: rewrite *OP to the
   underlying operand and return the inverse of CODE (since testing
   '~b != 0' is exactly testing 'b == 0'); otherwise leave *OP
   unchanged and return CODE as-is.  Confirmed necessary via gdb: 'if
   (!cond)' does NOT retest cond_N(D) with an inverted comparison the
   way 'if (x < 0)' retests x -- it computes '_1 = ~cond_N(D); if (_1
   != 0)', a fresh SSA temporary, so a plain 'same SSA_NAME' operand
   match never fires for it without this one-hop unwrap.  Mirrors
   contracts-gimple.cc's own cg_bool_phi_source_edges, which needed an
   analogous single extra hop through a trivial def for a different
   reason (a compound &&/|| condition's own PHI argument) -- confirms
   this class of "one more hop through a trivial def" is a recurring,
   bounded need, not scope creep.  */

static tree_code
ip_owner_unwrap_bool_not (tree *op, tree_code code)
{
  if (TREE_CODE (*op) != SSA_NAME)
    return code;
  gimple *def = SSA_NAME_DEF_STMT (*op);
  if (!is_gimple_assign (def) || gimple_assign_rhs_code (def) != BIT_NOT_EXPR)
    return code;
  tree inner = gimple_assign_rhs1 (def);
  if (TYPE_PRECISION (TREE_TYPE (inner)) != 1)
    return code;
  *op = inner;
  return invert_tree_comparison (code, HONOR_NANS (TREE_TYPE (inner)));
}

/* If E's source block ends in a GIMPLE_COND that is the exact logical
   inverse (invert_tree_comparison, same live SSA operand -- after
   ip_owner_unwrap_bool_not's own one-hop unwrap on EITHER side -- and
   same other operand) of a strictly-dominating GIMPLE_COND, return a
   refined, more-precise boolean for this one edge's own contribution,
   in place of E->src's own (possibly lossy, OR-merged) BLOCK_OUT:
   the OR of BLOCK_OUT over exactly those of E->src's own real
   predecessors that are NOT provably reachable only via the
   dominator's own INCOMPATIBLE edge.

   A predecessor P is excluded only when it is either the incompatible
   edge itself, or P is dominated by BOTH the dominator (confirming P
   sits entirely downstream of it, with no other, dom-bypassing route
   in) AND the incompatible edge's own destination (confirming that,
   given P is downstream of the dominator at all, it specifically went
   the incompatible way) -- both conjuncts matter: the first alone
   would wrongly exclude a predecessor merely dominated by the
   incompatible target for some unrelated reason that has nothing to
   do with this dominator's own branch.  Every other predecessor
   (including any this can't rule out) is safely INCLUDED, matching
   this profile's own soundness bar -- extra diagnostics are
   acceptable, silently dropping a real hazard is not.

   Motivating shape: 'if (cond) delete p; if (!cond) delete p;' (or
   'if (x >= 0) ...; if (x < 0) ...;') -- two mutually-exclusive
   conditions split across separate if-statements, where the SECOND
   condition's own dataflow "in" would otherwise be a naive OR-merge
   across BOTH of the first condition's arms, discarding the fact that
   only one of them is actually compatible with having reached this
   edge at all. A delete-expression's own implicit null-guard
   (ip_owner_delete_guard_cond_p's own doc comment) means the
   "compatible arm" in this shape is itself a small diamond with its
   OWN branch, not a single block or a simple unbranched chain --
   confirmed via gdb that an earlier, chain-walk-based version of this
   function still missed one of the two relevant edges for exactly
   this reason, which is why this iterates SRC's own real predecessors
   with a dominance test instead of trying to walk a single path
   between DOM and SRC. Shared by both ip_compute_owner_reach_info and
   ip_compute_owner_maybe_consumed_info's own "in" loops, and by
   ip_check_owner_binding's own leak-point-1 exit check -- the same
   lossy merge affects all three (confirmed empirically). See the
   d4324-profiles-invalidation-owner-mutually-exclusive-conds and
   d4324-profiles-invalidation-owner-relational-inverse-ok.C tests for
   the recognized shape.

   Restricted to SSA_NAME operands specifically (after the bool-not
   unwrap): SSA's own single-assignment guarantee is what makes "no
   redefinition in between" free to assume without a separate liveness
   check; a VAR_DECL operand could be reassigned between DOM and E's
   source, so this never fires for one -- not a hole, a deliberate
   scope limit matching this whole mechanism's "same operand, provably
   unchanged" premise.  */

static bool
ip_owner_edge_refined_out (edge e, const auto_vec<bool> &block_out,
			   tree null_refined_decl = NULL_TREE)
{
  basic_block src = e->src;
  gimple *last = gsi_stmt (gsi_last_bb (src));
  if (!last || gimple_code (last) != GIMPLE_COND)
    return block_out[src->index];
  gcond *c2 = as_a<gcond *> (last);
  tree op2 = gimple_cond_lhs (c2), rhs2 = gimple_cond_rhs (c2);
  tree_code code2 = ip_owner_unwrap_bool_not (&op2, gimple_cond_code (c2));
  if (null_refined_decl && (code2 == NE_EXPR || code2 == EQ_EXPR))
    {
      tree ptr_op = NULL_TREE;
      if (integer_zerop (rhs2))
	ptr_op = op2;
      else if (integer_zerop (op2))
	ptr_op = rhs2;
      if (ptr_op
	  && ip_owner_resolve_underlying_decl (ptr_op, last) == null_refined_decl)
	{
	  bool is_null_edge = (code2 == EQ_EXPR)
	    ? (e->flags & EDGE_TRUE_VALUE) != 0
	    : (e->flags & EDGE_FALSE_VALUE) != 0;
	  if (is_null_edge)
	    return false;
	}
    }
  if (TREE_CODE (op2) != SSA_NAME)
    return block_out[src->index];
  bool polarity_true = (e->flags & EDGE_TRUE_VALUE) != 0;

  for (basic_block dom = get_immediate_dominator (CDI_DOMINATORS, src); dom;
       dom = get_immediate_dominator (CDI_DOMINATORS, dom))
    {
      gimple *dlast = gsi_stmt (gsi_last_bb (dom));
      if (!dlast || gimple_code (dlast) != GIMPLE_COND)
	continue;
      gcond *c1 = as_a<gcond *> (dlast);
      tree op1 = gimple_cond_lhs (c1), rhs1 = gimple_cond_rhs (c1);
      tree_code code1 = ip_owner_unwrap_bool_not (&op1, gimple_cond_code (c1));
      if (TREE_CODE (op1) != SSA_NAME || op1 != op2
	  || !operand_equal_p (rhs1, rhs2, 0))
	continue;
      if (invert_tree_comparison (code1, HONOR_NANS (TREE_TYPE (op1)))
	  != code2)
	continue;

      /* C2 == invert (C1): C2's TRUE edge is only reachable via C1's
	 own FALSE edge, and vice versa.  */
      bool want_true = !polarity_true;
      edge compat = EDGE_SUCC (dom, 0);
      if (((compat->flags & EDGE_TRUE_VALUE) != 0) != want_true)
	compat = EDGE_SUCC (dom, 1);
      edge incompat = (compat == EDGE_SUCC (dom, 0)) ? EDGE_SUCC (dom, 1)
						      : EDGE_SUCC (dom, 0);

      bool refined = false;
      edge pe;
      edge_iterator pei;
      FOR_EACH_EDGE (pe, pei, src->preds)
	{
	  if (pe == incompat)
	    continue;
	  if (dominated_by_p (CDI_DOMINATORS, pe->src, dom)
	      && dominated_by_p (CDI_DOMINATORS, pe->src, incompat->dest))
	    continue;
	  if (block_out[pe->src->index])
	    {
	      refined = true;
	      break;
	    }
	}
      return refined;
    }
  return block_out[src->index]; /* No matching dominator -- decline.  */
}

static void
ip_compute_owner_reach_info (function *fun, tree decl, bool is_parameter,
			      bool fn_return_is_owner,
			      basic_block entry_succ,
			      ip_owner_reach_info *info)
{
  unsigned n = last_basic_block_for_fn (fun);
  info->block_in.safe_grow_cleared (n);
  info->block_out.safe_grow_cleared (n);

  bool changed = true;
  while (changed)
    {
      changed = false;
      basic_block bb;
      FOR_EACH_BB_FN (bb, fun)
	{
	  bool in = false;
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    if (ip_owner_edge_refined_out (e, info->block_out, decl))
	      {
		in = true;
		break;
	      }
	  if (in != info->block_in[bb->index])
	    {
	      info->block_in[bb->index] = in;
	      changed = true;
	    }

	  bool out = ip_owner_block_transfer (bb, info->block_in[bb->index],
					       decl, is_parameter,
					       fn_return_is_owner, entry_succ);
	  if (out != info->block_out[bb->index])
	    {
	      info->block_out[bb->index] = out;
	      changed = true;
	    }
	}
    }
}

/* True if DECL's tracked binding is still owned-and-unconsumed
   strictly BEFORE POINT executes -- INFO's own block_in, refined by an
   explicit same-block forward scan up to (not including) POINT, the
   same "block dataflow only tracks boundaries" reasoning ip_read_
   dominated_by_init_p's own comment gives.  Used only for the
   reassignment-leak check below: a write to DECL is itself a KILL
   candidate (per ip_owner_block_transfer's own gen/consume scan), but
   here we want the state strictly BEFORE that specific write, i.e.
   whether it discards an as-yet-unconsumed value.  */

static bool
ip_owner_unconsumed_before_stmt_p (gimple *point, tree decl,
				    bool is_parameter, bool fn_return_is_owner,
				    basic_block entry_succ,
				    const ip_owner_reach_info &info)
{
  basic_block bb = gimple_bb (point);
  bool state = info.block_in[bb->index] || (is_parameter && bb == entry_succ);
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (stmt == point)
	break;
      if (!is_parameter && ip_owner_gen_lhs_decl (stmt) == decl)
	state = true;
      if (state && ip_owner_consuming_stmt_p (stmt, decl, fn_return_is_owner))
	state = false;
    }
  return state;
}

/* Mirror of ip_owner_reach_info/ip_owner_block_transfer above: MAY
   DECL's binding already have been consumed along SOME path reaching
   this point -- still OR-across-predecessors, but with GEN and KILL
   swapped relative to the analysis above (a consuming event is THIS
   analysis's own GEN; DECL's own gen/rebind event -- ip_owner_gen_lhs_
   decl -- is THIS analysis's own KILL, since a fresh binding has
   obviously not been consumed yet).

   This is NOT simply the logical complement of ip_owner_reach_info's
   own "may still be unconsumed" fact once branches merge: at a diamond
   where one arm consumes DECL and the other does not, BOTH "may still
   be unconsumed" (true via the non-consuming arm) and "may already be
   consumed" (true via the consuming arm) hold simultaneously at the
   merge point. ip_check_owner_binding's own leak points 1 and 2
   genuinely want the existing fact (is there a path where a still-
   valid value would leak, or be discarded by a reassignment); leak
   points 3 and 4 want THIS one instead (is there a path where the
   value has already been spent, making a further consumption or read
   unsafe on that execution) -- distinct questions, not two views of
   the same fact.  Confirmed via gcc/testsuite/g++.dg/profiles/d4324-
   profiles-invalidation-owner-diamond-*.C.  */

struct ip_owner_maybe_consumed_info
{
  auto_vec<bool> block_in;
  auto_vec<bool> block_out;
};

static bool
ip_owner_maybe_consumed_block_transfer (basic_block bb, bool in, tree decl,
					 bool is_parameter,
					 bool fn_return_is_owner,
					 basic_block entry_succ)
{
  bool state = in && !(is_parameter && bb == entry_succ);
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (!is_parameter && ip_owner_gen_lhs_decl (stmt) == decl)
	state = false;
      if (ip_owner_consuming_stmt_p (stmt, decl, fn_return_is_owner))
	state = true;
    }
  return state;
}

static void
ip_compute_owner_maybe_consumed_info (function *fun, tree decl,
				       bool is_parameter,
				       bool fn_return_is_owner,
				       basic_block entry_succ,
				       ip_owner_maybe_consumed_info *info)
{
  unsigned n = last_basic_block_for_fn (fun);
  info->block_in.safe_grow_cleared (n);
  info->block_out.safe_grow_cleared (n);

  bool changed = true;
  while (changed)
    {
      changed = false;
      basic_block bb;
      FOR_EACH_BB_FN (bb, fun)
	{
	  bool in = false;
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    if (ip_owner_edge_refined_out (e, info->block_out))
	      {
		in = true;
		break;
	      }
	  if (in != info->block_in[bb->index])
	    {
	      info->block_in[bb->index] = in;
	      changed = true;
	    }

	  bool out = ip_owner_maybe_consumed_block_transfer
	    (bb, info->block_in[bb->index], decl, is_parameter,
	     fn_return_is_owner, entry_succ);
	  if (out != info->block_out[bb->index])
	    {
	      info->block_out[bb->index] = out;
	      changed = true;
	    }
	}
    }
}

/* Same-block refinement of ip_owner_maybe_consumed_info's own block_in,
   the mirror counterpart of ip_owner_unconsumed_before_stmt_p above --
   see that function's own comment for why the block-boundary dataflow
   alone isn't enough at POINT's own statement granularity.  */

static bool
ip_owner_maybe_consumed_before_stmt_p (gimple *point, tree decl,
					bool is_parameter,
					bool fn_return_is_owner,
					basic_block entry_succ,
					const ip_owner_maybe_consumed_info &info)
{
  basic_block bb = gimple_bb (point);
  bool state = info.block_in[bb->index] && !(is_parameter && bb == entry_succ);
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (stmt == point)
	break;
      if (!is_parameter && ip_owner_gen_lhs_decl (stmt) == decl)
	state = false;
      if (ip_owner_consuming_stmt_p (stmt, decl, fn_return_is_owner))
	state = true;
    }
  return state;
}

/* A second, simpler, PURELY-MONOTONIC dataflow (GEN-only, never
   killed, OR-across-predecessors): "has DECL's binding EVER become
   owned reaching this point" -- function entry for a parameter, any
   gen event for a local.  Needed to disambiguate ip_owner_unconsumed_
   before_stmt_p's own FALSE result, which otherwise conflates two
   different reasons: "already consumed" (a genuine double-
   consumption) vs. simply "not yet owned here at all", which for a
   LOCAL binding can be true at an EARLIER-in-program-order statement
   that happens to look, syntactically, exactly like a consuming event
   for the SAME decl name -- confirmed empirically: checking 'delete
   p; p = g (); delete p;' as the is_parameter=false run tracking the
   binding that starts at 'p = g ()' would otherwise misread the
   FIRST, entirely unrelated delete (of the original PARAMETER's own
   value, nothing to do with this run's own binding, which does not
   exist yet at that point) as "already consumed" and falsely flag it.
   Only ip_owner_ever_owned_before_stmt_p's own combination with
   ip_owner_unconsumed_before_stmt_p -- ever-owned-but-not-currently-
   unconsumed -- unambiguously means "already consumed".  */

struct ip_owner_ever_owned_info
{
  auto_vec<bool> block_in;
  auto_vec<bool> block_out;
};

static void
ip_compute_owner_ever_owned_info (function *fun, tree decl, bool is_parameter,
				   basic_block entry_succ,
				   ip_owner_ever_owned_info *info)
{
  unsigned n = last_basic_block_for_fn (fun);
  info->block_in.safe_grow_cleared (n);
  info->block_out.safe_grow_cleared (n);

  bool changed = true;
  while (changed)
    {
      changed = false;
      basic_block bb;
      FOR_EACH_BB_FN (bb, fun)
	{
	  bool in = false;
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    if (info->block_out[e->src->index])
	      {
		in = true;
		break;
	      }
	  if (in != info->block_in[bb->index])
	    {
	      info->block_in[bb->index] = in;
	      changed = true;
	    }

	  bool out = info->block_in[bb->index] || (is_parameter && bb == entry_succ);
	  if (!out && !is_parameter)
	    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
		 gsi_next (&gsi))
	      if (ip_owner_gen_lhs_decl (gsi_stmt (gsi)) == decl)
		{
		  out = true;
		  break;
		}
	  if (out != info->block_out[bb->index])
	    {
	      info->block_out[bb->index] = out;
	      changed = true;
	    }
	}
    }
}

static bool
ip_owner_ever_owned_before_stmt_p (gimple *point, tree decl, bool is_parameter,
				    basic_block entry_succ,
				    const ip_owner_ever_owned_info &info)
{
  basic_block bb = gimple_bb (point);
  if (info.block_in[bb->index] || (is_parameter && bb == entry_succ))
    return true;
  if (is_parameter)
    return false;
  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
       gsi_next (&gsi))
    {
      gimple *stmt = gsi_stmt (gsi);
      if (stmt == point)
	break;
      if (ip_owner_gen_lhs_decl (stmt) == decl)
	return true;
    }
  return false;
}

/* Run the definite-consumption check for one tracked binding: DECL is
   either an [[owner]]/[[owning_ptr]] PARM_DECL of FUN (IS_PARAMETER
   true, owned from function entry), or a local VAR_DECL some statement
   in FUN assigns a fresh owner-flavored value into (IS_PARAMETER
   false; DECL's own gen statement(s) are re-discovered here via ip_
   owner_gen_lhs_decl, the same on-demand per-variable scan pattern
   init-profile-gimple.cc's own per-[[uninit]]-local checkers already
   use, rather than threading a precomputed list through).  */

static void
ip_check_owner_binding (function *fun, tree decl, bool is_parameter)
{
  bool fn_return_is_owner = profiles_owning_ptr_p (fun->decl);
  /* DECL is not always itself declared '[[owner]]': a local that
     merely captures a fresh source (S8.1 rule 1) is tracked and
     checked here exactly like a genuinely owner-declared one, but
     saying so in a diagnostic ("'[[owner]]' pointer 'p'") would be
     false when the source reads 'int *p = new int(7);' with no
     attribute anywhere on p -- confirmed as a real, user-visible
     wording bug, not hypothetical.  IS_PARAMETER is always TRUE here
     (ip_check_owner_consumption's own caller only ever invokes this
     function on a PARM_DECL that already passed profiles_owning_ptr_p),
     so this only actually varies for a local (is_parameter false).  */
  bool decl_marked = profiles_owning_ptr_p (decl);
  basic_block entry_succ = single_succ (ENTRY_BLOCK_PTR_FOR_FN (fun));

  ip_owner_reach_info info;
  ip_compute_owner_reach_info (fun, decl, is_parameter, fn_return_is_owner,
				entry_succ, &info);
  ip_owner_ever_owned_info ever_owned_info;
  ip_compute_owner_ever_owned_info (fun, decl, is_parameter, entry_succ,
				     &ever_owned_info);
  ip_owner_maybe_consumed_info maybe_consumed_info;
  ip_compute_owner_maybe_consumed_info (fun, decl, is_parameter,
					 fn_return_is_owner, entry_succ,
					 &maybe_consumed_info);

  /* Leak point 1: some path reaches the function's own exit still
     owned-and-unconsumed.  Mirrors init-profile-gimple.cc's own
     "walk EXIT_BLOCK_PTR_FOR_FN's own preds, skip EH edges" idiom
     (ip_check_constructor_member) exactly.  One diagnostic per
     binding, anchored at DECL's own declaration -- not one per
     leaking exit edge, matching how this project's other whole-
     variable diagnostics (e.g. "cannot verify [[uninit]]") already
     anchor at the declaration rather than at every individual use.  */
  bool leaks_at_exit = false;
  if (!(VAR_P (decl) && is_global_var (decl) && profiles_owning_ptr_p (decl)))
    {
      edge e;
      edge_iterator ei;
      FOR_EACH_EDGE (e, ei, EXIT_BLOCK_PTR_FOR_FN (fun)->preds)
	{
	  if (e->flags & EDGE_EH)
	    continue;
	  if (ip_owner_edge_refined_out (e, info.block_out, decl))
	    {
	      leaks_at_exit = true;
	      break;
	    }
	}
    }
  location_t leak_loc = (TREE_CODE (decl) == FIELD_DECL)
			? DECL_SOURCE_LOCATION (fun->decl)
			: DECL_SOURCE_LOCATION (decl);
  if (leaks_at_exit
      && !profiles_diagnostic_exempt_p (leak_loc, fun->decl,
					"std::invalidation"))
    {
      if (TREE_CODE (decl) == FIELD_DECL)
	profiles_diagnostic_at (leak_loc, "std::invalidation",
		  "%<[[owner]]%> member %qD is never deleted or passed on "
		  "before destructor %qD returns, under the "
		  "%<std::invalidation%> profile", decl, fun->decl);
      else if (decl_marked)
	profiles_diagnostic_at (leak_loc, "std::invalidation",
		  "%<[[owner]]%> pointer %qD is never deleted or passed on "
		  "before the function returns, under the "
		  "%<std::invalidation%> profile", decl);
      else
	profiles_diagnostic_at (leak_loc, "std::invalidation",
		  "the freshly-allocated value assigned to %qD is never "
		  "deleted or passed on before the function returns, under "
		  "the %<std::invalidation%> profile", decl);
    }

  /* Leak point 2: DECL is reassigned (ip_owner_defines_decl_p) while its
     current value is still owned-and-unconsumed -- necessary for
     soundness, not optional: without this, 'p = g (); delete p;'
     would look "consumed" by only checking the FINAL value of p,
     silently leaking whatever p originally held.  Excludes DECL's own
     gen statement(s) (the statement that itself first establishes the
     binding is not a "reassignment" of anything).  */
  basic_block bb;
  bool decl_reassigned = false;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (!ip_owner_defines_decl_p (stmt, decl))
	  continue;
	if (!is_parameter && ip_owner_gen_lhs_decl (stmt) == decl)
	  continue;
	decl_reassigned = true;
	if (ip_owner_unconsumed_before_stmt_p (stmt, decl, is_parameter,
						fn_return_is_owner, entry_succ,
						info)
	    && !profiles_diagnostic_exempt_p (gimple_location (stmt),
					       fun->decl, "std::invalidation"))
	  {
	    if (decl_marked)
	      profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
			"%qD is reassigned here, discarding a not-yet-consumed "
			"%<[[owner]]%> pointer, under the %<std::invalidation%> "
			"profile", decl);
	    else
	      profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
			"%qD is reassigned here, discarding a not-yet-consumed "
			"freshly-allocated value, under the "
			"%<std::invalidation%> profile", decl);
	  }
      }

  /* Leak point 3: DECL reaches a SECOND consuming event -- e.g. 'int
     f (int *p [[owner]]); int g (int *p [[owner]]); h (f (x), g
     (x));' -- with no intervening reassignment (that shape is leak
     point 2's own territory: a fresh gen event resets state to true,
     so a later consume of the NEW value is correctly not flagged
     here).  Uses ip_owner_maybe_consumed_before_stmt_p's own dataflow
     query (the mirror of ip_owner_reach_info -- see its own comment):
     if it's TRUE right before a NEW consuming event, that event's own
     value was already given away on SOME path reaching it -- possibly,
     not necessarily every path -- which is enough: per this profile's
     own soundness requirement (silence must mean *provably* safe on
     every path, not merely *not provably* unsafe), a double-consume
     that is real on even one execution must be flagged, the same
     EXISTENTIAL standard Rule #0/#1's own diamond-shaped mutation
     tracking already applies (see d4324-profiles-invalidation-diamond-
     single-arm-mutation-bad.C).  So 'if (c) f (x); g (x);' IS now
     flagged: on the c-true path, g (x) genuinely is a double-consume,
     even though on the c-false path it is the legitimate first one --
     matches d4324-profiles-invalidation-owner-diamond-consumed-again-
     bad.C.  This used to instead require consumption on EVERY path
     (a universal test, the same class of unsoundness Rule #0/#1 had
     and was fixed for); the old comment here about the c-false case
     staying silent described the PRE-fix behavior, now corrected.

     Known, accepted residual imprecision: two mutually-exclusive
     conditions split across SEPARATE if-statements ('if (cond) delete
     p; if (!cond) delete p;') get flagged too, since plain CFG-
     reachability dataflow can't correlate 'cond' and '!cond' as
     complements the way Rule #0/#1's own dedicated PHI-of-constants
     recognizer does for a single compound &&/|| condition -- see
     d4324-profiles-invalidation-owner-mutually-exclusive-conds-known-
     limitation-bad.C.  A false positive on a rarer, more contrived
     shape, not fixed here; this profile's own soundness bar tolerates
     erring toward extra diagnostics far more than it tolerates
     silence on a genuinely unsafe program.

     A raw delete/deleting-destructor-dispatch CALL is deliberately
     skipped here: it is
     always paired with, and dominated by, its own null-guard COND
     (ip_owner_delete_guard_cond_p), which independently already
     matches ip_owner_consuming_stmt_p for the exact same logical
     delete-expression -- checking both would flag the same delete
     twice, once at the guard and once, redundantly and always
     falsely (state is already false there BECAUSE the guard just
     consumed it), at the call itself.

     Skipped entirely when IS_PARAMETER and DECL_REASSIGNED: a
     PARM_DECL's own state, unlike a local's, is never re-armed by a
     reassignment (ip_owner_block_transfer's, and identically ip_owner_
     maybe_consumed_block_transfer's own, GEN/KILL branches are
     deliberately is_parameter-exclusive -- a reassigned parameter's
     new value is, by design, tracked as its own separate
     is_parameter=false binding instead, see ip_check_owner_
     consumption's own comment), so once the ORIGINAL parameter value
     is consumed, this run's own "maybe consumed" state never goes
     back to false for the rest of the function -- making EVERY later
     consuming-shaped statement touching the same DECL name look, to
     this is_parameter=true run alone, like a repeat consumption of the
     (long since fully accounted for) original value, even though it
     is legitimately consuming whatever DECL holds *now*.  Confirmed
     empirically, by hand-tracing before implementing and then again
     against the built compiler: 'delete p; p = g (); delete p;' for a
     LOCAL p -- fully legitimate, the second delete consumes g()'s own
     result -- stays clean: the reassignment IS a gen event for a
     local, correctly resetting "maybe consumed" back to false before
     the second delete.  For a PARAMETER, this same shape is instead
     handled by this whole-guard skip, not by the reassignment being a
     gen event within one run.  Leak point 2 above already
     independently proves the original value itself was safely
     consumed before any reassignment; the separate is_parameter=false
     run this same reassignment seeds (its own GEN event correctly
     re-arms ITS OWN state, so IT does not have this problem)
     independently re-checks the new value from there on.  */
  /* Leak point 4: DECL is READ -- not consumed again, merely used as
     an ordinary operand (a call argument at a non-owner-sink
     position, an assignment's RHS, a dereference, a return operand
     of a non-owner-marked return) -- at a point where it may already
     have been consumed on SOME path reaching it (existential, per
     this profile's own soundness requirement -- see leak point 3's
     own comment above for the full reasoning and why "may on some
     path" is the right question here, not "must on every path").
     Whatever DECL was handed to may have destroyed the object it
     denoted; the value is not merely "no longer owned by DECL", it is
     not safe to read at all (confirmed directly: 'delete p; int x =
     *p;' compiled with no diagnostic whatsoever before this leak
     point existed; 'if (c) delete p; int x = *p;' compiled with no
     diagnostic even after this leak point existed, until the
     universal-vs-existential fix -- matches d4324-profiles-
     invalidation-owner-diamond-read-after-delete-bad.C).  Shares the
     exact same "already spent" test leak point 3 uses --
     ever_owned_before_stmt_p true, maybe_consumed_before_stmt_p true
     -- just applied to a read instead of a second consuming event; no
     new dataflow beyond what leak point 3 already computes, purely a
     new consumer of the analyses already computed above.  A statement
     is checked as EITHER a leak-point-3
     candidate OR a leak-point-4 candidate, never both (the early
     `continue` after the consuming-event branch below is what
     guarantees this) -- the statement that itself performs a second
     consumption is not also, redundantly, "a read of an already-spent
     value" in this checker's own model.

     Checked at whole-STATEMENT granularity (ip_owner_stmt_reads_decl_p
     's own comment): a single statement that both consumes DECL via
     one argument and reads it via a different, aliased argument is
     classified as consuming only, a documented residual scope limit,
     not fixed here.  */
  if (is_parameter && decl_reassigned)
    return;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (gcall *call = dyn_cast<gcall *> (stmt))
	  if (ip_owner_delete_call_p (call, decl)
	      || ip_owner_deleting_dtor_dispatch_p (call, decl)
	      || ip_owner_direct_dtor_call_p (call, decl))
	    continue;
	/* ever_owned_before_stmt_p is the disambiguating half: without
	   it, a LOCAL binding's own check would also match an earlier,
	   entirely unrelated, syntactically-identical-looking consuming
	   or reading statement that happens to precede this binding's
	   own gen event in program order (state is "false" there too,
	   but for the mundane reason that this run's own binding does
	   not exist yet, not because anything was already consumed) --
	   see ip_owner_ever_owned_before_stmt_p's own comment.  */
	bool already_spent
	  = ip_owner_ever_owned_before_stmt_p (stmt, decl, is_parameter,
						entry_succ, ever_owned_info)
	    && ip_owner_maybe_consumed_before_stmt_p (stmt, decl, is_parameter,
						       fn_return_is_owner,
						       entry_succ,
						       maybe_consumed_info);
	if (ip_owner_consuming_stmt_p (stmt, decl, fn_return_is_owner))
	  {
	    if (already_spent
		&& !profiles_diagnostic_exempt_p (gimple_location (stmt),
						   fun->decl, "std::invalidation"))
	      profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
			"%qD is consumed again here, after possibly already "
			"being consumed on some path reaching this point, "
			"under the %<std::invalidation%> profile", decl);
	    continue;
	  }
	if (already_spent && ip_owner_stmt_reads_decl_p (stmt, decl)
	    && !profiles_diagnostic_exempt_p (gimple_location (stmt),
					       fun->decl, "std::invalidation"))
	  profiles_diagnostic_at (gimple_location (stmt), "std::invalidation",
		    "%qD is read here, after possibly already being "
		    "consumed on some path reaching this point, under the "
		    "%<std::invalidation%> profile", decl);
      }
}

/* Top-level driver: find every binding worth definite-consumption
   checking in FUN (its own [[owner]]/[[owning_ptr]] parameters, and
   every local VAR_DECL that receives an owner-flavored value
   somewhere), and check each independently.  A PARM_DECL that is
   ALSO later reassigned an owner-flavored value (e.g. 'void f
   ([[owner]] T *p) { p = g (); ... }') is deliberately checked as
   BOTH a parameter binding (was the ORIGINAL value consumed before
   being overwritten -- ip_check_owner_binding's own reassignment
   check) AND, independently, as a local-style binding starting at
   that same reassignment (was the NEW value ALSO eventually
   consumed) -- two genuinely independent obligations on the same
   variable name, not a redundant double-check.  */

static void
ip_check_owner_consumption (function *fun)
{
  if (DECL_DESTRUCTOR_P (fun->decl)
      && !DECL_DELETING_DESTRUCTOR_P (fun->decl)
      && (!DECL_CLONED_FUNCTION_P (fun->decl)
	  || DECL_BASE_DESTRUCTOR_P (fun->decl)))
    {
      tree cls = DECL_CONTEXT (fun->decl);
      if (cls && CLASS_TYPE_P (cls))
	for (tree f = TYPE_FIELDS (cls); f; f = DECL_CHAIN (f))
	  if (TREE_CODE (f) == FIELD_DECL
	      && TREE_CODE (TREE_TYPE (f)) == POINTER_TYPE
	      && profiles_owning_ptr_p (f))
	    ip_check_owner_binding (fun, f, /*is_parameter=*/true);
    }

  for (tree parm = DECL_ARGUMENTS (fun->decl); parm; parm = DECL_CHAIN (parm))
    if (TREE_CODE (TREE_TYPE (parm)) == POINTER_TYPE
	&& profiles_owning_ptr_p (parm))
      ip_check_owner_binding (fun, parm, /*is_parameter=*/true);

  auto_vec<tree> local_decls;
  auto_vec<tree> global_owner_decls;
  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	tree d = ip_owner_gen_lhs_decl (stmt);
	if (d && !local_decls.contains (d))
	  local_decls.safe_push (d);
	if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
	  {
	    tree r = ip_trackable_decl (gimple_assign_rhs1 (stmt));
	    if (r && VAR_P (r) && is_global_var (r)
		&& TREE_CODE (TREE_TYPE (r)) == POINTER_TYPE
		&& profiles_owning_ptr_p (r)
		&& !global_owner_decls.contains (r))
	      global_owner_decls.safe_push (r);
	  }
      }
  for (unsigned i = 0; i < local_decls.length (); ++i)
    ip_check_owner_binding (fun, local_decls[i], /*is_parameter=*/false);
  for (unsigned i = 0; i < global_owner_decls.length (); ++i)
    if (!local_decls.contains (global_owner_decls[i]))
      ip_check_owner_binding (fun, global_owner_decls[i], /*is_parameter=*/true);
}

static unsigned int
ip_check_function (function *fun)
{
  ip_member_accesses.truncate (0);
  auto_vec<gimple *> mutating_calls;
  auto_vec<tree> mutated_decls;
  auto_vec<tree> mutated_types;
  auto_vec<ip_use> uses;
  auto_vec<gimple *> returns_to_check;
  auto_vec<gimple *> ref_member_inits_to_check;
  auto_vec<tree> ref_member_init_fields;
  auto_vec<gimple *> member_init_calls_to_check;
  auto_vec<tree> member_init_call_fields;

  bool check_returns
    = ip_escape_checkable_type_p (TREE_TYPE (TREE_TYPE (fun->decl)));

  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	/* P3446R0/P4296R0 Phase 7a: owner-flavor consistency (bidirectional
	   mismatch checks) -- unconditional over every statement, same
	   pattern init-profile-gimple.cc's own ip_check_function uses for
	   its three [[ref_to_uninit]] counterparts.  Independent of the
	   Rule #0/#1 work below: shares no state, and must not be skipped
	   by that work's own early-exit further down.  */
	ip_check_owner_call_flavor_consistency (stmt, fun->decl);
	ip_check_owner_assign_flavor_consistency (stmt, fun->decl);
	ip_check_owner_return_flavor_consistency (stmt, fun->decl);
	ip_check_owner_return_omission (stmt, fun->decl);
	ip_check_owner_call_arg_aliasing (stmt, fun->decl);

	/* A pointer/reference member's own direct initialization (see
	   ip_member_init_target's own comment) -- unconditional over every
	   statement, same reasoning as the owner-flavor checks just above:
	   a constructor with no other Rule #0/#1-relevant mutating call/
	   use/return at all (e.g. the minimal 'X(const int& r) :
	   ohnoes(r) {}' from https://godbolt.org/z/PPGWa13fM) must not be
	   skipped by that work's own early-exit further down.  */
	if (tree field = ip_member_init_target (stmt, fun->decl))
	  {
	    ref_member_inits_to_check.safe_push (stmt);
	    ref_member_init_fields.safe_push (field);
	  }

	/* A class-typed member's own constructor-call initialization,
	   checked for an explicit '&decl'-shaped argument (see
	   ip_member_init_call_target's own comment) -- unconditional for
	   the same reason as the plain-assignment case just above.  */
	if (tree field = ip_member_init_call_target (stmt, fun->decl))
	  {
	    member_init_calls_to_check.safe_push (stmt);
	    member_init_call_fields.safe_push (field);
	  }

	if (gcall *call = dyn_cast<gcall *> (stmt))
	  {
	    auto_vec<ip_mutation> muts;
	    ip_collect_mutations (call, &muts);
	    for (unsigned m = 0; m < muts.length (); ++m)
	      {
		mutating_calls.safe_push (call);
		mutated_decls.safe_push (muts[m].decl);
		mutated_types.safe_push (muts[m].type);
	      }
	    /* A std::now_valid call's own argument is never an ordinary
	       read needing validation against past mutations -- the
	       whole point of calling it is to supersede whatever the
	       argument's prior binding state was, not to read through
	       it one more time under the old rules (ip_defines_var_p/
	       ip_binding_established_by above handle the WRITE side of
	       this same call; this is what keeps the READ side from
	       flagging the very call meant to fix things).  */
	    if (!ip_now_valid_call_p (call))
	      {
		tree callee = gimple_call_fndecl (call);
		bool skip_this_addr
		  = callee
		    && (DECL_DESTRUCTOR_P (callee)
			|| DECL_CONSTRUCTOR_P (callee)
			|| (DECL_IOBJ_MEMBER_FUNCTION_P (callee)
			    && DECL_NAME (callee) == assign_op_identifier));
		for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
		  {
		    tree arg = gimple_call_arg (call, i);
		    /* P4417R0 [profiles.inval.use] p1.4: destruction of p
		       (~T(&var)), construction of p (T::T(&var, ...)), and
		       assignment to p (operator=(&var, rhs)) are not uses of
		       p's prior value.  */
		    if (i == 0 && skip_this_addr
			&& TREE_CODE (arg) == ADDR_EXPR)
		      continue;
		    if (tree decl = ip_use_decl (arg))
		      uses.safe_push ({ stmt, decl });
		  }
	      }
	  }
	else if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
	  {
	    if (tree decl = ip_use_decl (gimple_assign_rhs1 (stmt)))
	      uses.safe_push ({ stmt, decl });
	    if (tree decl = ip_deref_base_decl (gimple_assign_lhs (stmt)))
	      uses.safe_push ({ stmt, decl });
	  }
		else if (gimple_code (stmt) == GIMPLE_RETURN)
		  {
		    if (tree retval = gimple_return_retval (as_a<greturn *> (stmt)))
		      if (tree decl = ip_use_decl (retval))
			uses.safe_push ({ stmt, decl });
		    if (check_returns)
		      returns_to_check.safe_push (stmt);
		  }
      }

  /* GCC's dominator tree is needed by two, otherwise-unrelated
     consumers below: ip_check_return_escape's own machinery (as
     before), and now also ip_check_owner_consumption's own leak
     points 1-4, via ip_owner_edge_refined_out's dominator-chain walk
     (the mutation-ordering check above still doesn't need it, built
     entirely on ip_compute_var_reach_info/ip_compute_mutated_since_
     info's own explicit fixed-point dataflow instead).  Computed once
     upfront, unconditionally, since owner-consumption checking itself
     runs unconditionally for every function -- ip_owner_edge_refined_
     out's own cheap early-outs (no GIMPLE_COND, no SSA_NAME operand)
     mean the dominator-chain walk itself is skipped entirely for the
     common case, but CDI_DOMINATORS still needs to be validly
     available before get_immediate_dominator can be called at all.  */
  bool dominance_computed = false;
  if (!dom_info_available_p (CDI_DOMINATORS))
    {
      calculate_dominance_info (CDI_DOMINATORS);
      dominance_computed = true;
    }

  /* P3446R0/P4296R0 Phase 7a: definite-consumption checking (the
     actual leak checker) must run regardless of whether this
     function has any Rule #0/#1-relevant mutating call/use/return at
     all -- 'void f ([[owner]] int *p) {}' has none of those, but is
     unambiguously a leak.  Deliberately NOT gated by the early-exit
     just below, which is specific to the (unrelated) dangling-pointer
     machinery.  */
  ip_check_owner_consumption (fun);

  /* Pointer/reference member initialization checking (see
     ip_check_member_init's own comment) must likewise run regardless
     of whether this function has any Rule #0/#1-relevant mutating
     call/use/return at all -- a constructor doing nothing but binding
     a reference member ('X(const int& r) : ohnoes(r) {}') has none of
     those either.  */
  for (unsigned i = 0; i < ref_member_inits_to_check.length (); ++i)
    ip_check_member_init (ref_member_inits_to_check[i],
				     ref_member_init_fields[i], fun->decl);

  /* Class-typed member constructor-call initialization checking (see
     ip_check_member_init_call's own comment) -- same reasoning, must
     run regardless of whether this function has any other Rule #0/#1-
     relevant mutating call/use/return.  */
  for (unsigned i = 0; i < member_init_calls_to_check.length (); ++i)
    ip_check_member_init_call (member_init_calls_to_check[i],
				member_init_call_fields[i], fun->decl);

  ip_check_non_return_escapes (fun, ref_member_inits_to_check,
			       member_init_calls_to_check);

  ip_check_destroy_calls (fun);
  ip_check_not_invalidating_body (fun);

  if ((mutating_calls.is_empty () || uses.is_empty ())
      && returns_to_check.is_empty ())
    {
      if (dominance_computed)
	free_dominance_info (CDI_DOMINATORS);
      return 0;
    }

  if (!mutating_calls.is_empty () && !uses.is_empty ())
    {
      auto_vec<tree> seen_vars;
      for (unsigned i = 0; i < uses.length (); ++i)
	{
	  tree var = uses[i].var;
	  bool already = false;
	  for (unsigned j = 0; j < seen_vars.length (); ++j)
	    if (seen_vars[j] == var)
	      {
		already = true;
		break;
	      }
	  if (already)
	    continue;
	  seen_vars.safe_push (var);
	  ip_check_var_uses (fun, var, uses, mutating_calls, mutated_decls,
			      mutated_types, fun->decl);
	}
    }

  for (unsigned i = 0; i < returns_to_check.length (); ++i)
    ip_check_return_escape (returns_to_check[i], fun->decl);

  if (dominance_computed)
    free_dominance_info (CDI_DOMINATORS);

  return 0;
}

namespace {

const pass_data pass_data_invalidation_profile_gimple =
{
  GIMPLE_PASS,
  "invalidation_profile",
  OPTGROUP_NONE,
  TV_NONE,
  PROP_ssa,
  0,
  0,
  0,
  0,
};

class pass_invalidation_profile_gimple : public gimple_opt_pass
{
public:
  pass_invalidation_profile_gimple (gcc::context *ctxt)
    : gimple_opt_pass (pass_data_invalidation_profile_gimple, ctxt)
  {}

  bool gate (function *) final override
  {
    return profiles_active_p ("std::invalidation");
  }

  unsigned int execute (function *fun) final override
  {
    return ip_check_function (fun);
  }
};

} // anon namespace

gimple_opt_pass *
make_pass_invalidation_profile_gimple (gcc::context *ctxt)
{
  return new pass_invalidation_profile_gimple (ctxt);
}
