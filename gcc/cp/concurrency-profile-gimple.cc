/* Concurrency profile (std::concurrency) -- Sharing, Locking, Reclamation,
   and Coroutines checker (Papers B, C, D, F).
   Copyright (C) 2026 Free Software Foundation, Inc.

This file is part of GCC.

GCC is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3, or (at your option)
any later version.

GCC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with GCC; see the file COPYING3.  If not see
<http://www.gnu.org/licenses/>.  */

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "backend.h"
#include "tree.h"
#include "gimple.h"
#include "tree-pass.h"
#include "ssa.h"
#include "gimple-iterator.h"
#include "gimple-walk.h"
#include "cfganal.h"
#include "attribs.h"
#include "cp/cp-tree.h"
#include "cp/profiles.h"

/* -------------------------------------------------------------------------
   Standard library & sharing-kind classification helpers
   ------------------------------------------------------------------------- */

static bool
cp_in_std_namespace_p (tree decl)
{
  if (!decl)
    return false;
  tree ctx = TYPE_P (decl) ? TYPE_CONTEXT (decl) : DECL_CONTEXT (decl);
  while (ctx && (TYPE_P (ctx) || TREE_CODE (ctx) == NAMESPACE_DECL))
    {
      if (ctx == std_node)
	return true;
      ctx = TYPE_P (ctx) ? TYPE_CONTEXT (ctx) : DECL_CONTEXT (ctx);
    }
  return false;
}

static bool
cp_decl_is_std_named_p (tree decl, const char *target)
{
  if (!decl || !DECL_NAME (decl))
    return false;
  if (!cp_in_std_namespace_p (decl))
    return false;
  return strcmp (IDENTIFIER_POINTER (DECL_NAME (decl)), target) == 0;
}

static bool
cp_type_is_std_class_p (tree type, const char *target)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type))
    return false;
  tree tdecl = TYPE_NAME (type);
  if (!tdecl || TREE_CODE (tdecl) != TYPE_DECL)
    return false;
  return cp_decl_is_std_named_p (tdecl, target);
}

static bool
cp_type_in_std_p (tree type)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type))
    return false;
  tree tdecl = TYPE_NAME (type);
  return tdecl && TREE_CODE (tdecl) == TYPE_DECL && cp_in_std_namespace_p (tdecl);
}

static bool
cp_type_atomic_p (tree type)
{
  return cp_type_is_std_class_p (type, "atomic")
	 || cp_type_is_std_class_p (type, "__atomic_base")
	 || cp_type_is_std_class_p (type, "atomic_ref");
}

static bool
cp_type_recursive_mutex_p (tree type)
{
  return cp_type_is_std_class_p (type, "recursive_mutex")
	 || cp_type_is_std_class_p (type, "recursive_timed_mutex");
}

static bool
cp_type_std_mutex_p (tree type)
{
  return cp_type_is_std_class_p (type, "mutex")
	 || cp_type_is_std_class_p (type, "timed_mutex")
	 || cp_type_is_std_class_p (type, "shared_mutex")
	 || cp_type_is_std_class_p (type, "shared_timed_mutex")
	 || cp_type_recursive_mutex_p (type);
}

static bool
cp_type_mutex_types_p (tree type)
{
  return cp_type_std_mutex_p (type) || profiles_concurrency_mutex_type_p (type);
}

static bool
cp_type_existence_guard_p (tree type)
{
  return cp_type_is_std_class_p (type, "rcu_domain")
	 || cp_type_is_std_class_p (type, "hazard_pointer");
}

static bool
cp_type_valid_guard_p (tree type)
{
  return cp_type_mutex_types_p (type) || cp_type_existence_guard_p (type);
}

static bool
cp_type_lock_object_p (tree type)
{
  return cp_type_is_std_class_p (type, "lock_guard")
	 || cp_type_is_std_class_p (type, "scoped_lock")
	 || cp_type_is_std_class_p (type, "unique_lock")
	 || cp_type_is_std_class_p (type, "shared_lock");
}

static bool
cp_type_internally_synchronized_p (tree type)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  if (profiles_concurrency_synchronized_p (type)
      || cp_type_valid_guard_p (type))
    return true;
  return cp_type_is_std_class_p (type, "condition_variable")
	 || cp_type_is_std_class_p (type, "condition_variable_any")
	 || cp_type_is_std_class_p (type, "latch")
	 || cp_type_is_std_class_p (type, "barrier")
	 || cp_type_is_std_class_p (type, "counting_semaphore")
	 || cp_type_is_std_class_p (type, "stop_source")
	 || cp_type_is_std_class_p (type, "stop_token")
	 || cp_type_is_std_class_p (type, "once_flag")
	 || cp_type_is_std_class_p (type, "synchronized_value");
}

static bool
cp_type_derives_from_std_p (tree type, const char *base_name)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type) || !TYPE_BINFO (type))
    return false;
  if (cp_type_is_std_class_p (type, base_name))
    return true;
  tree binfo = TYPE_BINFO (type);
  unsigned i;
  tree base_binfo;
  for (i = 0; BINFO_BASE_ITERATE (binfo, i, base_binfo); ++i)
    if (cp_type_derives_from_std_p (BINFO_TYPE (base_binfo), base_name))
      return true;
  return false;
}

static bool
cp_type_has_adjacent_bitfields_p (tree type)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type) || !COMPLETE_TYPE_P (type))
    return false;
  bool prev_bf = false;
  for (tree f = TYPE_FIELDS (type); f; f = DECL_CHAIN (f))
    {
      if (TREE_CODE (f) != FIELD_DECL)
	continue;
      if (DECL_C_BIT_FIELD (f))
	{
	  bool zero_width = DECL_SIZE (f) && integer_zerop (DECL_SIZE (f));
	  if (zero_width)
	    prev_bf = false;
	  else if (prev_bf)
	    return true;
	  else
	    prev_bf = true;
	}
      else
	prev_bf = false;
    }
  return false;
}

static bool
cp_field_is_guarded_in_class_p (tree field, tree cls)
{
  if (lookup_attribute ("guarded_by", DECL_ATTRIBUTES (field)))
    return true;
  if (!cls || !CLASS_TYPE_P (cls) || !DECL_NAME (field))
    return false;
  const char *fname = IDENTIFIER_POINTER (DECL_NAME (field));
  for (tree f = TYPE_FIELDS (cls); f; f = DECL_CHAIN (f))
    if (TREE_CODE (f) == FIELD_DECL)
      if (tree g = lookup_attribute ("guards", DECL_ATTRIBUTES (f)))
	for (tree a = TREE_VALUE (g); a; a = TREE_CHAIN (a))
	  if (TREE_VALUE (a)
	      && strcmp (IDENTIFIER_POINTER (TREE_VALUE (a)), fname) == 0)
	    return true;
  return false;
}

/* Forward declaration.  */
static bool cp_type_const_shareable_p (tree type, hash_set<tree> *visited);

/* True if TYPE satisfies the const reach-through clause of Paper B §4.1:
   no unguarded non-atomic mutable member, no non-atomic volatile, and every
   pointer/reference member reaches a const-shareable (or shareable) target.  */

static bool
cp_type_const_shareable_p (tree type, hash_set<tree> *visited)
{
  if (!type)
    return false;
  if (TYPE_VOLATILE (type) && !cp_type_atomic_p (type))
    return false;
  if (TREE_CODE (type) == ARRAY_TYPE)
    return cp_type_const_shareable_p (TREE_TYPE (type), visited);
  if (POINTER_TYPE_P (type) || TYPE_REF_P (type))
    {
      tree ptee = TREE_TYPE (type);
      if (VOID_TYPE_P (ptee))
	return false;
      if (cp_type_atomic_p (ptee) || cp_type_internally_synchronized_p (ptee))
	return true;
      return CP_TYPE_CONST_P (ptee)
	     && cp_type_const_shareable_p (ptee, visited);
    }
  if (!CLASS_TYPE_P (type))
    return true;
  tree mv = TYPE_MAIN_VARIANT (type);
  if (cp_type_atomic_p (mv) || cp_type_internally_synchronized_p (mv))
    return true;
  if (cp_type_lock_object_p (mv))
    return false;
  if (cp_type_is_std_class_p (mv, "shared_ptr")
      || cp_type_is_std_class_p (mv, "unique_ptr")
      || cp_type_is_std_class_p (mv, "vector")
      || cp_type_is_std_class_p (mv, "deque")
      || cp_type_is_std_class_p (mv, "list")
      || cp_type_is_std_class_p (mv, "span")
      || cp_type_is_std_class_p (mv, "basic_string")
      || cp_type_is_std_class_p (mv, "basic_string_view"))
    {
      if (CLASSTYPE_TEMPLATE_INFO (mv))
	{
	  tree args = INNERMOST_TEMPLATE_ARGS (CLASSTYPE_TI_ARGS (mv));
	  if (TREE_VEC_LENGTH (args) >= 1 && TYPE_P (TREE_VEC_ELT (args, 0)))
	    return cp_type_const_shareable_p (TREE_VEC_ELT (args, 0), visited);
	}
      return true;
    }
  if (!COMPLETE_TYPE_P (mv))
    return false;
  if (visited->add (mv))
    return true;
  for (tree f = TYPE_FIELDS (mv); f; f = DECL_CHAIN (f))
    {
      if (TREE_CODE (f) != FIELD_DECL)
	continue;
      if (DECL_ARTIFICIAL (f) && !DECL_FIELD_IS_BASE (f))
	continue;
      tree ft = TREE_TYPE (f);
      if (DECL_MUTABLE_P (f))
	{
	  if (!cp_type_atomic_p (ft)
	      && !cp_type_internally_synchronized_p (ft)
	      && !cp_field_is_guarded_in_class_p (f, mv))
	    return false;
	  continue;
	}
      if (!cp_type_const_shareable_p (ft, visited))
	return false;
    }
  return true;
}

/* True if every non-static data member of class TYPE is individually shareable
   (e.g. Account with mutex m + balance [[guarded_by(m)]] + log [[guarded_by(m)]]).  */

static bool
cp_type_all_members_shareable_p (tree type)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type) || !COMPLETE_TYPE_P (type))
    return false;
  if (cp_type_internally_synchronized_p (type) || cp_type_atomic_p (type))
    return true;
  bool saw_member = false;
  for (tree f = TYPE_FIELDS (type); f; f = DECL_CHAIN (f))
    {
      if (TREE_CODE (f) != FIELD_DECL)
	continue;
      if (DECL_ARTIFICIAL (f) && !DECL_FIELD_IS_BASE (f))
	continue;
      saw_member = true;
      tree ft = TREE_TYPE (f);
      if (cp_type_atomic_p (ft) || cp_type_internally_synchronized_p (ft)
	  || cp_field_is_guarded_in_class_p (f, type))
	continue;
      if (CP_TYPE_CONST_P (ft))
	{
	  hash_set<tree> vis;
	  if (cp_type_const_shareable_p (ft, &vis))
	    continue;
	}
      return false;
    }
  return saw_member;
}

/* True if copying a value of TYPE across a thread boundary is safe
   (contains no pointers/references to non-shareable objects, not a lock
   object, not non-atomic volatile).  */

static bool
cp_type_copy_crosses_safely_p (tree type, hash_set<tree> *visited)
{
  if (!type)
    return true;
  if (TYPE_VOLATILE (type) && !cp_type_atomic_p (type))
    return false;
  if (TREE_CODE (type) == ARRAY_TYPE)
    return cp_type_copy_crosses_safely_p (TREE_TYPE (type), visited);
  if (POINTER_TYPE_P (type) || TYPE_REF_P (type))
    {
      tree ptee = TREE_TYPE (type);
      if (VOID_TYPE_P (ptee))
	return false;
      if (cp_type_atomic_p (ptee) || cp_type_internally_synchronized_p (ptee)
	  || cp_type_all_members_shareable_p (ptee))
	return true;
      hash_set<tree> cvis;
      return CP_TYPE_CONST_P (ptee) && cp_type_const_shareable_p (ptee, &cvis);
    }
  if (!CLASS_TYPE_P (type))
    return true;
  tree mv = TYPE_MAIN_VARIANT (type);
  if (cp_type_lock_object_p (mv))
    return false;
  if (cp_type_is_std_class_p (mv, "shared_ptr")
      || cp_type_is_std_class_p (mv, "weak_ptr"))
    {
      if (CLASSTYPE_TEMPLATE_INFO (mv))
	{
	  tree args = INNERMOST_TEMPLATE_ARGS (CLASSTYPE_TI_ARGS (mv));
	  if (TREE_VEC_LENGTH (args) >= 1 && TYPE_P (TREE_VEC_ELT (args, 0)))
	    {
	      tree ptee = TREE_VEC_ELT (args, 0);
	      if (cp_type_atomic_p (ptee)
		  || cp_type_internally_synchronized_p (ptee)
		  || cp_type_all_members_shareable_p (ptee))
		return true;
	      hash_set<tree> cvis;
	      return CP_TYPE_CONST_P (ptee)
		     && cp_type_const_shareable_p (ptee, &cvis);
	    }
	}
      return false;
    }
  if (cp_type_is_std_class_p (mv, "atomic"))
    {
      /* atomic<shared_ptr<T>> is atomic for the pointer only; T must be
	 shareable (Paper B §5).  */
      if (CLASSTYPE_TEMPLATE_INFO (mv))
	{
	  tree args = INNERMOST_TEMPLATE_ARGS (CLASSTYPE_TI_ARGS (mv));
	  if (TREE_VEC_LENGTH (args) >= 1 && TYPE_P (TREE_VEC_ELT (args, 0))
	      && cp_type_is_std_class_p (TREE_VEC_ELT (args, 0), "shared_ptr"))
	    return cp_type_copy_crosses_safely_p (TREE_VEC_ELT (args, 0),
						  visited);
	}
      return true;
    }
  if (cp_type_is_std_class_p (mv, "atomic_ref")
      || cp_type_internally_synchronized_p (mv))
    return true;
  if (cp_type_is_std_class_p (mv, "basic_string")
      || cp_type_is_std_class_p (mv, "vector")
      || cp_type_is_std_class_p (mv, "deque")
      || cp_type_is_std_class_p (mv, "list"))
    {
      if (CLASSTYPE_TEMPLATE_INFO (mv))
	{
	  tree args = INNERMOST_TEMPLATE_ARGS (CLASSTYPE_TI_ARGS (mv));
	  if (TREE_VEC_LENGTH (args) >= 1 && TYPE_P (TREE_VEC_ELT (args, 0)))
	    return cp_type_copy_crosses_safely_p (TREE_VEC_ELT (args, 0),
						  visited);
	}
      return true;
    }
  if (cp_type_is_std_class_p (mv, "unique_ptr"))
    return true; /* Moving unique_ptr transfers ownership; lvalue copy is ill-formed in C++.  */
  if (!COMPLETE_TYPE_P (mv))
    return false;
  if (visited->add (mv))
    return true;
  for (tree f = TYPE_FIELDS (mv); f; f = DECL_CHAIN (f))
    {
      if (TREE_CODE (f) != FIELD_DECL)
	continue;
      if (DECL_ARTIFICIAL (f) && !DECL_FIELD_IS_BASE (f))
	continue;
      if (!cp_type_copy_crosses_safely_p (TREE_TYPE (f), visited))
	return false;
    }
  return true;
}

/* -------------------------------------------------------------------------
   Front-end static-storage and class-definition hooks
   ------------------------------------------------------------------------- */

static vec<tree> cp_static_vars_pending;
static vec<tree> cp_guards_attr_vars;
static unsigned cp_single_discipline_mutex_count = 0;

void
profiles_concurrency_note_var_decl (tree decl)
{
  if (!decl || !VAR_P (decl) || DECL_ARTIFICIAL (decl))
    return;
  location_t loc = DECL_SOURCE_LOCATION (decl);
  tree type = strip_array_types (TREE_TYPE (decl));

  /* Paper A (std::sequential / std::concurrency(threads: none)): ban thread
     and jthread variables, with no static-storage or locking restrictions.  */
  if (profiles_active_p ("std::sequential")
      && !profiles_diagnostic_exempt_p (loc, current_function_decl,
					"std::sequential")
      && !profiles_diagnostic_exempt_p (loc, current_function_decl,
					"std::concurrency"))
    {
      if (cp_type_is_std_class_p (type, "thread")
	  || cp_type_is_std_class_p (type, "jthread"))
	profiles_diagnostic_at (loc, "std::sequential",
				"%qT is not permitted under the "
				"%<std::sequential%> profile (no threads may "
				"be created)", type);
    }

  if (!profiles_active_p ("std::concurrency"))
    return;
  if (profiles_diagnostic_exempt_p (loc, current_function_decl,
				    "std::concurrency"))
    return;

  if (cp_type_is_std_class_p (type, "thread"))
    {
      profiles_diagnostic_at (loc, "std::concurrency",
			      "%<std::thread%> is not permitted under the "
			      "%<std::concurrency%> profile; use "
			      "%<std::jthread%>");
      return;
    }
  if (cp_type_recursive_mutex_p (type))
    {
      profiles_diagnostic_at (loc, "std::concurrency",
			      "%qT is not permitted under the "
			      "%<std::concurrency%> profile", type);
      return;
    }
  if (profiles_get_locking_discipline () == PLD_SINGLE
      && cp_type_mutex_types_p (type))
    {
      if (++cp_single_discipline_mutex_count > 1)
	profiles_diagnostic_at (loc, "std::concurrency",
				"more than one mutex declared under "
				"%<std::concurrency(locking: single)%>");
    }

  if (lookup_attribute ("guards", DECL_ATTRIBUTES (decl)))
    {
      if (!cp_type_valid_guard_p (type))
	profiles_diagnostic_at (loc, "std::concurrency",
				"%qD carries %<[[guards]]%> but %qT is not a "
				"guard type, under the %<std::concurrency%> "
				"profile", decl, type);
      cp_guards_attr_vars.safe_push (decl);
    }

  if (TREE_STATIC (decl) && !DECL_THREAD_LOCAL_P (decl))
    cp_static_vars_pending.safe_push (decl);
}

