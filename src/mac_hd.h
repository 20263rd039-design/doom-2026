// Internal to the Cocoa side.
#import <Metal/Metal.h>
void HD_Setup (id<MTLDevice> dev, id<MTLCommandQueue> q);
int  HD_HasScene (void);
void HD_Encode (id<MTLCommandBuffer> cb, id<MTLTexture> target, const unsigned* over,
		int w, int h, const float* mul, const float* add, const unsigned char* gamma);
extern float hd_scale;
extern double hd_gpums;
#include "hd.h"
void HD_ModelSetup (id<MTLDevice> d, id<MTLCommandQueue> q);
size_t HD_ModelBones (const hdactor_t* a, int n, float* out, int* offset);
void HD_ModelDraw (id<MTLRenderCommandEncoder> e, const hdactor_t* a, int n, id<MTLBuffer> bones,
		   const int* offset, int shadow, int ghosts);
