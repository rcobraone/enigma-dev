/** Copyright (C) 2008-2018 Josh Ventura
*** Copyright (C) 2014 Robert B. Colton, TheExDeus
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

#include "var4.h"
#include "dynamic_args.h"
#include "random.h"

#include <limits>
#include <algorithm> // min/max
#include <cmath>

// Note: This hack is justifiable in that it was put here to prevent
// around contributors' bad habits, not because of developers' bad habits.
#define INCLUDED_FROM_SHELLMAIN Not really.
#include "mathnc.h"
#undef INCLUDED_FROM_SHELLMAIN

//overloading

namespace enigma_user
{
  ma_scalar triangle_area(ma_scalar x1, ma_scalar y1, ma_scalar x2, ma_scalar y2, ma_scalar x3, ma_scalar y3){
    return std::fabs(((x2 - x1)*(y3 - y1) - (x3 - x1)*(y2 - y1))/2.0);
  }

  bool point_in_circle(ma_scalar px, ma_scalar py, ma_scalar x1, ma_scalar y1, ma_scalar rad) {
    return (((px-x1)*(px-x1)+(py-y1)*(py-y1))<rad*rad);
  }

  bool point_in_rectangle(ma_scalar px, ma_scalar py, ma_scalar x1, ma_scalar y1, ma_scalar x2, ma_scalar y2) {
    return px >= x1 && px <= x2 && py >= y1 && py <= y2;
  }

  bool point_in_triangle(ma_scalar px, ma_scalar py, ma_scalar x1, ma_scalar y1, ma_scalar x2, ma_scalar y2, ma_scalar x3, ma_scalar y3) {
    const ma_scalar area =
        (x2 - x1) * (y3 - y1) -
        (x3 - x1) * (y2 - y1);
    if (area == 0)
      return false;
	  
    ma_scalar a = (x1 - px)*(y2 - py) - (x2 - px)*(y1 - py);
    ma_scalar b = (x2 - px)*(y3 - py) - (x3 - px)*(y2 - py);
    ma_scalar c = (x3 - px)*(y1 - py) - (x1 - px)*(y3 - py);
    return (sign(a) == sign(b) && sign(b) == sign(c));
  }

  //Based on GMLscripts.com
  ma_scalar lines_intersect(ma_scalar x1, ma_scalar y1, ma_scalar x2, ma_scalar y2, ma_scalar x3, ma_scalar y3, ma_scalar x4, ma_scalar y4, bool segment) {
    ma_scalar ud, ua = 0;
    ud = (y4 - y3) * (x2 - x1) - (x4 - x3) * (y2 - y1);
    if (ud != 0) {
        ua = ((x4 - x3) * (y1 - y3) - (y4 - y3) * (x1 - x3)) / ud;
        if (segment) {
            ma_scalar ub = ((x2 - x1) * (y1 - y3) - (y2 - y1) * (x1 - x3)) / ud;
            if (ua < 0 || ua > 1 || ub < 0 || ub > 1) ua = 0;
        }
    }
    return ua;
  }

   int rectangle_in_rectangle(ma_scalar sx1, ma_scalar sy1, ma_scalar sx2, ma_scalar sy2, ma_scalar dx1, ma_scalar dy1, ma_scalar dx2, ma_scalar dy2) {
    if (dx2 > sx1 && dx1 < sx2 && dy2 > sy1 && dy1 < sy2) {
      ma_scalar iw = std::min(sx2, dx2) - std::max(sx1, dx1);
      ma_scalar ih = std::min(sy2, dy2) - std::max(sy1, dy1);
      return (iw*ih==std::abs((sx2-sx1)*(sy2-sy1))?1:2);
    }
    return 0;
  }

  int rectangle_in_circle(ma_scalar sx1, ma_scalar sy1, ma_scalar sx2, ma_scalar sy2, ma_scalar x, ma_scalar y, ma_scalar rad){
    ma_scalar rw2 = (sx2-sx1)/2.0;
    ma_scalar rh2 = (sy2-sy1)/2.0;

    ma_scalar cDx = std::fabs(x - (sx1+rw2));
    ma_scalar cDy = std::fabs(y - (sy1+rh2));

    rw2 = std::fabs(rw2);
    rh2 = std::fabs(rh2);

    //Check no intersection
    if (cDx > (rw2 + rad)) return 0;
    if (cDy > (rh2 + rad)) return 0;

    //Check if totally inside
    ma_scalar cpx = std::fmax(std::fabs(x-sx1),std::fabs(x-sx2));
    ma_scalar cpy = std::fmax(std::fabs(y-sy1),std::fabs(y-sy2));
    if (cpx*cpx + cpy*cpy <= rad*rad) return 1;

    //Check partial overlap
    if (cDx <= rw2 ) return 2;
    if (cDy <= rh2 ) return 2;
    //Check corner case
    ma_scalar csq = (cDx - rw2)*(cDx - rw2) + (cDy - rh2)*(cDy - rh2);
    return ((csq <= (rad*rad))?2:0);
  }

  //Based on discussion here in http://seb.ly/2009/05/super-fast-trianglerectangle-intersection-test/
  int rectangle_in_triangle(ma_scalar sx1, ma_scalar sy1, ma_scalar sx2, ma_scalar sy2, ma_scalar x1, ma_scalar y1, ma_scalar x2, ma_scalar y2, ma_scalar x3, ma_scalar y3){
    //Check if all points of the triangle are on one side of the rectangle
    if ((sx1>x1 && sx1>x2 && sx1>x3) || (sx2<x1 && sx2<x2 && sx2<x3) || (sy1>y1 && sy1>y2 && sy1>y3) || (sy2<y1 && sy2<y2 && sy2<y3)){
         return 0;
    }

    // Check triangle edges against rectangle edges without slope division.
    const auto segments_intersect = [](ma_scalar ax, ma_scalar ay,
                                       ma_scalar bx, ma_scalar by,
                                       ma_scalar cx, ma_scalar cy,
                                       ma_scalar dx, ma_scalar dy) {
      const ma_scalar abx = bx - ax, aby = by - ay;
      const ma_scalar cdx = dx - cx, cdy = dy - cy;
      const ma_scalar denom = abx * cdy - aby * cdx;
      if (denom == 0) return false;

      const ma_scalar acx = cx - ax, acy = cy - ay;
      const ma_scalar t = (acx * cdy - acy * cdx) / denom;
      const ma_scalar u = (acx * aby - acy * abx) / denom;
      return t >= 0 && t <= 1 && u >= 0 && u <= 1;
    };

    const ma_scalar tx[] = {x1, x2, x3};
    const ma_scalar ty[] = {y1, y2, y3};
    const ma_scalar rx[] = {sx1, sx2, sx2, sx1};
    const ma_scalar ry[] = {sy1, sy1, sy2, sy2};

    for (int t = 0; t < 3; ++t) {
      const int next_t = (t + 1) % 3;
      for (int r = 0; r < 4; ++r) {
        const int next_r = (r + 1) % 4;
        if (segments_intersect(tx[t], ty[t], tx[next_t], ty[next_t],
                               rx[r], ry[r], rx[next_r], ry[next_r]))
          return 2;
      }
    }


    //Check if totally overlapped (at this point can be done by checking if the rectangle center is inside the triangle)
    if (point_in_triangle(sx1+(sx2-sx1)/2.0, sy1+(sy2-sy1)/2.0,x1,y1,x2,y2,x3,y3)) return 1;

    return 0;
  }

  int ray_sphere_intersect(ma_scalar xc, ma_scalar yc, ma_scalar zc, ma_scalar xs, ma_scalar ys, ma_scalar zs, ma_scalar xd, ma_scalar yd, ma_scalar zd, ma_scalar r){
    ma_scalar b = 2*(xd*(xs-xc)+yd*(ys-yc)+zd*(zs-zc));
    ma_scalar c = xs*xs - 2*xs*xc+xc*xc+ys*ys - 2*ys*yc+yc*yc+zs*zs - 2*zs*zc+zc*zc-r*r;
    ma_scalar det = (b*b-4*c);
    if (det < 0.0) return 0;
    else if (equal(det, 0.0) == 1) return 1;
    else return 2;
  }


  ma_scalar dot_product(ma_scalar x1,ma_scalar y1,ma_scalar x2,ma_scalar y2) { return (x1 * x2 + y1 * y2); }
  ma_scalar dot_product_3d(ma_scalar x1,ma_scalar y1,ma_scalar z1,ma_scalar x2,ma_scalar y2, ma_scalar z2) { return (x1 * x2 + y1 * y2 + z1 * z2); }
  ma_scalar dot_product_normalised(ma_scalar x1,ma_scalar y1,ma_scalar x2,ma_scalar y2) {
  	ma_scalar length = std::sqrt(x1*x1+y1*y1);
  	
    if (length == 0)
      return 0;

    x1 = x1/length;
    y1 = y1/length;

	length = std::sqrt(x2*x2+y2*y2);
	
	if (length == 0)
      return 0;

    x2 = x2/length;
    y2 = y2/length;
    return (x1 * x2 + y1 * y2);
  }
  ma_scalar dot_product_normalised_3d(ma_scalar x1,ma_scalar y1,ma_scalar z1,ma_scalar x2,ma_scalar y2, ma_scalar z2) {
	ma_scalar length = std::sqrt(x1*x1+y1*y1+z1*z1);

    if (length == 0)
      return 0;

    x1 = x1/length;
    y1 = y1/length;
    z1 = z1/length;

	length = std::sqrt(x2*x2+y2*y2+z2*z2);
	
	if (length == 0)
      return 0;

    x2 = x2/length;
    y2 = y2/length;
    z2 = z2/length;
    return (x1 * x2 + y1 * y2 + z1 * z2);
  }
  ma_scalar lerp(ma_scalar x, ma_scalar y, ma_scalar a) { return std::fma(a, y-x, x); }
  ma_scalar clamp(ma_scalar val, ma_scalar min, ma_scalar max) {
      if (val < min) { return min; }
      if (val > max) { return max; }
      return val;
  }

  ma_scalar min(ma_scalar x, ma_scalar y) { return x < y ? x : y; }
  ma_scalar max(ma_scalar x, ma_scalar y) { return x > y ? x : y; }

  ma_scalar max(const enigma::varargs &t)
  {
	if (t.argc <= 0)
      return 0;
        
    ma_scalar ret = t.get(0), tst;
    for (int i = 1; i < t.argc; i++)
      if ((tst = t.get(i)) > ret)
        ret = tst;
    return ret;
  }

  ma_scalar min(const enigma::varargs &t)
  {
	if (t.argc <= 0)
      return 0;

    ma_scalar ret = t.get(0), tst;
    for (int i = 1; i < t.argc; i++)
      if ((tst = t.get(i)) < ret)
        ret = tst;
    return ret;
  }

  ma_scalar median(enigma::varargs t)
  {
	if (t.argc <= 0)
      return 0;  
	  
    t.sort();
    if (t.argc & 1)
      return t.get(t.argc/2);
    return (t.get(t.argc/2) + t.get(t.argc/2-1)) / 2.;
  }

  ma_scalar mean(const enigma::varargs &t)
  {
    if (t.argc <= 0)
     return 0; 
	  
    ma_scalar ret = 0;
    for (int i = 0; i < t.argc; i++)
        ret += t.get(i);
    return ret/t.argc;
  }

  variant choose(const enigma::varargs& args) {
    if (args.argc <= 0)
      return variant();

    return args.get(random_integer(args.argc - 1));
  }
}
