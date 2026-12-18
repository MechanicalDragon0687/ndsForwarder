#include <3ds.h>
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <citro2d.h>
//#define BGR5A1_RGB5A1(src)  (((src >> 10) & 0b11111) | ((src & 0b11111) << 10) | (src & 0b1111100000))

u16 RGB5A1_BGR5A1(u16 color) {
    u16 r = ((color >> 10) & 0b11111);
    u16 g = ((color >> 5) & 0b11111);
    u16 b = ((color) & 0b11111);
    return b<<11|g<<6|r<<1|1;
}
void _DStoBMPorder(u8* store, u8 *source) {
  
  // ds icons are 8x8 pixel boxes, with 4bit width. 4x8 byte boxes
  // they are arranged in a 4 wide by 4 tall pattern of boxes to 32x32 pixels
  u8 tmp[0x200];
  int offset = 0;
  // start at the bottom set of boxes
  for (int yy=3;yy>=0;yy--) {
    // start at the bottom row of the bottom set of boxes
      for(int y=7;y>=0;y--) {
          for (int cc=0;cc<4;cc++) {
                  memcpy(tmp+offset,&source[y*4+cc*32+yy*128],4);
                  offset+=4;
          }
      }
  }
  for(int x=0;x<0x200;x++) {
      store[x*2]=tmp[x] & 0xF;
      store[1+x*2]=(tmp[x] >> 4) & 0xF;
  }
}
void convertIconToBmp(u16* bmp, tNDSBannerEx* banner ) {
	u8 store[0x400]={0};
	_DStoBMPorder(store,banner->icon);
	rotateInPlace90(store,32,32);
	u16 colors[16]={0};
     for (u8 x=0;x<16;x++) {
         colors[x] = RGB5A1_BGR5A1(banner->palette[x]);
     }
	for (u32 x=0;x<0x400;x++) {
		memcpy(bmp+(x),&colors[store[x]],2);
	}
	return;
}
void rotateInPlace90(u8 *source,u32 width,u32 height) {
	u8 n[width][height];
	for (u32 x=0;x<width;x++) {
		for(u32 y=0;y<height;y++) {
			memcpy(&n[y][x],source+((x*height)+y),1);
		}
	}
	memcpy(source,n,width*height);
}
static u32 mortonOffset(u32 x, u32 y) {
    return (x & 1) | ((y & 1) << 1) |
           ((x & 2) << 1) | ((y & 2) << 2) |
           ((x & 4) << 2) | ((y & 4) << 3);
}

static u16 paletteColorToRGBA5551(u16 color, bool transparent) {
    if (transparent) return 0;
    const u16 red = color & 0x1F;
    const u16 green = (color >> 5) & 0x1F;
    const u16 blue = (color >> 10) & 0x1F;
    return (red << 11) | (green << 6) | (blue << 1) | 1;
}

Result LoadIconFromBanner(const tNDSBannerEx* banner, tNDSIcon* output) {
    if (banner == NULL || output == NULL) return -1;
    memset(output, 0, sizeof(*output));

    if (!C3D_TexInit(&output->texture, 32, 32, GPU_RGBA5551)) return -1;

    u16 tiledPixels[32 * 32] = {0};
    for (u32 y = 0; y < 32; y++) {
        for (u32 x = 0; x < 32; x++) {
            const u32 tile = ((y >> 3) * 4) + (x >> 3);
            const u32 pixelInTile = ((y & 7) * 8) + (x & 7);
            const u8 packed = banner->icon[(tile * 32) + (pixelInTile >> 1)];
            const u8 paletteIndex = (pixelInTile & 1) ? (packed >> 4) : (packed & 0x0F);
            const u32 tiledIndex = (tile * 64) + mortonOffset(x & 7, y & 7);
            tiledPixels[tiledIndex] = paletteColorToRGBA5551(
                banner->palette[paletteIndex], paletteIndex == 0);
        }
    }

    C3D_TexUpload(&output->texture, tiledPixels);
    C3D_TexSetFilter(&output->texture, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&output->texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    output->subtexture = (Tex3DS_SubTexture){32, 32, 0.0f, 1.0f, 1.0f, 0.0f};
    output->image = (C2D_Image){&output->texture, &output->subtexture};
    output->loaded = true;
    return 0;
}

Result LoadIconFromNDS(const char* filename, tNDSIcon* output) {
    if (filename == NULL || output == NULL) return -1;
    memset(output, 0, sizeof(*output));

    FILE* f = fopen(filename, "rb");
    if (f == NULL) return -1;

    tNDSHeader header = {0};
    tNDSBannerEx banner = {0};
    if (fread(&header, sizeof(header), 1, f) != 1 ||
        header.bannerOffset == 0 ||
        fseek(f, header.bannerOffset, SEEK_SET) != 0 ||
        fread(&banner, NDS_BANNER_SIZE_v1, 1, f) != 1) {
        fclose(f);
        return -1;
    }
    fclose(f);

    return LoadIconFromBanner(&banner, output);
}

void FreeNDSIcon(tNDSIcon* icon) {
    if (icon == NULL || !icon->loaded) return;
    C3D_FrameSync();
    C3D_TexDelete(&icon->texture);
    memset(icon, 0, sizeof(*icon));
}
