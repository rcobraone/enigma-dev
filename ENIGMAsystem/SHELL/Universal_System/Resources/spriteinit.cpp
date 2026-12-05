/** Copyright (C) 2008-2011 Josh Ventura
***
*** This file is a part of the ENIGMA Development Environment.
***
*** ENIGMA is free software: you can redistribute it and/or modify it under the
*** terms of the GNU General Public License as published by the Free Software
*** Foundation, version 3 of the license or any later version.
***
*** This application and its source code is distributed AS-IS, WITHOUT ANY
*** WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
*** FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
*** details.
***
*** You should have received a copy of the GNU General Public License along
*** with this code. If not, see <http://www.gnu.org/licenses/>
**/

#include "libEGMstd.h"
#include "resinit.h"
#include "sprites_internal.h"
#include "Universal_System/zlib.h"
#include "Platforms/General/fileio.h"
#include "Graphics_Systems/graphics_mandatory.h"
#include "Platforms/platforms_mandatory.h"
#include "Widget_Systems/widgets_mandatory.h"

#include <cstring>
#include <string>
#include <limits>
#include <new>

using enigma_user::toString;

namespace enigma
{
  void exe_loadsprs(FILE_t *exe)
  {
    int nullhere;
    unsigned sprid, width, height, bbt, bbb, bbl, bbr, bbm, shape;
    int xorig, yorig;

    if (!fread_wrapper(&nullhere,4,1,exe)) return;
    if (memcmp(&nullhere, "SPR ", sizeof(int)) != 0)
      return;

    // Determine how many sprites we have
    int sprcount;
    if (!fread_wrapper(&sprcount,4,1,exe)) return;
    if (sprcount < 0) return;

    // Fetch the highest ID we will be using
    int spr_highid;
    if (!fread_wrapper(&spr_highid,4,1,exe)) return;
    if (spr_highid < 0 ||
        spr_highid == (std::numeric_limits<int>::max)()) return;

    if (sprcount == 0) return;
    if (static_cast<unsigned int>(sprcount) >
        static_cast<unsigned int>(spr_highid) + 1u) return;
    sprites.resize(spr_highid+1);

    for (int i = 0; i < sprcount; i++)
    {
      if (!fread_wrapper(&sprid, 4,1,exe)) return;
      if (sprid > static_cast<unsigned int>(spr_highid)) return;
      if (!fread_wrapper(&width, 4,1,exe)) return;
      if (!fread_wrapper(&height,4,1,exe)) return;
      if (!fread_wrapper(&xorig, 4,1,exe)) return;
      if (!fread_wrapper(&yorig, 4,1,exe)) return;
      if (!fread_wrapper(&bbt, 4,1,exe)) return;
      if (!fread_wrapper(&bbb, 4,1,exe)) return;
      if (!fread_wrapper(&bbl, 4,1,exe)) return;
      if (!fread_wrapper(&bbr, 4,1,exe)) return;
      if (!fread_wrapper(&bbm, 4,1,exe)) return;
      if (!fread_wrapper(&shape, 4,1,exe)) return;

      collision_type coll_type;
      switch (shape)
      {
        case ct_precise: coll_type = ct_precise; break;
        case ct_bbox: coll_type = ct_bbox; break;
        case ct_ellipse: coll_type = ct_ellipse; break;
        case ct_diamond: coll_type = ct_diamond; break;
        case ct_polygon: coll_type = ct_bbox; break; //FIXME: Change to ct_polygon once polygons are supported.
        case ct_circle: coll_type = ct_circle; break;
        default: coll_type = ct_bbox; break;
      };

      int subimages;
      if (!fread_wrapper(&subimages,4,1,exe)) return; //co//ut << "Subimages: " << subimages << endl;
      if (subimages < 0 || width == 0 || height == 0) {
        DEBUG_MESSAGE(
            "Sprite load error: Invalid image dimensions or subimage count.",
            MESSAGE_TYPE::M_ERROR);
        return;
      }
      Sprite spr(width, height, xorig, yorig);

      if (bbr < bbl || bbb < bbt ||
          bbr > width || bbb > height) {
        DEBUG_MESSAGE("Sprite load error: Invalid bounding box.",
                      MESSAGE_TYPE::M_ERROR);
        return;
      }
     
      spr.SetBBox(bbl, bbt, bbr-bbl, bbb-bbt);
      
      for (int ii=0;ii<subimages;ii++)
      {
        int unpacked;
        if (!fread_wrapper(&unpacked,4,1,exe)) return;
        if (unpacked < 0) return;

        const size_t sw = static_cast<size_t>(width);
        const size_t sh = static_cast<size_t>(height);

        if (sw > std::numeric_limits<size_t>::max() / sh)
          return;

        const size_t pixel_count = sw * sh;

        if (pixel_count >
            std::numeric_limits<size_t>::max() / 4u)
          return;

        const size_t expected_size = pixel_count * 4u;

        if (expected_size >
            static_cast<size_t>((std::numeric_limits<int>::max)()) ||
            static_cast<size_t>(unpacked) != expected_size) {
          DEBUG_MESSAGE(
              "Sprite load error: Invalid decompressed image size.",
              MESSAGE_TYPE::M_ERROR);
          return;
        }

        unsigned int size;
        if (!fread_wrapper(&size,4,1,exe)) return; //co//ut << "Alloc size: " << size << endl;
        if (size == (std::numeric_limits<unsigned int>::max)()) return;
        unsigned char* cpixels = new (std::nothrow) unsigned char[static_cast<size_t>(size) + 1];
        if (!cpixels)
        {  //FIXME: Uncomment these when tostring is available
          DEBUG_MESSAGE("Failed to load sprite: Cannot allocate enough memory "+ toString(unpacked), MESSAGE_TYPE::M_ERROR);
          return;
        }
        unsigned int sz2=fread_wrapper(cpixels,1,size,exe);
        if (size!=sz2) {
          DEBUG_MESSAGE("Failed to load sprite: Data is truncated before exe end. Read "+toString(sz2)+
                                  " out of expected "+toString(size), MESSAGE_TYPE::M_ERROR);
          delete[] cpixels;                                  
          return;
        }
        if (unpacked == std::numeric_limits<unsigned int>::max()) {
          DEBUG_MESSAGE("Sprite load error: Invalid decompressed size", MESSAGE_TYPE::M_ERROR);
          delete[] cpixels;
          return;
        }
        const size_t unpacked_size = static_cast<size_t>(unpacked);
        if (unpacked_size == (std::numeric_limits<size_t>::max)()) {
          delete[] cpixels;
          return;
        }
        unsigned char* pixels =
            new (std::nothrow) unsigned char[unpacked_size + 1];
        if (!pixels) {
          delete[] cpixels;
          return;
        }
        if (zlib_decompress(cpixels,size,unpacked,pixels) != unpacked)
        {
          DEBUG_MESSAGE("Sprite load error: Sprite does not match expected size", MESSAGE_TYPE::M_ERROR);
          delete[] pixels;
          delete[] cpixels;         
          continue;
        }
        delete[] cpixels;

        unsigned char* collision_data = 0;
        switch (coll_type)
        {
          case ct_precise: collision_data = pixels; break;
          case ct_circle:
          case ct_ellipse:
          case ct_diamond:
          case ct_bbox: collision_data = 0; break;
          case ct_polygon: collision_data = 0; break; //FIXME: Support vertex data.
          default: collision_data = 0; break;
        };

        spr.AddSubimage(RawImage(pixels, width, height), coll_type, collision_data);
        
        if (!fread_wrapper(&nullhere,4,1,exe)) return;

        if (nullhere)
        {
          DEBUG_MESSAGE("Sprite load error: Null terminator expected", MESSAGE_TYPE::M_ERROR);
          return;
        }
      }
      
      sprites.assign(sprid, std::move(spr));
    }
  }
}
