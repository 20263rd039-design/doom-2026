// Renders the modern picture without a window, for tests.
#import <Foundation/Foundation.h>
#include "mac_hd.h"
#include "hd.h"
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static id<MTLTexture> out;
int Mac_HasHD (void)
{
    if (!dev) { dev = MTLCreateSystemDefaultDevice (); q = [dev newCommandQueue]; HD_Setup (dev, q); }
    return getenv ("T_CLASSIC") == NULL;
}
double Bench_Present (const unsigned* p, int w, int h, const float* mul, const float* add,
		      const unsigned char* gamma, unsigned* read, int W, int H)
{
    @autoreleasepool {
	if (!out)
	{
	    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:H mipmapped:NO];
	    d.usage = MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead; d.storageMode = MTLStorageModeShared;
	    out = [dev newTextureWithDescriptor:d];
	    if (getenv ("T_SCALE")) hd_scale = atof (getenv ("T_SCALE"));
	}
	id<MTLCommandBuffer> cb = [q commandBuffer];
	HD_Encode (cb, out, p, w, h, mul, add, gamma);
	[cb commit];
	[cb waitUntilCompleted];
	if (cb.error) { printf ("Error: GPU %s\n", cb.error.localizedDescription.UTF8String); exit (1); }
	if (read) [out getBytes:read bytesPerRow:W*4 fromRegion:MTLRegionMake2D (0,0,W,H) mipmapLevel:0];
	return (cb.GPUEndTime-cb.GPUStartTime)*1000;
    }
}