static bool
cp_static_var_named_by_guards_p (tree decl)
{
  if (!DECL_NAME (decl))
    return false;
  const char *name = IDENTIFIER_POINTER (DECL_NAME (decl));
  tree ctx = DECL_CONTEXT (decl);
  for (tree gvar : cp_guards_attr_vars)
    {
      if (DECL_CONTEXT (gvar) != ctx)
	continue;
      if (tree a = lookup_attribute ("guards", DECL_ATTRIBUTES (gvar)))
	for (tree e = TREE_VALUE (a); e; e = TREE_CHAIN (e))
	  if (TREE_VALUE (e)
	      && strcmp (IDENTIFIER_POINTER (TREE_VALUE (e)), name) == 0)
	    return true;
    }
  return false;
}

void
profiles_concurrency_check_at_eof (void)
{
  for (tree decl : cp_static_vars_pending)
    {
      location_t loc = DECL_SOURCE_LOCATION (decl);
      tree fn_ctx = (DECL_CONTEXT (decl)
		     && TREE_CODE (DECL_CONTEXT (decl)) == FUNCTION_DECL)
		    ? DECL_CONTEXT (decl) : NULL_TREE;
      if (profiles_diagnostic_exempt_p (loc, fn_ctx, "std::concurrency"))
	continue;
      tree type = TREE_TYPE (decl);
      tree base_t = strip_array_types (type);
      if (cp_type_atomic_p (base_t)
	  || cp_type_internally_synchronized_p (base_t)
	  || cp_type_all_members_shareable_p (base_t)
	  || lookup_attribute ("guarded_by", DECL_ATTRIBUTES (decl))
	  || cp_static_var_named_by_guards_p (decl))
	continue;
      if (CP_TYPE_CONST_P (base_t))
	{
	  hash_set<tree> vis;
	  if (cp_type_const_shareable_p (type, &vis))
	    continue;
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "const static-storage object %qD is not "
				  "shareable (contains unguarded mutable or "
				  "non-const indirection), under the "
				  "%<std::concurrency%> profile", decl);
	  continue;
	}
      profiles_diagnostic_at (loc, "std::concurrency",
			      "static-storage object %qD must be "
			      "%<thread_local%>, %<const%>, atomic, "
			      "internally synchronized, or guarded under the "
			      "%<std::concurrency%> profile", decl);
    }
  cp_static_vars_pending.truncate (0);
  cp_guards_attr_vars.truncate (0);
}

void
profiles_concurrency_check_class (tree t)
{
  if (!t || !CLASS_TYPE_P (t) || !COMPLETE_TYPE_P (t))
    return;
  location_t tloc = DECL_SOURCE_LOCATION (TYPE_NAME (t));
  if (profiles_diagnostic_exempt_p (tloc, NULL_TREE, "std::concurrency"))
    return;

  for (tree f = TYPE_FIELDS (t); f; f = DECL_CHAIN (f))
    {
      if (TREE_CODE (f) != FIELD_DECL)
	continue;
      location_t floc = DECL_SOURCE_LOCATION (f);
      if (profiles_diagnostic_exempt_p (floc, NULL_TREE, "std::concurrency"))
	continue;
      tree ft = strip_array_types (TREE_TYPE (f));
      if (cp_type_is_std_class_p (ft, "thread"))
	profiles_diagnostic_at (floc, "std::concurrency",
				"%<std::thread%> member %qD is not permitted "
				"under the %<std::concurrency%> profile; use "
				"%<std::jthread%>", f);
      else if (cp_type_recursive_mutex_p (ft))
	profiles_diagnostic_at (floc, "std::concurrency",
				"%qT member %qD is not permitted under the "
				"%<std::concurrency%> profile", ft, f);

      if (lookup_attribute ("guards", DECL_ATTRIBUTES (f)))
	if (!cp_type_valid_guard_p (ft))
	  profiles_diagnostic_at (floc, "std::concurrency",
				  "member %qD carries %<[[guards]]%> but %qT "
				  "is not a guard type, under the "
				  "%<std::concurrency%> profile", f, ft);

      if (tree gb = lookup_attribute ("guarded_by", DECL_ATTRIBUTES (f)))
	if (TREE_VALUE (gb) && TREE_VALUE (TREE_VALUE (gb)))
	  {
	    const char *gname
	      = IDENTIFIER_POINTER (TREE_VALUE (TREE_VALUE (gb)));
	    tree found = NULL_TREE;
	    for (tree cand = TYPE_FIELDS (t); cand; cand = DECL_CHAIN (cand))
	      if ((TREE_CODE (cand) == FIELD_DECL || VAR_P (cand))
		  && DECL_NAME (cand)
		  && strcmp (IDENTIFIER_POINTER (DECL_NAME (cand)), gname) == 0)
		{
		  found = cand;
		  break;
		}
	    if (found && !cp_type_valid_guard_p (TREE_TYPE (found)))
	      profiles_diagnostic_at (floc, "std::concurrency",
				      "%qD is %<[[guarded_by(%s)]]%> but "
				      "%qD (%qT) is not a guard type, under "
				      "the %<std::concurrency%> profile",
				      f, gname, found, TREE_TYPE (found));
	  }
    }
}

/* -------------------------------------------------------------------------
   GIMPLE-level Sharing, Syntactic Bans, Thread Boundaries, and Scoped jthread
   ------------------------------------------------------------------------- */

static bool
cp_call_is_now_exclusive_p (gcall *call)
{
  tree fn = gimple_call_fndecl (call);
  return fn && cp_decl_is_std_named_p (fn, "now_exclusive");
}

static bool
cp_ssa_from_now_exclusive_p (tree expr, int depth = 0)
{
  if (!expr || depth > 8)
    return false;
  STRIP_NOPS (expr);
  if (TREE_CODE (expr) == ADDR_EXPR)
    return cp_ssa_from_now_exclusive_p (TREE_OPERAND (expr, 0), depth + 1);
  if (TREE_CODE (expr) == SSA_NAME && !SSA_NAME_IS_DEFAULT_DEF (expr))
    {
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (gcall *call = dyn_cast<gcall *> (def))
	return cp_call_is_now_exclusive_p (call);
      if (is_gimple_assign (def) && gimple_assign_single_p (def))
	return cp_ssa_from_now_exclusive_p (gimple_assign_rhs1 (def),
					    depth + 1);
    }
  if (VAR_P (expr) && !is_global_var (expr))
    {
      basic_block bb;
      FOR_EACH_BB_FN (bb, cfun)
	for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	     gsi_next (&gsi))
	  {
	    gimple *s = gsi_stmt (gsi);
	    if (gcall *call = dyn_cast<gcall *> (s))
	      {
		if (cp_call_is_now_exclusive_p (call))
		  {
		    tree lhs = gimple_call_lhs (call);
		    if (lhs == expr)
		      return true;
		    if (gimple_call_num_args (call) >= 1)
		      {
			tree a0 = gimple_call_arg (call, 0);
			if (TREE_CODE (a0) == ADDR_EXPR
			    && TREE_OPERAND (a0, 0) == expr)
			  return true;
		      }
		  }
	      }
	    else if (is_gimple_assign (s) && gimple_assign_single_p (s)
		     && gimple_assign_lhs (s) == expr)
	      if (cp_ssa_from_now_exclusive_p (gimple_assign_rhs1 (s),
					       depth + 1))
		return true;
	  }
    }
  return false;
}

static bool
cp_decl_is_shareable_obj_p (tree decl)
{
  if (!decl)
    return false;
  if (TREE_CODE (decl) == PARM_DECL)
    {
      tree fn = DECL_CONTEXT (decl);
      if (fn && TREE_CODE (fn) == FUNCTION_DECL)
	{
	  unsigned pos = 1;
	  for (tree p = DECL_ARGUMENTS (fn); p; p = DECL_CHAIN (p), ++pos)
	    {
	      if (DECL_ARTIFICIAL (p) && p != decl)
		{
		  if (DECL_NAME (p) == this_identifier)
		    {
		      --pos;
		      continue;
		    }
		}
	      if (p == decl)
		{
		  if (profiles_concurrency_param_attr_p (fn, pos, "exclusive")
		      || profiles_concurrency_param_attr_p (fn, pos,
							    "cross_thread"))
		    return true;
		  break;
		}
	    }
	}
    }
  if (lookup_attribute ("guarded_by", DECL_ATTRIBUTES (decl))
      || cp_static_var_named_by_guards_p (decl))
    return true;
  if (cp_ssa_from_now_exclusive_p (decl))
    return true;
  tree t = TREE_TYPE (decl);
  if (TYPE_REF_P (t) || POINTER_TYPE_P (t))
    t = TREE_TYPE (t);
  tree base_t = strip_array_types (t);
  if (cp_type_lock_object_p (base_t))
    return false;
  if (TYPE_VOLATILE (base_t) && !cp_type_atomic_p (base_t))
    return false;
  if (cp_type_atomic_p (base_t)
      || cp_type_internally_synchronized_p (base_t)
      || cp_type_all_members_shareable_p (base_t))
    return true;
  if (CP_TYPE_CONST_P (base_t))
    {
      hash_set<tree> vis;
      return cp_type_const_shareable_p (t, &vis);
    }
  return false;
}

static bool
cp_is_std_execution_policy_p (tree type)
{
  if (!type)
    return false;
  if (TYPE_REF_P (type) || POINTER_TYPE_P (type))
    type = TREE_TYPE (type);
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type))
    return false;
  tree tdecl = TYPE_NAME (type);
  if (!tdecl || !DECL_NAME (tdecl))
    return false;
  const char *n = IDENTIFIER_POINTER (DECL_NAME (tdecl));
  return strcmp (n, "sequenced_policy") == 0
	 || strcmp (n, "parallel_policy") == 0
	 || strcmp (n, "parallel_unsequenced_policy") == 0
	 || strcmp (n, "unsequenced_policy") == 0
	 || strstr (n, "execution_policy") != NULL;
}

static bool
cp_is_std_spawn_call_p (gcall *call, bool *is_jthread_ctor_out = NULL)
{
  if (is_jthread_ctor_out)
    *is_jthread_ctor_out = false;
  tree fn = gimple_call_fndecl (call);
  if (!fn)
    return false;
  if (DECL_CONSTRUCTOR_P (fn))
    {
      tree ctx = DECL_CONTEXT (fn);
      if (cp_type_is_std_class_p (ctx, "jthread"))
	{
	  /* Default/move ctor has 1 or 2 args (this [, other]); spawn ctor
	     takes a callable.  */
	  if (gimple_call_num_args (call) >= 2)
	    {
	      tree a1 = TREE_TYPE (gimple_call_arg (call, 1));
	      if (POINTER_TYPE_P (a1) || TYPE_REF_P (a1))
		a1 = TREE_TYPE (a1);
	      if (!cp_type_is_std_class_p (a1, "jthread"))
		{
		  if (is_jthread_ctor_out)
		    *is_jthread_ctor_out = true;
		  return true;
		}
	    }
	}
      return false;
    }
  if (cp_decl_is_std_named_p (fn, "async")
      || cp_decl_is_std_named_p (fn, "call_once"))
    return true;
  if (cp_in_std_namespace_p (fn) && gimple_call_num_args (call) >= 1)
    if (cp_is_std_execution_policy_p (TREE_TYPE (gimple_call_arg (call, 0))))
      return true;
  return false;
}

/* True if CLASS_TYPE is a coroutine return handle type (defines a nested
   promise_type or is std::coroutine_handle).  Declaration-only check: works
   across TUs and coroutine wrappers without inspecting bodies (Paper F §11).  */

static bool
cp_type_is_coro_handle_p (tree type)
{
  if (!type)
    return false;
  if (TYPE_REF_P (type) || POINTER_TYPE_P (type))
    type = TREE_TYPE (type);
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type) || !COMPLETE_TYPE_P (type))
    return false;
  if (cp_type_is_std_class_p (type, "coroutine_handle"))
    return true;
  tree pt = lookup_member (type, get_identifier ("promise_type"),
			   /*protect=*/0, /*want_type=*/true, tf_none);
  return pt != NULL_TREE && pt != error_mark_node;
}

/* Resolve EXPR to a canonical lock-object identifier: a VAR_DECL/PARM_DECL,
   or a FIELD_DECL inside a coroutine frame (frame_ptr->lk_1_2).  */

static tree
cp_lock_var_id (tree expr, int depth = 0)
{
  if (!expr || depth > 8)
    return NULL_TREE;
  STRIP_NOPS (expr);
  if (TREE_CODE (expr) == ADDR_EXPR)
    return cp_lock_var_id (TREE_OPERAND (expr, 0), depth + 1);
  if (TREE_CODE (expr) == COMPONENT_REF)
    {
      tree field = TREE_OPERAND (expr, 1);
      if (TREE_CODE (field) == FIELD_DECL
	  && cp_type_lock_object_p (TREE_TYPE (field)))
	return field;
    }
  if (VAR_P (expr) || TREE_CODE (expr) == PARM_DECL)
    return expr;
  if (TREE_CODE (expr) == SSA_NAME)
    {
      if (SSA_NAME_IS_DEFAULT_DEF (expr))
	return SSA_NAME_VAR (expr);
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (is_gimple_assign (def) && gimple_assign_single_p (def))
	return cp_lock_var_id (gimple_assign_rhs1 (def), depth + 1);
    }
  return NULL_TREE;
}

/* Resolve EXPR to its underlying local VAR_DECL or PARM_DECL if any.  */

static tree
cp_underlying_decl (tree expr, int depth = 0)
{
  if (!expr || depth > 8)
    return NULL_TREE;
  STRIP_NOPS (expr);
  if (TREE_CODE (expr) == ADDR_EXPR || TREE_CODE (expr) == MEM_REF
      || TREE_CODE (expr) == INDIRECT_REF)
    return cp_underlying_decl (TREE_OPERAND (expr, 0), depth + 1);
  if (TREE_CODE (expr) == COMPONENT_REF || TREE_CODE (expr) == ARRAY_REF)
    return cp_underlying_decl (TREE_OPERAND (expr, 0), depth + 1);
  if (VAR_P (expr) || TREE_CODE (expr) == PARM_DECL)
    return expr;
  if (TREE_CODE (expr) == SSA_NAME)
    {
      if (SSA_NAME_IS_DEFAULT_DEF (expr))
	return SSA_NAME_VAR (expr);
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (is_gimple_assign (def) && gimple_assign_single_p (def))
	return cp_underlying_decl (gimple_assign_rhs1 (def), depth + 1);
      if (gcall *c = dyn_cast<gcall *> (def))
	{
	  tree fn = gimple_call_fndecl (c);
	  if (fn && (cp_decl_is_std_named_p (fn, "move")
		     || cp_decl_is_std_named_p (fn, "forward"))
	      && gimple_call_num_args (c) >= 1)
	    return cp_underlying_decl (gimple_call_arg (c, 0), depth + 1);
	}
    }
  return NULL_TREE;
}

/* Find the reaching RHS assigned to CLOSURE_VAR.FIELD before POINT.  */

static tree
cp_find_closure_field_init (tree closure_var, tree field, gimple *point)
{
  basic_block bb;
  tree found = NULL_TREE;
  FOR_EACH_BB_FN (bb, cfun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *s = gsi_stmt (gsi);
	if (s == point)
	  return found;
	if (is_gimple_assign (s) && gimple_assign_single_p (s))
	  {
	    tree lhs = gimple_assign_lhs (s);
	    if (TREE_CODE (lhs) == COMPONENT_REF
		&& TREE_OPERAND (lhs, 1) == field
		&& TREE_OPERAND (lhs, 0) == closure_var)
	      found = gimple_assign_rhs1 (s);
	  }
	else if (gcall *call = dyn_cast<gcall *> (s))
	  {
	    tree fn = gimple_call_fndecl (call);
	    if (fn && DECL_CONSTRUCTOR_P (fn) && gimple_call_num_args (call) >= 1)
	      {
		tree a0 = gimple_call_arg (call, 0);
		if (TREE_CODE (a0) == ADDR_EXPR)
		  {
		    tree target = TREE_OPERAND (a0, 0);
		    if (TREE_CODE (target) == COMPONENT_REF
			&& TREE_OPERAND (target, 1) == field
			&& TREE_OPERAND (target, 0) == closure_var
			&& gimple_call_num_args (call) >= 2)
		      found = gimple_call_arg (call, 1);
		  }
	      }
	  }
      }
  return found;
}

struct cp_scoped_handoff
{
  tree jthread_var;
  tree handed_var;
  gimple *spawn_stmt;
};

/* Check whether lambda closure CLOSURE_VAR crosses a thread boundary safely.
   If SCOPED_JTHREAD is non-NULL, thread-confined locals captured by reference
   are recorded in HANDOFFS (Paper B §4.4) instead of immediately rejected.  */

