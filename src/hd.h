// Modern renderer: interface between DOOM and Metal. No DOOM or Apple types.
#ifndef __HD__
#define __HD__
#include "hd_types.h"

typedef struct
{
    float	pos[3], uv[2], n[3], t[3];
    float	light;		// sector light 0-1
    float	glow;		// 1 = full bright
    float	alpha;
} hdvert_t;			// 14 floats

typedef struct { int tex, first, count; } hdbatch_t;	// in indices
typedef struct { float pos[3], color[4], uv[2], seed; } hdpvert_t;	// seed: ragged, 0 = round

typedef struct
{
    int		health, armor, ammo, ammomax, weapon, keys, owned;
    int		visible;
    char	message[96];
    int		mate, matehealth, mic, level;	// companion
    char	subtitle[260];
} hdhud_t;

// Something drawn with a skeleton. Positions in the stretched world.
typedef struct
{
    int		model;
    float	pos[3], yaw, scale;
    int		anim[2];
    float	frame[2], blend;	// blend 1: only the second
    unsigned	hide;			// parts of the model left out, by index
    int		far, offscreen;
    int		view;			// placed by m (3 rows of 4) instead
    float	m[12];
    hdskin_t	skin;
} hdactor_t;

typedef struct
{
    const hdactor_t*	actors;	int nactors;
    const hdvert_t*	verts;	int nverts;
    const unsigned*	index;	int nindex;
    const hdbatch_t*	batches; int nbatches;
    const hdlight_t*	lights;	int nlights;
    const float*	shadows;	// nlights rows of HD_SHADOWBINS
    const hdpvert_t*	parts;	int nparts;	// triangles
    float		x, y, z, yaw, pitch;	// z already stretched
    float		skycolor[3];
    int			outdoors;	// any sky on this map
    int			cut;		// camera jumped, drop the history
    int			invul, amp;
    hdhud_t		hud;
} hdscene_t;

// hd_scene.c
extern int	hd_on;
extern float	hd_pitch;
void HD_LevelInit (void);
void HD_Render (void);
void HD_Look (int dy);
int  HD_Slope (void* mo);	// where the player looks, for free aiming
void HD_Message (const char* s);
void HD_Sparks (int x, int y, int z, int kind);
int  HD_TexturePixels (int id, unsigned** out, int* w, int* h, hdmaterial_t* m);
int  HD_NumTextures (void);		// ids are below this

// hd_actors.c
int  HD_Actor (void* mo, float t, float light, const float* cam, const float* fwd, const float* right);
void HD_ActorsReset (void);
int  HD_ViewWeapon (void* player, const float* cam, const float* fwd, const float* right, const float* up, float light);
int  HD_ViewFlash (float* pos, float* rgb, float* size);	// where the shot comes out, this frame
void HD_Fired (void);
int  HD_Static (int sprite, void* mo, float hot, float light, const float* cam, const float* fwd);
int  HD_Floater (void* mo, float t, float light, const float* cam, const float* fwd);
void HD_RocketModel (const float* pos, const float* dir, float size, float roll, float light, int far);
float HD_Progress (void* mo, int start, int* inside);	// 0-1 through a chain of states
// hd_fx.c: fire, smoke and energy
void HD_FxBegin (const float* cam, const float* right, const float* up, float dt, float t);
int  HD_Effect (void* mo, float x, float y, float z, float light);	// 1: drawn, 2: draw nothing else
void HD_Explosion (float x, float y, float z, float size);
int  HD_FxQuads (hdpvert_t* out, int max);
int  HD_ActorsBegin (float dt);
const hdactor_t* HD_ActorList (int* n);

// mac_models.m
int  Mac_Model (const char* name);		// -1 if not installed
int  Mac_ModelAnim (int model, const char* name, int* frames, float* fps);	// -1 if missing
int  Mac_ModelPart (int model, const char* name);
int  Mac_ModelFlash (int model, int anim, float frame, float* pos);	// muzzle, in model units

// mac_hd.m
void Mac_HDScene (const hdscene_t* s);
void Mac_HDPrecache (const int* ids, int n);
void Mac_HDReset (const int* keep, int n);	// drops all other materials
#endif
