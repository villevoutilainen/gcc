/* Concurrency profile (std::concurrency) -- GIMPLE-level checker.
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

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "backend.h"
#include "tree.h"
#include "gimple.h"
#include "tree-pass.h"
#include "ssa.h"
#include "gimple-iterator.h"
#include "cp/cp-tree.h"
#include "cp/profiles.h"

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

  unsigned int execute (function *) final override
  {
    return 0;
  }
};

} // anon namespace

gimple_opt_pass *
make_pass_concurrency_profile_gimple (gcc::context *ctxt)
{
  return new pass_concurrency_profile_gimple (ctxt);
}
