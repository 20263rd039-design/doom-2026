// Native macOS window, keyboard and mouse for DOOM (Cocoa + Metal).
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <Metal/Metal.h>
#import <ImageIO/ImageIO.h>
#include "mac_host.h"
#include "mac_hd.h"
#include "hd.h"

static NSWindow*	window;
static CAMetalLayer*	layer;
static id<MTLDevice>	device;
static id<MTLCommandQueue> commands;
static id<MTLRenderPipelineState> pipeline;
static dispatch_semaphore_t inflight;
#define NFRAMES 2
static id<MTLBuffer>	buffers[NFRAMES];
static id<MTLTexture>	textures[NFRAMES];
static NSUInteger	pitch;
static int		texw, texh, current;
static BOOL		wantcapture, captured, quitting;
static int		buttons;
static int		heldkeys[256];		// DOOM key sent for each keyCode

#define QSIZE 256
static macevent_t	queue[QSIZE];
static int		qhead, qtail;

static void push (int type, int key, int dx, int dy)
{
    int next = (qhead+1) % QSIZE;
    if (next == qtail)
	return;
    queue[qhead] = (macevent_t){ type, key, buttons, dx, dy };
    qhead = next;
}

static void updatecapture (void)
{
    BOOL on = wantcapture && [NSApp isActive] && [window isKeyWindow];

    if (on == captured)
	return;
    captured = on;
    CGAssociateMouseAndMouseCursorPosition (!on);
    if (on)
	[NSCursor hide];
    else
	[NSCursor unhide];
}

static void releaseall (void)
{
    for (int i=0 ; i<256 ; i++)
	if (heldkeys[i])
	{
	    push (MAC_KEYUP, heldkeys[i], 0, 0);
	    heldkeys[i] = 0;
	}
    if (buttons)
    {
	buttons = 0;
	push (MAC_MOUSE, 0, 0, 0);
    }
}

@interface DoomView : NSView
@end
@implementation DoomView
- (BOOL)acceptsFirstResponder { return YES; }
- (void)keyDown:(NSEvent*)e { (void)e; }	// no beep
@end

@interface DoomDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@end
@implementation DoomDelegate
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)a
{
    (void)a;
    quitting = YES;		// let DOOM save its settings first
    return NSTerminateCancel;
}
- (BOOL)windowShouldClose:(NSWindow*)w { (void)w; quitting = YES; return NO; }
- (void)windowDidResignKey:(NSNotification*)n { (void)n; releaseall (); updatecapture (); }
- (void)windowDidBecomeKey:(NSNotification*)n { (void)n; updatecapture (); }
@end
static DoomDelegate* delegate;

static int translate (NSEvent* e)
{
    static const char digits[] = { [18]='1',[19]='2',[20]='3',[21]='4',[23]='5',
				   [22]='6',[26]='7',[28]='8',[25]='9',[29]='0' };
    int code = e.keyCode;

    switch (code)
    {
      case 123: return 0xac;		// left
      case 124: return 0xae;		// right
      case 125: return 0xaf;		// down
      case 126: return 0xad;		// up
      case 53:  return 27;
      case 36: case 76: return 13;
      case 48:  return 9;
      case 51: case 117: return 127;
      case 122: return 0x80+0x3b;	// F1
      case 120: return 0x80+0x3c;
      case 99:  return 0x80+0x3d;
      case 118: return 0x80+0x3e;
      case 96:  return 0x80+0x3f;
      case 97:  return 0x80+0x40;
      case 98:  return 0x80+0x41;
      case 100: return 0x80+0x42;
      case 101: return 0x80+0x43;
      case 109: return 0x80+0x44;	// F10
      case 103: return 0x80+0x57;
      case 111: return 0x80+0x58;
    }
    // Digits by position, so weapons work on every layout and with Shift.
    if (code < (int)sizeof(digits) && digits[code])
	return digits[code];

    NSString* s = [e charactersByApplyingModifiers:0];
    if (s.length)
    {
	unichar c = [s characterAtIndex:0];
	if (c >= 'A' && c <= 'Z')
	    c += 32;
	if (c >= ' ' && c < 127)
	    return c;
    }
    return 0;
}

