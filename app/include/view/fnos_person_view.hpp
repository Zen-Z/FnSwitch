#pragma once

#include <api/fnos/types.hpp>

namespace fnos {

// Opens the person (actor) page: profile of the actor plus the works he/she
// starred in. Mirrors the FNTV "PersonDetail" page.
void openPersonView(const fnos::ActorItem& actor);

}  // namespace fnos