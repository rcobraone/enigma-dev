/********************************************************************************\
**                                                                              **
**  Copyright (C) 2011 IsmAvatar <IsmAvatar@gmail.com>                          **
**  Copyright (C) 2008, 2018 Josh Ventura                                       **
**                                                                              **
**  This file is a part of the ENIGMA Development Environment.                  **
**                                                                              **
**                                                                              **
**  ENIGMA is free software: you can redistribute it and/or modify it under the **
**  terms of the GNU General Public License as published by the Free Software   **
**  Foundation, version 3 of the license or any later version.                  **
**                                                                              **
**  This application and its source code is distributed AS-IS, WITHOUT ANY      **
**  WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS   **
**  FOR A PARTICULAR PURPOSE. See the GNU General Public License for more       **
**  details.                                                                    **
**                                                                              **
**  You should have recieved a copy of the GNU General Public License along     **
**  with this code. If not, see <http://www.gnu.org/licenses/>                  **
**                                                                              **
**  ENIGMA is an environment designed to create games and other programs with a **
**  high-level, fully compilable language. Developers of ENIGMA or anything     **
**  associated with ENIGMA are in no way responsible for its users or           **
**  applications created by its users, or damages caused by the environment     **
**  or programs made in the environment.                                        **
**                                                                              **
\********************************************************************************/

#include <stdio.h>
#include <iostream>
#include <fstream>
#include <limits>

using namespace std;


#include "syntax/syncheck.h"
#include "parser/parser.h"

#include "backend/GameData.h"
#include "parser/object_storage.h"
#include "compiler/compile_common.h"

#include "backend/ideprint.h"

#include "languages/lang_CPP.h"

static_assert(sizeof(int) == 4,
              "The ENIGMA game module format requires 32-bit int.");


inline bool writei(int x, FILE *f) {
  return f != nullptr && fwrite(&x, sizeof(x), 1, f) == 1;
}

int lang_CPP::module_write_paths(const GameData &game, FILE *gameModule)
{
  if (gameModule == nullptr) {
    user << "Cannot write paths: invalid game module stream." << flushl;
    return 15;
  }
	
  // Now we're going to add paths
  edbg << "Adding " << game.paths.size() << " Paths to Game Module: " << flushl;

  if (game.paths.size() >
      static_cast<size_t>(std::numeric_limits<int>::max())) {
    user << "Too many paths for the game module format." << flushl;
    return 14;
  }
  // Validate all point counts before writing anything.
  for (size_t i = 0; i < game.paths.size(); ++i) {
    if (static_cast<size_t>(game.paths[i]->points().size()) >
        static_cast<size_t>(std::numeric_limits<int>::max())) {
      user << "Path `" << game.paths[i].name
           << "' contains too many points for the game module format."
           << flushl;
      return 14;
    }
   }
  //Magic Number
  if (fwrite("PTH ", 1, 4, gameModule) != 4) {
    user << "Failed to write paths module header." << flushl;
    return 15;
  }

  //Indicate how many
  const int path_count = static_cast<int>(game.paths.size());
  if (!writei(path_count, gameModule)) {
    user << "Failed to write paths count." << flushl;
    return 15;
  }

  int path_maxid = 0;
  for (int i = 0; i < path_count; i++)
    if (game.paths[i].id() > path_maxid)
      path_maxid = game.paths[i].id();

  if (!writei(path_maxid, gameModule)) {
    user << "Failed to write maximum path ID." << flushl;
    return 15;
  }

  for (int i = 0; i < path_count; i++)
  {
    if (!writei(game.paths[i].id(), gameModule) ||
        !writei(game.paths[i]->smooth(), gameModule) ||
        !writei(game.paths[i]->closed(), gameModule) ||
        !writei(game.paths[i]->precision(), gameModule)) {
      user << "Failed to write path properties." << flushl;
      return 15;
   }
    // possibly snapX/Y?

    // Track how many path points we're copying
    const size_t point_count = game.paths[i]->points().size();
    if (point_count > static_cast<size_t>(std::numeric_limits<int>::max())) {
      user << "Path `" << game.paths[i].name
           << "' contains too many points for the game module format." << flushl;
      return 14;
    }
    const int pointCount = static_cast<int>(point_count);

    if (!writei(pointCount, gameModule)) {
      user << "Failed to write path point count." << flushl;
      return 15;
    }

    for (int ii = 0; ii < pointCount; ii++)
    {
      if (!writei(game.paths[i]->points(ii).x(), gameModule) ||
          !writei(game.paths[i]->points(ii).y(), gameModule) ||
          !writei(game.paths[i]->points(ii).speed(), gameModule)) {
        user << "Failed to write path point data." << flushl;
        return 15;
      }
    }
  }

  edbg << "Done writing paths." << flushl;
  return 0;
}