static void
cp_check_lambda_crossing (tree closure_var, tree closure_type,
			  gimple *stmt, tree enclosing_fndecl,
			  tree scoped_jthread,
			  vec<cp_scoped_handoff> *handoffs)
{
  location_t loc = gimple_location (stmt);
  for (tree f = TYPE_FIELDS (closure_type); f; f = DECL_CHAIN (f))
    {
      if (TREE_CODE (f) != FIELD_DECL)
	continue;
      tree ft = TREE_TYPE (f);
      tree init_rhs = closure_var
		      ? cp_find_closure_field_init (closure_var, f, stmt)
		      : NULL_TREE;
      tree captured = init_rhs ? cp_underlying_decl (init_rhs) : NULL_TREE;

      /* Owning lock object captured by value or ref -> NEVER crosses!  */
      tree check_t = (TYPE_REF_P (ft) || POINTER_TYPE_P (ft))
		     ? TREE_TYPE (ft) : ft;
      if (cp_type_lock_object_p (check_t))
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "owning lock object cannot cross a thread "
				  "boundary under the %<std::concurrency%> "
				  "profile");
	  continue;
	}
      if (TYPE_VOLATILE (check_t) && !cp_type_atomic_p (check_t))
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "%<volatile%> non-atomic object cannot cross "
				  "a thread boundary under the "
				  "%<std::concurrency%> profile");
	  continue;
	}

      /* Capture of 'this' pointer.  */
      if (POINTER_TYPE_P (ft) && DECL_NAME (f) == this_identifier)
	{
	  tree cls = TREE_TYPE (ft);
	  hash_set<tree> cvis;
	  bool ok = cp_type_internally_synchronized_p (cls)
		    || cp_type_all_members_shareable_p (cls)
		    || (CP_TYPE_CONST_P (cls)
			&& cp_type_const_shareable_p (cls, &cvis));
	  if (!ok)
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "capturing %<this%> across a thread "
				    "boundary requires %<*this%> to be "
				    "const-shareable, guarded, or "
				    "%<[[synchronized]]%>, under the "
				    "%<std::concurrency%> profile");
	  continue;
	}

      /* By-reference capture (or pointer-typed capture).  */
      if (TYPE_REF_P (ft) || POINTER_TYPE_P (ft))
	{
	  if (init_rhs && cp_ssa_from_now_exclusive_p (init_rhs))
	    continue;
	  if (captured && cp_decl_is_shareable_obj_p (captured))
	    continue;
	  if (cp_type_atomic_p (check_t)
	      || cp_type_internally_synchronized_p (check_t)
	      || cp_type_all_members_shareable_p (check_t))
	    continue;
	  if (CP_TYPE_CONST_P (check_t))
	    {
	      hash_set<tree> cvis;
	      if (cp_type_const_shareable_p (check_t, &cvis))
		continue;
	    }
	  /* Scoped jthread handing over a local or reference parameter!  */
	  if (scoped_jthread && captured
	      && ((VAR_P (captured) && !is_global_var (captured))
		  || TREE_CODE (captured) == PARM_DECL))
	    {
	      cp_scoped_handoff h = { scoped_jthread, captured, stmt };
	      handoffs->safe_push (h);
	      continue;
	    }
	  if (captured)
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "thread-confined object %qD cannot cross "
				    "a thread boundary by reference under the "
				    "%<std::concurrency%> profile", captured);
	  else
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "thread-confined object cannot cross a "
				    "thread boundary by reference under the "
				    "%<std::concurrency%> profile");
	  continue;
	}

      /* By-value capture.  */
      if (init_rhs && cp_ssa_from_now_exclusive_p (init_rhs))
	continue;
      if (captured && cp_ssa_from_now_exclusive_p (captured))
	continue;
      if (cp_type_has_adjacent_bitfields_p (ft)
	  && !(captured && cp_decl_is_shareable_obj_p (captured)))
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "type %qT with adjacent nonzero-width "
				  "bit-fields cannot cross a thread boundary "
				  "unguarded under the %<std::concurrency%> "
				  "profile", ft);
	  continue;
	}
      hash_set<tree> vis;
      if (!cp_type_copy_crosses_safely_p (ft, &vis))
	{
	  if (captured)
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "captured object %qD of type %qT cannot "
				    "cross a thread boundary under the "
				    "%<std::concurrency%> profile",
				    captured, ft);
	  else
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "captured value of type %qT cannot cross "
				    "a thread boundary under the "
				    "%<std::concurrency%> profile", ft);
	}
    }
  (void) enclosing_fndecl;
}

/* Collect thread-confined decls borrowed by a coroutine handle VAR_DECL
   (Paper F §2-§4: Task t = f(x); -> t borrows x; co_await f(x) is scoped,
   launching t across a thread boundary diagnoses x!).  */

static void
cp_collect_coro_handle_borrows (tree task_var, gimple *point,
				vec<tree> *borrows_out, int depth = 0)
{
  if (!task_var || depth > 6)
    return;
  basic_block bb;
  FOR_EACH_BB_FN (bb, cfun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *s = gsi_stmt (gsi);
	if (s == point)
	  return;
	if (is_gimple_assign (s) && gimple_assign_single_p (s)
	    && cp_underlying_decl (gimple_assign_lhs (s)) == task_var)
	  {
	    tree src = cp_underlying_decl (gimple_assign_rhs1 (s));
	    if (src && src != task_var)
	      cp_collect_coro_handle_borrows (src, s, borrows_out, depth + 1);
	    continue;
	  }
	gcall *call = dyn_cast<gcall *> (s);
	if (!call || gimple_call_internal_p (call))
	  continue;
	tree fn = gimple_call_fndecl (call);
	if (!fn || cp_decl_is_std_named_p (fn, "move")
	    || cp_decl_is_std_named_p (fn, "forward"))
	  continue;
	/* Copy/move ctor into task_var temporary: Task::Task(&D.1, &t).  */
	if (DECL_CONSTRUCTOR_P (fn) && gimple_call_num_args (call) >= 2
	    && cp_underlying_decl (gimple_call_arg (call, 0)) == task_var)
	  {
	    tree src = cp_underlying_decl (gimple_call_arg (call, 1));
	    if (src && src != task_var)
	      cp_collect_coro_handle_borrows (src, s, borrows_out, depth + 1);
	    continue;
	  }
	tree lhs = gimple_call_lhs (call);
	if (!lhs || cp_underlying_decl (lhs) != task_var)
	  continue;
	tree ret_t = TREE_TYPE (TREE_TYPE (fn));
	if (!cp_type_is_coro_handle_p (ret_t))
	  continue;
	/* Inspect pointer/reference arguments to the coroutine factory call.  */
	tree arg_t = TYPE_ARG_TYPES (TREE_TYPE (fn));
	bool is_mem = DECL_IOBJ_MEMBER_FUNCTION_P (fn);
	unsigned start = is_mem ? 1 : 0;
	if (is_mem && arg_t)
	  arg_t = TREE_CHAIN (arg_t);
	for (unsigned i = start; i < gimple_call_num_args (call); ++i,
	     arg_t = arg_t ? TREE_CHAIN (arg_t) : NULL_TREE)
	  {
	    tree pt = (arg_t && TREE_VALUE (arg_t) != void_type_node)
		      ? TREE_VALUE (arg_t) : NULL_TREE;
	    if (!pt || (!POINTER_TYPE_P (pt) && !TYPE_REF_P (pt)))
	      continue;
	    tree a = gimple_call_arg (call, i);
	    if (cp_ssa_from_now_exclusive_p (a))
	      continue;
	    tree d = cp_underlying_decl (a);
	    if (d && d != task_var && !cp_decl_is_shareable_obj_p (d))
	      borrows_out->safe_push (d);
	  }
      }
}

/* Check one argument crossing a thread boundary at STMT.  */

static void
cp_check_crossing_arg (tree arg, tree param_type, gimple *stmt,
		       tree enclosing_fndecl, tree scoped_jthread,
		       vec<cp_scoped_handoff> *handoffs)
{
  if (!arg)
    return;
  if (cp_ssa_from_now_exclusive_p (arg))
    return;

  tree arg_type = TREE_TYPE (arg);
  tree base_type = arg_type;
  bool is_ptr_or_ref = POINTER_TYPE_P (arg_type) || TYPE_REF_P (arg_type);
  if (is_ptr_or_ref)
    base_type = TREE_TYPE (arg_type);

  /* Lambda closure passed to spawn / cross_thread / external call.  */
  if (CLASS_TYPE_P (base_type) && LAMBDA_TYPE_P (TYPE_MAIN_VARIANT (base_type)))
    {
      tree cvar = cp_underlying_decl (arg);
      cp_check_lambda_crossing (cvar, TYPE_MAIN_VARIANT (base_type), stmt,
				enclosing_fndecl, scoped_jthread, handoffs);
      return;
    }

  /* Paper F §3.1: Coroutine handle launched across a thread boundary!  */
  if (cp_type_is_coro_handle_p (base_type))
    {
      tree tvar = cp_underlying_decl (arg);
      if (tvar)
	{
	  auto_vec<tree> borrows;
	  cp_collect_coro_handle_borrows (tvar, stmt, &borrows);
	  for (tree bd : borrows)
	    {
	      if (scoped_jthread
		  && ((VAR_P (bd) && !is_global_var (bd))
		      || TREE_CODE (bd) == PARM_DECL))
		{
		  cp_scoped_handoff h = { scoped_jthread, bd, stmt };
		  handoffs->safe_push (h);
		  continue;
		}
	      profiles_diagnostic_at (gimple_location (stmt),
				      "std::concurrency",
				      "coroutine handle %qD refers to "
				      "thread-confined object %qD and cannot "
				      "cross a thread boundary under the "
				      "%<std::concurrency%> profile",
				      tvar, bd);
	    }
	  if (!borrows.is_empty ())
	    return;
	}
      /* A coroutine handle owning only value/shareable state moves cleanly!  */
      return;
    }

  location_t loc = gimple_location (stmt);
  if (cp_type_lock_object_p (base_type))
    {
      profiles_diagnostic_at (loc, "std::concurrency",
			      "owning lock object cannot cross a thread "
			      "boundary under the %<std::concurrency%> "
			      "profile");
      return;
    }
  if (TYPE_VOLATILE (base_type) && !cp_type_atomic_p (base_type))
    {
      profiles_diagnostic_at (loc, "std::concurrency",
			      "%<volatile%> non-atomic object cannot cross a "
			      "thread boundary under the %<std::concurrency%> "
			      "profile");
      return;
    }

  tree decl = cp_underlying_decl (arg);

  /* If this is a non-const PARM_DECL of the current function without
     [[cross_thread]], check callee-side crossing rule (Paper B §4.2)!  */
  if (decl && TREE_CODE (decl) == PARM_DECL && !scoped_jthread
      && enclosing_fndecl)
    {
      tree pt = TREE_TYPE (decl);
      bool const_parm = (TYPE_REF_P (pt) || POINTER_TYPE_P (pt))
			&& CP_TYPE_CONST_P (TREE_TYPE (pt));
      if (!const_parm)
	{
	  unsigned pos = 1;
	  for (tree p = DECL_ARGUMENTS (enclosing_fndecl); p;
	       p = DECL_CHAIN (p), ++pos)
	    {
	      if (DECL_ARTIFICIAL (p) && DECL_NAME (p) == this_identifier)
		{
		  --pos;
		  continue;
		}
	      if (p == decl)
		{
		  if (profiles_concurrency_param_attr_p (enclosing_fndecl, pos,
							 "confined"))
		    {
		      profiles_diagnostic_at (loc, "std::concurrency",
					      "%<[[confined]]%> parameter %qD "
					      "cannot cross a thread boundary "
					      "under the %<std::concurrency%> "
					      "profile", decl);
		      return;
		    }
		  if (!profiles_concurrency_param_attr_p (enclosing_fndecl, pos,
							  "cross_thread")
		      && !cp_decl_is_shareable_obj_p (decl))
		    {
		      profiles_diagnostic_at (loc, "std::concurrency",
					      "parameter %qD crosses a thread "
					      "boundary without being declared "
					      "%<[[cross_thread]]%>, under the "
					      "%<std::concurrency%> profile",
					      decl);
		      return;
		    }
		  break;
		}
	    }
	}
    }

  /* Moving unique_ptr by rvalue reference transfers ownership cleanly.  */
  if (param_type && TYPE_REF_P (param_type) && TYPE_REF_IS_RVALUE (param_type)
      && cp_type_is_std_class_p (base_type, "unique_ptr"))
    return;

  if (is_ptr_or_ref
      || (param_type && (POINTER_TYPE_P (param_type) || TYPE_REF_P (param_type))))
    {
      if (decl && cp_decl_is_shareable_obj_p (decl))
	return;
      if (cp_type_atomic_p (base_type)
	  || cp_type_internally_synchronized_p (base_type)
	  || cp_type_all_members_shareable_p (base_type))
	return;
      if (param_type && (POINTER_TYPE_P (param_type) || TYPE_REF_P (param_type))
	  && CP_TYPE_CONST_P (TREE_TYPE (param_type)))
	{
	  tree ptee = TREE_TYPE (param_type);
	  if (cp_type_in_std_p (ptee))
	    {
	      hash_set<tree> cvis;
	      if (cp_type_const_shareable_p (ptee, &cvis))
		return;
	    }
	  else if (COMPLETE_TYPE_P (TYPE_MAIN_VARIANT (ptee)))
	    {
	      hash_set<tree> cvis;
	      if (cp_type_const_shareable_p (ptee, &cvis))
		return;
	    }
	}
      if (scoped_jthread && decl
	  && ((VAR_P (decl) && !is_global_var (decl))
	      || TREE_CODE (decl) == PARM_DECL))
	{
	  cp_scoped_handoff h = { scoped_jthread, decl, stmt };
	  handoffs->safe_push (h);
	  return;
	}
      if (decl)
	profiles_diagnostic_at (loc, "std::concurrency",
				"thread-confined object %qD cannot cross a "
				"thread boundary under the "
				"%<std::concurrency%> profile", decl);
      else
	profiles_diagnostic_at (loc, "std::concurrency",
				"thread-confined object of type %qT cannot "
				"cross a thread boundary under the "
				"%<std::concurrency%> profile", base_type);
      return;
    }

  hash_set<tree> vis;
  if (!cp_type_copy_crosses_safely_p (base_type, &vis))
    profiles_diagnostic_at (loc, "std::concurrency",
			    "object of type %qT cannot cross a thread "
			    "boundary under the %<std::concurrency%> profile",
			    base_type);
}

/* True if STMT references DECL (read, write, or address taken).  */

static tree
cp_find_decl_cb (tree *tp, int *, void *data)
{
  struct walk_stmt_info *wi = (struct walk_stmt_info *) data;
  if (*tp == (tree) wi->info)
    return *tp;
  return NULL_TREE;
}

static bool
cp_stmt_uses_decl_p (gimple *stmt, tree decl)
{
  if (gimple_clobber_p (stmt))
    return false;
  struct walk_stmt_info wi;
  memset (&wi, 0, sizeof (wi));
  wi.info = decl;
  return walk_gimple_op (stmt, cp_find_decl_cb, &wi) != NULL_TREE;
}

static bool
cp_stmt_joins_jthread_p (gimple *stmt, tree jthread_var)
{
  if (gimple_clobber_p (stmt) && is_gimple_assign (stmt)
      && gimple_assign_lhs (stmt) == jthread_var)
    return true;
  if (gcall *call = dyn_cast<gcall *> (stmt))
    {
      tree fn = gimple_call_fndecl (call);
      if (fn && gimple_call_num_args (call) >= 1)
	{
	  tree recv = cp_underlying_decl (gimple_call_arg (call, 0));
	  if (recv == jthread_var
	      && (DECL_DESTRUCTOR_P (fn)
		  || (DECL_NAME (fn)
		      && strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)),
				 "join") == 0)))
	    return true;
	}
    }
  return false;
}

/* Paper B §4.4: check that between jthread construction and its join/dtor,
   the parent thread does not touch any object handed over to the child, and
   that two overlapping scoped jthreads do not share the same confined object.  */

static void
cp_check_scoped_jthread_handoffs (function *fun,
				  const vec<cp_scoped_handoff> &handoffs)
{
  for (unsigned h = 0; h < handoffs.length (); ++h)
    {
      tree jt = handoffs[h].jthread_var;
      tree hv = handoffs[h].handed_var;
      gimple *spawn = handoffs[h].spawn_stmt;

      /* Forward reachability from SPAWN stopping at join/dtor of JT.  */
      auto_bitmap visited_bb;
      auto_vec<basic_block> work;
      basic_block start_bb = gimple_bb (spawn);
      if (!start_bb)
	continue;

      /* First scan remainder of start_bb after spawn.  */
      bool joined_in_start = false;
      bool past_spawn = false;
      for (gimple_stmt_iterator gsi = gsi_start_bb (start_bb);
	   !gsi_end_p (gsi); gsi_next (&gsi))
	{
	  gimple *s = gsi_stmt (gsi);
	  if (!past_spawn)
	    {
	      if (s == spawn)
		past_spawn = true;
	      continue;
	    }
	  if (cp_stmt_joins_jthread_p (s, jt))
	    {
	      joined_in_start = true;
	      break;
	    }
	  if (cp_stmt_uses_decl_p (s, hv)
	      && !profiles_diagnostic_exempt_p (gimple_location (s),
						fun->decl, "std::concurrency"))
	    profiles_diagnostic_at (gimple_location (s), "std::concurrency",
				    "access to %qD while handed to scoped "
				    "%<std::jthread%> %qD (before join), not "
				    "permitted under the %<std::concurrency%> "
				    "profile", hv, jt);
	}
      if (joined_in_start)
	continue;

      edge e;
      edge_iterator ei;
      FOR_EACH_EDGE (e, ei, start_bb->succs)
	if (e->dest != EXIT_BLOCK_PTR_FOR_FN (fun))
	  work.safe_push (e->dest);

      while (!work.is_empty ())
	{
	  basic_block bb = work.pop ();
	  if (!bitmap_set_bit (visited_bb, bb->index))
	    continue;
	  bool joined = false;
	  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	       gsi_next (&gsi))
	    {
	      gimple *s = gsi_stmt (gsi);
	      if (cp_stmt_joins_jthread_p (s, jt))
		{
		  joined = true;
		  break;
		}
	      if (cp_stmt_uses_decl_p (s, hv)
		  && !profiles_diagnostic_exempt_p (gimple_location (s),
						    fun->decl,
						    "std::concurrency"))
		profiles_diagnostic_at (gimple_location (s), "std::concurrency",
					"access to %qD while handed to scoped "
					"%<std::jthread%> %qD (before join), "
					"not permitted under the "
					"%<std::concurrency%> profile", hv, jt);
	    }
	  if (!joined)
	    FOR_EACH_EDGE (e, ei, bb->succs)
	      if (e->dest != EXIT_BLOCK_PTR_FOR_FN (fun))
		work.safe_push (e->dest);
	}
    }
}

static bool
cp_is_coro_synthesized_call_p (tree fn)
{
  if (!fn)
    return false;
  if (DECL_ARTIFICIAL (fn))
    return true;
  if (DECL_NAME (fn))
    {
      const char *id = IDENTIFIER_POINTER (DECL_NAME (fn));
      if (strstr (id, ".actor") || strstr (id, ".destroy"))
	return true;
    }
  if (DECL_CLASS_SCOPE_P (fn))
    {
      tree ctx = DECL_CONTEXT (fn);
      if (TYPE_NAME (ctx) && DECL_NAME (TYPE_NAME (ctx))
	  && strcmp (IDENTIFIER_POINTER (DECL_NAME (TYPE_NAME (ctx))),
		     "promise_type") == 0)
	return true;
    }
  return false;
}