static void modifier (int code, int key, BOOL down)
{
    if (down && !heldkeys[code])
    {
	heldkeys[code] = key;
	push (MAC_KEYDOWN, key, 0, 0);
    }
    else if (!down && heldkeys[code])
    {
	heldkeys[code] = 0;
	push (MAC_KEYUP, key, 0, 0);
    }
}

static void handle (NSEvent* e)
{
    int bit;

    switch (e.type)
    {
      case NSEventTypeKeyDown:
	if (e.modifierFlags & NSEventModifierFlagCommand)
	    break;
	if (!e.isARepeat || !captured)
	{
	    int key = translate (e);
	    if (key)
	    {
		heldkeys[e.keyCode & 255] = key;
		push (MAC_KEYDOWN, key, 0, 0);
	    }
	}
	return;

      case NSEventTypeKeyUp:
	if (heldkeys[e.keyCode & 255])
	{
	    push (MAC_KEYUP, heldkeys[e.keyCode & 255], 0, 0);
	    heldkeys[e.keyCode & 255] = 0;
	}
	return;

      case NSEventTypeFlagsChanged:
	modifier (56, 0x80+0x36, (e.modifierFlags & NSEventModifierFlagShift) != 0);
	modifier (59, 0x80+0x1d, (e.modifierFlags & NSEventModifierFlagControl) != 0);
	modifier (58, 0x80+0x38, (e.modifierFlags & NSEventModifierFlagOption) != 0);
	break;

      case NSEventTypeLeftMouseDown:
      case NSEventTypeRightMouseDown:
      case NSEventTypeOtherMouseDown:
	if (!captured)
	    break;
	bit = e.buttonNumber == 0 ? 1 : e.buttonNumber == 1 ? 2 : 4;
	buttons |= bit;
	push (MAC_MOUSE, 0, 0, 0);
	return;

      case NSEventTypeLeftMouseUp:
      case NSEventTypeRightMouseUp:
      case NSEventTypeOtherMouseUp:
	bit = e.buttonNumber == 0 ? 1 : e.buttonNumber == 1 ? 2 : 4;
	if (buttons & bit)
	{
	    buttons &= ~bit;
	    push (MAC_MOUSE, 0, 0, 0);
	}
	break;

      case NSEventTypeMouseMoved:
      case NSEventTypeLeftMouseDragged:
      case NSEventTypeRightMouseDragged:
      case NSEventTypeOtherMouseDragged:
	if (captured)
	{
	    push (MAC_MOUSE, 0, (int)e.deltaX, (int)e.deltaY);
	    return;
	}
	break;

      default:
	break;
    }
    [NSApp sendEvent:e];
}

static const char shader[] =
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"struct V { float4 pos [[position]]; float2 uv; };\n"
"struct U { float4 mul, add; float gamma[256]; };\n"
"vertex V vmain (uint i [[vertex_id]]) {\n"
"  float2 p = float2 ((i << 1) & 2, i & 2);\n"
"  V v; v.pos = float4 (p.x*2-1, 1-p.y*2, 0, 1); v.uv = p; return v; }\n"
"fragment float4 fmain (V v [[stage_in]], texture2d<float> t [[texture(0)]],\n"
"                       constant U& u [[buffer(0)]]) {\n"
"  constexpr sampler s (filter::linear, address::clamp_to_edge);\n"
"  float3 c = saturate (t.sample (s, v.uv).rgb*u.mul.rgb + u.add.rgb)*255;\n"
"  uint3 a = uint3 (c), b = min (a+1, 255u);\n"
"  float3 lo = float3 (u.gamma[a.r], u.gamma[a.g], u.gamma[a.b]);\n"
"  float3 hi = float3 (u.gamma[b.r], u.gamma[b.g], u.gamma[b.b]);\n"
"  return float4 (mix (lo, hi, c-floor (c)), 1); }\n";

typedef struct { float mul[4], add[4], gamma[256]; } uniforms_t;

static void fail (NSString* why)
{
    fprintf (stderr, "\nMetal: %s\n", why.UTF8String);
    exit (1);
}

