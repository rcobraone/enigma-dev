/** Copyright (C) 2008-2011 Josh Ventura
*** Copyright (C) 2014 Seth N. Hetu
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

#include <algorithm>
#include <map>
#include <math.h>
#include <memory>
#include <string>
#include <limits>
#include <new>
#include <utility>
#include <cmath>
#include <cassert>
#include <limits.h>
#include "var4.h"
#include "reflexive_types.h"

#include "Platforms/platforms_mandatory.h"
#include "Platforms/General/PFwindow.h"
#include "Widget_Systems/widgets_mandatory.h"
#include "Graphics_Systems/graphics_mandatory.h"
#include "Universal_System/Instances/callbacks_events.h"
#include "libEGMstd.h"
#include "Instances/instance_system.h"
#include "Instances/instance.h"
#include "Object_Tiers/planar_object.h"
#include "Resources/backgrounds.h"

#include "roomsystem.h"
#include "depth_draw.h"

#include "Platforms/General/PFmain.h"

#include "lives.h"
#include <string.h>

namespace enigma_user
{

int room_speed  = 60;

int room_width  = 640;
int room_height = 480;

int room_first = 0;
int room_last = 0;

int room_persistent = 0;
var room_caption = "";

int background_color = 0xFFFFFF;
int background_showcolor=1;

var background_visible, background_foreground, background_index, background_x, background_y, background_htiled,
    background_vtiled, background_hspeed, background_vspeed, background_alpha, background_coloring, background_width,
    background_height, background_xscale, background_yscale;

int view_current = 0;
int view_enabled = 0;
room_view_array_type
    view_hborder, view_hport, view_hspeed, view_hview, view_object, view_vborder,
    view_visible, view_vspeed, view_wport, view_wview, view_xport, view_xview,
    view_yport, view_yview, view_angle;

}

namespace enigma
{

  roomstruct** roomdata;
  roomstruct** roomorder;

static void test_room_order_integrity()
{
  assert(enigma::valid_room_order());
}

static inline bool can_add_room(size_t room_count)
{
  return room_count < static_cast<size_t>(
      std::numeric_limits<int>::max());
}

  void follow_object(int vob, size_t vc)
  {
    using namespace enigma_user;
    if (vc >= 8) {
      return;
    }
    if (!valid_view_dimensions(view_wview[vc], view_hview[vc])) {
      return;
    }
    if (view_hborder[vc] < 0 || view_vborder[vc] < 0 ||
        view_hspeed[vc] < -1 || view_vspeed[vc] < -1) {
      return;
    }
    if (!std::isfinite(static_cast<double>(view_hspeed[vc])) ||
        !std::isfinite(static_cast<double>(view_vspeed[vc])) ||
        !std::isfinite(static_cast<double>(view_hborder[vc])) ||
        !std::isfinite(static_cast<double>(view_vborder[vc]))) {
      return;
    }
    object_basic *instanceexists = fetch_instance_by_int(vob);

    if (instanceexists)
    {
      object_planar* vobr = (object_planar*)instanceexists;

      double vobx = vobr->x, voby = vobr->y;
      if (!std::isfinite(vobx) || !std::isfinite(voby)) {
        return;
      }
      //int bbl=*vobr.x+*vobr.bbox_left,bbr=*vobr.x+*vobr.bbox_right,bbt=*vobr.y+*vobr.bbox_top,bbb=*vobr.y+*vobr.bbox_bottom;
      //if (bbl<view_xview[vc]+view_hbor[vc]) view_xview[vc]=bbl-view_hbor[vc];

      double vbc_h, vbc_v;
      (view_hborder[vc] > view_wview[vc]/2) ? vbc_h = view_wview[vc]/2 : vbc_h = view_hborder[vc];
      (view_vborder[vc] > view_hview[vc]/2) ? vbc_v = view_hview[vc]/2 : vbc_v = view_vborder[vc];

      if (view_hspeed[vc] == -1)
      {
        if (vobx < view_xview[vc] + vbc_h)
          view_xview[vc] = vobx - vbc_h;
        else if (vobx > view_xview[vc] + view_wview[vc] - vbc_h)
          view_xview[vc] = vobx + vbc_h - view_wview[vc];
      }
      else
      {
        if (vobx < view_xview[vc] + vbc_h)
        {
          view_xview[vc] -= view_hspeed[vc];
          if (view_xview[vc] < vobx - vbc_h)
            view_xview[vc] = vobx - vbc_h;
        }
        else if (vobx > view_xview[vc] + view_wview[vc] - vbc_h)
        {
          view_xview[vc] += view_hspeed[vc];
          if (view_xview[vc] > vobx + vbc_h - view_wview[vc])
            view_xview[vc] = vobx + vbc_h - view_wview[vc];
        }
      }

      if (view_vspeed[vc] == -1)
      {
        if (voby < view_yview[vc] + vbc_v)
          view_yview[vc] = voby - vbc_v;
        else if (voby > view_yview[vc] + view_hview[vc] - vbc_v)
          view_yview[vc] = voby + vbc_v - view_hview[vc];
      }
      else
      {
        if (voby < view_yview[vc] + vbc_v)
        {
          view_yview[vc] -= view_vspeed[vc];
          if (view_yview[vc] < voby - vbc_v)
            view_yview[vc] = voby - vbc_v;
        }
        if (voby > view_yview[vc] + view_hview[vc] - vbc_v)
        {
          view_yview[vc] += view_vspeed[vc];
          if (view_yview[vc] > voby + vbc_v - view_hview[vc])
            view_yview[vc] = voby + vbc_v - view_hview[vc];
        }
      }

      const double max_x = std::max(
          0.0, static_cast<double>(room_width) - view_wview[vc]);
      const double max_y = std::max(
          0.0, static_cast<double>(room_height) - view_hview[vc]);

      view_xview[vc] = std::max(
          0.0, std::min(static_cast<double>(view_xview[vc]), max_x));
      view_yview[vc] = std::max(
          0.0, std::min(static_cast<double>(view_yview[vc]), max_y));
    }
  }


  void roomstruct::end() {
    // Fire the Room End event.
    instance_event_iterator = &dummy_event_iterator;
    for (enigma::iterator it = enigma::instance_list_first(); it; ++it) {
      it->myevent_roomend();
    }
    // This needs to be a separate loop because the room end event for some object may
    // access another instance.
    for (enigma::iterator it = enigma::instance_list_first(); it; ++it) {
      // Destroy the object if it is not persistent
      if (!((object_planar*)*it)->persistent)
        enigma_user::instance_destroy(it->id, false);
    }
  }

  void roomstruct::gotome(bool gamestart)
  {
    using namespace enigma_user;

    // Allocate bookkeeping storage before changing room state.
    std::vector<int> created;
    try
    {
      created.reserve(instances.size());
    }
    catch (const std::bad_alloc&)
    {
      return;
    }
    {
      return;
    }

    this->end();

    perform_callbacks_clean_up_roomend();

    // Set the index to self
    room.rval.d = id;
    room_caption = cap;
    room_width   = width;
    room_height  = height;
    room_speed   = spd;
    room_persistent = persistent;
    background_color = backcolor;
    background_showcolor = drawbackcolor;

    if (gamestart) {
      reset_lives();
    }

    //We may still be holding on to deactivated instances; they can interact badly with existing instances in certain cases.
    instance_deactivated_list.clear();

    // Initialize background variants so they do not throw uninitialized variable access errors.
    for (unsigned i=0;i<8;i++) {
      background_visible[i] = backs[i].visible;
      background_foreground[i] = backs[i].foreground;
      background_index[i] = backs[i].background;
      background_x[i] = backs[i].area_x; background_y[i] = backs[i].area_y;
      background_hspeed[i] = backs[i].horSpeed; background_vspeed[i] = backs[i].verSpeed;
      background_htiled[i] = backs[i].tileHor; background_vtiled[i] = backs[i].tileVert;
      background_alpha[i] = backs[i].alpha;
      background_coloring[i] = backs[i].color;
      if (enigma_user::background_exists(background_index[i])) {
        background_width[i] = background_get_width(background_index[i]); background_height[i] = background_get_height(background_index[i]);
      background_xscale[i] =
          (backs[i].stretch && background_width[i] > 0)
              ? static_cast<double>(room_width) / background_width[i]
              : 1.0;
      background_yscale[i] =
          (backs[i].stretch && background_height[i] > 0)
              ? static_cast<double>(room_height) / background_height[i]
              : 1.0;
      }
      else {
        background_width[i] = 0; background_height[i] = 0;
        background_xscale[i] = 1;
        background_yscale[i] = 1;
      }
    }
    //Backgrounds end

    view_enabled = views_enabled;

    // Initialize view variants so they do not throw uninitialized variable access errors.
    for (unsigned i=0;i<8;i++) {
      view_xview[i] = views[i].area_x; view_yview[i] = views[i].area_y; view_wview[i] = views[i].area_w; view_hview[i] = views[i].area_h;
      view_xport[i] = views[i].port_x; view_yport[i] = views[i].port_y; view_wport[i] = views[i].port_w; view_hport[i] = views[i].port_h;
      view_object[i] = views[i].object2follow;
      view_hborder[i] = views[i].hborder; view_vborder[i] = views[i].vborder; view_hspeed[i] = views[i].hspd; view_vspeed[i] = views[i].vspd;
      view_visible[i] = (bool)views[i].start_vis;
      view_angle[i] = 0;
    }
    
    // In pull request 1831, it was decided to adopt GMS behavior instead of GM8.
    // The window is no longer moved, centered, or resized when switching rooms.
    // This is always true, even if the room sizes are different.
    enigma_user::window_default(false);
    // window sized by first room, can make visible now
    enigma_user::window_set_visible(true);
    enigma_user::io_clear();
    // we only initialize the screen and clear the window color during game start
    // NOTE: no version of GM has EVER reset the drawing color or alpha during room transition
    if (gamestart) {
      enigma_user::screen_init();
      enigma_user::screen_refresh();
    }

    //Load tiles
    delete_tiles();
    for (enigma::diter dit = drawing_depths.rbegin(); dit != drawing_depths.rend(); dit++){
      if (dit->second.tiles.size()){
        dit->second.tiles.clear();
      }
    }
    for (size_t i = 0; i < tiles.size(); i++) {
      tile t = tiles[i];
      drawing_depths[t.depth].tiles.push_back(t);
    }
    load_tiles();
    //Tiles end

    std::vector<int> created;
    created.reserve(instances.size());
    
    for (const inst &obj : instances)
    {
      if (!enigma::fetch_instance_by_id(obj.id))
      {
        object_basic *instance =
            instance_create_id(obj.x, obj.y, obj.obj, obj.id);

        if (instance)
          created.emplace_back(obj.id);
      }
    }

    instance_event_iterator = &dummy_event_iterator;

    // Fire the rooms preCreation code. This code includes instance sprite transformations added in the room editor.
    // (NOTE: This code uses instance_deactivated_list to look up instances by ID, in addition to the normal lookup approach).
    if (precreatecode) {
      precreatecode();
    }

    // Fire the create event of all the new instances.
    for (int instance_id : created)
    {
      enigma::fetch_roominst_iter_by_id(instance_id);
      
      if (instance)
        instance->myevent_create();
    }

    // Fire the game start event for all the new instances, persistent objects don't matter since this is the first time
    // the game ran they won't even exist yet
    if (gamestart) {
      for (int instance_id : created)
      {
        enigma::fetch_roominst_iter_by_id(instance_id);
        if (instance)
          instance->myevent_gamestart();
      }
    }

    // Fire the rooms creation code. This includes instance creation code.
    // (NOTE: This code uses instance_deactivated_list to look up instances by ID, in addition to the normal lookup approach).
    if (createcode) {
      createcode();
    }

    // Fire the room start event for all persistent objects still kept alive and all the new instances
    for (enigma::iterator it = enigma::instance_list_first(); it; ++it) {
      it->myevent_roomstart();
    }
  }

  extern int room_loadtimecount;
  extern roomstruct grd_rooms[];
  extern size_t room_idmax;
  int room_switching_id = -1;
  int room_switching_restartgame = false;
  
  void rooms_load()
  {
    if (room_loadtimecount < 0)
      return;

    if (room_loadtimecount > 0 && room_idmax == 0)
      return;

    try {
      std::unique_ptr<roomstruct*[]> new_roomdata(
          new roomstruct*[room_idmax]());

      std::unique_ptr<roomstruct*[]> new_roomorder(
          new roomstruct*[static_cast<size_t>(room_loadtimecount)]());

      for (int i = 0; i < room_loadtimecount; ++i) {
        const int id = grd_rooms[i].id;

        if (id < 0 ||
            static_cast<size_t>(id) >= room_idmax ||
            new_roomdata[id] != nullptr) {
          return;
        }

        new_roomdata[id] = &grd_rooms[i];
        new_roomorder[static_cast<size_t>(i)] = &grd_rooms[i];
      }

      roomstruct** committed_roomdata = new_roomdata.release();
      roomstruct** committed_roomorder = new_roomorder.release();

      delete[] roomdata;
      delete[] roomorder;

      roomdata = committed_roomdata;
      roomorder = committed_roomorder;

      if (room_loadtimecount > 0) {
        enigma_user::room_first = roomorder[0]->id;
        enigma_user::room_last =
            roomorder[static_cast<size_t>(room_loadtimecount - 1)]->id;
      } else {
        enigma_user::room_first = 0;
        enigma_user::room_last = 0;            
      }
    }
    catch (const std::bad_alloc&) {
      return;
    }
  }
}


//Implement the "room" global before we continue
void enigma::roomv::function(const variant &oldval)
{
  const double requested_room = rval.d;

  if (std::isfinite(requested_room) &&
      requested_room >= static_cast<double>(
          std::numeric_limits<int>::min()) &&
      requested_room <= static_cast<double>(
          std::numeric_limits<int>::max()))
  {
    enigma_user::room_goto(static_cast<int>(requested_room));
  }

  rval.d = oldval.rval.d;
}
namespace enigma_user {
  enigma::roomv room;
}

#if DEBUG_MODE
#define errcheck(indx,err,v) \
  if (unsigned(indx) >= unsigned(enigma::room_idmax) or !enigma::roomdata[indx]) \
    return (DEBUG_MESSAGE(err, MESSAGE_TYPE::M_USER_ERROR), (v))
  #define errcheck_o(indx,err) \
  if (unsigned(indx) >= unsigned(enigma::room_loadtimecount)) \
    return (DEBUG_MESSAGE(err,MESSAGE_TYPE::M_USER_ERROR), 0)
#else
  #define errcheck(indx,err,v)
  #define errcheck_o(indx,err)
#endif

namespace enigma_user
{

static inline bool valid_room_index(int indx)
{
  return enigma::roomdata != nullptr &&
         indx >= 0 &&
         static_cast<size_t>(indx) < enigma::room_idmax &&
         enigma::roomdata[indx] != nullptr;
}

static inline bool get_current_room_index(int &index)
{
  const double value = room.rval.d;

  if (!std::isfinite(value) ||
      value < 0.0 ||
      value > static_cast<double>(
          std::numeric_limits<int>::max()) ||
      std::floor(value) != value)
  {
    return false;
  }

  index = static_cast<int>(value);
  return valid_room_index(index);
}

static inline bool valid_room_order_index(int indx)
{
  return enigma::roomorder != nullptr &&
         indx >= 0 &&
         indx < enigma::room_loadtimecount &&
         enigma::roomorder[indx] != nullptr;
}

int room_goto(int indx)
{
  if (!valid_room_index(indx))
    return 0;

  enigma::room_switching_id = indx;
  enigma::room_switching_restartgame = false;
  return 1;
}

int room_restart()
{
  int indx = -1;
  
  if (!get_current_room_index(indx))
    return 0;

  enigma::room_switching_id = indx;
  enigma::room_switching_restartgame = true;
  return 1;
}

string room_get_name(int indx)
{
  if (!valid_room_index(indx)) {
    return "<undefined>";
  } else {
    return enigma::roomdata[indx]->name;
  }
}

int room_goto_absolute(int indx)
{
if (!valid_room_order_index(indx))
    return 0;

  errcheck_o(indx,"Room index out of range");
  enigma::roomstruct *rit = enigma::roomorder[indx];
  int index = rit->id;

  enigma::room_switching_id = index;
  enigma::room_switching_restartgame = false;
  return 1;
}

#undef room_count
int room_count() {
  return enigma::room_loadtimecount;
}

int room_goto_first(bool restart_game)
{
  if (!valid_room_order_index(0))
    return 0;

  errcheck_o(0,"Game must have at least one room to do anything");
  enigma::roomstruct *rit = enigma::roomorder[0];
  enigma::room_switching_id = rit->id;
  enigma::room_switching_restartgame = restart_game;
  return 1;
}

int room_goto_next()
{
  int current = -1;
  if (!get_current_room_index(current))
    return 0;

  enigma::roomstruct *rit = enigma::roomdata[current];
  if (rit->order < 0 ||
      rit->order >= enigma::room_loadtimecount - 1 ||
      !valid_room_order_index(rit->order + 1))
    return 0;

  rit = enigma::roomorder[rit->order + 1];

  enigma::room_switching_id = rit->id;
  enigma::room_switching_restartgame = false;
  return 1;
}

int room_goto_previous()
{
  int current = -1;
  if (!get_current_room_index(current))
    return 0;

  enigma::roomstruct *rit = enigma::roomdata[current];
  if (rit->order <= 0 ||
      rit->order >= enigma::room_loadtimecount ||
      !valid_room_order_index(rit->order - 1))
    return 0;

  rit = enigma::roomorder[rit->order - 1];

  enigma::room_switching_id = rit->id;
  enigma::room_switching_restartgame = false;
  return 1;
}


int room_next(int num)
{
  if (!valid_room_index(num))
    return -1;
    
  enigma::roomstruct *rit = enigma::roomdata[num];
  if (rit->order < 0 ||
      rit->order >= enigma::room_loadtimecount - 1 ||
      !valid_room_order_index(rit->order + 1))
    return -1;
    
  return enigma::roomorder[rit->order + 1]->id;
}
int room_previous(int num)
{
  if (!valid_room_index(num))
    return -1;
    
  enigma::roomstruct *rit = enigma::roomdata[num];
  if (rit->order <= 0 ||
      rit->order >= enigma::room_loadtimecount ||
      !valid_room_order_index(rit->order - 1))
    return -1;
    
  return enigma::roomorder[rit->order - 1]->id;
}

bool room_exists(int roomid)
{
  return valid_room_index(roomid);
}

int room_set_width(int indx, int wid)
{
  if (!valid_room_index(indx) || wid <= 0)
    return 0;
  errcheck(indx,"Nonexistent room", 0);
  enigma::roomdata[indx]->width = wid;
  return 1;
}

int room_set_height(int indx, int hei)
{
  if (!valid_room_index(indx) || hei <= 0)
    return 0;
  errcheck(indx,"Nonexistent room", 0);
  enigma::roomdata[indx]->height = hei;
  return 1;
}

int room_set_background(int indx, int bind, bool vis, bool fore, bool back, double x, double y, bool htiled, bool vtiled, double hspeed, double vspeed, double alpha, int color)
{
if (!valid_room_index(indx) || bind < 0 || bind >= 8)
    return 0;

  if (!std::isfinite(x) ||
      !std::isfinite(y) ||
      !std::isfinite(hspeed) ||
      !std::isfinite(vspeed) ||
      !std::isfinite(alpha))
  {
    return 0;
  }
    
  enigma::backstruct &bk = enigma::roomdata[indx]->backs[bind];
  bk.visible = vis;
  bk.foreground = fore;
  bk.background = back;
  bk.area_x = x;
  bk.area_y = y;
  bk.tileHor = htiled;
  bk.tileVert = vtiled;
  bk.horSpeed = hspeed;
  bk.verSpeed = vspeed;
  bk.alpha = alpha;
  bk.color = color;
  return 1;
}

int room_set_view(int indx, int vind, int vis, int xview, int yview, int wview, int hview, int xport, int yport, int wport, int hport, int hborder, int vborder, int hspeed, int vspeed, int obj)
{
  if (!valid_room_index(indx) ||
      vind < 0 || vind >= 8 ||
      !enigma::valid_view_dimensions(wview, hview) ||
      !enigma::valid_view_dimensions(wport, hport) ||
      hborder < 0 || vborder < 0 ||
      hspeed < -1 || vspeed < -1)
  {
    return 0;
  }
     
  enigma::viewstruct &vw = enigma::roomdata[indx]->views[vind];
  vw.start_vis = vis;
  vw.area_x = xview;
  vw.area_y = yview;
  vw.area_w = wview;
  vw.area_h = hview;
  vw.port_x = xport;
  vw.port_y = yport;
  vw.port_w = wport;
  vw.port_h = hport;
  vw.hborder = hborder;
  vw.vborder = vborder;
  vw.hspd = hspeed;
  vw.vspd = vspeed;
  vw.object2follow = obj;
  return 1;
}

int room_set_background_color(int indx, int col, bool show)
{
  if (!valid_room_index(indx))
    return 0;
  errcheck(indx,"Nonexistent room", 0);
  enigma::roomdata[indx]->backcolor = col;
  enigma::roomdata[indx]->drawbackcolor = show;
  return 1;
}

int room_set_caption(int indx, string str)
{
  if (!valid_room_index(indx))
    return 0;
  errcheck(indx,"Nonexistent room", 0);
  enigma::roomdata[indx]->cap = str;
  return 1;
}

int room_set_persistent(int indx, bool pers)
{
  if (!valid_room_index(indx))
    return 0;
  errcheck(indx,"Nonexistent room", 0);
  enigma::roomdata[indx]->persistent = pers;
  return 1;
}

int room_set_view_enabled(int indx, int val)
{
  if (!valid_room_index(indx))
    return 0;
  errcheck(indx,"Nonexistent room", 0);
  enigma::roomdata[indx]->views_enabled = val;
  return 1;
}

}

namespace enigma_user
{

 

int room_tile_add_ext(int indx, int bck, int left, int top,
                      int width, int height, int x, int y,
                      int depth, double xscale, double yscale,
                      double alpha, int color)

{

  if (!valid_room_index(indx))
    return 0;

  if (!std::isfinite(xscale) ||
      !std::isfinite(yscale) ||
      !std::isfinite(alpha))
  {
    return 0;
  }

  if (width <= 0 || height <= 0)
    return 0;


  if (enigma::maxtileid < 0 ||
      enigma::maxtileid >= INT_MAX)
    return 0;

  enigma::roomstruct* rm = enigma::roomdata[indx];

  const int tile_id = enigma::maxtileid;

  try
  {
    rm->tiles.emplace_back(
        tile_id,
        bck,
        left,
        top,
        depth,
        height,
        width,
        x,
        y,
        alpha,
        xscale,
        yscale,
        color
    );
  }
  catch (const std::bad_alloc&)
  {
    return 0;
  }
  catch (const std::length_error&)
  {
    return 0;
  }

  // Increment only after successful insertion.
  ++enigma::maxtileid;

  return 1;
}


int room_instance_add(int indx, int x, int y, int obj)
{
  if (!valid_room_index(indx))
    return 0;

  if (enigma::maxid < 0 || enigma::maxid >= INT_MAX)
    return 0;
     
  enigma::roomstruct *rm = enigma::roomdata[indx];

  const int instance_id = enigma::maxid;
  try {
    rm->instances.emplace_back(instance_id, obj, x, y);
  }
  catch (const std::bad_alloc&) {
    return 0;
  }
  catch (const std::length_error&) {
    return 0;
  }

  ++enigma::maxid;
  return 1;
}

int room_instance_clear(int indx)
{
  if (!valid_room_index(indx))
    return 0;
  enigma::roomstruct *rm = enigma::roomdata[indx];
  rm->instances.clear();
  return 1;
}

int room_add()
{
  if (enigma::room_idmax >= static_cast<size_t>(INT_MAX))
    return -1;

  if (enigma::room_idmax != 0 && enigma::roomdata == nullptr)
    return -1;
    
  const int newrm = static_cast<int>(enigma::room_idmax);
  const size_t new_count = enigma::room_idmax + 1;

  try {
  std::unique_ptr<enigma::roomstruct*[]> newroomdata(
      new enigma::roomstruct*[new_count]());

  for (size_t i = 0; i < enigma::room_idmax; ++i)
    newroomdata[i] = enigma::roomdata[i];

  std::unique_ptr<enigma::roomstruct> rm(
      new enigma::roomstruct());

  rm->id = newrm;
  rm->order = -1;
  rm->name = "New Room";
  rm->cap = "";
  rm->backcolor = 0xFFFFFF;
  rm->drawbackcolor = true;
  rm->width = 640;
  rm->height = 480;
  rm->spd = 60;
  rm->persistent = false;
  rm->views_enabled = false;
  rm->createcode = NULL;
  rm->precreatecode = NULL;

  enigma::viewstruct vw{};
  for (int i = 0; i < 10; i++)
  {
    vw.start_vis = false;
    vw.area_x = 0;
    vw.area_y = 0;
    vw.area_w = 640;
    vw.area_h = 480;
    vw.port_x = 0;
    vw.port_y = 0;
    vw.port_w = 640;
    vw.port_h = 480;
    vw.hborder = 32;
    vw.vborder = 32;
    vw.hspd = -1;
    vw.vspd = -1;
    vw.object2follow = -4;
    rm->views[i] = vw;
  }

  enigma::backstruct bk{};
  for (int i = 0; i < 10; i++)
  {
    bk.visible = 0;
    bk.foreground = 0;
    bk.background = 0;
    bk.area_x = 0;
    bk.area_y = 0;
    bk.tileHor = true;
    bk.tileVert = true;
    bk.horSpeed = 0;
    bk.verSpeed = 0;
    bk.alpha = 1;
    bk.color = 0xFFFFFF;
    rm->backs[i] = bk;
  }
  newroomdata[newrm] = rm.get();

  rm.release();
  delete[] enigma::roomdata;
  enigma::roomdata = newroomdata.release();
  enigma::room_idmax = new_count;

  return newrm;
  } catch (const std::bad_alloc&) {
    return -1;
  } catch (const std::length_error&) {	  
    return -1;
  }
}

int room_duplicate(int indx, bool ass, int assroom)
{
  if (enigma::roomdata == nullptr ||
      indx < 0 ||
      static_cast<size_t>(indx) >= enigma::room_idmax ||
      enigma::roomdata[indx] == nullptr)
  {
    return -1;
  }

  enigma::roomstruct* destination = enigma::roomdata[indx];

  // Assignment: copy assroom into indx.
  if (ass)
  {
    if (assroom < 0 ||
        static_cast<size_t>(assroom) >= enigma::room_idmax ||
        enigma::roomdata[assroom] == nullptr)
    {
      return -1;
    }

    if (indx == assroom)
      return indx;

    enigma::roomstruct* source = enigma::roomdata[assroom];

 

    // Prepare the replacement before modifying the destination.
    std::unique_ptr<enigma::roomstruct> replacement;

    try
    {
      replacement.reset(new enigma::roomstruct(*source));
    }
    catch (...)
    {
      return -1;
    } 

    // Preserve destination identity.
    replacement->id = destination->id;
    replacement->order = destination->order;
    // Commit the prepared room.
    using std::swap;
    swap(*destination, *replacement);

    return indx;
  }

  // Duplicate: append a new room.
  const size_t old_count = enigma::room_idmax;

  if (old_count >=
      static_cast<size_t>(std::numeric_limits<int>::max()))
  {
    return -1;
  }

  if (old_count > 0 && enigma::roomdata == nullptr)
    return -1;

  if (old_count == std::numeric_limits<size_t>::max())
    return -1;

  const size_t new_count = old_count + 1;
  const int new_id = static_cast<int>(old_count);

  std::unique_ptr<enigma::roomstruct> new_room;

  try
  {
    new_room.reset(new enigma::roomstruct(*destination));
    new_room->id = new_id;
    new_room->order = -1;
    new_room->name = "New Room";
  }
  catch (...)
{ 
    return -1;
  }

  std::unique_ptr<enigma::roomstruct*[]> new_roomdata(
      new (std::nothrow) enigma::roomstruct*[new_count]());

  if (!new_roomdata)
    return -1;

  for (size_t i = 0; i < old_count; ++i)
    new_roomdata[i] = enigma::roomdata[i];

  new_roomdata[new_id] = new_room.get(); 

  // Commit after all allocations and copies succeed.
  enigma::roomstruct** old_roomdata = enigma::roomdata; 

  enigma::roomdata = new_roomdata.release();
  enigma::room_idmax = new_count;

  new_room.release();

  delete[] old_roomdata;

  return new_id;
}

int view_set(int vind, int vis, int xview, int yview, int wview, int hview, int xport, int yport, int wport, int hport, int hborder, int vborder, int hspeed, int vspeed, int obj)
{
  if (vind < 0 || vind >= 8 ||
      !enigma::valid_view_dimensions(wview, hview) ||
      !enigma::valid_view_dimensions(wport, hport))
  {
    return 0;
  }
   
  view_visible[vind] = vis;
  view_xview[vind] = xview;
  view_yview[vind] = yview;
  view_wview[vind] = wview;
  view_hview[vind] = hview;
  view_xport[vind] = xport;
  view_yport[vind] = yport;
  view_wport[vind] = wport;
  view_hport[vind] = hport;
  view_hborder[vind] = hborder;
  view_vborder[vind] = vborder;
  view_hspeed[vind] = hspeed;
  view_vspeed[vind] = vspeed;
  view_object[vind] = obj;
  return 1;
}

static inline int clamp_mouse_coordinate(long long value)
{
  return static_cast<int>(
      std::max(
          static_cast<long long>(std::numeric_limits<int>::min()),
          std::min(
              value,
              static_cast<long long>(
                  std::numeric_limits<int>::max()))));
}

int window_view_mouse_get_x(int id)
{
  if (id < 0 || id >= 8)
    return window_mouse_get_x();

  return clamp_mouse_coordinate(
      static_cast<long long>(window_mouse_get_x()) +
      static_cast<long long>(view_xview[id]));
}

int window_view_mouse_get_y(int id)
{
  if (id < 0 || id >= 8)
    return window_mouse_get_y();

  return clamp_mouse_coordinate(
      static_cast<long long>(window_mouse_get_y()) +
      static_cast<long long>(view_yview[id]));
}

void window_view_mouse_set(int id, int x, int y)
{
  if (id < 0 || id >= 8)
    return;

  const int mouse_x = clamp_mouse_coordinate(
      static_cast<long long>(window_get_x()) +
      static_cast<long long>(x) +
      static_cast<long long>(view_xview[id]));

  const int mouse_y = clamp_mouse_coordinate(
      static_cast<long long>(window_get_y()) +
      static_cast<long long>(y) +
      static_cast<long long>(view_yview[id]));

  window_mouse_set(mouse_x, mouse_y);
}

//NOTE: GM8.1 allowed the mouse to go outside the window, for basically all mouse functions and constants, Studio however
//now wraps the mouse not allowing it to go out of bounds, so it will never report a negative mouse position for constants or functions.
//On top of this, it not only appears that they have wrapped it, but it appears that they in fact stop updating the mouse altogether in Studio
//because moving the mouse outside the window will sometimes freeze at a positive number, so it appears to be a bug in their window manager.
//ENIGMA's behaviour is a modified version of GM8.1, it uses the current view to obtain these positions so that it will work correctly
//for overlapped views while being backwards compatible.
int window_views_mouse_get_x() {
  gs_scalar sx;
  const gs_scalar scaled_width = window_get_region_width_scaled();
  if (scaled_width <= 0)
    return window_mouse_get_x();

  sx = (window_get_width() - scaled_width) / 2;
  int x = (window_mouse_get_x() - sx) *
          (window_get_region_width() / scaled_width);
  if (view_enabled) {
    if (view_current < 0 || view_current >= 8 ||
        view_wport[view_current] <= 0)
      return x;
    x = view_xview[view_current]+((x-view_xport[view_current])/(double)view_wport[view_current])*view_wview[view_current];
  }
  return x;
/* This code replicates GM8.1's broken mouse_x/y
  int x = window_mouse_get_x();
  int y = window_mouse_get_y();
  if (view_enabled) {
    for (int i = 0; i < 8; i++) {
      if (view_visible[i]) {
        if (x >= view_xport[i] && x < view_xport[i]+view_wport[i] &&  y >= view_yport[i] && y < view_yport[i]+view_hport[i]) {
          return view_xview[i]+((x-view_xport[i])/(double)view_wport[i])*view_wview[i];
        }
      }
    }
  }
  return x;
*/
}

