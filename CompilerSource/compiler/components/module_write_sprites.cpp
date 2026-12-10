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

#include "backend/GameData.h"
#include "parser/object_storage.h"
#include "compiler/compile_common.h"

#include "backend/ideprint.h"

inline bool writei(int x, FILE *f) {
  return f != nullptr && fwrite(&x, sizeof(x), 1, f) == 1;
}

#include "languages/lang_CPP.h"
int lang_CPP::module_write_sprites(const GameData &game, FILE *gameModule)
{
  if (gameModule == nullptr) return 1;
	
  // Now we're going to add sprites
  edbg << game.sprites.size() << " Adding Sprites to Game Module: " << flushl;

  //Magic Number
  if (fwrite("SPR ", 4, 1, gameModule) != 1) return 1;

  //Indicate how many
  if (game.sprites.size() >
      static_cast<size_t>(std::numeric_limits<int>::max())) {
    return 14;
  }

  const int sprite_count = static_cast<int>(game.sprites.size());
  if (!writei(sprite_count, gameModule)) return 1;


  int sprite_maxid = 0;
  for (size_t i = 0; i < game.sprites.size(); ++i)
    if (game.sprites[i].id() > sprite_maxid)
      sprite_maxid = game.sprites[i].id();
  fwrite(&sprite_maxid,4,1,gameModule);

  for (int i = 0; i < sprite_count; i++)
  {
    if (!writei(game.sprites[i].id(), gameModule)) return 1;

    // Track how many subImages we're copying
    const size_t sub_count = game.sprites[i].image_data.size();
    if (sub_count > static_cast<size_t>(std::numeric_limits<int>::max())) {
      user << "Sprite `" << game.sprites[i].name
           << "' contains too many subimages for the game module format." << flushl;
      return 14;
    }
    const int subCount = static_cast<int>(sub_count);

    int swidth = 0, sheight = 0;
    for (size_t ii = 0; ii < sub_count; ++ii)
    {
      if (!swidth and !sheight) {
        swidth =  game.sprites[i].image_data[ii].width;
        sheight = game.sprites[i].image_data[ii].height;
      }
      else if (swidth != game.sprites[i].image_data[ii].width
           || sheight != game.sprites[i].image_data[ii].height) {
        user << "Subimages of sprite `" << game.sprites[i].name << "' vary in dimensions; do not want." << flushl;
        return 14;
      }
    }
    if (swidth <= 0 || sheight <= 0 || subCount == 0) {
      user << "Subimages of sprite `" << game.sprites[i].name << "' have zero size." << flushl;
      return 14;
    }


    // The module format stores the uncompressed RGBA size as an int.
    const size_t max_size =
        static_cast<size_t>(std::numeric_limits<int>::max());

    if (static_cast<size_t>(swidth) > max_size / 4 ||
        static_cast<size_t>(sheight) >
            max_size / (static_cast<size_t>(swidth) * 4)) {
      user << "Sprite `" << game.sprites[i].name
           << "' dimensions exceed the game module format limits." << flushl;
      return 14;
    }

    const int unpacked_size =
        static_cast<int>(static_cast<size_t>(swidth) *
                         static_cast<size_t>(sheight) * 4);

    if (!writei(swidth, gameModule) ||
        !writei(sheight, gameModule) ||
        !writei(game.sprites[i]->origin_x(), gameModule) ||
        !writei(game.sprites[i]->origin_y(), gameModule) ||
        !writei(game.sprites[i]->bbox_top(), gameModule) ||
        !writei(game.sprites[i]->bbox_bottom(), gameModule) ||
        !writei(game.sprites[i]->bbox_left(), gameModule) ||
        !writei(game.sprites[i]->bbox_right(), gameModule) ||
        !writei(game.sprites[i]->bbox_mode(), gameModule) ||
        !writei(game.sprites[i]->shape(), gameModule) ||
        !writei(subCount, gameModule)) {
      return 1;
    }

    for (size_t ii = 0; ii < sub_count; ++ii)
    {
      //strans = game.sprites[i].image_data[ii].transColor, fwrite(&idttrans,4,1,exe); //Transparent color
      if (!writei(unpacked_size, gameModule)) return 1;
      const size_t pixel_size =
          game.sprites[i].image_data[ii].pixels.size();
      if (pixel_size > static_cast<size_t>(std::numeric_limits<int>::max())) {
        user << "Subimage " << ii << " of sprite `"
             << game.sprites[i].name
             << "' is too large for the game module format." << flushl;
        return 14;
      }
      if (!writei(static_cast<int>(pixel_size), gameModule)) return 1;
      if (pixel_size != 0 &&
          fwrite(game.sprites[i].image_data[ii].pixels.data(), 1,
                 pixel_size, gameModule) != pixel_size) return 1;

      if (!writei(0, gameModule)) return 1;
    }
  }

  edbg << "Done writing sprites." << flushl;
  return 0;
}