static bool
cp_callee_outside_dominion_p (tree fndecl)
{
  if (!fndecl)
    return true;
  if (cp_in_std_namespace_p (fndecl))
    return false; /* Covered by [res.on.data.races] (Paper B §3.3).  */
  if (fndecl_built_in_p (fndecl) || DECL_ARTIFICIAL (fndecl)
      || cp_is_coro_synthesized_call_p (fndecl))
    return false;
  /* A coroutine-handle-returning factory is lazy (Paper F §2, §4): its
     arguments are checked if/when the handle is launched, not at creation!  */
  if (TREE_TYPE (fndecl)
      && cp_type_is_coro_handle_p (TREE_TYPE (TREE_TYPE (fndecl))))
    return false;
  if (profiles_header_exempt_p (DECL_SOURCE_LOCATION (fndecl),
				"std::concurrency"))
    return true;
  /* A function declared without a definition in this TU (and not from a
     module that enforced std::concurrency) is outside the dominion.  */
  if (!DECL_INITIAL (fndecl) && !DECL_SAVED_TREE (fndecl))
    {
      unsigned mod_mask = module_profiles_enforced_mask (fndecl);
      if ((mod_mask & (1u << 2)) == 0)
	return true;
    }
  return false;
}

static void
cp_check_function_sharing (function *fun)
{
  auto_vec<cp_scoped_handoff> handoffs;
  basic_block bb;

  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (gimple_clobber_p (stmt))
	  continue;
	gcall *call = dyn_cast<gcall *> (stmt);
	if (!call || gimple_call_internal_p (call))
	  continue;
	location_t loc = gimple_location (stmt);
	if (profiles_diagnostic_exempt_p (loc, fun->decl, "std::concurrency"))
	  continue;

	tree fn = gimple_call_fndecl (call);
	/* [profiles.conc.share] p5: a [[confined]] parameter shall not be
	   passed to an indirect callable (not declared [[confined]] for it).  */
	if (!fn
	    || (DECL_IOBJ_MEMBER_FUNCTION_P (fn)
		&& (cp_type_is_std_class_p (DECL_CONTEXT (fn), "function")
		    || cp_type_is_std_class_p (DECL_CONTEXT (fn),
					       "move_only_function")
		    || cp_type_is_std_class_p (DECL_CONTEXT (fn),
					       "copyable_function"))
		&& DECL_NAME (fn)
		&& strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)), "operator()")
		   == 0))
	  {
	    unsigned start = fn ? 1 : 0;
	    for (unsigned i = start; i < gimple_call_num_args (call); ++i)
	      {
		tree d = cp_underlying_decl (gimple_call_arg (call, i));
		if (!d || TREE_CODE (d) != PARM_DECL)
		  continue;
		unsigned pos = 1;
		for (tree p = DECL_ARGUMENTS (fun->decl); p; p = DECL_CHAIN (p))
		  {
		    if (DECL_ARTIFICIAL (p) && DECL_NAME (p) == this_identifier)
		      continue;
		    if (p == d)
		      {
			if (profiles_concurrency_param_attr_p (fun->decl, pos,
							       "confined"))
			  profiles_diagnostic_at (loc, "std::concurrency",
						  "%<[[confined]]%> parameter "
						  "%qD cannot be passed to an "
						  "unannotated callable under "
						  "the %<std::concurrency%> "
						  "profile", d);
			break;
		      }
		    ++pos;
		  }
	      }
	    if (!fn)
	      continue;
	  }
	if (cp_is_coro_synthesized_call_p (fn))
	  continue;
	/* Skip GCC-synthesized coroutine ramp/destroy calls passing frame_ptr.  */
	if (gimple_call_num_args (call) >= 1)
	  {
	    tree a0t = TREE_TYPE (gimple_call_arg (call, 0));
	    if (POINTER_TYPE_P (a0t) && CLASS_TYPE_P (TREE_TYPE (a0t))
		&& TYPE_NAME (TREE_TYPE (a0t))
		&& DECL_NAME (TYPE_NAME (TREE_TYPE (a0t)))
		&& strstr (IDENTIFIER_POINTER
			     (DECL_NAME (TYPE_NAME (TREE_TYPE (a0t)))),
			   ".Frame"))
	      continue;
	  }

	/* 1. Syntactic bans: std::thread, detach(), std::async without policy,
	      recursive_mutex.  */
	if (DECL_CONSTRUCTOR_P (fn))
	  {
	    tree ctx = DECL_CONTEXT (fn);
	    if (cp_type_is_std_class_p (ctx, "thread"))
	      {
		profiles_diagnostic_at (loc, "std::concurrency",
					"%<std::thread%> is not permitted "
					"under the %<std::concurrency%> "
					"profile; use %<std::jthread%>");
		continue;
	      }
	    if (cp_type_recursive_mutex_p (ctx))
	      {
		profiles_diagnostic_at (loc, "std::concurrency",
					"%qT is not permitted under the "
					"%<std::concurrency%> profile", ctx);
		continue;
	      }
	  }
	if (DECL_IOBJ_MEMBER_FUNCTION_P (fn) && DECL_NAME (fn)
	    && strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)), "detach") == 0
	    && (cp_type_is_std_class_p (DECL_CONTEXT (fn), "thread")
		|| cp_type_is_std_class_p (DECL_CONTEXT (fn), "jthread")))
	  {
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "%<detach()%> is not permitted under the "
				    "%<std::concurrency%> profile");
	    continue;
	  }
	if (cp_decl_is_std_named_p (fn, "async")
	    && gimple_call_num_args (call) >= 1)
	  {
	    tree a0t = TYPE_MAIN_VARIANT (TREE_TYPE (gimple_call_arg (call, 0)));
	    bool has_launch = TREE_CODE (a0t) == ENUMERAL_TYPE
			      && TYPE_NAME (a0t) && DECL_NAME (TYPE_NAME (a0t))
			      && strcmp (IDENTIFIER_POINTER
					   (DECL_NAME (TYPE_NAME (a0t))),
					 "launch") == 0;
	    if (!has_launch)
	      profiles_diagnostic_at (loc, "std::concurrency",
				      "%<std::async%> must be called with an "
				      "explicit %<std::launch%> policy under "
				      "the %<std::concurrency%> profile");
	  }

	/* 2. Standard spawn points.  */
	bool is_jthread_ctor = false;
	if (cp_is_std_spawn_call_p (call, &is_jthread_ctor))
	  {
	    tree scoped_jt = NULL_TREE;
	    if (is_jthread_ctor && gimple_call_num_args (call) >= 1)
	      {
		tree cand = cp_underlying_decl (gimple_call_arg (call, 0));
		if (cand && VAR_P (cand) && !is_global_var (cand)
		    && !DECL_ARTIFICIAL (cand))
		  scoped_jt = cand;
	      }
	    unsigned start_arg = is_jthread_ctor ? 1 : 0;
	    tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fn));
	    if (is_jthread_ctor && arg_type)
	      arg_type = TREE_CHAIN (arg_type);
	    for (unsigned i = start_arg; i < gimple_call_num_args (call); ++i,
		 arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	      {
		tree a = gimple_call_arg (call, i);
		if (i == 0 && cp_is_std_execution_policy_p (TREE_TYPE (a)))
		  continue;
		if (i == 0 && cp_decl_is_std_named_p (fn, "async")
		    && TREE_CODE (TREE_TYPE (a)) == ENUMERAL_TYPE)
		  continue;
		if (i == 0 && cp_decl_is_std_named_p (fn, "call_once"))
		  continue;
		/* For parallel algorithms, skip iterator args and check the
		   callable argument (last/lambda arg).  */
		if (cp_in_std_namespace_p (fn) && !is_jthread_ctor
		    && !cp_decl_is_std_named_p (fn, "async")
		    && !cp_decl_is_std_named_p (fn, "call_once"))
		  {
		    tree at = TREE_TYPE (a);
		    if (POINTER_TYPE_P (at) || TYPE_REF_P (at))
		      at = TREE_TYPE (at);
		    if (!CLASS_TYPE_P (at)
			|| !LAMBDA_TYPE_P (TYPE_MAIN_VARIANT (at)))
		      continue;
		  }
		tree ptype
		  = (arg_type && TREE_VALUE (arg_type) != void_type_node)
		    ? TREE_VALUE (arg_type) : NULL_TREE;
		cp_check_crossing_arg (a, ptype, stmt, fun->decl, scoped_jt,
				       &handoffs);
	      }
	    continue;
	  }

	/* 3. Declared [[cross_thread]] parameters & external dominion calls.  */
	bool is_member = DECL_IOBJ_MEMBER_FUNCTION_P (fn);
	bool outside = cp_callee_outside_dominion_p (fn);
	tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fn));
	if (is_member && arg_type)
	  arg_type = TREE_CHAIN (arg_type);
	unsigned first = is_member ? 1 : 0;
	for (unsigned i = first; i < gimple_call_num_args (call); ++i,
	     arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	  {
	    unsigned pos = is_member ? i : (i + 1);
	    tree ptype = (arg_type && TREE_VALUE (arg_type) != void_type_node)
			 ? TREE_VALUE (arg_type) : NULL_TREE;
	    bool is_cross
	      = profiles_concurrency_param_attr_p (fn, pos, "cross_thread");
	    bool is_conf
	      = profiles_concurrency_param_attr_p (fn, pos, "confined");
	    if (is_cross)
	      {
		cp_check_crossing_arg (gimple_call_arg (call, i), ptype, stmt,
				       fun->decl, NULL_TREE, &handoffs);
		continue;
	      }
	    if (outside && !is_conf && ptype)
	      {
		bool ptr_ref = POINTER_TYPE_P (ptype) || TYPE_REF_P (ptype);
		bool callable
		  = CLASS_TYPE_P (TYPE_MAIN_VARIANT (ptr_ref ? TREE_TYPE (ptype)
							     : ptype))
		    && (LAMBDA_TYPE_P (TYPE_MAIN_VARIANT
					 (ptr_ref ? TREE_TYPE (ptype) : ptype))
			|| cp_type_is_std_class_p (ptr_ref ? TREE_TYPE (ptype)
							   : ptype, "function")
			|| cp_type_is_std_class_p (ptr_ref ? TREE_TYPE (ptype)
							   : ptype,
						   "move_only_function"));
		if (ptr_ref || callable)
		  cp_check_crossing_arg (gimple_call_arg (call, i), ptype, stmt,
					 fun->decl, NULL_TREE, &handoffs);
	      }
	  }
      }

  /* 4. Check scoped jthread handoffs (Paper B §4.4).  */
  if (!handoffs.is_empty ())
    cp_check_scoped_jthread_handoffs (fun, handoffs);
}

/* -------------------------------------------------------------------------
   Paper C: Locking, RAII Ownership Dataflow, Guard Guarantees, Condition
   Variables, Unknown Code, Lock Ordering, and Locking Disciplines
   ------------------------------------------------------------------------- */

enum cp_guard_mode
{
  CGM_NONE = 0,
  CGM_EXISTENCE = 1,
  CGM_SHARED = 2,
  CGM_UNIQUE = 3
};

struct cp_guard_key
{
  tree decl;     /* FIELD_DECL or VAR_DECL of the guard (or NULL for global RCU).  */
  tree receiver; /* Enclosing object decl for FIELD_DECL (e.g. 'this' or 'a'), or NULL.  */
  bool is_rcu_domain;

  bool operator== (const cp_guard_key &o) const
  {
    if (is_rcu_domain || o.is_rcu_domain)
      return is_rcu_domain && o.is_rcu_domain && decl == o.decl;
    if (decl != o.decl)
      return false;
    if (receiver == o.receiver)
      return true;
    return !receiver || !o.receiver;
  }
};

struct cp_lock_entry
{
  tree lock_var;              /* Local/param lock-object VAR_DECL/PARM_DECL, or NULL for [[requires_lock]].  */
  cp_guard_key guard;
  cp_guard_mode mode;
  bool conditional;           /* true if try_to_lock / timed / unannotated return until tested.  */
};

/* Resolve an identifier name GNAME (from [[guarded_by(m)]], [[requires_lock(m)]],
   [[acquired_after(m)]]) in the context of FNDECL / CLASS_TYPE.  */

static tree
cp_resolve_guard_name (const char *gname, tree cls, tree fndecl)
{
  if (!gname)
    return NULL_TREE;
  /* Handle dotted name like "a.m" -> look up field "m" in type of param "a".  */
  if (const char *dot = strchr (gname, '.'))
    {
      size_t plen = (size_t) (dot - gname);
      const char *fname = dot + 1;
      if (fndecl)
	for (tree p = DECL_ARGUMENTS (fndecl); p; p = DECL_CHAIN (p))
	  if (DECL_NAME (p)
	      && strlen (IDENTIFIER_POINTER (DECL_NAME (p))) == plen
	      && strncmp (IDENTIFIER_POINTER (DECL_NAME (p)), gname, plen) == 0)
	    {
	      tree pt = TREE_TYPE (p);
	      if (TYPE_REF_P (pt) || POINTER_TYPE_P (pt))
		pt = TREE_TYPE (pt);
	      pt = TYPE_MAIN_VARIANT (pt);
	      if (CLASS_TYPE_P (pt))
		for (tree f = TYPE_FIELDS (pt); f; f = DECL_CHAIN (f))
		  if (TREE_CODE (f) == FIELD_DECL && DECL_NAME (f)
		      && strcmp (IDENTIFIER_POINTER (DECL_NAME (f)), fname) == 0)
		    return f;
	    }
    }
  if (cls && CLASS_TYPE_P (cls))
    for (tree f = TYPE_FIELDS (cls); f; f = DECL_CHAIN (f))
      if ((TREE_CODE (f) == FIELD_DECL || VAR_P (f)) && DECL_NAME (f)
	  && strcmp (IDENTIFIER_POINTER (DECL_NAME (f)), gname) == 0)
	return f;
  if (fndecl && DECL_CLASS_SCOPE_P (fndecl))
    {
      tree c = DECL_CONTEXT (fndecl);
      for (tree f = TYPE_FIELDS (c); f; f = DECL_CHAIN (f))
	if ((TREE_CODE (f) == FIELD_DECL || VAR_P (f)) && DECL_NAME (f)
	    && strcmp (IDENTIFIER_POINTER (DECL_NAME (f)), gname) == 0)
	  return f;
    }
  /* Check global namespace variables recorded in cp_guards_attr_vars or lookup.  */
  tree id = get_identifier (gname);
  tree found = lookup_qualified_name (global_namespace, id);
  if (found && found != error_mark_node && VAR_P (found))
    return found;
  return NULL_TREE;
}

/* Extract the guard key for a guard expression passed to a lock constructor
   (e.g. &m, &this->m, &a.m, or rcu_default_domain()).  */

static bool
cp_extract_guard_key (tree expr, cp_guard_key *out, int depth = 0)
{
  if (!expr || depth > 8)
    return false;
  STRIP_NOPS (expr);
  if (TREE_CODE (expr) == ADDR_EXPR)
    return cp_extract_guard_key (TREE_OPERAND (expr, 0), out, depth + 1);
  if (TREE_CODE (expr) == COMPONENT_REF)
    {
      tree field = TREE_OPERAND (expr, 1);
      if (TREE_CODE (field) == FIELD_DECL)
	{
	  tree base = TREE_OPERAND (expr, 0);
	  if (TREE_CODE (base) == MEM_REF || TREE_CODE (base) == INDIRECT_REF)
	    base = TREE_OPERAND (base, 0);
	  tree recv = cp_underlying_decl (base);
	  out->decl = field;
	  out->receiver = recv;
	  out->is_rcu_domain = cp_type_is_std_class_p (TREE_TYPE (field),
						       "rcu_domain");
	  return true;
	}
    }
  if (VAR_P (expr) || TREE_CODE (expr) == PARM_DECL)
    {
      tree t = TREE_TYPE (expr);
      if (TYPE_REF_P (t) || POINTER_TYPE_P (t))
	t = TREE_TYPE (t);
      out->decl = expr;
      out->receiver = NULL_TREE;
      out->is_rcu_domain = cp_type_is_std_class_p (t, "rcu_domain");
      return true;
    }
  if (TREE_CODE (expr) == SSA_NAME)
    {
      if (SSA_NAME_IS_DEFAULT_DEF (expr))
	{
	  tree v = SSA_NAME_VAR (expr);
	  if (v)
	    return cp_extract_guard_key (v, out, depth + 1);
	  return false;
	}
      gimple *def = SSA_NAME_DEF_STMT (expr);
      if (is_gimple_assign (def) && gimple_assign_single_p (def))
	return cp_extract_guard_key (gimple_assign_rhs1 (def), out, depth + 1);
      if (gcall *c = dyn_cast<gcall *> (def))
	{
	  tree fn = gimple_call_fndecl (c);
	  if (fn && cp_decl_is_std_named_p (fn, "rcu_default_domain"))
	    {
	      out->decl = NULL_TREE;
	      out->receiver = NULL_TREE;
	      out->is_rcu_domain = true;
	      return true;
	    }
	}
    }
  return false;
}

/* Return the guard decl protecting ACCESS_EXPR (if any), setting GUARD_OUT.  */

