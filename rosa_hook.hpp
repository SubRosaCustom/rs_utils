#pragma once

#include "sol/sol.hpp"
#include "subhook.h"

namespace rosa_hook {

// rosaserver caps its type lookups at the stock counts. instead of pushing its
// usertypes ourselves (compiler and sol2 dependent), we redirect the native
// function it registered, so rosaserver still builds every lua object.
void *find_free_function(const sol::object &function, const char *description);
void redirect(subhook::Hook &hook, void *target, void *replacement,
              const char *description);

} // namespace rosa_hook
