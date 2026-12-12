/********************************************************************************\
**                                                                              **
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

static bool writei_checked(int x, FILE *f) {
  return f != nullptr && fwrite(&x, sizeof(x), 1, f) == 1;
}

int lang_CPP::module_write_sounds(const GameData &game, FILE *gameModule)

{
  if (gameModule == nullptr) {
    return 1;
  }

  edbg << game.sounds.size() << " Sounds:" << flushl;

  // Validate all sounds before writing the SND chunk.
  size_t sound_count = 0;
  int sound_maxid = 0;

 

  for (size_t i = 0; i < game.sounds.size(); ++i) {
    edbg << " " << game.sounds[i].name << flushl;

    if (game.sounds[i].id() > sound_maxid) {
      sound_maxid = game.sounds[i].id();
    }

    const size_t sound_size = game.sounds[i].audio.size();

    if (sound_size == 0) {
      continue;
    }

    if (sound_size >
        static_cast<size_t>(std::numeric_limits<int>::max())) {
      user << "Sound `" << game.sounds[i].name
           << "' is too large for the game module format."
           << flushl;
      return 14;

    }

    if (sound_count >=
        static_cast<size_t>(std::numeric_limits<int>::max())) {
      user << "Too many sounds for the game module format."
           << flushl;
      return 14;
    }
    ++sound_count;
  }

  const int sound_count32 = static_cast<int>(sound_count);

  // Write SND chunk header.
  if (fwrite("SND ", 4, 1, gameModule) != 1) {
    return 1;

  }

  if (!writei_checked(sound_count32, gameModule) ||
      !writei_checked(sound_maxid, gameModule)) {
    return 1;
  }

  // Write sound records.
  for (size_t i = 0; i < game.sounds.size(); ++i) {
    const size_t sound_size = game.sounds[i].audio.size();

    if (sound_size == 0) {
      continue;
    }

    if (!writei_checked(game.sounds[i].id(), gameModule) ||
        !writei_checked(static_cast<int>(sound_size), gameModule)) {
      return 1;
    }

    if (fwrite(game.sounds[i].audio.data(),
               1, sound_size, gameModule) != sound_size) {
      return 1;
    }
  }

  edbg << "Done writing sounds." << flushl;
  return 0;
}