static void initmetal (void)
{
    NSError* err = nil;

    device = MTLCreateSystemDefaultDevice ();
    if (!device)
	fail (@"no hay GPU disponible");
    commands = [device newCommandQueue];
    id<MTLLibrary> lib = [device newLibraryWithSource:@(shader) options:nil error:&err];
    if (!lib)
	fail (err.localizedDescription);
    MTLRenderPipelineDescriptor* d = [MTLRenderPipelineDescriptor new];
    d.vertexFunction = [lib newFunctionWithName:@"vmain"];
    d.fragmentFunction = [lib newFunctionWithName:@"fmain"];
    d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    pipeline = [device newRenderPipelineStateWithDescriptor:d error:&err];
    if (!pipeline)
	fail (err.localizedDescription);
    inflight = dispatch_semaphore_create (NFRAMES);
}

static void initframes (int w, int h)
{
    NSUInteger align = [device minimumLinearTextureAlignmentForPixelFormat:MTLPixelFormatBGRA8Unorm];

    pitch = (w*4+align-1)/align*align;
    for (int i=0 ; i<NFRAMES ; i++)
    {
	buffers[i] = [device newBufferWithLength:pitch*h options:MTLResourceStorageModeShared];
	MTLTextureDescriptor* d = [MTLTextureDescriptor
	    texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
	    width:w height:h mipmapped:NO];
	d.storageMode = MTLStorageModeShared;
	d.usage = MTLTextureUsageShaderRead;
	textures[i] = [buffers[i] newTextureWithDescriptor:d offset:0 bytesPerRow:pitch];
	if (!textures[i])
	    fail (@"no hay memoria para la imagen");
    }
    texw = w;
    texh = h;
}

int Mac_HasHD (void)
{
    initmetal ();
    if (![device supportsFamily:MTLGPUFamilyApple7])
	return 0;
    HD_Setup (device, commands);
    return 1;
}

