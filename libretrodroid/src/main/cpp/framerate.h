/*
 *     Copyright (C) 2019  Filippo Scognamiglio
 *
 *     This program is free software: you can redistribute it and/or modify
 *     it under the terms of the GNU General Public License as published by
 *     the Free Software Foundation, either version 3 of the License, or
 *     (at your option) any later version.
 *
 *     This program is distributed in the hope that it will be useful,
 *     but WITHOUT ANY WARRANTY; without even the implied warranty of
 *     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *     GNU General Public License for more details.
 *
 *     You should have received a copy of the GNU General Public License
 *     along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef LIBRETRODROID_FRAMERATE_H
#define LIBRETRODROID_FRAMERATE_H

#include <functional>
#include <optional>
#include <string>

namespace libretrodroid {

/**
 * The frame rate of a core that just changed its picture; nothing when it said nothing about its rate.
 *
 * Dolphin announces twice the rate of an American or Japanese game as it starts, then corrects it with a new geometry,
 * which carries no rate: it is asked each time. No other core is: Flycast resizes its picture when asked.
 */
inline std::optional<double> frameRateAfterPictureChange(
    const std::string& coreName,
    std::optional<double> announced,
    const std::function<double()>& askCore
) {
    if (coreName == "dolphin-emu") {
        return askCore();
    }
    return announced;
}

}

#endif //LIBRETRODROID_FRAMERATE_H
