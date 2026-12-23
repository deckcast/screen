// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Runs the show on the full screen of a TV. The device uses it.

#include "options.hpp"
#include "show.hpp"

namespace dc::screen::app {

/// Runs the show until the program gets SIGTERM or SIGINT. Waits for a TV when there is none. Gives the exit code. A
/// build without the display output gives an error.
int run_display(Show& show, const Options& options);

}  // namespace dc::screen::app
