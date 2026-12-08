#ifndef MELEE_GR_GRAKSTATE_H
#define MELEE_GR_GRAKSTATE_H
#include <melee/gr/types.h>
#include <sysdolphin/baselib/gobj.h>
#include <string.h>
#include <stdint.h>
/* Value-only, fixed byte order: host addresses/padding never enter peer hashes. */
static inline u32 grAkHashWord(u32 h,u32 v)
{ for(int shift=24;shift>=0;shift-=8){h^=(v>>shift)&255U;h*=16777619U;}return h; }
static inline u32 grAkHashFloat(u32 h,float v)
{u32 bits;memcpy(&bits,&v,4);return grAkHashWord(h,bits);}
static inline u32 grAkHashVec(u32 h,const Vec3* v)
{h=grAkHashFloat(h,v->x);h=grAkHashFloat(h,v->y);return grAkHashFloat(h,v->z);}
static inline u32 grAkHashMap(u32 h,Ground_GObj* g)
{return grAkHashWord(h,g && g->user_data?(u32)((Ground*)g->user_data)->map_id:UINT32_MAX);}
#endif
