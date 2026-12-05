/** Copyright (C) 2008-2011 Josh Ventura
*** Copyright (C) 2021 Nabeel Danish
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

/**
 * @file  graphics_object.h
 * @brief Adds a collisions-related tier following the transform tier.
 */

#include "collisions_object.h"
#include "Universal_System/math_consts.h"
#include "Universal_System/Resources/sprites.h"
#include "Universal_System/Resources/sprites_internal.h"

#include <cmath>
#include <limits>
#include <floatcomp.h>

using enigma_user::sprite_get_bbox_right_relative;
using enigma_user::sprite_get_bbox_left_relative;
using enigma_user::sprite_get_bbox_top_relative;
using enigma_user::sprite_get_bbox_bottom_relative;

namespace enigma
{
	///safe bounding box conversion helper function
      static inline int bbox_to_int(double value)
    {
        if (std::isnan(value))
            return 0;

        const double min_value =
            static_cast<double>(std::numeric_limits<int>::min());

        const double max_value =
            static_cast<double>(std::numeric_limits<int>::max());

        if (value <= min_value)
            return std::numeric_limits<int>::min();
        if (value >= max_value)
            return std::numeric_limits<int>::max();

        return static_cast<int>(value);
    }
    	
    static inline int bbox_quadrant(double angle)
    {
      if (!std::isfinite(angle))
          return 0;

       return static_cast<int>(
        std::fmod(std::fmod(angle, 360.0) + 360.0, 360.0) / 90.0
       );
    }