static bool
cp_access_guard_key (tree access_expr, tree fndecl, cp_guard_key *guard_out,
		     tree *guarded_decl_out)
{
  if (!access_expr)
    return false;
  tree cur = access_expr;
  while (TREE_CODE (cur) == ARRAY_REF || TREE_CODE (cur) == BIT_FIELD_REF
	 || TREE_CODE (cur) == VIEW_CONVERT_EXPR)
    cur = TREE_OPERAND (cur, 0);

  if (TREE_CODE (cur) == COMPONENT_REF)
    {
      tree field = TREE_OPERAND (cur, 1);
      tree obj = TREE_OPERAND (cur, 0);
      tree cls = TYPE_MAIN_VARIANT (TREE_TYPE (obj));
      tree base = obj;
      if (TREE_CODE (base) == MEM_REF || TREE_CODE (base) == INDIRECT_REF)
	base = TREE_OPERAND (base, 0);
      tree recv = cp_underlying_decl (base);
      if (TREE_CODE (field) == FIELD_DECL)
	{
	  if (tree gb = lookup_attribute ("guarded_by", DECL_ATTRIBUTES (field)))
	    if (TREE_VALUE (gb) && TREE_VALUE (TREE_VALUE (gb)))
	      {
		const char *gn
		  = IDENTIFIER_POINTER (TREE_VALUE (TREE_VALUE (gb)));
		tree gdecl = cp_resolve_guard_name (gn, cls, fndecl);
		if (gdecl)
		  {
		    guard_out->decl = gdecl;
		    guard_out->receiver
		      = (TREE_CODE (gdecl) == FIELD_DECL) ? recv : NULL_TREE;
		    guard_out->is_rcu_domain
		      = cp_type_is_std_class_p (TREE_TYPE (gdecl), "rcu_domain");
		    *guarded_decl_out = field;
		    return true;
		  }
	      }
	  if (CLASS_TYPE_P (cls) && DECL_NAME (field))
	    {
	      const char *fn = IDENTIFIER_POINTER (DECL_NAME (field));
	      for (tree f = TYPE_FIELDS (cls); f; f = DECL_CHAIN (f))
		if (TREE_CODE (f) == FIELD_DECL)
		  if (tree g = lookup_attribute ("guards", DECL_ATTRIBUTES (f)))
		    for (tree e = TREE_VALUE (g); e; e = TREE_CHAIN (e))
		      if (TREE_VALUE (e)
			  && strcmp (IDENTIFIER_POINTER (TREE_VALUE (e)), fn)
			     == 0)
			{
			  guard_out->decl = f;
			  guard_out->receiver = recv;
			  guard_out->is_rcu_domain
			    = cp_type_is_std_class_p (TREE_TYPE (f),
						      "rcu_domain");
			  *guarded_decl_out = field;
			  return true;
			}
	    }
	}
      /* Check enclosing object too (e.g. a.log.push_back where log is guarded).  */
      if (cp_access_guard_key (obj, fndecl, guard_out, guarded_decl_out))
	return true;
    }

  if (VAR_P (cur))
    {
      if (tree gb = lookup_attribute ("guarded_by", DECL_ATTRIBUTES (cur)))
	if (TREE_VALUE (gb) && TREE_VALUE (TREE_VALUE (gb)))
	  {
	    const char *gn = IDENTIFIER_POINTER (TREE_VALUE (TREE_VALUE (gb)));
	    tree gdecl = cp_resolve_guard_name (gn, NULL_TREE, fndecl);
	    if (gdecl)
	      {
		guard_out->decl = gdecl;
		guard_out->receiver = NULL_TREE;
		guard_out->is_rcu_domain
		  = cp_type_is_std_class_p (TREE_TYPE (gdecl), "rcu_domain");
		*guarded_decl_out = cur;
		return true;
	      }
	  }
      if (DECL_NAME (cur))
	{
	  const char *vn = IDENTIFIER_POINTER (DECL_NAME (cur));
	  tree ctx = DECL_CONTEXT (cur);
	  for (tree gvar : cp_guards_attr_vars)
	    {
	      if (DECL_CONTEXT (gvar) != ctx)
		continue;
	      if (tree g = lookup_attribute ("guards", DECL_ATTRIBUTES (gvar)))
		for (tree e = TREE_VALUE (g); e; e = TREE_CHAIN (e))
		  if (TREE_VALUE (e)
		      && strcmp (IDENTIFIER_POINTER (TREE_VALUE (e)), vn) == 0)
		    {
		      guard_out->decl = gvar;
		      guard_out->receiver = NULL_TREE;
		      guard_out->is_rcu_domain
			= cp_type_is_std_class_p (TREE_TYPE (gvar),
						  "rcu_domain");
		      *guarded_decl_out = cur;
		      return true;
		    }
	    }
	}
    }
  return false;
}

static cp_guard_mode
cp_held_mode_for (const vec<cp_lock_entry> &state, const cp_guard_key &key)
{
  cp_guard_mode best = CGM_NONE;
  for (unsigned i = 0; i < state.length (); ++i)
    if (!state[i].conditional && state[i].guard == key
	&& state[i].mode > best)
      best = state[i].mode;
  return best;
}

static bool
cp_any_guard_held_p (const vec<cp_lock_entry> &state,
		     bool *any_shared_or_exist_out = NULL)
{
  bool any = false;
  bool se = false;
  for (unsigned i = 0; i < state.length (); ++i)
    if (!state[i].conditional && state[i].mode != CGM_NONE)
      {
	any = true;
	if (state[i].mode == CGM_SHARED || state[i].mode == CGM_EXISTENCE)
	  se = true;
      }
  if (any_shared_or_exist_out)
    *any_shared_or_exist_out = se;
  return any;
}

static unsigned
cp_held_mutex_count (const vec<cp_lock_entry> &state)
{
  unsigned n = 0;
  for (unsigned i = 0; i < state.length (); ++i)
    if (!state[i].conditional && state[i].mode != CGM_NONE
	&& !state[i].guard.is_rcu_domain)
      ++n;
  return n;
}

/* True if guard B is declared [[acquired_after(A)]] (transitively).  */

static bool
cp_guard_acquired_after_p (tree b, tree a, tree fndecl, int depth = 0)
{
  if (!b || !a || depth > 8)
    return false;
  tree cls = (TREE_CODE (b) == FIELD_DECL) ? DECL_CONTEXT (b) : NULL_TREE;
  for (tree attr = lookup_attribute ("acquired_after", DECL_ATTRIBUTES (b));
       attr; attr = lookup_attribute ("acquired_after", TREE_CHAIN (attr)))
    for (tree e = TREE_VALUE (attr); e; e = TREE_CHAIN (e))
      if (TREE_VALUE (e))
	{
	  tree prev = cp_resolve_guard_name
			(IDENTIFIER_POINTER (TREE_VALUE (e)), cls, fndecl);
	  if (prev == a)
	    return true;
	  if (prev && cp_guard_acquired_after_p (prev, a, fndecl, depth + 1))
	    return true;
	}
  return false;
}

static bool
cp_is_waiting_call_p (gcall *call, tree fn)
{
  if (!fn)
    return true;
  if (profiles_concurrency_fn_attr (fn, "lock_free"))
    return false;
  if (DECL_CONSTRUCTOR_P (fn))
    {
      tree ctx = DECL_CONTEXT (fn);
      if (cp_type_lock_object_p (ctx))
	{
	  /* try_to_lock does not wait; unconditional mutex lock does.  */
	  for (unsigned i = 1; i < gimple_call_num_args (call); ++i)
	    {
	      tree at = TREE_TYPE (gimple_call_arg (call, i));
	      if (TYPE_REF_P (at) || POINTER_TYPE_P (at))
		at = TREE_TYPE (at);
	      if (cp_type_is_std_class_p (at, "try_to_lock_t")
		  || cp_type_is_std_class_p (at, "adopt_lock_t")
		  || cp_type_is_std_class_p (at, "rcu_domain"))
		return false;
	    }
	  if (gimple_call_num_args (call) >= 2)
	    {
	      tree a1 = TREE_TYPE (gimple_call_arg (call, 1));
	      if (TYPE_REF_P (a1) || POINTER_TYPE_P (a1))
		a1 = TREE_TYPE (a1);
	      if (cp_type_lock_object_p (a1))
		return false; /* Move ctor does not wait.  */
	      return true;
	    }
	}
      return false;
    }
  if (DECL_DESTRUCTOR_P (fn))
    return cp_type_is_std_class_p (DECL_CONTEXT (fn), "jthread");
  if (DECL_NAME (fn))
    {
      const char *id = IDENTIFIER_POINTER (DECL_NAME (fn));
      if (cp_in_std_namespace_p (fn))
	{
	  tree ctx = DECL_CLASS_SCOPE_P (fn) ? DECL_CONTEXT (fn) : NULL_TREE;
	  if (ctx
	      && (cp_type_is_std_class_p (ctx, "condition_variable")
		  || cp_type_is_std_class_p (ctx, "condition_variable_any")
		  || cp_type_is_std_class_p (ctx, "latch")
		  || cp_type_is_std_class_p (ctx, "barrier")
		  || cp_type_is_std_class_p (ctx, "future")
		  || cp_type_is_std_class_p (ctx, "shared_future")
		  || cp_type_is_std_class_p (ctx, "atomic"))
	      && (strcmp (id, "wait") == 0 || strcmp (id, "wait_for") == 0
		  || strcmp (id, "wait_until") == 0
		  || strcmp (id, "arrive_and_wait") == 0
		  || strcmp (id, "get") == 0))
	    return true;
	  if (ctx && cp_type_is_std_class_p (ctx, "counting_semaphore")
	      && strcmp (id, "acquire") == 0)
	    return true;
	  if (ctx
	      && (cp_type_is_std_class_p (ctx, "jthread")
		  || cp_type_is_std_class_p (ctx, "thread"))
	      && strcmp (id, "join") == 0)
	    return true;
	  return false;
	}
    }
  if (fndecl_built_in_p (fn) || DECL_ARTIFICIAL (fn))
    return false;
  /* Non-stdlib function not declared [[lock_free]] may wait.  */
  return true;
}

static bool
cp_is_direct_mutex_method_p (tree fn)
{
  if (!fn || !DECL_IOBJ_MEMBER_FUNCTION_P (fn)
      || DECL_CONSTRUCTOR_P (fn) || DECL_DESTRUCTOR_P (fn)
      || !DECL_NAME (fn))
    return false;
  if (!cp_type_mutex_types_p (DECL_CONTEXT (fn)))
    return false;
  const char *id = IDENTIFIER_POINTER (DECL_NAME (fn));
  return strcmp (id, "lock") == 0 || strcmp (id, "unlock") == 0
	 || strcmp (id, "try_lock") == 0 || strcmp (id, "try_lock_for") == 0
	 || strcmp (id, "try_lock_until") == 0
	 || strcmp (id, "lock_shared") == 0
	 || strcmp (id, "unlock_shared") == 0
	 || strcmp (id, "try_lock_shared") == 0
	 || strcmp (id, "try_lock_shared_for") == 0
	 || strcmp (id, "try_lock_shared_until") == 0;
}

static bool
cp_is_forbidden_lock_obj_method_p (tree fn)
{
  if (!fn || !DECL_IOBJ_MEMBER_FUNCTION_P (fn)
      || DECL_CONSTRUCTOR_P (fn) || DECL_DESTRUCTOR_P (fn)
      || !DECL_NAME (fn))
    return false;
  if (!cp_type_lock_object_p (DECL_CONTEXT (fn)))
    return false;
  const char *id = IDENTIFIER_POINTER (DECL_NAME (fn));
  return strcmp (id, "lock") == 0 || strcmp (id, "unlock") == 0
	 || strcmp (id, "release") == 0 || strcmp (id, "try_lock") == 0
	 || strcmp (id, "try_lock_for") == 0
	 || strcmp (id, "try_lock_until") == 0;
}

static cp_guard_mode
cp_parse_acquires_mode (tree attr)
{
  if (!attr || !TREE_VALUE (attr) || !TREE_VALUE (TREE_VALUE (attr)))
    return CGM_UNIQUE;
  const char *k = IDENTIFIER_POINTER (TREE_VALUE (TREE_VALUE (attr)));
  if (strcmp (k, "shared") == 0)
    return CGM_SHARED;
  if (strcmp (k, "existence") == 0)
    return CGM_EXISTENCE;
  return CGM_UNIQUE;
}

static bool
cp_state_equal_p (const vec<cp_lock_entry> &a, const vec<cp_lock_entry> &b)
{
  if (a.length () != b.length ())
    return false;
  for (unsigned i = 0; i < a.length (); ++i)
    if (a[i].lock_var != b[i].lock_var || !(a[i].guard == b[i].guard)
	|| a[i].mode != b[i].mode || a[i].conditional != b[i].conditional)
      return false;
  return true;
}

static void
cp_remove_lock_var (vec<cp_lock_entry> *state, tree lk_var)
{
  for (unsigned i = state->length (); i > 0; --i)
    if ((*state)[i - 1].lock_var == lk_var)
      state->unordered_remove (i - 1);
}

static bool
cp_any_rcu_domain_held_p (const vec<cp_lock_entry> &state)
{
  for (unsigned i = 0; i < state.length (); ++i)
    if (!state[i].conditional && state[i].guard.is_rcu_domain
	&& state[i].mode >= CGM_EXISTENCE)
      return true;
  return false;
}

static bool
cp_any_unique_guard_held_p (const vec<cp_lock_entry> &state)
{
  for (unsigned i = 0; i < state.length (); ++i)
    if (!state[i].conditional && state[i].mode == CGM_UNIQUE)
      return true;
  return false;
}

/* Paper D §3: check accesses through a pointer to a std::rcu_obj_base-derived
   object (e.g. n->key, n->next under RCU read-side critical section).  */

static void
cp_check_rcu_obj_access (tree expr, bool write_p,
			 const vec<cp_lock_entry> &state,
			 gimple *stmt, tree fndecl)
{
  if (!expr)
    return;
  tree cur = expr;
  tree field = NULL_TREE;
  while (TREE_CODE (cur) == COMPONENT_REF || TREE_CODE (cur) == ARRAY_REF
	 || TREE_CODE (cur) == BIT_FIELD_REF
	 || TREE_CODE (cur) == VIEW_CONVERT_EXPR)
    {
      if (TREE_CODE (cur) == COMPONENT_REF && !field)
	field = TREE_OPERAND (cur, 1);
      cur = TREE_OPERAND (cur, 0);
    }
  if (TREE_CODE (cur) != MEM_REF && TREE_CODE (cur) != INDIRECT_REF)
    return;
  tree obj_t = TREE_TYPE (cur);
  if (!cp_type_derives_from_std_p (obj_t, "rcu_obj_base"))
    return;
  if ((DECL_CONSTRUCTOR_P (fndecl) || DECL_DESTRUCTOR_P (fndecl))
      && cp_underlying_decl (TREE_OPERAND (cur, 0)) == DECL_ARGUMENTS (fndecl))
    return;

  location_t loc = gimple_location (stmt);
  if (profiles_diagnostic_exempt_p (loc, fndecl, "std::concurrency"))
    return;

  /* Inside an updater holding a unique guard, writes/reads are permitted.  */
  if (cp_any_unique_guard_held_p (state))
    return;

  if (!cp_any_rcu_domain_held_p (state))
    {
      if (field)
	profiles_diagnostic_at (loc, "std::concurrency",
				"accessing %qD of RCU-protected object %qT "
				"outside an RCU read-side critical section, "
				"not permitted under the %<std::concurrency%> "
				"profile", field, TYPE_MAIN_VARIANT (obj_t));
      else
	profiles_diagnostic_at (loc, "std::concurrency",
				"accessing RCU-protected object %qT outside "
				"an RCU read-side critical section, not "
				"permitted under the %<std::concurrency%> "
				"profile", TYPE_MAIN_VARIANT (obj_t));
      return;
    }

  /* Inside an RCU existence section: only reads of const or atomic subobjects
     are permitted (Paper C §3.1, Paper D §3).  */
  tree access_t = field ? TREE_TYPE (field) : TREE_TYPE (expr);
  if (write_p)
    {
      if (field)
	profiles_diagnostic_at (loc, "std::concurrency",
				"modifying %qD of RCU-protected object under "
				"an %<existence%> guard is not permitted under "
				"the %<std::concurrency%> profile", field);
      else
	profiles_diagnostic_at (loc, "std::concurrency",
				"modifying RCU-protected object under an "
				"%<existence%> guard is not permitted under "
				"the %<std::concurrency%> profile");
      return;
    }
  if (!CP_TYPE_CONST_P (access_t) && !cp_type_atomic_p (access_t))
    {
      if (field)
	profiles_diagnostic_at (loc, "std::concurrency",
				"reading non-const, non-atomic member %qD of "
				"RCU-protected object under an %<existence%> "
				"guard is not permitted under the "
				"%<std::concurrency%> profile", field);
      else
	profiles_diagnostic_at (loc, "std::concurrency",
				"reading non-const, non-atomic RCU-protected "
				"object under an %<existence%> guard is not "
				"permitted under the %<std::concurrency%> "
				"profile");
    }
}

/* Paper D §2: enforce memory_order_seq_cst on atomic operations & fences.  */

static void
cp_check_memory_order_call (gcall *call, tree fn, location_t loc)
{
  if (!fn || !cp_in_std_namespace_p (fn))
    return;
  bool is_atomic_op = false;
  if (DECL_IOBJ_MEMBER_FUNCTION_P (fn) && cp_type_atomic_p (DECL_CONTEXT (fn)))
    is_atomic_op = true;
  else if (cp_decl_is_std_named_p (fn, "atomic_thread_fence")
	   || cp_decl_is_std_named_p (fn, "atomic_signal_fence")
	   || (DECL_NAME (fn)
	       && strncmp (IDENTIFIER_POINTER (DECL_NAME (fn)), "atomic_", 7)
		  == 0))
    is_atomic_op = true;
  if (!is_atomic_op)
    return;

  for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
    {
      tree arg = gimple_call_arg (call, i);
      tree at = TYPE_MAIN_VARIANT (TREE_TYPE (arg));
      if (TREE_CODE (at) != ENUMERAL_TYPE || !TYPE_NAME (at)
	  || !DECL_NAME (TYPE_NAME (at)))
	continue;
      if (strcmp (IDENTIFIER_POINTER (DECL_NAME (TYPE_NAME (at))),
		  "memory_order") != 0)
	continue;
      /* std::memory_order::seq_cst == 5 in libstdc++ bits/atomic_base.h.  */
      if (TREE_CODE (arg) != INTEGER_CST || tree_to_shwi (arg) != 5)
	profiles_diagnostic_at (loc, "std::concurrency",
				"atomic operation uses a memory order other "
				"than %<memory_order_seq_cst%>, not permitted "
				"under the %<std::concurrency%> profile "
				"without suppression");
    }
}

/* Check whether an access to EXPR (WRITE_P = true for modification) violates
   its guard requirement under STATE.  */

