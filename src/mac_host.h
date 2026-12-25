// Bridge between DOOM and macOS. Kept free of DOOM and Apple headers,
// because both define true/false in incompatible ways.
#ifndef __MAC_HOST__
#define __MAC_HOST__

enum { MAC_NONE, MAC_KEYDOWN, MAC_KEYUP, MAC_MOUSE, MAC_QUIT };

typedef struct
{
    int type;
    int key;		// DOOM key code
    int buttons;	// bit 0 left, bit 1 right, bit 2 middle
    int dx, dy;
} macevent_t;

void Mac_VideoInit (int fullscreen);
void Mac_VideoShutdown (void);
void Mac_ScreenSize (int* w, int* h);		// best size for the display
// out = gamma[in*mul + add], per channel in the order red, green, blue
void Mac_Present (const unsigned int* bgra, int w, int h,
		  const float* mul, const float* add,
		  const unsigned char* gamma);
int  Mac_WritePNG (const char* name, const unsigned int* bgra, int w, int h);
int  Mac_HasHD (void);
void Mac_Parallel (int count, void (*work) (int index));
int  Mac_NextEvent (macevent_t* ev);
void Mac_CaptureMouse (int on);

int  Mac_AudioInit (void);
void Mac_AudioShutdown (void);
int  Mac_SfxStart (const unsigned char* data, int length, int rate,
		   float left, float right, float pitch);
void Mac_SfxUpdate (int handle, float left, float right);
void Mac_SfxStop (int handle);
int  Mac_SfxPlaying (int handle);

int  Mac_SongLoad (const void* midi, int length);
void Mac_SongPlay (int looping);
void Mac_SongPause (int paused);
void Mac_SongStop (void);
void Mac_SongVolume (float volume);
void Mac_SongTick (void);

#endif