    int object_collisions::$bbox_left() const
    {
        if (fzero(image_angle))
            return (image_xscale >= 0) ?
                   ((mask_index >= 0 ? sprite_get_bbox_left_relative(mask_index)*image_xscale : (sprite_index >= 0 ? sprite_get_bbox_left_relative(sprite_index)*image_xscale : 0)) + x + .5) :
                   ((mask_index >= 0 ? (sprite_get_bbox_right_relative(mask_index) + 1)*image_xscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_right_relative(sprite_index) + 1)*image_xscale - 1: 0)) + x + .5);

        const double arad = image_angle*(std::acos(-1.0)/180.0);
        const int quad = bbox_quadrant(image_angle);
        double w, h;
        w = ((image_xscale >= 0)^(quad == 1 || quad == 2)) ?
            (mask_index >= 0 ? sprite_get_bbox_left_relative(mask_index)*image_xscale : (sprite_index >= 0 ? sprite_get_bbox_left_relative(sprite_index)*image_xscale : 0)) :
            (mask_index >= 0 ? (sprite_get_bbox_right_relative(mask_index) + 1)*image_xscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_right_relative(sprite_index) + 1)*image_xscale - 1: 0));
        h = ((image_yscale >= 0)^(quad == 2 || quad == 3)) ?
            (mask_index >= 0 ? sprite_get_bbox_top_relative(mask_index)*image_yscale : (sprite_index >= 0 ? sprite_get_bbox_top_relative(sprite_index)*image_yscale : 0)) :
            (mask_index >= 0 ? (sprite_get_bbox_bottom_relative(mask_index) + 1)*image_yscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_bottom_relative(sprite_index) + 1)*image_yscale - 1: 0));

        return bbox_to_int(cos(arad)*w + sin(arad)*h + x + .5);
    }

    int object_collisions::$bbox_right() const
    {
        if (fzero(image_angle))
            return (image_xscale >= 0) ?
                   ((mask_index >= 0 ? (sprite_get_bbox_right_relative(mask_index) + 1)*image_xscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_right_relative(sprite_index) + 1)*image_xscale - 1: 0)) + x + .5) :
                   ((mask_index >= 0 ? sprite_get_bbox_left_relative(mask_index)*image_xscale : (sprite_index >= 0 ? sprite_get_bbox_left_relative(sprite_index)*image_xscale : 0)) + x + .5);

        const double arad = image_angle*(std::acos(-1.0)/180.0);
        const int quad = bbox_quadrant(image_angle);
        double w, h;
        w = ((image_xscale >= 0)^(quad == 1 || quad == 2)) ?
            (mask_index >= 0 ? (sprite_get_bbox_right_relative(mask_index) + 1)*image_xscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_right_relative(sprite_index) + 1)*image_xscale - 1: 0)) :
            (mask_index >= 0 ? sprite_get_bbox_left_relative(mask_index)*image_xscale : (sprite_index >= 0 ? sprite_get_bbox_left_relative(sprite_index)*image_xscale : 0));
        h = ((image_yscale >= 0)^(quad == 2 || quad == 3)) ?
            (mask_index >= 0 ? (sprite_get_bbox_bottom_relative(mask_index) + 1)*image_yscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_bottom_relative(sprite_index) + 1)*image_yscale - 1: 0)) :
            (mask_index >= 0 ? sprite_get_bbox_top_relative(mask_index)*image_yscale : (sprite_index >= 0 ? sprite_get_bbox_top_relative(sprite_index)*image_yscale : 0));

        return bbox_to_int(cos(arad)*w + sin(arad)*h + x + .5);
    }

    int object_collisions::$bbox_top() const
    {
        if (fzero(image_angle))
            return (image_yscale >= 0) ?
                ((mask_index >= 0 ? sprite_get_bbox_top_relative(mask_index)*image_yscale : (sprite_index >= 0 ? sprite_get_bbox_top_relative(sprite_index)*image_yscale : 0)) + y + .5):
                ((mask_index >= 0 ? (sprite_get_bbox_bottom_relative(mask_index) + 1)*image_yscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_bottom_relative(sprite_index) + 1)*image_yscale - 1: 0)) + y + .5);

        const double arad = image_angle*(std::acos(-1.0)/180.0);
        const int quad = bbox_quadrant(image_angle);
        double w, h;
        w = ((image_xscale >= 0)^(quad == 2 || quad == 3)) ?
            (mask_index >= 0 ? (sprite_get_bbox_right_relative(mask_index) + 1)*image_xscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_right_relative(sprite_index) + 1)*image_xscale - 1: 0)) :
            (mask_index >= 0 ? sprite_get_bbox_left_relative(mask_index)*image_xscale : (sprite_index >= 0 ? sprite_get_bbox_left_relative(sprite_index)*image_xscale : 0));
        h = ((image_yscale >= 0)^(quad == 1 || quad == 2)) ?
            (mask_index >= 0 ? sprite_get_bbox_top_relative(mask_index)*image_yscale : (sprite_index >= 0 ? sprite_get_bbox_top_relative(sprite_index)*image_yscale : 0)) :
            (mask_index >= 0 ? (sprite_get_bbox_bottom_relative(mask_index) + 1)*image_yscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_bottom_relative(sprite_index) + 1)*image_yscale - 1: 0));

        return bbox_to_int(cos(arad)*h - sin(arad)*w + y + .5);
    }

    int object_collisions::$bbox_bottom() const
    {
        if (fzero(image_angle))
            return (image_yscale >= 0) ?
                ((mask_index >= 0 ? (sprite_get_bbox_bottom_relative(mask_index) + 1)*image_yscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_bottom_relative(sprite_index) + 1)*image_yscale - 1: 0)) + y + .5) :
                ((mask_index >= 0 ? sprite_get_bbox_top_relative(mask_index)*image_yscale : (sprite_index >= 0 ? sprite_get_bbox_top_relative(sprite_index)*image_yscale : 0)) + y + .5);

        const double arad = image_angle*(std::acos(-1.0)/180.0);
        const int quad = bbox_quadrant(image_angle);
        double w, h;
        w = ((image_xscale >= 0)^(quad == 2 || quad == 3)) ?
            (mask_index >= 0 ? sprite_get_bbox_left_relative(mask_index)*image_xscale : (sprite_index >= 0 ? sprite_get_bbox_left_relative(sprite_index)*image_xscale : 0)) :
            (mask_index >= 0 ? (sprite_get_bbox_right_relative(mask_index) + 1)*image_xscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_right_relative(sprite_index) + 1)*image_xscale - 1: 0));
        h = ((image_yscale >= 0)^(quad == 1 || quad == 2)) ?
            (mask_index >= 0 ? (sprite_get_bbox_bottom_relative(mask_index) + 1)*image_yscale - 1 : (sprite_index >= 0 ? (sprite_get_bbox_bottom_relative(sprite_index) + 1)*image_yscale - 1: 0)) :
            (mask_index >= 0 ? sprite_get_bbox_top_relative(mask_index)*image_yscale : (sprite_index >= 0 ? sprite_get_bbox_top_relative(sprite_index)*image_yscale : 0));

        return bbox_to_int(cos(arad)*h - sin(arad)*w + y + .5);
    }

    const BoundingBox object_collisions::$bbox_relative() const
    {
        if (mask_index >= 0)
            return sprite_get_bbox_relative(mask_index);
        if (sprite_index >= 0)
            return sprite_get_bbox_relative(sprite_index);
        return BoundingBox{0, 0, 0, 0};
    }
    
    const BoundingBox& object_collisions::$bbox() const
    {
        if (mask_index >= 0)
            return sprite_get_bbox(mask_index);
        if (sprite_index >= 0)
            return sprite_get_bbox(sprite_index);

        static const BoundingBox empty_bbox{0, 0, 0, 0};
        return empty_bbox;
    }

    object_collisions::object_collisions(): object_transform() {
        mask_index = -1;
        solid = false;		 
        polygon_index = -1;
        polygon_xscale = polygon_yscale = 1;
        polygon_angle = 0;
    }

    object_collisions::object_collisions(unsigned _id,int _objid): object_transform(_id,_objid) {
        mask_index = -1;
        solid = false;		
        polygon_index = -1;
        polygon_xscale = polygon_yscale = 1;
        polygon_angle = 0;
    }

    object_collisions::~object_collisions() {}
}
