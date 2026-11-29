#pragma once
#include "Arduino.h"
#include <jpeglib.h>
#include <vector>
#include <functional>
class TJpg_Decoder {
  uint8_t scale = 1;
  std::function<bool(int16_t, int16_t, uint16_t, uint16_t, uint16_t*)> cb;
public:
  void setJpgScale(uint8_t s) { scale = max((uint8_t)1, s); }
  void setCallback(std::function<bool(int16_t, int16_t, uint16_t, uint16_t, uint16_t*)> f) { cb = f; }
  void getJpgSize(uint16_t* w, uint16_t* h, const uint8_t* buf, size_t len) {
    struct jpeg_decompress_struct cinfo; struct jpeg_error_mgr jerr;
    cinfo.err = jpeg_std_error(&jerr); jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, buf, len); jpeg_read_header(&cinfo, TRUE);
    *w = cinfo.image_width; *h = cinfo.image_height; jpeg_destroy_decompress(&cinfo);
  }
  bool drawJpg(int16_t x, int16_t y, const uint8_t* buf, size_t len) {
    if (!cb || !buf || len == 0) return false;
    struct jpeg_decompress_struct cinfo; struct jpeg_error_mgr jerr;
    cinfo.err = jpeg_std_error(&jerr); jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, buf, len); jpeg_read_header(&cinfo, TRUE);
    cinfo.scale_num = 1; cinfo.scale_denom = scale;
    jpeg_start_decompress(&cinfo);
    int w = cinfo.output_width, h = cinfo.output_height, ch = cinfo.output_components;
    std::vector<uint16_t> rgb565(w * h); std::vector<uint8_t> row(w * ch);
    while (cinfo.output_scanline < (JDIMENSION)h) {
      uint8_t* p = row.data(); int rIdx = cinfo.output_scanline;
      jpeg_read_scanlines(&cinfo, &p, 1);
      for (int i = 0; i < w; i++) {
        uint8_t r = row[i*ch], g = row[i*ch + (ch>1?1:0)], b = row[i*ch + (ch>2?2:0)];
        rgb565[rIdx * w + i] = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
      }
    }
    jpeg_finish_decompress(&cinfo); jpeg_destroy_decompress(&cinfo);
    return cb(x, y, w, h, rgb565.data());
  }
} TJpgDec;