static void
cp_check_guarded_access (tree expr, bool write_p,
			 const vec<cp_lock_entry> &state,
			 gimple *stmt, tree fndecl)
{
  if (!expr)
    return;
  cp_check_rcu_obj_access (expr, write_p, state, stmt, fndecl);
  cp_guard_key gkey;
  tree gdecl = NULL_TREE;
  if (!cp_access_guard_key (expr, fndecl, &gkey, &gdecl))
    return;
  /* Inside a class's own ctor or dtor, accessing this->member is thread-confined
     (Paper C §5 p. 15).  */
  if ((DECL_CONSTRUCTOR_P (fndecl) || DECL_DESTRUCTOR_P (fndecl))
      && TREE_CODE (gdecl) == FIELD_DECL
      && gkey.receiver && TREE_CODE (gkey.receiver) == PARM_DECL
      && DECL_NAME (gkey.receiver) == this_identifier)
    return;

  location_t loc = gimple_location (stmt);
  if (profiles_diagnostic_exempt_p (loc, fndecl, "std::concurrency"))
    return;

  cp_guard_mode held = cp_held_mode_for (state, gkey);
  if (write_p)
    {
      if (held == CGM_UNIQUE)
	return;
      if (held == CGM_SHARED || held == CGM_EXISTENCE)
	profiles_diagnostic_at (loc, "std::concurrency",
				"modifying %qD requires a %<unique%> guard on "
				"%qD (currently held in %s mode), under the "
				"%<std::concurrency%> profile",
				gdecl, gkey.decl,
				held == CGM_SHARED ? "shared" : "existence");
      else
	profiles_diagnostic_at (loc, "std::concurrency",
				"accessing guarded object %qD without holding "
				"%qD, not permitted under the "
				"%<std::concurrency%> profile",
				gdecl, gkey.decl);
      return;
    }

  /* Read access.  */
  if (held == CGM_UNIQUE || held == CGM_SHARED)
    return;
  /* Paper D §3 dual-guarded atomic: std::atomic<Node*> head guarded by updater
     mutex is readable under an RCU existence guard!  */
  if (cp_type_atomic_p (TREE_TYPE (expr)) && cp_any_rcu_domain_held_p (state))
    return;
  if (held == CGM_EXISTENCE)
    {
      tree at = TREE_TYPE (expr);
      if (CP_TYPE_CONST_P (at) || cp_type_atomic_p (at))
	return;
      profiles_diagnostic_at (loc, "std::concurrency",
			      "reading non-const, non-atomic %qD under an "
			      "%<existence%> guard is not permitted under the "
			      "%<std::concurrency%> profile", gdecl);
      return;
    }
  profiles_diagnostic_at (loc, "std::concurrency",
			  "accessing guarded object %qD without holding %qD, "
			  "not permitted under the %<std::concurrency%> "
			  "profile", gdecl, gkey.decl);
}

/* Check lock acquisition against locking discipline & [[acquired_after]].  */

static void
cp_check_acquire_discipline (const cp_guard_key &new_g,
			     const vec<cp_lock_entry> &state,
			     location_t loc, tree fndecl)
{
  profiles_locking_discipline disc = profiles_get_locking_discipline ();
  if (!new_g.is_rcu_domain)
    {
      if (disc == PLD_NONE)
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "locking primitives are not permitted under "
				  "%<std::concurrency(locking: none)%>");
	  return;
	}
      if (disc == PLD_PARTITIONED && new_g.decl && DECL_LANG_SPECIFIC (new_g.decl)
	  && DECL_MODULE_IMPORT_P (new_g.decl))
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "acquiring lock %qD declared in another "
				  "module is not permitted under "
				  "%<std::concurrency(locking: partitioned)%>",
				  new_g.decl);
	  return;
	}
      if (disc == PLD_ONE_AT_A_TIME && cp_held_mutex_count (state) >= 1)
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "holding more than one mutex simultaneously "
				  "is not permitted under "
				  "%<std::concurrency(locking: one_at_a_time)%>");
	  return;
	}
      if (disc != PLD_DYNAMIC && new_g.decl)
	for (unsigned i = 0; i < state.length (); ++i)
	  {
	    if (state[i].conditional || state[i].mode == CGM_NONE
		|| state[i].guard.is_rcu_domain || !state[i].guard.decl)
	      continue;
	    tree held_d = state[i].guard.decl;
	    if (held_d == new_g.decl)
	      continue;
	    if (cp_guard_acquired_after_p (held_d, new_g.decl, fndecl))
	      profiles_diagnostic_at (loc, "std::concurrency",
				      "lock order violated: %qD acquired while "
				      "%qD (%<[[acquired_after]]%>) is already "
				      "held, under the %<std::concurrency%> "
				      "profile", new_g.decl, held_d);
	    else if (disc == PLD_HIERARCHY
		     && !cp_guard_acquired_after_p (new_g.decl, held_d, fndecl))
	      profiles_diagnostic_at (loc, "std::concurrency",
				      "acquiring %qD while %qD is held without "
				      "a declared %<[[acquired_after]]%> order "
				      "under %<std::concurrency(locking: "
				      "hierarchy)%>", new_g.decl, held_d);
	  }
    }
}

/* Step STATE across one GIMPLE statement STMT.  When CHECK_P is true, emit
   diagnostics for violations at STMT.  Returns the lock_var (if any) whose
   owns_lock() / operator bool() test result is stored in a GIMPLE_COND
   operand (tracked in COND_LOCK_MAP).  */

static void
cp_locking_step (gimple *stmt, vec<cp_lock_entry> *state,
		 hash_map<tree, tree> *cond_lock_map,
		 tree fndecl, bool check_p, bool fn_is_lockless,
		 bool fn_is_lock_free)
{
  location_t loc = gimple_location (stmt);
  bool exempt = !check_p
		|| profiles_diagnostic_exempt_p (loc, fndecl,
						 "std::concurrency");

  /* Clobber / end-of-lifetime releases any lock held by that var.  */
  if (gimple_clobber_p (stmt) && is_gimple_assign (stmt))
    {
      tree lk = cp_lock_var_id (gimple_assign_lhs (stmt));
      if (lk)
	cp_remove_lock_var (state, lk);
      return;
    }

  /* Plain GIMPLE assignment: check guarded LHS write and RHS read.  */
  if (is_gimple_assign (stmt))
    {
      tree lhs = gimple_assign_lhs (stmt);
      if (!exempt)
	cp_check_guarded_access (lhs, /*write_p=*/true, *state, stmt, fndecl);
      for (unsigned i = 1; i < gimple_num_ops (stmt); ++i)
	{
	  tree op = gimple_op (stmt, i);
	  if (!op)
	    continue;
	  if (TREE_CODE (op) == ADDR_EXPR)
	    {
	      tree inner = TREE_OPERAND (op, 0);
	      /* Taking &obj.atomic_field into a temporary SSA pointer before
		 calling atomic::load() is not itself a write; writes/reads are
		 checked at the atomic member call (or if atomic, read-only!).  */
	      bool mut_ref = !CP_TYPE_CONST_P (TREE_TYPE (inner))
			     && !cp_type_atomic_p (TREE_TYPE (inner));
	      if (!exempt)
		cp_check_guarded_access (inner, mut_ref, *state, stmt, fndecl);
	    }
	  else if (!exempt)
	    cp_check_guarded_access (op, /*write_p=*/false, *state, stmt,
				     fndecl);
	}
      /* Propagate owns_lock() bool SSA copy.  */
      if (gimple_assign_single_p (stmt) && TREE_CODE (lhs) == SSA_NAME)
	if (tree *lk = cond_lock_map->get (gimple_assign_rhs1 (stmt)))
	  cond_lock_map->put (lhs, *lk);
      return;
    }

  gcall *call = dyn_cast<gcall *> (stmt);
  if (!call || gimple_call_internal_p (call))
    return;
  tree fn = gimple_call_fndecl (call);

  /* Paper D §2: check memory_order_seq_cst on atomic ops/fences.  */
  if (!exempt && fn)
    cp_check_memory_order_call (call, fn, loc);

  /* Paper D §5: [[lock_free]] compositional checks (no waiting, only
     [[lock_free]] / lock-free stdlib callees, always-lock-free atomics).  */
  if (!exempt && fn_is_lock_free)
    {
      if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
	  && cp_type_atomic_p (DECL_CONTEXT (fn))
	  && CLASSTYPE_TEMPLATE_INFO (DECL_CONTEXT (fn)))
	{
	  tree ta = INNERMOST_TEMPLATE_ARGS
		      (CLASSTYPE_TI_ARGS (DECL_CONTEXT (fn)));
	  if (TREE_VEC_LENGTH (ta) >= 1 && TYPE_P (TREE_VEC_ELT (ta, 0)))
	    {
	      tree vt = TREE_VEC_ELT (ta, 0);
	      if (COMPLETE_TYPE_P (vt) && TYPE_SIZE_UNIT (vt)
		  && tree_fits_uhwi_p (TYPE_SIZE_UNIT (vt))
		  && tree_to_uhwi (TYPE_SIZE_UNIT (vt)) > 16)
		profiles_diagnostic_at (loc, "std::concurrency",
					"atomic operation on non-lock-free "
					"type %qT is not permitted in a "
					"%<[[lock_free]]%> function under the "
					"%<std::concurrency%> profile", vt);
	    }
	}
      if (!fn)
	profiles_diagnostic_at (loc, "std::concurrency",
				"indirect call is not permitted in a "
				"%<[[lock_free]]%> function under the "
				"%<std::concurrency%> profile");
      else if (DECL_CONSTRUCTOR_P (fn)
	       && cp_type_lock_object_p (DECL_CONTEXT (fn)))
	{ /* Diagnosed by lockless check below.  */ }
      else if (cp_is_waiting_call_p (call, fn))
	profiles_diagnostic_at (loc, "std::concurrency",
				"call to non-%<[[lock_free]]%> or waiting "
				"function %qD is not permitted in a "
				"%<[[lock_free]]%> function under the "
				"%<std::concurrency%> profile", fn);
    }

  /* 1. Direct mutex calls banned (Paper C §3.4).  */
  if (fn && cp_is_direct_mutex_method_p (fn))
    {
      if (!exempt)
	profiles_diagnostic_at (loc, "std::concurrency",
				"direct call to mutex member function %qD is "
				"not permitted under the %<std::concurrency%> "
				"profile; use an RAII lock object", fn);
      return;
    }

  /* 2. Forbidden post-construction lock-object methods (lock/unlock/release).  */
  if (fn && cp_is_forbidden_lock_obj_method_p (fn))
    {
      if (!exempt)
	profiles_diagnostic_at (loc, "std::concurrency",
				"calling %qD on a lock object after "
				"construction is not permitted under the "
				"%<std::concurrency%> profile", fn);
      return;
    }

  /* 3. Lock-object ownership test: owns_lock() / operator bool().  */
  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
      && cp_type_lock_object_p (DECL_CONTEXT (fn)))
    {
      const char *id = DECL_NAME (fn) ? IDENTIFIER_POINTER (DECL_NAME (fn)) : "";
      if (DECL_CONV_FN_P (fn) || strcmp (id, "owns_lock") == 0)
	{
	  tree lhs = gimple_call_lhs (call);
	  tree lk = gimple_call_num_args (call) >= 1
		    ? cp_lock_var_id (gimple_call_arg (call, 0))
		    : NULL_TREE;
	  if (lhs && lk)
	    cond_lock_map->put (lhs, lk);
	  return;
	}
      /* Move-assignment (e.g. lk = {}): reset or transfer lock state.  */
      if (DECL_NAME (fn) == assign_op_identifier
	  && gimple_call_num_args (call) >= 2)
	{
	  tree dst = cp_lock_var_id (gimple_call_arg (call, 0));
	  tree src = cp_lock_var_id (gimple_call_arg (call, 1));
	  if (dst)
	    {
	      cp_remove_lock_var (state, dst);
	      if (src)
		for (unsigned i = 0; i < state->length (); ++i)
		  if ((*state)[i].lock_var == src)
		    {
		      cp_lock_entry moved = (*state)[i];
		      moved.lock_var = dst;
		      state->safe_push (moved);
		    }
	      if (src)
		cp_remove_lock_var (state, src);
	    }
	  return;
	}
    }

  /* 4. Lock-object destructor releases its held guards.  */
  if (fn && DECL_DESTRUCTOR_P (fn) && cp_type_lock_object_p (DECL_CONTEXT (fn)))
    {
      if (gimple_call_num_args (call) >= 1)
	if (tree lk = cp_lock_var_id (gimple_call_arg (call, 0)))
	  cp_remove_lock_var (state, lk);
      return;
    }

  /* 4b. Paper F §5 (CP.52): holding a lock across a co_await suspension point
     (await_suspend) is forbidden!  */
  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn) && DECL_NAME (fn)
      && strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)), "await_suspend") == 0)
    {
      if (!exempt && cp_any_guard_held_p (*state))
	profiles_diagnostic_at (loc, "std::concurrency",
				"holding a lock across a %<co_await%> "
				"suspension point is not permitted under the "
				"%<std::concurrency%> profile");
      return;
    }

  /* 5. Lock-object constructor acquires guard(s).  */
  if (fn && DECL_CONSTRUCTOR_P (fn) && cp_type_lock_object_p (DECL_CONTEXT (fn)))
    {
      tree lk_var = gimple_call_num_args (call) >= 1
		    ? cp_lock_var_id (gimple_call_arg (call, 0))
		    : NULL_TREE;
      tree cls = DECL_CONTEXT (fn);
      bool is_shared_lk = cp_type_is_std_class_p (cls, "shared_lock");

      /* Default ctor (no mutex args): unowned lock object.  */
      if (gimple_call_num_args (call) <= 1)
	return;

      /* Move ctor from another lock object: transfer state.  */
      tree a1t = TREE_TYPE (gimple_call_arg (call, 1));
      if (TYPE_REF_P (a1t) || POINTER_TYPE_P (a1t))
	a1t = TREE_TYPE (a1t);
      if (cp_type_lock_object_p (a1t))
	{
	  tree src = cp_underlying_decl (gimple_call_arg (call, 1));
	  if (lk_var && src)
	    {
	      for (unsigned i = 0; i < state->length (); ++i)
		if ((*state)[i].lock_var == src)
		  {
		    cp_lock_entry e = (*state)[i];
		    e.lock_var = lk_var;
		    state->safe_push (e);
		  }
	      cp_remove_lock_var (state, src);
	    }
	  return;
	}

      /* Unnamed temporary lock object (e.g. std::lock_guard<mutex>{m};),
	 skipping NRVO / return-slot construction in a lock-returning fn.  */
      if (!exempt && lk_var && VAR_P (lk_var) && DECL_ARTIFICIAL (lk_var)
	  && !DECL_NAME (lk_var)
	  && !cp_type_lock_object_p (TREE_TYPE (TREE_TYPE (fndecl))))
	profiles_diagnostic_at (loc, "std::concurrency",
				"unnamed lock object is destroyed immediately "
				"and not permitted under the "
				"%<std::concurrency%> profile");

      /* Check for defer_lock / try_to_lock / timed constructors.  */
      bool is_cond = false;
      for (unsigned i = 1; i < gimple_call_num_args (call); ++i)
	{
	  tree at = TREE_TYPE (gimple_call_arg (call, i));
	  if (TYPE_REF_P (at) || POINTER_TYPE_P (at))
	    at = TREE_TYPE (at);
	  if (cp_type_is_std_class_p (at, "defer_lock_t"))
	    {
	      if (!exempt)
		profiles_diagnostic_at (loc, "std::concurrency",
					"%<std::defer_lock%> is not permitted "
					"under the %<std::concurrency%> "
					"profile");
	      return;
	    }
	  if (cp_type_is_std_class_p (at, "try_to_lock_t")
	      || cp_type_is_std_class_p (at, "duration")
	      || cp_type_is_std_class_p (at, "time_point"))
	    is_cond = true;
	}

      if (!exempt && fn_is_lockless)
	profiles_diagnostic_at (loc, "std::concurrency",
				"%<[[lockless]]%> function %qD cannot acquire "
				"a lock under the %<std::concurrency%> "
				"profile", fndecl);

      /* No-waiting check if already holding shared/existence guard.  */
      bool se_held = false;
      if (!exempt && !is_cond && cp_any_guard_held_p (*state, &se_held)
	  && se_held && cp_is_waiting_call_p (call, fn))
	profiles_diagnostic_at (loc, "std::concurrency",
				"acquiring a lock while holding a %<shared%> "
				"or %<existence%> guard may wait, not "
				"permitted under the %<std::concurrency%> "
				"profile");

      /* Extract all guard arguments (scoped_lock can acquire >1 atomically!).  */
      auto_vec<cp_guard_key> acquired;
      for (unsigned i = 1; i < gimple_call_num_args (call); ++i)
	{
	  tree arg = gimple_call_arg (call, i);
	  tree at = TREE_TYPE (arg);
	  if (TYPE_REF_P (at) || POINTER_TYPE_P (at))
	    at = TREE_TYPE (at);
	  if (cp_type_is_std_class_p (at, "try_to_lock_t")
	      || cp_type_is_std_class_p (at, "adopt_lock_t")
	      || cp_type_is_std_class_p (at, "duration")
	      || cp_type_is_std_class_p (at, "time_point"))
	    continue;
	  cp_guard_key gk;
	  if (cp_extract_guard_key (arg, &gk))
	    acquired.safe_push (gk);
	}

      for (unsigned i = 0; i < acquired.length (); ++i)
	{
	  if (!exempt)
	    cp_check_acquire_discipline (acquired[i], *state, loc, fndecl);
	  cp_guard_mode mode = acquired[i].is_rcu_domain ? CGM_EXISTENCE
			       : (is_shared_lk ? CGM_SHARED : CGM_UNIQUE);
	  cp_lock_entry e = { lk_var, acquired[i], mode, is_cond };
	  state->safe_push (e);
	}
      return;
    }

  /* 6. Condition variable rules (Paper C §3.5).  */
  if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn) && DECL_NAME (fn))
    {
      tree ctx = DECL_CONTEXT (fn);
      const char *id = IDENTIFIER_POINTER (DECL_NAME (fn));
      bool is_cv = cp_type_is_std_class_p (ctx, "condition_variable");
      bool is_cva = cp_type_is_std_class_p (ctx, "condition_variable_any");
      if ((is_cv || is_cva)
	  && (strcmp (id, "wait") == 0 || strcmp (id, "wait_for") == 0
	      || strcmp (id, "wait_until") == 0))
	{
	  unsigned min_args_with_pred = (strcmp (id, "wait") == 0) ? 3 : 4;
	  if (!exempt && gimple_call_num_args (call) < min_args_with_pred)
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "%qD must be called with a predicate under "
				    "the %<std::concurrency%> profile", fn);
	  if (!exempt && is_cva && gimple_call_num_args (call) >= 2)
	    {
	      tree lkt = TREE_TYPE (gimple_call_arg (call, 1));
	      if (TYPE_REF_P (lkt) || POINTER_TYPE_P (lkt))
		lkt = TREE_TYPE (lkt);
	      lkt = TYPE_MAIN_VARIANT (lkt);
	      if (cp_type_is_std_class_p (lkt, "unique_lock")
		  && CLASSTYPE_TEMPLATE_INFO (lkt))
		{
		  tree ta = INNERMOST_TEMPLATE_ARGS (CLASSTYPE_TI_ARGS (lkt));
		  if (TREE_VEC_LENGTH (ta) >= 1
		      && cp_type_is_std_class_p (TREE_VEC_ELT (ta, 0), "mutex"))
		    profiles_diagnostic_at (loc, "std::concurrency",
					    "%<std::condition_variable_any%> "
					    "on plain %<std::mutex%> is not "
					    "permitted under the "
					    "%<std::concurrency%> profile; use "
					    "%<std::condition_variable%>");
		}
	    }
	  bool se_held = false;
	  if (!exempt && cp_any_guard_held_p (*state, &se_held) && se_held)
	    profiles_diagnostic_at (loc, "std::concurrency",
				    "waiting on condition variable while "
				    "holding a %<shared%> or %<existence%> "
				    "guard is not permitted under the "
				    "%<std::concurrency%> profile");
	  return;
	}
    }

  /* 7. No-waiting rule under shared / existence guard (Paper C §3.1).  */
  bool se_held = false;
  bool any_held = cp_any_guard_held_p (*state, &se_held);
  if (!exempt && se_held && cp_is_waiting_call_p (call, fn))
    {
      if (fn)
	profiles_diagnostic_at (loc, "std::concurrency",
				"waiting operation %qD is not permitted while "
				"holding a %<shared%> or %<existence%> guard "
				"under the %<std::concurrency%> profile", fn);
      else
	profiles_diagnostic_at (loc, "std::concurrency",
				"indirect call may wait and is not permitted "
				"while holding a %<shared%> or %<existence%> "
				"guard under the %<std::concurrency%> profile");
    }

  /* 8. Check guarded member/var accesses in call arguments & receiver.  */
  if (!exempt)
    {
      bool is_mem = fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn);
      tree arg_t = fn ? TYPE_ARG_TYPES (TREE_TYPE (fn)) : NULL_TREE;
      for (unsigned i = 0; i < gimple_call_num_args (call); ++i,
	   arg_t = arg_t ? TREE_CHAIN (arg_t) : NULL_TREE)
	{
	  tree a = gimple_call_arg (call, i);
	  if (TREE_CODE (a) == ADDR_EXPR)
	    {
	      tree inner = TREE_OPERAND (a, 0);
	      bool mut = true;
	      if (i == 0 && is_mem)
		mut = !DECL_CONST_MEMFUNC_P (fn);
	      else if (arg_t && TREE_VALUE (arg_t) != void_type_node)
		{
		  tree pt = TREE_VALUE (arg_t);
		  if ((POINTER_TYPE_P (pt) || TYPE_REF_P (pt))
		      && CP_TYPE_CONST_P (TREE_TYPE (pt)))
		    mut = false;
		}
	      cp_check_guarded_access (inner, mut, *state, stmt, fndecl);
	    }
	  else
	    cp_check_guarded_access (a, /*write_p=*/false, *state, stmt,
				     fndecl);
	}
    }

  /* 9. Function returning a lock object by value (Paper C §3.4: hold/hold_if_idle).  */
  if (fn)
    {
      tree ret_t = TREE_TYPE (TREE_TYPE (fn));
      if (cp_type_lock_object_p (ret_t))
	{
	  tree dst_lk = gimple_call_lhs (call)
			? cp_underlying_decl (gimple_call_lhs (call))
			: NULL_TREE;
	  /* RVO hidden return-slot arg 0 on non-member or arg 0/1.  */
	  if (!dst_lk && gimple_call_return_slot_opt_p (call)
	      && gimple_call_lhs (call))
	    dst_lk = cp_underlying_decl (gimple_call_lhs (call));
	  tree acq = profiles_concurrency_fn_attr (fn, "acquires");
	  tree try_acq = profiles_concurrency_fn_attr (fn, "try_acquires");
	  bool is_cond = (acq == NULL_TREE) || (try_acq != NULL_TREE);
	  cp_guard_mode mode = acq ? cp_parse_acquires_mode (acq)
			       : (try_acq ? cp_parse_acquires_mode (try_acq)
					  : (cp_type_is_std_class_p
					       (ret_t, "shared_lock")
					     ? CGM_SHARED : CGM_UNIQUE));
	  /* Infer guarded mutex from first reference argument if it holds a
	     mutex member (e.g. hold(Account& a) -> a.m).  */
	  cp_guard_key gk = { NULL_TREE, NULL_TREE, false };
	  for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
	    {
	      tree a = gimple_call_arg (call, i);
	      tree at = TREE_TYPE (a);
	      if (TYPE_REF_P (at) || POINTER_TYPE_P (at))
		at = TREE_TYPE (at);
	      at = TYPE_MAIN_VARIANT (at);
	      if (cp_type_valid_guard_p (at))
		{
		  if (cp_extract_guard_key (a, &gk))
		    break;
		}
	      else if (CLASS_TYPE_P (at))
		{
		  for (tree f = TYPE_FIELDS (at); f; f = DECL_CHAIN (f))
		    if (TREE_CODE (f) == FIELD_DECL
			&& cp_type_valid_guard_p (TREE_TYPE (f)))
		      {
			gk.decl = f;
			gk.receiver = cp_underlying_decl (a);
			gk.is_rcu_domain
			  = cp_type_is_std_class_p (TREE_TYPE (f),
						    "rcu_domain");
			break;
		      }
		  if (gk.decl)
		    break;
		}
	    }
	  if (dst_lk && (gk.decl || gk.is_rcu_domain))
	    {
	      cp_lock_entry e = { dst_lk, gk, mode, is_cond };
	      state->safe_push (e);
	    }
	  return;
	}
    }

  /* 10. [[requires_lock(g)]] caller check (Paper C §3.3).  */
  if (!exempt && fn)
    {
      if (tree rl = profiles_concurrency_fn_attr (fn, "requires_lock"))
	{
	  tree cls = DECL_CLASS_SCOPE_P (fn) ? DECL_CONTEXT (fn) : NULL_TREE;
	  tree recv = (DECL_IOBJ_MEMBER_FUNCTION_P (fn)
		       && gimple_call_num_args (call) >= 1)
		      ? cp_underlying_decl (gimple_call_arg (call, 0))
		      : NULL_TREE;
	  for (tree e = TREE_VALUE (rl); e; e = TREE_CHAIN (e))
	    if (TREE_VALUE (e))
	      {
		const char *gn = IDENTIFIER_POINTER (TREE_VALUE (e));
		tree gd = cp_resolve_guard_name (gn, cls, fn);
		if (gd)
		  {
		    cp_guard_key req
		      = { gd, (TREE_CODE (gd) == FIELD_DECL) ? recv : NULL_TREE,
			  cp_type_is_std_class_p (TREE_TYPE (gd),
						  "rcu_domain") };
		    if (cp_held_mode_for (*state, req) == CGM_NONE)
		      profiles_diagnostic_at (loc, "std::concurrency",
					      "calling %qD requires holding "
					      "guard %qD, under the "
					      "%<std::concurrency%> profile",
					      fn, gd);
		  }
	      }
	}
      /* Check [[requires_lock]] on lock-object parameters.  */
      bool is_mem = DECL_IOBJ_MEMBER_FUNCTION_P (fn);
      unsigned first = is_mem ? 1 : 0;
      for (unsigned i = first; i < gimple_call_num_args (call); ++i)
	{
	  unsigned pos = is_mem ? i : (i + 1);
	  if (profiles_concurrency_param_attr_p (fn, pos, "requires_lock"))
	    {
	      tree lk_arg = cp_underlying_decl (gimple_call_arg (call, i));
	      bool owns = false;
	      if (lk_arg)
		for (unsigned j = 0; j < state->length (); ++j)
		  if ((*state)[j].lock_var == lk_arg && !(*state)[j].conditional
		      && (*state)[j].mode != CGM_NONE)
		    {
		      owns = true;
		      break;
		    }
	      if (!owns)
		profiles_diagnostic_at (loc, "std::concurrency",
					"argument %u to %qD requires an owning "
					"lock object (%<[[requires_lock]]%>), "
					"under the %<std::concurrency%> "
					"profile", pos, fn);
	    }
	}
    }

  /* 11. Never call unknown code while holding a lock (Paper C §3.6).  */
  if (!exempt && any_held)
    {
      bool is_indirect = !fn || (DECL_VIRTUAL_P (fn)
				 && TREE_CODE (gimple_call_fn (call))
				    == OBJ_TYPE_REF);
      if (is_indirect)
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "calling unknown code (virtual or indirect "
				  "call) while holding a lock is not permitted "
				  "under the %<std::concurrency%> profile");
	  return;
	}
      /* Calling a std::function / move_only_function parameter is unknown code!  */
      if (DECL_IOBJ_MEMBER_FUNCTION_P (fn)
	  && (cp_type_is_std_class_p (DECL_CONTEXT (fn), "function")
	      || cp_type_is_std_class_p (DECL_CONTEXT (fn),
					 "move_only_function")
	      || cp_type_is_std_class_p (DECL_CONTEXT (fn),
					 "copyable_function"))
	  && DECL_NAME (fn)
	  && strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)), "operator()") == 0)
	{
	  profiles_diagnostic_at (loc, "std::concurrency",
				  "invoking callable %qD while holding a lock "
				  "is not permitted under the "
				  "%<std::concurrency%> profile", fn);
	  return;
	}
      if (!cp_in_std_namespace_p (fn) && !fndecl_built_in_p (fn)
	  && !DECL_ARTIFICIAL (fn) && !DECL_DESTRUCTOR_P (fn)
	  && !cp_is_coro_synthesized_call_p (fn)
	  && !profiles_concurrency_fn_attr (fn, "requires_lock")
	  && !profiles_concurrency_fn_attr (fn, "lockless")
	  && !profiles_concurrency_fn_attr (fn, "lock_free"))
	profiles_diagnostic_at (loc, "std::concurrency",
				"calling unannotated function %qD while "
				"holding a lock is not permitted under the "
				"%<std::concurrency%> profile (declare "
				"%<[[lockless]]%>, %<[[lock_free]]%>, or "
				"%<[[requires_lock(...)]]%>)", fn);
    }
}

