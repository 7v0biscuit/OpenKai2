// SPDX-License-Identifier: GPL-3.0-only
#pragma once

class PS2Runtime;
class StateArchive;

namespace openkai2 {

void install_budokai15(PS2Runtime &runtime);
void draw_budokai15();
void serialize_budokai15(StateArchive &archive);

}