int window_views_mouse_get_y() {
  gs_scalar sy;
  const gs_scalar scaled_height = window_get_region_height_scaled();
  if (scaled_height <= 0)
    return window_mouse_get_y();

  sy = (window_get_height() - scaled_height) / 2;
  int y = (window_mouse_get_y() - sy) *
          (window_get_region_height() / scaled_height);
  if (view_enabled) {
    if (view_current < 0 || view_current >= 8 ||
        view_hport[view_current] <= 0)
      return y;
    y = view_yview[view_current]+((y-view_yport[view_current])/(double)view_hport[view_current])*view_hview[view_current];
  }
  return y;
/*
  int x = window_mouse_get_x();
  int y = window_mouse_get_y();
  if (view_enabled) {
    for (int i = 0; i < 8; i++) {
      if (view_visible[i]) {
        if (x >= view_xport[i] && x < view_xport[i]+view_wport[i] &&  y >= view_yport[i] && y < view_yport[i]+view_hport[i]) {
          return view_yview[i]+((y-view_yport[i])/(double)view_hport[i])*view_hview[i];
        }
      }
    }
  }
  return y;
*/
}

void window_views_mouse_set(int x, int y) {
  if (view_enabled) {
    for (int i = 0; i < 8; i++) {
      if (view_visible[i]) {
        window_view_mouse_set(i, x, y);
        return;
      }
    }
  }
  window_mouse_set(x, y);
  return;
}

