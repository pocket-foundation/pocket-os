/* SPDX-License-Identifier: AGPL-3.0-only */
/* A made-up libretro core for scripts/test-saves.sh: it counts frames, a save state is the counter, a reset puts it to 0.
 * $FAKE_SLIM: like FBNeo, its states are 64 KB smaller while GET_AUDIO_VIDEO_ENABLE gets no answer ("slim" in the log).
 * What happened goes to $FAKE_LOG; $FAKE_KB = size of a state (0: none), $FAKE_NOSTATE: saving fails,
 * every cheat it is given is logged ("cheat:<code>"), $FAKE_CRASH: it ends the program in its 30th frame if it got one,
 * $FAKE_BLACK: so many black pictures first, like a game that loads. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define X __attribute__((visibility("default")))
static void (*vid)(const void*,unsigned,unsigned,size_t); static size_t (*ab)(const int16_t*,size_t); static uint16_t fb[240*160];
static uint32_t n, runs; static int cheats;
static void lg(const char*w){const char*p=getenv("FAKE_LOG");FILE*f=p?fopen(p,"a"):0;if(f){fprintf(f,"%s %u @%u\n",w,n,runs);fclose(f);}}
static _Bool (*env)(unsigned,void*); static int slim(void){int v=-1;return getenv("FAKE_SLIM")&&env&&!env(47|0x10000,&v);}
static size_t sz(void){const char*p=getenv("FAKE_KB");return (p?(size_t)atoi(p)*1024:700*1024)-(slim()?65536:0);}
X void retro_set_environment(void*f){env=f;} X void retro_set_video_refresh(void*f){vid=f;} X void retro_set_audio_sample(void*f){(void)f;}
X void retro_set_audio_sample_batch(void*f){ab=f;} X void retro_set_input_poll(void*f){(void)f;} X void retro_set_input_state(void*f){(void)f;}
X void retro_init(void){} X void retro_deinit(void){} X unsigned retro_api_version(void){return 1;}
struct si{const char*n,*v,*e;_Bool a,b;}; X void retro_get_system_info(struct si*i){memset(i,0,sizeof*i);i->n="Fake";i->v="1";i->e="gba|sfc";i->a=1;}
struct av{unsigned w,h,mw,mh;float ar;double fps,sr;}; X void retro_get_system_av_info(struct av*a){a->w=a->mw=240;a->h=a->mh=160;a->ar=1.5f;a->fps=60;a->sr=32000;}
X void retro_set_controller_port_device(unsigned a,unsigned b){(void)a;(void)b;} X void retro_reset(void){lg("reset");n=0;}
static void tell(void);
X void retro_run(void){++n;++runs;tell();if(runs==30&&getenv("FAKE_CRASH")&&cheats)_exit(9);for(int i=0;i<240*160;i++)fb[i]=(uint16_t)((i%240<(int)(n%240))?0x7e0:0x18);const char*bl=getenv("FAKE_BLACK");if(bl&&runs<(uint32_t)atoi(bl))memset(fb,0,sizeof fb);if(vid)vid(fb,240,160,480);int16_t s[1068]={0};if(ab)ab(s,534);}
X size_t retro_serialize_size(void){return sz();}
X _Bool retro_serialize(void*d,size_t z){if(getenv("FAKE_NOSTATE"))return 0;memset(d,7,z);memcpy(d,&n,4);lg(slim()?"slimsave":"save");return 1;}
X _Bool retro_unserialize(const void*d,size_t z){if(getenv("FAKE_SLIM")&&z!=sz()){lg("mixup");return 0;}memcpy(&n,d,4);lg(slim()?"slimload":"load");return 1;}
X void retro_cheat_reset(void){} X void retro_cheat_set(unsigned a,_Bool b,const char*c){char w[64];(void)a;if(b){snprintf(w,sizeof w,"cheat:%.40s",c);lg(w);cheats=1;}}
X _Bool retro_load_game(const void*g){(void)g;n=0;lg("start");return 1;} X _Bool retro_load_game_special(unsigned t,const void*i,size_t n){(void)t;(void)i;(void)n;return 0;} X void retro_unload_game(void){lg("quit");}
X unsigned retro_get_region(void){return 0;} /* $FAKE_RAM: 8 KB of memory for the achievements test: [0x10] the frame in this second, [0x11] seconds. */
static uint8_t ram[8192]; X void*retro_get_memory_data(unsigned i){return i==2&&getenv("FAKE_RAM")?ram:0;} X size_t retro_get_memory_size(unsigned i){return i==2&&getenv("FAKE_RAM")?sizeof ram:0;}
static void tell(void){ram[0x10]=(uint8_t)(n%60);ram[0x11]=(uint8_t)(n/60);}
