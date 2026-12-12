/********************************************************************************\
**                                                                              **
**  Copyright (C) 2008 Josh Ventura                                             **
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

#include "parser/object_storage.h"
#include "compiler/compile_common.h"

#include "backend/ideprint.h"
#include "languages/lang_CPP.h"

static bool writei_checked(int x, FILE *f) {
  return f != nullptr && fwrite(&x, sizeof(x), 1, f) == 1;
}

int lang_CPP::module_write_backgrounds(const GameData &game, FILE *gameModule)
{
if (gameModule == nullptr) {
  return 1;
}
	
  // Now we're going to add backgrounds
  edbg << game.backgrounds.size() << " Adding Backgrounds to Game Module: " << flushl;

  //Magic Number
  if (fwrite("BKG ", 4, 1, gameModule) != 1) {
  return 1;
  }

  //Indicate how many
  if (game.backgrounds.size() >
     static_cast<size_t>(std::numeric_limits<int>::max())) {
    return 14;
  }
  const int back_count = static_cast<int>(game.backgrounds.size());

  if (!writei_checked(back_count, gameModule)) {
    return 1;
  }
  int back_maxid = 0;
    
  for (size_t i = 0; i < game.backgrounds.size(); ++i) {

  if (game.backgrounds[i].id() > back_maxid) {
    back_maxid = game.backgrounds[i].id();
   }
 }
 if (!writei_checked(back_maxid, gameModule)) {
  return 1;
 }

  for (size_t i = 0; i < game.backgrounds.size(); ++i)
  {
    if (!writei_checked(game.backgrounds[i].id(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i].image_data.width, gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i].image_data.height, gameModule)) return 1;

    if (!writei_checked(game.backgrounds[i].legacy_transparency, gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->smooth_edges(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->preload(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->use_as_tileset(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->tile_width(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->tile_height(), gameModule)) return 1;;
    if (!writei_checked(game.backgrounds[i]->horizontal_offset(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->vertical_offset(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->horizontal_spacing(), gameModule)) return 1;
    if (!writei_checked(game.backgrounds[i]->vertical_spacing(), gameModule)) return 1;

    const size_t pixel_size = game.backgrounds[i].image_data.pixels.size();
    if (pixel_size > static_cast<size_t>(std::numeric_limits<int>::max())) {
      user << "Background `" << game.backgrounds[i].name
           << "' image data is too large for the game module format." << flushl;
      return 14;
    }
    const int sz = static_cast<int>(pixel_size);
    if (!writei_checked(sz, gameModule)) {
     return 1;
     }
    if (sz > 0 &&
    fwrite(game.backgrounds[i].image_data.pixels.data(),
           1, pixel_size, gameModule) != pixel_size) {
   return 1;
   }
  }

  edbg << "Done writing backgrounds." << flushl;
  return 0;
}
