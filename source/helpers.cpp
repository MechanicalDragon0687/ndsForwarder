#include <3ds.h>
#include <string>
#include <vector>
#include "aes.h"
#include <cstring>
#include <algorithm>
#include <citro2d.h>
#include "helpers.hpp"
#include "graphics.h"
#include <sys/stat.h>

static const u64 systemDsiWare[] = {
  0x00048005484E4441,
  0x0004800542383841,
  0x0004800F484E4841,
  0x0004800F484E4C41,
  0x00048005484E4443,
  0x00048005484E444B
};

std::string sha256(u8* data, u32 size) 
{
    u8 buf[0x20]={0};
    Result res = FSUSER_UpdateSha256Context(data,size,buf);
    if (R_SUCCEEDED(res)) {
        return std::string((char*)buf,0x20);
    }
    return "";
}
// taken from pseudocode in GBATEK
u16 crc16Modbus(const void* data, u32 size) {
    u8* values = (u8*)data;
  unsigned short crc = 0xFFFF;
  for (unsigned int i=0; i < size; i++) {
    crc=crc ^ values[i];
    for (unsigned char j=0;j<8;j++) {
      bool carry = (crc & 0x0001) > 0;
      crc=crc >> 1;
      if (carry)
        crc=crc^ 0xA001;
    }
  }
  return crc;
}
void memcpyrev(void* dest, void* source, u32 size) {
    for (u32 i=0; i<size; i++) {
        ((u8*)dest)[i] = ((u8*)source)[(size-1)-i];
    }
}
Result sign(u8* hash, u8* mod, u32 modSize, u8* exp, u32 expSize, u8* signature) {
  psRSAContext ctx({.rsa_bitsize=2048});
  memcpy(ctx.exponent,exp,expSize);
  memcpy(ctx.modulo,exp,modSize);
  return PS_SignRsaSha256(hash,&ctx,signature);
}

void encryptAES128CBC(u8* out, u8* iv, u8* key, u8* data, u32 size) {
  AES_ctx ctx;
  u8 buf[size]={0};
  memcpy(buf,data,size);
  AES_init_ctx_iv(&ctx, key, iv);
  AES_CBC_encrypt_buffer(&ctx, buf, size);
  memcpy(out,buf,size);
}
std::string aligned(const void* data, u64 size, u64 padTo) {
    return aligned(std::string((char*)data,size),padTo);
}
std::string aligned(std::string data, u64 padTo) {
    return data + alignmentPadding(data.size(),padTo);
}
std::string alignmentPadding(u64 size, u64 padTo) {
    u64 count = padTo-(size % padTo);
    if (count > 0 && count < padTo) {
      char pad[count]={0};
      return std::string(pad,count);
    }
    return std::string();
}
std::string toLowerCase(std::string s) {
  std::string ret=s;
  std::transform(ret.begin(), ret.end(), ret.begin(),[](unsigned char c){ return std::tolower(c); });
  return ret;
}

std::string scrollingText(const std::string& text, size_t maxCharacters, u64 elapsedMs) {
  if (maxCharacters == 0 || text.empty()) return "";
  if (text.size() <= maxCharacters) return text;

  std::vector<std::string> characters;
  for (size_t offset = 0; offset < text.size();) {
    const unsigned char first = static_cast<unsigned char>(text[offset]);
    size_t length = 1;
    if ((first & 0xE0) == 0xC0) length = 2;
    else if ((first & 0xF0) == 0xE0) length = 3;
    else if ((first & 0xF8) == 0xF0) length = 4;

    if (offset + length > text.size()) length = 1;
    for (size_t i = 1; i < length; i++) {
      if ((static_cast<unsigned char>(text[offset + i]) & 0xC0) != 0x80) {
        length = 1;
        break;
      }
    }
    characters.push_back(text.substr(offset, length));
    offset += length;
  }

  if (characters.size() <= maxCharacters) return text;

  const size_t spacerCharacters = 3;
  const size_t pauseSteps = 6;
  const size_t cycleLength = pauseSteps + characters.size() + spacerCharacters;
  const size_t animationStep = (elapsedMs / 180) % cycleLength;
  const size_t start = animationStep < pauseSteps ? 0 : animationStep - pauseSteps;

  std::string visible;
  for (size_t i = 0; i < maxCharacters; i++) {
    const size_t index = (start + i) % (characters.size() + spacerCharacters);
    visible += index < characters.size() ? characters[index] : " ";
  }
  return visible;
}

std::string scrollingTextToWidth(const std::string& text, float maxWidth, float scale, u64 elapsedMs) {
  if (text.empty()) return "";

  C2D_TextBuf buf = C2D_TextBufNew(4096);
  C2D_Font font = getFont();
  auto measureWidth = [&](const std::string& value) {
    C2D_TextBufClear(buf);
    C2D_Text measuredText;
    if (font) {
      C2D_TextFontParse(&measuredText, font, buf, value.c_str());
    } else {
      C2D_TextParse(&measuredText, buf, value.c_str());
    }
    float measuredWidth = 0;
    C2D_TextGetDimensions(&measuredText, scale, scale, &measuredWidth, NULL);
    return measuredWidth;
  };

  if (measureWidth(text) <= maxWidth) {
    C2D_TextBufDelete(buf);
    return text;
  }

  size_t lower = 1;
  size_t upper = text.size();
  size_t best = 1;
  while (lower <= upper) {
    const size_t middle = lower + ((upper - lower) / 2);
    const std::string candidate = scrollingText(text, middle, elapsedMs);
    if (measureWidth(candidate) <= maxWidth) {
      best = middle;
      lower = middle + 1;
    } else {
      upper = middle - 1;
    }
  }

  C2D_TextBufDelete(buf);
  return scrollingText(text, best, elapsedMs);
}

bool isSystemDsiWare(u64 titleId) {
  for (u64 systemTitleId : systemDsiWare) {
    if (titleId == systemTitleId) return true;
  }
  return false;
}

u32 getDsiWareCount() {
  u32 titleCount = 0;
  if (R_FAILED(AM_GetTitleCount(MEDIATYPE_NAND, &titleCount))) return 1000;

  std::vector<u64> titleIds(titleCount);
  u32 titlesRead = 0;
  if (titleCount > 0 && R_FAILED(AM_GetTitleList(&titlesRead, MEDIATYPE_NAND, titleCount, titleIds.data()))) {
    return 1000;
  }

  u32 dsiWareCount = 0;
  for (u32 i = 0; i < titlesRead; i++) {
    const u16 category = static_cast<u16>((titleIds[i] >> 32) & 0xFFFF);
    if ((category == 0x8004 || category == 0x8005 || category == 0x800F || category == 0x8015) &&
        !isSystemDsiWare(titleIds[i])) {
      dsiWareCount++;
    }
  }
  return dsiWareCount;
}
std::string readEntireFile(const std::string& path) {
  FILE * f = fopen(path.c_str(),"rb");
  fseek(f,0,SEEK_END);
  size_t s = ftell(f);
  fseek(f,0,SEEK_SET);
  char *buf=(char*)calloc(1,s);
  fread(buf,1,s,f);
  fclose(f);
  std::string ret(buf,s);
  free(buf);
  return ret;
}

bool fileExists (const std::string& name) {
  struct stat buffer;   
  return (stat (name.c_str(), &buffer) == 0); 
}
unsigned long fileSize (const std::string& name) {
  struct stat buffer;   
  if (stat (name.c_str(), &buffer)==0) {
    return buffer.st_size;
  }
  return 0;
}
