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
  if (profiles_diagnostic_exempt_p (loc, current_function_decl,
				    "std::concurrency"))
    return;

  tree type = strip_array_types (TREE_TYPE (decl));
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
  if (TYPE_REF_P (type))
    type = TREE_TYPE (type);
  type = TYPE_MAIN_VARIANT (type);
  if (!CLASS_TYPE_P (type))
    return false;
  tree tdecl = TYPE_NAME (type);
  if (!tdecl || !DECL_NAME (tdecl))
    return false;
  const char *n = IDENTIFIER_POINTER (DECL_NAME (tdecl));
  return strstr (n, "execution_policy") != NULL;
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

/* Resolve EXPR to its underlying local VAR_DECL or PARM_DECL if any.  */

static tree
cp_underlying_decl (tree expr, int depth = 0)
{
  if (!expr || depth > 8)
    return NULL_TREE;
  STRIP_NOPS (expr);
  if (TREE_CODE (expr) == ADDR_EXPR)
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
cp_callee_outside_dominion_p (tree fndecl)
{
  if (!fndecl)
    return true;
  if (cp_in_std_namespace_p (fndecl))
    return false; /* Covered by [res.on.data.races] (Paper B §3.3).  */
  if (fndecl_built_in_p (fndecl) || DECL_ARTIFICIAL (fndecl))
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
	if (!fn)
	  continue;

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
    return profiles_active_p ("std::concurrency")
	   && fun && fun->decl
	   && !profiles_header_exempt_p (DECL_SOURCE_LOCATION (fun->decl),
					 "std::concurrency");
  }

  unsigned int execute (function *fun) final override
  {
    cp_check_function_sharing (fun);
    return 0;
  }
};

} // anon namespace

gimple_opt_pass *
make_pass_concurrency_profile_gimple (gcc::context *ctxt)
{
  return new pass_concurrency_profile_gimple (ctxt);
}
