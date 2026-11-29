#pragma once

#include <utils/filepath.h>

namespace Direnv::Internal {

/**
 * @brief Makes the CMake support of Qt Creator use the current system environment.
 *
 * Qt Creator looks for CMake in `PATH` at start, and a CMake project creates the
 * kits of its presets in its constructor. Both happen before the environment of
 * direnv is loaded. This function registers the CMake executables that are in
 * `PATH` now and creates the preset kits of the projects in @p directory again.
 *
 * @param directory project directory that the environment was loaded for
 */
void refreshCMake(const Utils::FilePath &directory);

} // namespace Direnv::Internal