/* Intersect held-lock sets from two predecessors (all-branches-executed).  */

static void
cp_intersect_states (vec<cp_lock_entry> *dst, const vec<cp_lock_entry> &src)
{
  for (unsigned i = dst->length (); i > 0; --i)
    {
      cp_lock_entry &d = (*dst)[i - 1];
      bool found = false;
      for (unsigned j = 0; j < src.length (); ++j)
	if (src[j].lock_var == d.lock_var && src[j].guard == d.guard)
	  {
	    found = true;
	    if (src[j].conditional)
	      d.conditional = true;
	    if (src[j].mode < d.mode)
	      d.mode = src[j].mode;
	    break;
	  }
      if (!found)
	dst->unordered_remove (i - 1);
    }
}

static hash_map<tree, cp_guard_key> *cp_cv_pred_guard_map;
static hash_map<tree, cp_guard_key> *cp_ast_lock_guards;

void
profiles_concurrency_note_call (tree call)
{
  if (!call || TREE_CODE (call) != CALL_EXPR)
    return;
  tree fn = get_callee_fndecl (call);
  if (!fn || !DECL_IOBJ_MEMBER_FUNCTION_P (fn))
    return;
  tree ctx = DECL_CONTEXT (fn);

  /* Record unique_lock / shared_lock ctor -> mutex mapping at AST time so
     condition_variable::wait(lk, pred) can seed the predicate lambda with
     ONLY lk's exact mutex (Paper E [profiles.conc.lock] p6).  */
  if (DECL_CONSTRUCTOR_P (fn) && cp_type_lock_object_p (ctx)
      && call_expr_nargs (call) >= 2)
    {
      tree a0 = CALL_EXPR_ARG (call, 0);
      STRIP_NOPS (a0);
      if (TREE_CODE (a0) == ADDR_EXPR)
	a0 = TREE_OPERAND (a0, 0);
      tree a1 = CALL_EXPR_ARG (call, 1);
      STRIP_NOPS (a1);
      if (TREE_CODE (a1) == ADDR_EXPR)
	a1 = TREE_OPERAND (a1, 0);
      cp_guard_key gk = { NULL_TREE, NULL_TREE, false };
      if (TREE_CODE (a1) == COMPONENT_REF
	  && TREE_CODE (TREE_OPERAND (a1, 1)) == FIELD_DECL)
	gk.decl = TREE_OPERAND (a1, 1);
      else if (VAR_P (a1) || TREE_CODE (a1) == PARM_DECL)
	gk.decl = a1;
      if (VAR_P (a0) && gk.decl)
	{
	  if (!cp_ast_lock_guards)
	    cp_ast_lock_guards = new hash_map<tree, cp_guard_key>;
	  cp_ast_lock_guards->put (a0, gk);
	}
      return;
    }

  if (!DECL_NAME (fn))
    return;
  if (!cp_type_is_std_class_p (ctx, "condition_variable")
      && !cp_type_is_std_class_p (ctx, "condition_variable_any"))
    return;
  const char *id = IDENTIFIER_POINTER (DECL_NAME (fn));
  if (strcmp (id, "wait") != 0 && strcmp (id, "wait_for") != 0
      && strcmp (id, "wait_until") != 0)
    return;
  int nargs = call_expr_nargs (call);
  if (nargs < 3)
    return;
  tree lk_arg = CALL_EXPR_ARG (call, 1);
  STRIP_NOPS (lk_arg);
  if (TREE_CODE (lk_arg) == ADDR_EXPR)
    lk_arg = TREE_OPERAND (lk_arg, 0);
  tree pred = CALL_EXPR_ARG (call, nargs - 1);
  tree pt = TREE_TYPE (pred);
  if (TYPE_REF_P (pt) || POINTER_TYPE_P (pt))
    pt = TREE_TYPE (pt);
  pt = TYPE_MAIN_VARIANT (pt);
  if (CLASS_TYPE_P (pt) && LAMBDA_TYPE_P (pt))
    if (tree op = lambda_function (pt))
      if (cp_ast_lock_guards)
	if (cp_guard_key *gk = cp_ast_lock_guards->get (lk_arg))
	  {
	    if (!cp_cv_pred_guard_map)
	      cp_cv_pred_guard_map = new hash_map<tree, cp_guard_key>;
	    cp_cv_pred_guard_map->put (op, *gk);
	  }
}