// Panel pixels, in the shape of the area below the camera housing.
void Mac_ScreenSize (int* w, int* h)
{
    @autoreleasepool
    {
	[NSApplication sharedApplication];
	NSScreen* s = [NSScreen mainScreen];
	NSSize size = s.frame.size;
	CGDirectDisplayID id = [s.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
	size_t panel = 0;
	CFArrayRef modes = CGDisplayCopyAllDisplayModes (id, NULL);

	if (modes)
	{
	    for (CFIndex i=0 ; i<CFArrayGetCount (modes) ; i++)
	    {
		CGDisplayModeRef m = (CGDisplayModeRef)CFArrayGetValueAtIndex (modes, i);
		if ((CGDisplayModeGetIOFlags (m) & 0x02000000)	// native
		    && CGDisplayModeGetPixelWidth (m) > panel)
		    panel = CGDisplayModeGetPixelWidth (m);
	    }
	    CFRelease (modes);
	}
	if (!panel)
	    panel = size.width*s.backingScaleFactor;
	if (size.width < 1 || size.height < 1)
	{
	    *w = 1280;
	    *h = 800;
	    return;
	}
	*w = (int)panel;
	*h = (int)(panel*(size.height-s.safeAreaInsets.top)/size.width);
    }
}

void Mac_VideoInit (int fullscreen)
{
    @autoreleasepool
    {
	[NSApplication sharedApplication];
	[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
	delegate = [DoomDelegate new];
	[NSApp setDelegate:delegate];

	NSMenu* bar = [NSMenu new];
	NSMenuItem* item = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
	NSMenu* menu = [[NSMenu alloc] initWithTitle:@"DOOM"];
	NSMenuItem* full = [menu addItemWithTitle:@"Pantalla completa"
	    action:@selector(toggleFullScreen:) keyEquivalent:@"f"];
	full.keyEquivalentModifierMask =
	    NSEventModifierFlagCommand | NSEventModifierFlagControl;
	[menu addItemWithTitle:@"Ocultar" action:@selector(hide:) keyEquivalent:@"h"];
	[menu addItem:[NSMenuItem separatorItem]];
	[menu addItemWithTitle:@"Salir de DOOM" action:@selector(terminate:) keyEquivalent:@"q"];
	item.submenu = menu;
	[NSApp setMainMenu:bar];

	NSRect area = [NSScreen mainScreen].visibleFrame;
	int pw, ph;
	Mac_ScreenSize (&pw, &ph);
	CGFloat h = floor (area.size.height * 0.85);
	CGFloat w = floor (h * pw / ph);
	if (w > area.size.width * 0.95)
	{
	    w = floor (area.size.width * 0.95);
	    h = floor (w * ph / pw);
	}
	window = [[NSWindow alloc] initWithContentRect:NSMakeRect (0,0,w,h)
	    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
		| NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
	    backing:NSBackingStoreBuffered defer:NO];
	window.title = @"DOOM";
	window.releasedWhenClosed = NO;
	window.contentMinSize = NSMakeSize (320, 240);
	window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
	window.backgroundColor = [NSColor blackColor];
	window.acceptsMouseMovedEvents = YES;
	window.delegate = delegate;

	DoomView* view = [[DoomView alloc] initWithFrame:NSMakeRect (0,0,w,h)];
	if (!device)
	    initmetal ();
	layer = [CAMetalLayer layer];
	layer.device = device;
	layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
	layer.framebufferOnly = YES;
	layer.displaySyncEnabled = YES;
	CGColorSpaceRef srgb = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
	layer.colorspace = srgb;
	CGColorSpaceRelease (srgb);
	layer.opaque = YES;
	view.layer = layer;
	view.wantsLayer = YES;
	window.contentView = view;
	[window makeFirstResponder:view];
	[window center];

	[NSApp finishLaunching];
	[window makeKeyAndOrderFront:nil];
	[NSApp activateIgnoringOtherApps:YES];
	if (fullscreen)
	    [window toggleFullScreen:nil];
    }
}

void Mac_VideoShutdown (void)
{
    if (!window)
	return;
    wantcapture = NO;
    updatecapture ();
    [window orderOut:nil];
    window = nil;
}

void Mac_CaptureMouse (int on)
{
    wantcapture = on != 0;
    updatecapture ();
}

int Mac_NextEvent (macevent_t* ev)
{
    if (qhead == qtail)
    {
	@autoreleasepool
	{
	    NSEvent* e;
	    while ((e = [NSApp nextEventMatchingMask:NSEventMaskAny
			 untilDate:[NSDate distantPast]
			 inMode:NSDefaultRunLoopMode dequeue:YES]))
		handle (e);
	}
    }
    if (quitting)
    {
	ev->type = MAC_QUIT;
	return 1;
    }
    if (qhead == qtail)
	return 0;
    *ev = queue[qtail];
    qtail = (qtail+1) % QSIZE;
    return 1;
}

static void copyrows (const unsigned int* src, unsigned char* dst, int w, int h)
{
    dispatch_apply (8, DISPATCH_APPLY_AUTO, ^(size_t part)
    {
	for (int y=h*(int)part/8 ; y<h*((int)part+1)/8 ; y++)
	    memcpy (dst+y*pitch, src+(size_t)y*w, w*4);
    });
}

// Keeps the frame rate by trading resolution of the 3D picture.
static void adapt (void)
{
    static double	avg;
    static int		wait;

    if (hd_gpums < 3)		// title screens say nothing about levels
	return;
    avg = avg ? avg*0.95+hd_gpums*0.05 : hd_gpums;
    if (++wait < 90)
	return;
    if (avg > 15.3 && hd_scale > 0.55f)
	hd_scale -= 0.1f;
    else if (avg < 9 && hd_scale < 0.95f)
	hd_scale += 0.1f;
    else
	return;
    wait = 0;
    avg = 0;
}

static void
drawframe
( id<MTLCommandBuffer>	cb,
  id<MTLTexture>	target,
  int			n,
  int			w,
  int			h,
  const float*		mul,
  const float*		add,
  const unsigned char*	gamma )
{
    uniforms_t u;
    for (int i=0 ; i<3 ; i++)
    {
	    u.mul[i] = mul[i];
	    u.add[i] = add[i];
    }
    u.mul[3] = 1;
    u.add[3] = 0;
    for (int i=0 ; i<256 ; i++)
	    u.gamma[i] = gamma[i]/255.0f;

    double tw = target.width, th = target.height;
    double scale = MIN (tw/w, th/h);
    MTLViewport vp = { (tw-w*scale)/2, (th-h*scale)/2, w*scale, h*scale, 0, 1 };

    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].clearColor = MTLClearColorMake (0, 0, 0, 1);
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
    [enc setRenderPipelineState:pipeline];
    [enc setViewport:vp];
    [enc setFragmentTexture:textures[n] atIndex:0];
    [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
}

void
Mac_Present
( const unsigned int*	src,
  int			w,
  int			h,
  const float*		mul,
  const float*		add,
  const unsigned char*	gamma )
{
    static int	measure = -1, count;
    static double since;

    if (!window)
	return;
    // Hidden or minimized: nothing to show, keep the game clock running.
    if (!(window.occlusionState & NSWindowOcclusionStateVisible))
    {
	usleep (15000);
	return;
    }

    @autoreleasepool
    {
	if (!hd_on && (w != texw || h != texh))
	    initframes (w, h);

	dispatch_semaphore_wait (inflight, DISPATCH_TIME_FOREVER);
	int n = current;
	current = (current+1) % NFRAMES;
	if (!hd_on)
	    copyrows (src, buffers[n].contents, w, h);

	NSSize size = [window.contentView convertSizeToBacking:window.contentView.bounds.size];
	if (hd_on && size.width > 2560)
	{
	    // Not more than the panel really has.
	    size.height = floor (size.height*2560/size.width);
	    size.width = 2560;
	}
	if (size.width >= 1 && size.height >= 1
	    && !CGSizeEqualToSize (layer.drawableSize, size))
	    layer.drawableSize = size;

	// Waits for the display, which sets the pace of the game loop.
	id<CAMetalDrawable> target = [layer nextDrawable];
	if (!target)
	{
	    dispatch_semaphore_signal (inflight);
	    return;
	}

	id<MTLCommandBuffer> cb = [commands commandBuffer];
	if (hd_on)
	{
	    HD_Encode (cb, target.texture, src, w, h, mul, add, gamma);
	    adapt ();
	}
	else
	    drawframe (cb, target.texture, n, w, h, mul, add, gamma);
	[cb presentDrawable:target];
	dispatch_semaphore_t done = inflight;
	[cb addCompletedHandler:^(id<MTLCommandBuffer> b) { (void)b; dispatch_semaphore_signal (done); }];
	[cb commit];
    }

    // DOOM_FPS=1 prints the frame rate once per second.
    if (measure < 0)
	measure = getenv ("DOOM_FPS") != NULL;
    if (measure)
    {
	double now = CACurrentMediaTime ();
	count++;
	if (now-since >= 1)
	{
	    if (since > 0)
		fprintf (stderr, "fps %.1f (%dx%d) gpu %.1f ms escala %.1f\n", count/(now-since), w, h, hd_gpums, hd_scale);
	    since = now;
	    count = 0;
	}
    }
}

int Mac_WritePNG (const char* name, const unsigned int* bgra, int w, int h)
{
    int ok = 0;

    @autoreleasepool
    {
	CGColorSpaceRef space = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
	CGContextRef ctx = CGBitmapContextCreate ((void*)bgra, w, h, 8, (size_t)w*4, space,
	    kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaNoneSkipFirst);
	CGImageRef image = ctx ? CGBitmapContextCreateImage (ctx) : NULL;
	CGImageDestinationRef out = CGImageDestinationCreateWithURL (
	    (__bridge CFURLRef)[NSURL fileURLWithPath:@(name)], CFSTR ("public.png"), 1, NULL);

	if (image && out)
	{
	    CGImageDestinationAddImage (out, image, NULL);
	    ok = CGImageDestinationFinalize (out);
	}
	if (out) CFRelease (out);
	if (image) CGImageRelease (image);
	if (ctx) CGContextRelease (ctx);
	CGColorSpaceRelease (space);
    }
    return ok;
}
