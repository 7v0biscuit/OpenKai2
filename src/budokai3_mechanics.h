// SPDX-License-Identifier: GPL-3.0-only
#pragma once

class PS2Runtime;
class StateArchive;

namespace openkai2 {

void install_budokai15(PS2Runtime &runtime);
void install_budokai25(PS2Runtime &runtime);
void draw_budokai3_mechanics();
void serialize_budokai3_mechanics(StateArchive &archive);

}