static void
cp_check_function_locking (function *fun)
{
  tree fndecl = fun->decl;
  bool fn_is_lock_free
    = profiles_concurrency_fn_attr (fndecl, "lock_free") != NULL_TREE;
  bool fn_is_lockless
    = fn_is_lock_free
      || profiles_concurrency_fn_attr (fndecl, "lockless") != NULL_TREE;

  /* Build entry state from [[requires_lock(...)]] on fndecl and params, plus
     the mutex owned by lk if this is a condition_variable::wait predicate
     lambda (Paper E [profiles.conc.lock] p6).  */
  auto_vec<cp_lock_entry> entry_state;
  if (cp_cv_pred_guard_map)
    if (cp_guard_key *cv_gk = cp_cv_pred_guard_map->get (fndecl))
      {
	cp_lock_entry le = { NULL_TREE, *cv_gk, CGM_UNIQUE, false };
	entry_state.safe_push (le);
      }
  if (tree rl = profiles_concurrency_fn_attr (fndecl, "requires_lock"))
    {
      tree cls = DECL_CLASS_SCOPE_P (fndecl) ? DECL_CONTEXT (fndecl) : NULL_TREE;
      tree this_p = (DECL_IOBJ_MEMBER_FUNCTION_P (fndecl)
		     && DECL_ARGUMENTS (fndecl))
		    ? DECL_ARGUMENTS (fndecl) : NULL_TREE;
      for (tree e = TREE_VALUE (rl); e; e = TREE_CHAIN (e))
	if (TREE_VALUE (e))
	  {
	    const char *gn = IDENTIFIER_POINTER (TREE_VALUE (e));
	    tree gd = cp_resolve_guard_name (gn, cls, fndecl);
	    if (gd)
	      {
		cp_guard_key gk
		  = { gd, (TREE_CODE (gd) == FIELD_DECL) ? this_p : NULL_TREE,
		      cp_type_is_std_class_p (TREE_TYPE (gd), "rcu_domain") };
		cp_lock_entry le
		  = { NULL_TREE, gk,
		      gk.is_rcu_domain ? CGM_EXISTENCE : CGM_UNIQUE, false };
		entry_state.safe_push (le);
	      }
	  }
    }
  {
    unsigned pos = 1;
    for (tree p = DECL_ARGUMENTS (fndecl); p; p = DECL_CHAIN (p), ++pos)
      {
	if (DECL_ARTIFICIAL (p) && DECL_NAME (p) == this_identifier)
	  {
	    --pos;
	    continue;
	  }
	tree rl_args = NULL_TREE;
	if (profiles_concurrency_param_attr_p (fndecl, pos, "requires_lock",
					       &rl_args))
	  {
	    tree pt = TREE_TYPE (p);
	    if (TYPE_REF_P (pt) || POINTER_TYPE_P (pt))
	      pt = TREE_TYPE (pt);
	    cp_guard_mode mode = cp_type_is_std_class_p (pt, "shared_lock")
				 ? CGM_SHARED : CGM_UNIQUE;
	    if (rl_args)
	      {
		for (tree e = rl_args; e; e = TREE_CHAIN (e))
		  if (TREE_VALUE (e))
		    {
		      tree gd = cp_resolve_guard_name
				  (IDENTIFIER_POINTER (TREE_VALUE (e)),
				   NULL_TREE, fndecl);
		      if (gd)
			{
			  cp_guard_key gk = { gd, NULL_TREE, false };
			  cp_lock_entry le = { p, gk, mode, false };
			  entry_state.safe_push (le);
			}
		    }
	      }
	    else
	      {
		cp_guard_key gk = { NULL_TREE, NULL_TREE, false };
		cp_lock_entry le = { p, gk, mode, false };
		entry_state.safe_push (le);
	      }
	  }
      }
  }

  unsigned n_bb = last_basic_block_for_fn (fun);
  auto_vec<vec<cp_lock_entry> > bb_in;
  auto_vec<vec<cp_lock_entry> > bb_out;
  auto_vec<bool> bb_visited;
  bb_in.safe_grow_cleared (n_bb);
  bb_out.safe_grow_cleared (n_bb);
  bb_visited.safe_grow_cleared (n_bb);

  hash_map<tree, tree> cond_lock_map;

  /* Iterative fixpoint over CFG (converges in 1-2 rounds for normal code).  */
  bool changed = true;
  unsigned iter = 0;
  while (changed && ++iter <= 8)
    {
      changed = false;
      basic_block bb;
      FOR_EACH_BB_FN (bb, fun)
	{
	  auto_vec<cp_lock_entry> cur;
	  bool first_pred = true;
	  edge e;
	  edge_iterator ei;
	  FOR_EACH_EDGE (e, ei, bb->preds)
	    {
	      if (e->src == ENTRY_BLOCK_PTR_FOR_FN (fun))
		{
		  if (first_pred)
		    {
		      cur.safe_splice (entry_state);
		      first_pred = false;
		    }
		  else
		    cp_intersect_states (&cur, entry_state);
		  continue;
		}
	      if (!bb_visited[e->src->index])
		continue;

	      auto_vec<cp_lock_entry> pred_state;
	      pred_state.safe_splice (bb_out[e->src->index]);

	      /* Promote conditional lock on TRUE edge of 'if (lk.owns_lock())'
		 or 'if (lk)'!  */
	      gimple_stmt_iterator lgsi = gsi_last_nondebug_bb (e->src);
	      if (!gsi_end_p (lgsi))
		if (gcond *cond = dyn_cast<gcond *> (gsi_stmt (lgsi)))
		  {
		    tree lhs = gimple_cond_lhs (cond);
		    tree rhs = gimple_cond_rhs (cond);
		    tree_code code = gimple_cond_code (cond);
		    if (tree *lkp = cond_lock_map.get (lhs))
		      if (integer_zerop (rhs))
			{
			  bool true_means_owned
			    = (code == NE_EXPR && (e->flags & EDGE_TRUE_VALUE))
			      || (code == EQ_EXPR
				  && (e->flags & EDGE_FALSE_VALUE));
			  if (true_means_owned)
			    for (unsigned k = 0; k < pred_state.length (); ++k)
			      if (pred_state[k].lock_var == *lkp)
				pred_state[k].conditional = false;
			}
		  }

	      if (first_pred)
		{
		  cur.safe_splice (pred_state);
		  first_pred = false;
		}
	      else
		cp_intersect_states (&cur, pred_state);
	    }

	  /* Do not initialize a block with empty state before any predecessor
	     has been visited (prevents loop-body blocks ordered before their
	     loop header from poisoning greatest-fixpoint intersection).  */
	  if (first_pred)
	    continue;

	  if (!bb_visited[bb->index] || !cp_state_equal_p (bb_in[bb->index], cur))
	    {
	      bb_in[bb->index].truncate (0);
	      bb_in[bb->index].safe_splice (cur);
	      changed = true;
	    }

	  auto_vec<cp_lock_entry> out;
	  out.safe_splice (bb_in[bb->index]);
	  for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	       gsi_next (&gsi))
	    cp_locking_step (gsi_stmt (gsi), &out, &cond_lock_map, fndecl,
			     /*check_p=*/false, fn_is_lockless,
			     fn_is_lock_free);

	  if (!bb_visited[bb->index] || !cp_state_equal_p (bb_out[bb->index], out))
	    {
	      bb_out[bb->index].truncate (0);
	      bb_out[bb->index].safe_splice (out);
	      changed = true;
	    }
	  bb_visited[bb->index] = true;
	}
    }

  /* Final diagnostic pass using converged bb_in states.  */
  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    {
      auto_vec<cp_lock_entry> state;
      state.safe_splice (bb_in[bb->index]);
      for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	   gsi_next (&gsi))
	cp_locking_step (gsi_stmt (gsi), &state, &cond_lock_map, fndecl,
			 /*check_p=*/true, fn_is_lockless, fn_is_lock_free);
    }

  for (unsigned i = 0; i < n_bb; ++i)
    {
      bb_in[i].release ();
      bb_out[i].release ();
    }
}

/* Paper D §4: Hazard-pointer protection epoch & existence-access checker.
   Tracks pointers returned by std::hazard_pointer::protect()/try_protect():
   1. Only const or atomic subobjects may be read through them (no writes,
      no non-const/non-atomic member reads).
   2. A subsequent protect()/try_protect()/reset_protection()/dtor on the same
      hazard_pointer ends the epoch; any subsequent use of the old pointer is
      diagnosed.  */

struct cp_hp_binding
{
  tree ptr_id;      /* SSA_NAME or local VAR_DECL holding protected pointer.  */
  tree hp_var;      /* Underlying hazard_pointer VAR_DECL.  */
  bool ended;       /* true once hp started a new epoch or was reset/destroyed.  */
};

static void
cp_check_function_hazard_pointers (function *fun)
{
  tree fndecl = fun->decl;
  auto_vec<cp_hp_binding> bindings;
  basic_block bb;

  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (gimple_clobber_p (stmt))
	  continue;
	location_t loc = gimple_location (stmt);
	bool exempt = profiles_diagnostic_exempt_p (loc, fndecl,
						    "std::concurrency");

	if (gcall *call = dyn_cast<gcall *> (stmt))
	  {
	    tree fn = gimple_call_fndecl (call);
	    if (fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn)
		&& cp_type_is_std_class_p (DECL_CONTEXT (fn), "hazard_pointer")
		&& gimple_call_num_args (call) >= 1)
	      {
		tree hp = cp_underlying_decl (gimple_call_arg (call, 0));
		const char *id = DECL_NAME (fn)
				 ? IDENTIFIER_POINTER (DECL_NAME (fn)) : "";
		bool is_protect = strcmp (id, "protect") == 0
				  || strcmp (id, "try_protect") == 0;
		bool ends_epoch = is_protect
				  || strcmp (id, "reset_protection") == 0
				  || DECL_DESTRUCTOR_P (fn);
		if (ends_epoch && hp)
		  for (unsigned i = 0; i < bindings.length (); ++i)
		    if (bindings[i].hp_var == hp)
		      bindings[i].ended = true;
		if (is_protect && hp)
		  if (tree lhs = gimple_call_lhs (call))
		    {
		      cp_hp_binding b = { lhs, hp, false };
		      bindings.safe_push (b);
		    }
		continue;
	      }
	  }

	/* Propagate pointer copies p2 = p1.  */
	if (is_gimple_assign (stmt) && gimple_assign_single_p (stmt))
	  {
	    tree lhs = gimple_assign_lhs (stmt);
	    tree rhs = gimple_assign_rhs1 (stmt);
	    for (unsigned i = 0; i < bindings.length (); ++i)
	      if (bindings[i].ptr_id == rhs)
		{
		  if (!exempt && bindings[i].ended)
		    profiles_diagnostic_at (loc, "std::concurrency",
					    "use of hazard-pointer-protected "
					    "pointer after its protection "
					    "epoch ended, under the "
					    "%<std::concurrency%> profile");
		  cp_hp_binding copy = bindings[i];
		  copy.ptr_id = lhs;
		  bindings.safe_push (copy);
		  break;
		}
	  }

	if (exempt || bindings.is_empty ())
	  continue;

	/* Check dereferences through any tracked hazard-protected pointer.  */
	auto check_deref = [&] (tree op, bool write_p)
	  {
	    if (!op)
	      return;
	    tree cur = op;
	    tree field = NULL_TREE;
	    while (TREE_CODE (cur) == COMPONENT_REF
		   || TREE_CODE (cur) == ARRAY_REF
		   || TREE_CODE (cur) == BIT_FIELD_REF
		   || TREE_CODE (cur) == VIEW_CONVERT_EXPR)
	      {
		if (TREE_CODE (cur) == COMPONENT_REF && !field)
		  field = TREE_OPERAND (cur, 1);
		cur = TREE_OPERAND (cur, 0);
	      }
	    if (TREE_CODE (cur) != MEM_REF && TREE_CODE (cur) != INDIRECT_REF)
	      return;
	    tree base = TREE_OPERAND (cur, 0);
	    for (unsigned i = 0; i < bindings.length (); ++i)
	      if (bindings[i].ptr_id == base)
		{
		  if (bindings[i].ended)
		    {
		      profiles_diagnostic_at (loc, "std::concurrency",
					      "use of hazard-pointer-protected "
					      "pointer after its protection "
					      "epoch ended, under the "
					      "%<std::concurrency%> profile");
		      return;
		    }
		  tree at = field ? TREE_TYPE (field) : TREE_TYPE (op);
		  if (write_p)
		    profiles_diagnostic_at (loc, "std::concurrency",
					    "modifying object protected by a "
					    "hazard pointer (%<existence%> "
					    "guard) is not permitted under the "
					    "%<std::concurrency%> profile");
		  else if (!CP_TYPE_CONST_P (at) && !cp_type_atomic_p (at))
		    profiles_diagnostic_at (loc, "std::concurrency",
					    "reading non-const, non-atomic "
					    "member %qD under a hazard-pointer "
					    "%<existence%> guard is not "
					    "permitted under the "
					    "%<std::concurrency%> profile",
					    field ? field : base);
		  return;
		}
	  };

	if (is_gimple_assign (stmt))
	  {
	    check_deref (gimple_assign_lhs (stmt), /*write_p=*/true);
	    for (unsigned i = 1; i < gimple_num_ops (stmt); ++i)
	      {
		tree op = gimple_op (stmt, i);
		if (op && TREE_CODE (op) == ADDR_EXPR)
		  {
		    tree inner = TREE_OPERAND (op, 0);
		    check_deref (inner,
				 !CP_TYPE_CONST_P (TREE_TYPE (inner))
				 && !cp_type_atomic_p (TREE_TYPE (inner)));
		  }
		else
		  check_deref (op, /*write_p=*/false);
	      }
	  }
	else if (gcall *call = dyn_cast<gcall *> (stmt))
	  {
	    tree fn = gimple_call_fndecl (call);
	    bool is_mem = fn && DECL_IOBJ_MEMBER_FUNCTION_P (fn);
	    for (unsigned i = 0; i < gimple_call_num_args (call); ++i)
	      {
		tree a = gimple_call_arg (call, i);
		if (TREE_CODE (a) == ADDR_EXPR)
		  {
		    bool mut = (i == 0 && is_mem) ? !DECL_CONST_MEMFUNC_P (fn)
						  : true;
		    if (i == 0 && is_mem && cp_type_atomic_p (DECL_CONTEXT (fn))
			&& DECL_NAME (fn)
			&& strcmp (IDENTIFIER_POINTER (DECL_NAME (fn)), "load")
			   == 0)
		      mut = false;
		    check_deref (TREE_OPERAND (a, 0), mut);
		  }
		else
		  check_deref (a, /*write_p=*/false);
	      }
	  }
      }
}

/* Paper A (std::sequential / std::concurrency(threads: none)): every thread
   boundary is ill-formed — std::thread, std::jthread, std::async (even
   deferred), parallel execution-policy algorithms, [[cross_thread]] calls,
   and external unannotated calls with non-const ptr/ref/callable args unless
   [[confined]].  Ordinary mutable statics, mutexes, atomics, and sequential
   algorithms are accepted with zero annotations.  */

static void
cp_check_function_sequential (function *fun)
{
  basic_block bb;
  FOR_EACH_BB_FN (bb, fun)
    for (gimple_stmt_iterator gsi = gsi_start_bb (bb); !gsi_end_p (gsi);
	 gsi_next (&gsi))
      {
	gimple *stmt = gsi_stmt (gsi);
	if (gimple_clobber_p (stmt))
	  continue;
	gcall *call = dyn_cast<gcall *> (stmt);
	if (!call || gimple_call_internal_p (call))
	  continue;
	location_t loc = gimple_location (stmt);
	if (profiles_diagnostic_exempt_p (loc, fun->decl, "std::sequential")
	    || profiles_diagnostic_exempt_p (loc, fun->decl,
					     "std::concurrency"))
	  continue;

	tree fn = gimple_call_fndecl (call);
	if (!fn || cp_is_coro_synthesized_call_p (fn))
	  continue;

	/* Standard spawn points: thread, jthread, async (even deferred),
	   execution-policy algorithms, std::execution::schedule.  */
	if (DECL_CONSTRUCTOR_P (fn)
	    && (cp_type_is_std_class_p (DECL_CONTEXT (fn), "thread")
		|| cp_type_is_std_class_p (DECL_CONTEXT (fn), "jthread")))
	  {
	    profiles_diagnostic_at (loc, "std::sequential",
				    "creating %qT is not permitted under the "
				    "%<std::sequential%> profile",
				    DECL_CONTEXT (fn));
	    continue;
	  }
	if (cp_decl_is_std_named_p (fn, "async"))
	  {
	    profiles_diagnostic_at (loc, "std::sequential",
				    "calling %<std::async%> is not permitted "
				    "under the %<std::sequential%> profile");
	    continue;
	  }
	if (cp_in_std_namespace_p (fn) && gimple_call_num_args (call) >= 1
	    && cp_is_std_execution_policy_p (TREE_TYPE (gimple_call_arg (call,
									 0))))
	  {
	    profiles_diagnostic_at (loc, "std::sequential",
				    "calling parallel algorithm %qD is not "
				    "permitted under the %<std::sequential%> "
				    "profile", fn);
	    continue;
	  }

	/* Calls through [[cross_thread]] or external unannotated boundaries
	   (Paper A §2-§3).  */
	bool is_member = DECL_IOBJ_MEMBER_FUNCTION_P (fn);
	bool outside = cp_callee_outside_dominion_p (fn);
	tree arg_type = TYPE_ARG_TYPES (TREE_TYPE (fn));
	if (is_member && arg_type)
	  arg_type = TREE_CHAIN (arg_type);
	unsigned first = is_member ? 1 : 0;
	for (unsigned i = first; i < gimple_call_num_args (call); ++i,
	     arg_type = arg_type ? TREE_CHAIN (arg_type) : NULL_TREE)
	  {
	    unsigned pos = is_member ? i : (i + 1);
	    tree ptype = (arg_type && TREE_VALUE (arg_type) != void_type_node)
			 ? TREE_VALUE (arg_type) : NULL_TREE;
	    if (profiles_concurrency_param_attr_p (fn, pos, "cross_thread"))
	      {
		profiles_diagnostic_at (loc, "std::sequential",
					"calling %qD through a "
					"%<[[cross_thread]]%> parameter is not "
					"permitted under the "
					"%<std::sequential%> profile", fn);
		break;
	      }
	    if (outside && ptype
		&& !profiles_concurrency_param_attr_p (fn, pos, "confined"))
	      {
		bool ptr_ref = POINTER_TYPE_P (ptype) || TYPE_REF_P (ptype);
		bool non_const_pr = ptr_ref
				    && !CP_TYPE_CONST_P (TREE_TYPE (ptype));
		tree bt = ptr_ref ? TREE_TYPE (ptype) : ptype;
		bool callable
		  = CLASS_TYPE_P (TYPE_MAIN_VARIANT (bt))
		    && (LAMBDA_TYPE_P (TYPE_MAIN_VARIANT (bt))
			|| cp_type_is_std_class_p (bt, "function")
			|| cp_type_is_std_class_p (bt, "move_only_function"));
		if (non_const_pr || callable)
		  {
		    profiles_diagnostic_at (loc, "std::sequential",
					    "calling unannotated external "
					    "function %qD with non-const "
					    "pointer/reference or callable "
					    "argument is not permitted under "
					    "the %<std::sequential%> profile "
					    "(mark parameter %<[[confined]]%>)",
					    fn);
		    break;
		  }
	      }
	  }
      }
}

namespace {

const pass_data pass_data_concurrency_profile_gimple =
{
  GIMPLE_PASS,
  "concurrency_profile",
  OPTGROUP_NONE,
  TV_NONE,
  PROP_cfg | PROP_ssa,
  0,
  0,
  0,
  0,
};

class pass_concurrency_profile_gimple : public gimple_opt_pass
{
public:
  pass_concurrency_profile_gimple (gcc::context *ctxt)
    : gimple_opt_pass (pass_data_concurrency_profile_gimple, ctxt)
  {}

  bool gate (function *fun) final override
  {
    if (!fun || !fun->decl)
      return false;
    location_t loc = DECL_SOURCE_LOCATION (fun->decl);
    if (profiles_active_p ("std::concurrency")
	&& !profiles_header_exempt_p (loc, "std::concurrency"))
      return true;
    if (profiles_active_p ("std::sequential")
	&& !profiles_header_exempt_p (loc, "std::sequential"))
      return true;
    return false;
  }

  unsigned int execute (function *fun) final override
  {
    location_t loc = DECL_SOURCE_LOCATION (fun->decl);
    if (profiles_active_p ("std::sequential")
	&& !profiles_header_exempt_p (loc, "std::sequential"))
      cp_check_function_sequential (fun);
    if (profiles_active_p ("std::concurrency")
	&& !profiles_header_exempt_p (loc, "std::concurrency"))
      {
	cp_check_function_sharing (fun);
	cp_check_function_locking (fun);
	cp_check_function_hazard_pointers (fun);
      }
    return 0;
  }
};

} // anon namespace

gimple_opt_pass *
make_pass_concurrency_profile_gimple (gcc::context *ctxt)
{
  return new pass_concurrency_profile_gimple (ctxt);
}
