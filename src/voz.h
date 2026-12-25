// The companion's ears, voice and wits. Plain C on both sides.
#ifndef __VOZ__
#define __VOZ__
void Voz_Start (void);
int  Voz_Heard (char* out, int size);			// a finished sentence
void Voz_Say (const char* text);
void Voz_Ask (const char* state, const char* said);	// answers later
int  Voz_Answer (char* text, int tsize);		// 1 text (already spoken), 2 failed
int  Voz_Meaning (const char* said, char* order, int osize); // what is being asked for, 0 just talk
int  Voz_Greeting (char* text, int tsize);		// once, when ready
int  Voz_Busy (void);					// thinking
int  Voz_Talking (void);
int  Voz_Hearing (void);				// he is in the middle of a sentence
int  Voz_Level (void);
int  Voz_Partial (char* out, int size);			// words while they are being said
int  Voz_Mic (void);					// 0 none, 1 listening, 2 muted
int  Voz_Brain (void);					// 1 ready, 0 not
void Voz_Mute (void);
void Voz_Stop (void);

// comp_nav.c
extern int comp_nav;
void Nav_Start (void* mo, int goal);
int  Nav_Run (int budget);
int  Nav_Route (int i, int* x, int* y);
int  Nav_Length (void);
void Nav_Stop (void);
void Nav_Act (void);
int  Nav_Lift (void* sector);
void Nav_LevelInit (void);

// comp.c, called from the game
void Comp_Removed (void* mo);
void Comp_Ticker (void);
void Comp_LevelInit (void);
void Comp_Key (int key);
int  Comp_Friends (void* a, void* b);		// must not hurt or block each other
int  Comp_Hurt (void* target, void* source, int damage);	// damage left to do
int  Comp_Hud (char* sub, int size, int* health, int* mic, int* level);	// 0: no companion
#endif