void window_update_mouse() {
  enigma::update_mouse_variables();
}

void window_update() {
  enigma::ENIGMA_events();
}

}

namespace enigma
{
  double mouse_xprevious, mouse_yprevious;
  void update_mouse_variables()
  {
    using namespace enigma_user;
    mouse_xprevious = mouse_x;
    mouse_yprevious = mouse_y;

    gs_scalar sx, sy;
    const gs_scalar scaled_width = window_get_region_width_scaled();
    const gs_scalar scaled_height = window_get_region_height_scaled();

    if (scaled_width == 0 || scaled_height == 0) {
      mouse_x = window_mouse_get_x();
      mouse_y = window_mouse_get_y();
      return;
    }

    sx = (window_get_width() - scaled_width) / 2;
    sy = (window_get_height() - scaled_height) / 2;

    // scale the mouse positions to the area on screen where we put the scaled viewports for the scaling options
    mouse_x = (window_mouse_get_x() - sx) *
              (window_get_region_width() / scaled_width);
    mouse_y = (window_mouse_get_y() - sy) *
              (window_get_region_height() / scaled_height);

    if (view_enabled) {

      for (int i = 0; i < 8; i++) {
        if (view_visible[i]) {
		  if (view_wport[i] <= 0 || view_hport[i] <= 0)
            continue;
          if (mouse_x >= view_xport[i] && mouse_x < view_xport[i]+view_wport[i] &&  mouse_y >= view_yport[i] && mouse_y < view_yport[i]+view_hport[i]) {
             mouse_x = view_xview[i]+((mouse_x-view_xport[i])/(double)view_wport[i])*view_wview[i];
             mouse_y = view_yview[i]+((mouse_y-view_yport[i])/(double)view_hport[i])*view_hview[i];
            return;
          }
        }
      }

      if (view_current < 0 || view_current >= 8)
        return;

      if (view_wport[view_current] <= 0 ||
          view_hport[view_current] <= 0)
        return;

      mouse_x = view_xview[view_current]+((mouse_x-view_xport[view_current])/(double)view_wport[view_current])*view_wview[view_current];
      mouse_y = view_yview[view_current]+((mouse_y-view_yport[view_current])/(double)view_hport[view_current])*view_hview[view_current];
    }
  }

  void rooms_switch()
  {
    const int target_room = room_switching_id;
    const bool restart_game = room_switching_restartgame;

    room_switching_id = -1;
    room_switching_restartgame = false;

    if (!enigma_user::room_exists(target_room))
      return;

    enigma::roomdata[target_room]->gotome(restart_game);}
  }

  void game_start() {
    if (enigma::room_loadtimecount <= 0 ||
        enigma::roomorder == nullptr ||
        enigma::roomdata == nullptr)
      return;

    enigma::roomstruct *rit = enigma::roomorder[0];

    if (rit == nullptr ||
        rit->id < 0 ||
        static_cast<size_t>(rit->id) >= enigma::room_idmax ||
      return; 

    if (enigma::roomdata[rit->id] != rit)
      return;

    rit->gotome(true)
  }
}
