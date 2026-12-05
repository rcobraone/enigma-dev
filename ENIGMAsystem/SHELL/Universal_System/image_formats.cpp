/** Copyright (C) 2008-2011 Josh Ventura
*** Copyright (C) 2013 Ssss
*** Copyright (C) 2013-2014 Robert B. Colton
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

#include "image_formats.h"
#include "strings_util.h"
#include "image_formats_exts.h"
#include "Universal_System/estring.h"
#include "Widget_Systems/widgets_mandatory.h"
#include "Universal_System/nlpo2.h"
#include "Platforms/General/fileio.h"

#include <map>
#include <fstream>      // std::ofstream
#include <sstream>
#include <algorithm>
#include <string>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <cstdio>
#include <limits>
#include <memory>
#include "nlpo2.h"

using namespace std;

namespace enigma
{

std::map<std::filesystem::path, ImageLoadFunction> image_load_handlers = {{".bmp", image_load_bmp}, {".gif", image_load_gif}};
std::map<std::filesystem::path, ImageSaveFunction> image_save_handlers = {{".bmp", image_save_bmp}};

Color image_get_pixel_color(const RawImage& in, unsigned x, unsigned y) {
    Color c{};
    if (in.pxdata == nullptr || x >= in.w || y >= in.h)
      return c;

  const size_t index = (static_cast<size_t>(y) * in.w + x) * 4u;
  c.b = in.pxdata[index];
  c.g = in.pxdata[index + 1];
  c.r = in.pxdata[index + 2];
  c.a = in.pxdata[index + 3];
  return c;
}

void image_swap_color(RawImage& in, Color oldColor, Color newColor) {  
if (in.pxdata == nullptr || in.w == 0 || in.h == 0) {
    return;
  }

  
  unsigned int ih, iw;
  for (ih = 0; ih < in.h; ih++) {
    size_t index = (static_cast<size_t>(ih) * in.w) * 4u;
    
    for (iw = 0; iw < in.w; iw++) {
      if (
           in.pxdata[index]     == oldColor.b
        && in.pxdata[index + 1] == oldColor.g
        && in.pxdata[index + 2] == oldColor.r
        && in.pxdata[index + 3] == oldColor.a
        ) {
          in.pxdata[index]     = newColor.b;
          in.pxdata[index + 1] = newColor.g;
          in.pxdata[index + 2] = newColor.r;
          in.pxdata[index + 3] = newColor.a;
      }

      index += 4;
    }
  }
}

void image_remove_color(RawImage& in, Color oldColor) {
  if (in.pxdata == nullptr || in.w == 0 || in.h == 0)
    return;

  for (size_t ih = 0; ih < in.h; ++ih) {
    for (size_t iw = 0; iw < in.w; ++iw) {
      const size_t index = (ih * in.w + iw) * 4u;
           if (in.pxdata[index]     == oldColor.b
        && in.pxdata[index + 1] == oldColor.g
        && in.pxdata[index + 2] == oldColor.r
        ) {
          in.pxdata[index + 3] = 0;
      } else {
        const size_t x_start = (iw == 0) ? 0 : iw - 1;
        const size_t y_start = (ih == 0) ? 0 : ih - 1;
        const size_t x_end = std::min(iw + 1, static_cast<size_t>(in.w - 1));
        const size_t y_end = std::min(ih + 1, static_cast<size_t>(in.h - 1));


        unsigned neighbors = 0;
        unsigned counted = 0;

        for (size_t nh = y_start; nh <= y_end; ++nh) {
          for (size_t nw = x_start; nw <= x_end; ++nw) {
            ++counted;
            const size_t ni = (nh * in.w + nw) * 4u;
            if (
                 in.pxdata[ni]     != oldColor.b
              || in.pxdata[ni + 1] != oldColor.g
              || in.pxdata[ni + 2] != oldColor.r
              )
              ++neighbors;
          }
        }

        if (counted != 0) {
          in.pxdata[index + 3] = static_cast<unsigned char>(
              (neighbors * 255u) / counted);
        }
      }


    }
  }
}

void image_remove_color(RawImage& in) {
  if (in.pxdata == nullptr || in.w == 0 || in.h == 0)
    return;
	
  Color bottom_left = image_get_pixel_color(in, 0, in.h - 1);
  image_remove_color(in, bottom_left);
}

std::vector<RawImage> image_split(const RawImage& in, unsigned imgcount) {
  if (imgcount == 0)
    return {};

  if (in.w == 0 || in.h == 0 || in.pxdata == nullptr)
    return {};

  if (imgcount > in.w)
    return {};
    
  std::vector<RawImage> imgs(imgcount);
  const unsigned base_width = in.w / imgcount;
  const unsigned remainder = in.w % imgcount;
  size_t x_offset = 0;
  
  for (unsigned i = 0; i < imgcount; ++i) {
    const unsigned splitWidth =
        base_width + (i < remainder ? 1u : 0u);
    
    const size_t row_size = static_cast<size_t>(splitWidth) * 4u;
    if (in.h != 0 &&
        row_size > std::numeric_limits<size_t>::max() /
                       static_cast<size_t>(in.h)) {
      return {};
    }
   
    const size_t allocation_size =
        row_size * static_cast<size_t>(in.h);

    imgs[i].pxdata = new unsigned char[allocation_size];
    imgs[i].w = splitWidth;
    imgs[i].h = in.h;
    
    for (size_t row = 0; row < in.h; ++row) {
      const size_t src_offset =
          (row * static_cast<size_t>(in.w) + x_offset) * 4u;
      const size_t dst_offset = row * row_size;

      std::memcpy(
          imgs[i].pxdata + dst_offset,
          in.pxdata + src_offset,
          row_size
      );
    }
    
    x_offset += splitWidth;
  }
  
  return imgs;
}

RawImage image_pad(const RawImage& in, unsigned newWidth, unsigned newHeight) {
  RawImage padded;
  if (newWidth < in.w || newHeight < in.h)
    return padded;

  const size_t width = static_cast<size_t>(newWidth);
  const size_t height = static_cast<size_t>(newHeight);

  if (height != 0 &&
      width > std::numeric_limits<size_t>::max() / height / 4u)
    return padded;

  if (in.pxdata == nullptr && in.w != 0 && in.h != 0)
    return padded;

  const size_t row_size = width * 4u;
  const size_t allocation_size = row_size * height;
  
  padded.w = newWidth;
  padded.h = newHeight;
  
  padded.pxdata = new unsigned char[allocation_size]();

  if (in.pxdata != nullptr) {
    const size_t source_row_size =
        static_cast<size_t>(in.w) * 4u;

    for (size_t row = 0; row < in.h; ++row) {
      std::memcpy(
          padded.pxdata + row * row_size,
          in.pxdata + row * source_row_size,
          source_row_size
      );
    }
  }
  
  return padded;
}

RawImage image_crop(const RawImage& in, unsigned newWidth, unsigned newHeight) {
  if (newWidth == 0 || newHeight == 0)
    return RawImage();

  if (newWidth > in.w || newHeight > in.h)
    return RawImage();

  if (in.pxdata == nullptr && newHeight != 0)
    return RawImage();

  if (newWidth != 0 &&
      static_cast<size_t>(newHeight) >
          std::numeric_limits<size_t>::max() /
          static_cast<size_t>(newWidth) / 4u)
    return RawImage();
  
  RawImage img;
  img.w = newWidth;
  img.h = newHeight;
  const size_t row_size = static_cast<size_t>(newWidth) * 4u;
  const size_t image_size = row_size * newHeight;

  img.pxdata = new unsigned char[image_size];

  for (size_t y = 0; y < newHeight; ++y) {
    const size_t src_offset = y * static_cast<size_t>(in.w) * 4u;
    const size_t dst_offset = y * row_size;

    std::memcpy(
        img.pxdata + dst_offset,
        in.pxdata + src_offset,
        row_size
    );
  }
  
  return img;
}

unsigned long *bgra_to_argb(
    unsigned char *bgra_data,
    unsigned pngwidth,
    unsigned pngheight,
    bool prepend_size

) {

  if (pngwidth == 0 || pngheight == 0 || bgra_data == nullptr)
    return nullptr;

  const unsigned widfull = nlpo2(pngwidth);
  const unsigned hgtfull = nlpo2(pngheight);

  if (widfull == 0 || hgtfull == 0)
    return nullptr;

  const size_t width = static_cast<size_t>(pngwidth);
  const size_t height = static_cast<size_t>(pngheight);

  if (width > std::numeric_limits<size_t>::max() / height)
    return nullptr;

  const size_t pixel_count = width * height;
  const size_t extra = prepend_size ? 2u : 0u;

  if (pixel_count >
      std::numeric_limits<size_t>::max() - extra)
    return nullptr;

  const size_t elem_count = pixel_count + extra;

  const size_t full_width = static_cast<size_t>(widfull);
  const size_t full_height = static_cast<size_t>(hgtfull);

  if (full_width >
      std::numeric_limits<size_t>::max() / full_height / 4u)
    return nullptr;

  const size_t bitmap_size = full_width * full_height * 4u;

  std::unique_ptr<unsigned char[]> bitmap(
      new unsigned char[bitmap_size]());

  std::unique_ptr<unsigned long[]> result(
      new unsigned long[elem_count]());


  size_t i = 0;

  if (prepend_size) {
    result[i++] = pngwidth;
    result[i++] = pngheight;

  }

  for (size_t y = 0; y < height; ++y) {
    const size_t src_row = y * width * 4u;
    const size_t dst_row = y * full_width * 4u;

    for (size_t x = 0; x < width; ++x) {
      const size_t src = src_row + x * 4u;
      const size_t dst = dst_row + x * 4u;

      bitmap[dst]     = bgra_data[src];
      bitmap[dst + 1] = bgra_data[src + 1];
      bitmap[dst + 2] = bgra_data[src + 2];
      bitmap[dst + 3] = bgra_data[src + 3];

      const uint32_t pixel =
          static_cast<uint32_t>(bitmap[dst]) |
          (static_cast<uint32_t>(bitmap[dst + 1]) << 8) |
          (static_cast<uint32_t>(bitmap[dst + 2]) << 16) |
          (static_cast<uint32_t>(bitmap[dst + 3]) << 24);
          
      result[i++] = static_cast<unsigned long>(pixel);
    }
  }

  return result.release();

}

unsigned char* mono_to_rgba(unsigned char* pxdata, unsigned width, unsigned height) {
  if (pxdata == nullptr || width == 0 || height == 0)
    return nullptr;

const size_t w = static_cast<size_t>(width);
const size_t h = static_cast<size_t>(height);

  if (h != 0 &&
    w > std::numeric_limits<size_t>::max() / h)
  return nullptr;

const size_t pixel_count = w * h;

  if (pixel_count >
      std::numeric_limits<size_t>::max() / 4u)
    return nullptr;

  const size_t output_size = pixel_count * 4u;
  unsigned char* rgba = new unsigned char[output_size];

  for (size_t i = 0; i < pixel_count; ++i) {
    const size_t index_out = i * 4u;
    rgba[index_out] = rgba[index_out + 1] = rgba[index_out + 2] = 255;
    rgba[index_out + 3] = pxdata[i];
  }
  return rgba;
}

void image_add_loader(
    const std::filesystem::path& extension,
    ImageLoadFunction fnc
) {
  image_load_handlers[
      std::filesystem::path(ToLower(extension.u8string()))
  ] = std::move(fnc);
}

void image_add_saver(
    const std::filesystem::path& extension,
    ImageSaveFunction fnc
) {
  image_save_handlers[
      std::filesystem::path(ToLower(extension.u8string()))
  ] = std::move(fnc);
}

void image_flip(RawImage& in) {
  if (in.pxdata == nullptr || in.w == 0 || in.h == 0)
    return;

  constexpr size_t bytes_per_pixel = 4u;
  const size_t row_size =
      static_cast<size_t>(in.w) * bytes_per_pixel;

  if (static_cast<size_t>(in.h) >
      std::numeric_limits<size_t>::max() / row_size)
    return;

  const size_t image_size = row_size * in.h;
  unsigned char* rgbdata = new unsigned char[image_size];

  for (size_t i = 0; i < in.h; ++i) {
    const size_t destination_offset = i * row_size;
    const size_t source_offset =
        (static_cast<size_t>(in.h) - i - 1u) * row_size;

    std::memcpy(
        rgbdata + destination_offset,
        in.pxdata + source_offset,
        row_size
    );
  }
  
  delete[] in.pxdata;
  in.pxdata = rgbdata;
}

/// Generic all-purpose image loading call that will regexp the filename for the format and call the appropriate function.
std::vector<RawImage> image_load(const std::filesystem::path& filename) {
  std::filesystem::path extension = filename.extension();
  if (extension.empty()) {
    DEBUG_MESSAGE("No extension in image filename: " + filename.u8string() + ". Assumimg .bmp", MESSAGE_TYPE::M_WARNING);
    extension = ".bmp";
  }
  
  auto handler = image_load_handlers.find(ToLower(extension.u8string()));
  if (handler != image_load_handlers.end() && handler->second) {
    return (*handler).second(filename);
  } else {
    DEBUG_MESSAGE("Unsupported image format extension in image filename: " + filename.u8string() , MESSAGE_TYPE::M_ERROR);
    return std::vector<RawImage>();
  }
}

/// Generic all-purpose image saving call.
int image_save(const std::filesystem::path& filename, const unsigned char* data, unsigned width, unsigned height, unsigned fullwidth, unsigned fullheight, bool flipped) {
  std::filesystem::path extension = filename.extension();
  auto handler = image_save_handlers.find(ToLower(extension.u8string()));
  if (!extension.empty() && handler != image_save_handlers.end()) {
    return (*handler).second(filename, data, width, height, fullwidth, fullheight, flipped);
  } else {
    DEBUG_MESSAGE("Unsupported image format extension in image filename: " + filename.u8string() + " saving as BMP" , MESSAGE_TYPE::M_WARNING);
    return image_save_bmp(filename, data, width, height, fullwidth, fullheight, flipped);
  }
}

std::vector<RawImage> image_load_bmp(const std::filesystem::path& filename) {
  if (std::ifstream bmp{filename, ios::in | ios::binary}) {
    std::stringstream buffer;
    buffer << bmp.rdbuf();
    return image_decode_bmp(buffer.str());
  }
  return std::vector<RawImage>();
}

namespace {

#pragma pack(push, whatever)
#pragma pack(2)
enum class BitmapCompression: uint32_t {
  RGB       = 0x00,
  RLE8      = 0x01,
  RLE4      = 0x02,
  BITFIELDS = 0x03,
  JPEG      = 0x04,
  PNG       = 0x05,
  CMYK      = 0x0B,
  CMYKRLE8  = 0x0C,
  CMYKRLE4  = 0x0D
};

enum class LogicalColorSpace: uint32_t {
  CALIBRATED_RGB = 0,   // Invokes the wrath of the calibration vectors below
  sRGB    = 0x73524742, // 'sRGB', big endian
  WINDOWS = 0x57696E20  // 'Win ', big endian (Windows default colorspace)
};

enum class BitmapIntent: uint32_t {
  ABS_COLORIMETRIC, // Maintains white point; match to nearest color in dest gamut.
  BUSINESS, // Maintains saturation; used when undithered colors are required.
  GRAPHICS, // Maintains colorimetric match; used for everything
  IMAGES // Maintains contrast; used for photographs and natural images
};

struct FP2d30 {
  int32_t fraction: 30;
  int32_t whole: 2;
  FP2d30(): fraction(0), whole(0) {}
};

struct FP2d30Vec {
  FP2d30 x, y, z;
};

struct BMPFileHeader {
  int8_t magic_b = 'B';
  int8_t magic_m = 'M';
  uint32_t size = 0;
  int16_t reserved1 = 0;
  int16_t reserved2 = 0;
  uint32_t dataStart;
};

static_assert(sizeof(BMPFileHeader) == 14);

struct BMPInfoHeader {
  uint32_t size = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  uint16_t numMipmaps = 0;
  uint16_t bitsPerPixel = 0;
  BitmapCompression compression = BitmapCompression::RGB;
  uint32_t imageSize = 0;
  uint32_t hPixelsPerMeter = 0;
  uint32_t vPixelsPerMeter = 0;
  uint32_t colorUsed = 0;
  uint32_t colorImportant = 0;
  uint32_t maskRed = 0;
  uint32_t maskGreen = 0;
  uint32_t maskBlue = 0;
  uint32_t maskAlpha = 0;
  LogicalColorSpace colorSpace = LogicalColorSpace::sRGB;
  FP2d30Vec endpointRed = {};
  FP2d30Vec endpointGreen = {};
  FP2d30Vec endpointBlue = {};
  uint32_t gammaRed = 0;
  uint32_t gammaGreen = 0;
  uint32_t gammaBlue = 0;
  BitmapIntent intent = BitmapIntent::GRAPHICS;
  int32_t profileData = 0;
  int32_t profileSize = 0;
  int32_t reserved = 0;

  bool isRGBA() const {
    return  maskRed == 0xFF000000 && maskGreen == 0x00FF0000 &&
           maskBlue == 0x0000FF00 && maskAlpha == 0x000000FF;
  }
  bool isARGB() const {
    return maskAlpha == 0xFF000000 &&  maskRed == 0x00FF0000 &&
           maskGreen == 0x0000FF00 && maskBlue == 0x000000FF;
  }
};

static_assert(sizeof(BMPInfoHeader) == 56,
              "Unexpected BMP information header layout");

#pragma pack(pop)
}  // namespace


std::vector<RawImage> image_decode_bmp(const string& image_data) {
  std::vector<RawImage> imgs;
  
  if (image_data.size() <
    sizeof(BMPFileHeader) + sizeof(BMPInfoHeader)) {
    fprintf(stderr, "Truncated bitmap header\n");
  return imgs;
}

  BMPFileHeader bmp_file{};
  std::memcpy(&bmp_file, image_data.data(), sizeof(bmp_file));

// Verify magic number, check header offset sanity.
if (bmp_file.magic_b != 'B' || bmp_file.magic_m != 'M' ||
      image_data.size() - sizeof(BMPFileHeader) < sizeof(BMPInfoHeader) ||
      bmp_file.dataStart < sizeof(BMPFileHeader) + sizeof(BMPInfoHeader)) {
  fprintf(stderr, "Junk bitmap of size %zu\n", image_data.size());
  return imgs;
}

  BMPInfoHeader bmp_info{};
  std::memcpy(
      &bmp_info,
      image_data.data() + sizeof(BMPFileHeader),
      sizeof(bmp_info)
  );
  
  if (bmp_info.size < sizeof(BMPInfoHeader) ||
      bmp_info.size > bmp_file.dataStart - sizeof(BMPFileHeader)) {
    fprintf(stderr, "Unsupported BMP information header size\n");
    return imgs;
  }      
  // BMP dimensions are signed 32-bit values. 
  int32_t signed_width = 0; 
  int32_t signed_height = 0; 
  std::memcpy(&signed_width, &bmp_info.width, sizeof(signed_width)); 
  std::memcpy(&signed_height, &bmp_info.height, sizeof(signed_height)); 
 
  if (signed_width <= 0 || 
      signed_height == 0 || 
      signed_height == INT32_MIN) { 
    fprintf(stderr, "Invalid BMP dimensions\n");
    return imgs;
  }
 
  const uint32_t image_width = 
      static_cast<uint32_t>(signed_width); 
  const uint32_t image_height = static_cast<uint32_t>( 
      signed_height < 0 
          ? -static_cast<int64_t>(signed_height) 
          : signed_height 
  ); 
  const bool top_down = signed_height < 0; 
     
  if(bmp_info.bitsPerPixel != 32 && bmp_info.bitsPerPixel != 24) {
    fprintf(stderr, "No support for %dbpp bitmaps\n", bmp_info.bitsPerPixel);
    return imgs;
  }
  
  const uint64_t bytes_per_pixel = bmp_info.bitsPerPixel / 8;
  const uint64_t row_bytes =
      static_cast<uint64_t>(bmp_info.width) * bytes_per_pixel;
  if (row_bytes > UINT64_MAX - 3u) {
    fprintf(stderr, "Invalid bitmap row size\n");
    return imgs;
  }      
  const uint64_t padded_row_bytes =
      (row_bytes + 3u) & ~uint64_t(3u);
  if (bmp_info.height != 0 &&
      padded_row_bytes > UINT64_MAX / image_height) { 
    fprintf(stderr, "Invalid bitmap dimensions\n");
    return imgs;
  }      
  const uint64_t pixel_data_size =
      padded_row_bytes * static_cast<uint64_t>(image_height); 

  if (bmp_file.dataStart > image_data.size() ||
      pixel_data_size > image_data.size() - bmp_file.dataStart) {
    fprintf(stderr, "Truncated bitmap data\n");
    return imgs;
  }
  if (static_cast<uint64_t>(image_width) > 
      static_cast<uint64_t>(SIZE_MAX) / image_height / 4u) { 
    fprintf(stderr, "Bitmap dimensions exceed addressable memory\n");
    return imgs;
  }
  const size_t output_size =
      static_cast<size_t>(image_width) * image_height * 4u; 
  
  bool rgba = bmp_info.isRGBA();
  bool argb = bmp_info.isARGB();
  if (bmp_info.bitsPerPixel == 32 && !rgba && !argb) {
    fprintf(stderr, "No support for mask format (%08X, %08X, %08X, %08X)\n",
            bmp_info.maskRed, bmp_info.maskGreen, bmp_info.maskBlue,
            bmp_info.maskAlpha);
            
    argb = true;
    //return imgs;
  }
  
  unsigned char* bitmap;
  auto &img = imgs.emplace_back();
  img.w = image_width; 
  img.h = image_height; 
  img.pxdata = bitmap = new unsigned char[output_size](); // Initialize to 0.

  // Calculate the number of nulls that follows each line.
  const size_t pad = static_cast<size_t>(
      padded_row_bytes - row_bytes
  );
  const char *bmp_it = image_data.data() + bmp_file.dataStart;

  for (uint32_t ih = 0; ih < image_height; ++ih) { 
    const uint32_t destination_row = 
        top_down ? ih : image_height - 1u - ih; 
    size_t tmp = 
        static_cast<size_t>(destination_row) * image_width * 4u; 
    for (uint32_t iw = 0; iw < image_width; ++iw) { 
      if (bmp_info.bitsPerPixel == 24) {
        bitmap[tmp+0] = *bmp_it++;
        bitmap[tmp+1] = *bmp_it++;
        bitmap[tmp+2] = *bmp_it++;
        bitmap[tmp+3] = (char) 0xFF;
      }
      else if (bmp_info.bitsPerPixel == 32) {
        if (argb) {
          bitmap[tmp+0] = *bmp_it++;
          bitmap[tmp+1] = *bmp_it++;
          bitmap[tmp+2] = *bmp_it++;
          bitmap[tmp+3] = *bmp_it++;
        } else {
          bitmap[tmp+3] = *bmp_it++;
          bitmap[tmp+0] = *bmp_it++;
          bitmap[tmp+1] = *bmp_it++;
          bitmap[tmp+2] = *bmp_it++;
        }
      }
      tmp += 4;
    }
    bmp_it += pad;
  }

  return imgs;
}

int image_save_bmp(const std::filesystem::path& filename, const unsigned char* data, unsigned width, unsigned height, unsigned fullwidth, unsigned fullheight, bool flipped) {
  const uint64_t output_size =
      static_cast<uint64_t>(width) * height * 4u;
  const uint64_t source_size =
      static_cast<uint64_t>(fullwidth) * height * 4u;

  if (width == 0 || height == 0 ||
      fullwidth < width || fullheight < height ||
      data == nullptr ||
      output_size > UINT32_MAX - 122u ||
      source_size > UINT_MAX ||
      static_cast<uint64_t>(width) * 4u > UINT_MAX ||
      static_cast<uint64_t>(fullwidth) * 4u > UINT_MAX) {
    return -1;
  }

  unsigned sz = width * height;
  FILE_t *bmp = fopen_wrapper(filename.u8string().c_str(), "wb");
  if (!bmp) return -1;

  // Write BITMAP_FILE_HEADER
  fwrite_wrapper("BM", 2, 1, bmp);
  sz <<= 2;
  fwrite_wrapper(&sz,4,1,bmp);
  fwrite_wrapper("\0\0", 2, 1, bmp);
  fwrite_wrapper("\0\0", 2, 1, bmp);
  // 14 + 108 = 122 byte offset for bmp with transparency
  fwrite_wrapper("\x7A\0\0\0", 4, 1, bmp);

  // Write BITMAP_INFO_HEADER
  // x6C = 108 byte info_header indicates use of BITMAPV4HEADER to support transparency
  fwrite_wrapper("\x6C\0\0\0",4,1,bmp);
  fwrite_wrapper(&width,4,1,bmp);
  fwrite_wrapper(&height,4,1,bmp);
  fwrite_wrapper("\1\0", 2, 1, bmp);
  //NOTE: x20 = 32bit full color, x18 = 24bit no alpha
  fwrite_wrapper("\x20\0", 2, 1, bmp);
  // x03 indicates compression method as BI_BITFIELDS
  fwrite_wrapper("\x03\0\0\0", 4, 1, bmp);
  constexpr char k20Zeroes[20] = {};
  fwrite_wrapper(k20Zeroes, 20, 1, bmp);

  // bit masks per channel in RGBA format (in big-endian)
  fwrite_wrapper("\0\0\xff\0", 4, 1, bmp);
  fwrite_wrapper("\0\xff\0\0", 4, 1, bmp);
  fwrite_wrapper("\xff\0\0\0", 4, 1, bmp);
  fwrite_wrapper("\0\0\0\xff", 4, 1, bmp);

  // little-endian "Win"
  fwrite_wrapper("\x20\x6E\x69\x57", 4, 1, bmp);
  constexpr char k48Zeroes[48] = {};
  fwrite_wrapper(k48Zeroes, 48, 1, bmp);
  
  unsigned bytes = 4;

  width *= bytes;
  fullwidth *= bytes;
  unsigned lastbyte = fullwidth * height;

  for (unsigned i = 0; i < lastbyte; i += fullwidth) {
    unsigned tmp = i;
    if (!flipped) {
      tmp = lastbyte - fullwidth - i;
    }
    for (unsigned ii = 0; ii < width; ii += bytes) {
      fwrite_wrapper(&data[tmp + ii + 0],sizeof(char),1,bmp);
      fwrite_wrapper(&data[tmp + ii + 1],sizeof(char),1,bmp);
      fwrite_wrapper(&data[tmp + ii + 2],sizeof(char),1,bmp);
      fwrite_wrapper(&data[tmp + ii + 3],sizeof(char),1,bmp);
    }
  }

  fclose_wrapper(bmp);
  return 0;
}

}
