#include <vitaGL.h>
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* ============================================================
   BLOODBORNE DEMAKE — FINAL (v49)
   ============================================================ */

/* ---------- Matrices ---------- */
static void m4_identity(float*m){memset(m,0,64);m[0]=m[5]=m[10]=m[15]=1.0f;}
static void m4_mul(float*o,const float*a,const float*b){
    float r[16];
    for(int c=0;c<4;c++)for(int rw=0;rw<4;rw++)
        r[c*4+rw]=a[0*4+rw]*b[c*4+0]+a[1*4+rw]*b[c*4+1]
                 +a[2*4+rw]*b[c*4+2]+a[3*4+rw]*b[c*4+3];
    memcpy(o,r,64);
}
static void m4_translate(float*m,float x,float y,float z){
    float t[16];m4_identity(t);t[12]=x;t[13]=y;t[14]=z;m4_mul(m,m,t);
}
static void m4_rotate_y(float*m,float a){
    float r[16];m4_identity(r);float c=cosf(a),s=sinf(a);
    r[0]=c;r[2]=-s;r[8]=s;r[10]=c;m4_mul(m,m,r);
}
static void m4_scale(float*m,float x,float y,float z){
    float s[16];m4_identity(s);s[0]=x;s[5]=y;s[10]=z;m4_mul(m,m,s);
}
static void m4_perspective(float*m,float fov,float asp,float n,float f){
    float t=1.0f/tanf(fov*0.5f);memset(m,0,64);
    m[0]=t/asp;m[5]=t;m[10]=(f+n)/(n-f);m[11]=-1.0f;m[14]=(2.0f*f*n)/(n-f);
}
static void m4_ortho(float*m,float l,float r,float b,float t,float n,float f){
    memset(m,0,64);
    m[0]=2.0f/(r-l);m[5]=2.0f/(t-b);m[10]=-2.0f/(f-n);
    m[12]=-(r+l)/(r-l);m[13]=-(t+b)/(t-b);m[14]=-(f+n)/(f-n);m[15]=1.0f;
}
static void m4_lookat(float*m,const float*e,const float*a,const float*u){
    float f[3]={a[0]-e[0],a[1]-e[1],a[2]-e[2]};
    float fl=sqrtf(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]);
    f[0]/=fl;f[1]/=fl;f[2]/=fl;
    float s[3]={f[1]*u[2]-f[2]*u[1],f[2]*u[0]-f[0]*u[2],f[0]*u[1]-f[1]*u[0]};
    float sl=sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]);
    s[0]/=sl;s[1]/=sl;s[2]/=sl;
    float uu[3]={s[1]*f[2]-s[2]*f[1],s[2]*f[0]-s[0]*f[2],s[0]*f[1]-s[1]*f[0]};
    memset(m,0,64);
    m[0]=s[0];m[1]=uu[0];m[2]=-f[0];
    m[4]=s[1];m[5]=uu[1];m[6]=-f[1];
    m[8]=s[2];m[9]=uu[2];m[10]=-f[2];
    m[12]=-(s[0]*e[0]+s[1]*e[1]+s[2]*e[2]);
    m[13]=-(uu[0]*e[0]+uu[1]*e[1]+uu[2]*e[2]);
    m[14]=(f[0]*e[0]+f[1]*e[1]+f[2]*e[2]);
    m[15]=1.0f;
}

/* ---------- Shaders ---------- */
static const char*VS=
    "#version 100\n"
    "attribute vec3 aPos;\n"
    "uniform mat4 uMVP;\n"
    "uniform mat4 uMV;\n"
    "varying float vY;\n"
    "varying float vDepth;\n"
    "void main(){\n"
    "  vY=aPos.y;\n"
    "  vec4 mv=uMV*vec4(aPos,1.0);\n"
    "  vDepth=-mv.z;\n"
    "  gl_Position=uMVP*vec4(aPos,1.0);\n"
    "}\n";
static const char*FS=
    "#version 100\n"
    "precision mediump float;\n"
    "uniform vec3 uColor;\n"
    "uniform float uFlash;\n"
    "uniform float uAlpha;\n"
    "uniform float uFogStart;\n"
    "uniform float uFogEnd;\n"
    "uniform vec3 uFogColor;\n"
    "varying float vY;\n"
    "varying float vDepth;\n"
    "void main(){\n"
    "  float h=clamp(vY*0.5+0.5,0.0,1.0);\n"
    "  vec3 c=mix(uColor*0.45,uColor,h);\n"
    "  c=mix(c,vec3(1.0),uFlash);\n"
    "  float fog=clamp((vDepth-uFogStart)/(uFogEnd-uFogStart),0.0,1.0);\n"
    "  c=mix(c,uFogColor,fog);\n"
    "  gl_FragColor=vec4(c,uAlpha);\n"
    "}\n";

/* ---------- Primitives ---------- */
static const float CUBE[]={
    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.5f,0.5f,0.5f,
    -0.5f,-0.5f,0.5f, 0.5f,0.5f,0.5f, -0.5f,0.5f,0.5f,
     0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f,0.5f,-0.5f,
     0.5f,-0.5f,-0.5f,-0.5f,0.5f,-0.5f, 0.5f,0.5f,-0.5f,
    -0.5f,-0.5f,-0.5f,-0.5f,-0.5f,0.5f,-0.5f,0.5f,0.5f,
    -0.5f,-0.5f,-0.5f,-0.5f,0.5f,0.5f,-0.5f,0.5f,-0.5f,
     0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f,0.5f,0.5f,-0.5f,
     0.5f,-0.5f,0.5f, 0.5f,0.5f,-0.5f, 0.5f,0.5f,0.5f,
    -0.5f,0.5f,0.5f, 0.5f,0.5f,0.5f, 0.5f,0.5f,-0.5f,
    -0.5f,0.5f,0.5f, 0.5f,0.5f,-0.5f,-0.5f,0.5f,-0.5f,
    -0.5f,-0.5f,-0.5f,0.5f,-0.5f,-0.5f,0.5f,-0.5f,0.5f,
    -0.5f,-0.5f,-0.5f,0.5f,-0.5f,0.5f,-0.5f,-0.5f,0.5f,
};
static const float WEDGE[]={
    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.5f,0.0f,0.5f,
    -0.5f,-0.5f,0.5f, 0.5f,0.0f,0.5f, -0.5f,0.0f,0.5f,
     0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f,0.0f,-0.5f,
     0.5f,-0.5f,-0.5f,-0.5f,0.0f,-0.5f, 0.5f,0.0f,-0.5f,
    -0.5f,-0.5f,-0.5f,-0.5f,-0.5f,0.5f,-0.5f,0.0f,0.5f,
    -0.5f,-0.5f,-0.5f,-0.5f,0.0f,0.5f,-0.5f,0.0f,-0.5f,
     0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f, 0.5f,0.0f,-0.5f,
     0.5f,-0.5f,0.5f, 0.5f,0.0f,-0.5f, 0.5f,0.0f,0.5f,
    -0.5f,0.0f,0.5f, 0.5f,0.0f,0.5f, 0.5f,0.0f,-0.5f,
    -0.5f,0.0f,0.5f, 0.5f,0.0f,-0.5f,-0.5f,0.0f,-0.5f,
    -0.5f,-0.5f,-0.5f,0.5f,-0.5f,-0.5f,0.5f,-0.5f,0.5f,
    -0.5f,-0.5f,-0.5f,0.5f,-0.5f,0.5f,-0.5f,-0.5f,0.5f,
};
static const float PYRAMID[]={
    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.0f,0.5f,0.0f,
     0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f, 0.0f,0.5f,0.0f,
     0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f, 0.0f,0.5f,0.0f,
    -0.5f,-0.5f,-0.5f,-0.5f,-0.5f,0.5f, 0.0f,0.5f,0.0f,
    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f,
    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f,
};
static const float PRISM[]={
    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.0f,0.5f,0.5f,
     0.5f,-0.5f,-0.5f,-0.5f,-0.5f,-0.5f, 0.0f,0.5f,-0.5f,
    -0.5f,-0.5f,-0.5f,-0.5f,-0.5f,0.5f, 0.0f,0.5f,0.5f,
    -0.5f,-0.5f,-0.5f, 0.0f,0.5f,0.5f, 0.0f,0.5f,-0.5f,
     0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f, 0.0f,0.5f,-0.5f,
     0.5f,-0.5f,0.5f, 0.0f,0.5f,-0.5f, 0.0f,0.5f,0.5f,
    -0.5f,-0.5f,-0.5f, 0.5f,-0.5f,-0.5f, 0.5f,-0.5f,0.5f,
    -0.5f,-0.5f,-0.5f, 0.5f,-0.5f,0.5f,-0.5f,-0.5f,0.5f,
};
/* ---------- GL state ---------- */
static GLuint prog,vbo,vbo_wedge,vbo_pyramid,vbo_prism;
static GLuint aPos,uMVP,uMV,uColor,uFlash,uAlpha,uFogS,uFogE,uFogC;
static float g_fog[3]={0.02f,0.02f,0.03f};
static float g_fog_start=18.0f, g_fog_end=45.0f;

/* ---------- Forward declarations ---------- */
static void draw_shadow(const float*view,const float*proj,float x,float z,float s);
static void prism3d(const float*view,const float*proj,
                    float x,float y,float z,float sx,float sy,float sz,
                    float ry,float r,float g,float b,float flash);
static void wedge3d(const float*view,const float*proj,
                    float x,float y,float z,float sx,float sy,float sz,
                    float ry,float r,float g,float b,float flash);
static void pyramid3d(const float*view,const float*proj,
                      float x,float y,float z,float sx,float sy,float sz,
                      float ry,float r,float g,float b,float flash);

/* ---------- Entities ---------- */
enum { E_BEAST=0, E_HUNTER, E_BRUTE, E_BOSS, E_SPIDER, E_SHADE, E_BOSS_BRUTE, E_BOSS_YOUNG };

typedef struct {
    float x,z,angle;
    float vx,vz;
    float hp,hp_max;
    float rally_hp,rally_timer;
    float stam,stam_max,stam_delay;
    float atk_cd,dodge_cd,dodge_anim;
    float dodge_dx,dodge_dz;
    float stagger_timer,stagger_meter;
    float windup_timer;
    float hit_flash,hp_show;
    float speed,damage,size,atk_range,atk_cd_max;
    int type,alive,phase;
    int active;
    int is_slamming;
    float slam_x,slam_z;
    float charge_dx,charge_dz;
    float charge_timer;
    float teleport_cd;
    float flee_timer;
    int   is_fleeing;
    float lunge_timer,lunge_dx,lunge_dz;
    int   is_lunging;
    float aoe_timer,aoe_x,aoe_z;
    float aoe_flash;
    int   aoe_active;
} Actor;

static Actor player;
#define N_ENEMY 100
static Actor enemies[N_ENEMY];

#define N_PROP 80
static float props[N_PROP][6];

#define N_SECRET 6
static int secret_opened[N_SECRET];
static float secret_pos[N_SECRET][2];

static int killed=0,alive_count=0,boss_spawned=0;
static int state=0;
static int current_level=0;
static int paused=0;
static float t_now=0,shake_t=0,shake_amp=0,flash_screen=0;
static int lock_target=-1;
static float blood_vials=5,bullets=10;
static float vial_timer=0;
static int trick_mode=0;
static float last_attack_time=-10;
static float intro_timer=0;
static float state_timer=0;
static float title_pulse=0,title_angle=0;
static int boss_defeated=0;
static float portal_glow=0;
static int insight=0;
static int music_box=1;
static int music_box_used=0;
static int echo=0;
static int upgrade=0;
static float lantern_x=0, lantern_z=-4;
static int lantern_lit=0;
static int npc_near=0;
static int has_save=0;
static int insight_speed_applied=0;

/* attack FSM */
#define PA_IDLE 0
#define PA_WINDUP 1
#define PA_ACTIVE 2
#define PA_RECOVER 3
static int pa_state=PA_IDLE;
static float pa_t=0;
static int pa_type=0;
static int pa_backstab=0;

/* particles */
#define MAX_PART 200
typedef struct { float x,y,z,vx,vy,vz,life; int yellow,ember,rain,gold; } Part;
static Part parts[MAX_PART];
static int part_n=0;
static unsigned int rng_state=12345;
static float synth_noise(void){
    rng_state=rng_state*1103515245u+12345u;
    return ((float)((rng_state>>16)&0x7FFF)/16384.0f)-1.0f;
}

/* decals */
#define MAX_DECAL 32
typedef struct { float x,z,r; } Decal;
static Decal decals[MAX_DECAL];
static int decal_n=0;

/* camera */
static float cam_x=0,cam_y=3.2f,cam_z=-8.0f;

/* NPC */
static float npc_x=3.0f, npc_z=-2.0f;

/* ---------- Утилиты ---------- */
static float d2(float x1,float z1,float x2,float z2){
    float dx=x1-x2,dz=z1-z2; return sqrtf(dx*dx+dz*dz);
}
static void shake(float a,float t){ if(a>shake_amp){shake_amp=a;shake_t=t;} }

/* ---------- Спавн ---------- */
static void spawn_enemy(int type,float x,float z){
    for(int i=0;i<N_ENEMY;i++){
        if(!enemies[i].alive){
            memset(&enemies[i],0,sizeof(Actor));
            enemies[i].x=x;enemies[i].z=z;
            enemies[i].alive=1;enemies[i].active=0;
            enemies[i].type=type;
            switch(type){
                case E_BEAST:
                    enemies[i].hp_max=25;enemies[i].speed=4.0f;
                    enemies[i].damage=10;enemies[i].size=0.7f;
                    enemies[i].atk_range=1.6f;enemies[i].atk_cd_max=0.85f;
                    break;
                case E_HUNTER:
                    enemies[i].hp_max=55;enemies[i].speed=2.6f;
                    enemies[i].damage=16;enemies[i].size=0.85f;
                    enemies[i].atk_range=1.8f;enemies[i].atk_cd_max=1.2f;
                    break;
                case E_BRUTE:
                    enemies[i].hp_max=90;enemies[i].speed=1.6f;
                    enemies[i].damage=24;enemies[i].size=1.15f;
                    enemies[i].atk_range=2.2f;enemies[i].atk_cd_max=1.9f;
                    break;
                case E_SPIDER:
                    enemies[i].hp_max=30;enemies[i].speed=3.5f;
                    enemies[i].damage=14;enemies[i].size=0.6f;
                    enemies[i].atk_range=1.5f;enemies[i].atk_cd_max=0.65f;
                    break;
                case E_SHADE:
                    enemies[i].hp_max=45;enemies[i].speed=3.5f;
                    enemies[i].damage=16;enemies[i].size=0.9f;
                    enemies[i].atk_range=2.0f;enemies[i].atk_cd_max=1.05f;
                    enemies[i].teleport_cd=2.5f;
                    break;
                case E_BOSS:
                    if(current_level==1){
                        enemies[i].hp_max=380;enemies[i].speed=2.5f;
                        enemies[i].damage=28;enemies[i].size=1.6f;
                        enemies[i].atk_range=2.6f;enemies[i].atk_cd_max=1.4f;
                    } else {
                        enemies[i].hp_max=420;enemies[i].speed=2.4f;
                        enemies[i].damage=34;enemies[i].size=1.7f;
                        enemies[i].atk_range=2.8f;enemies[i].atk_cd_max=1.5f;
                        enemies[i].teleport_cd=3.5f;
                        enemies[i].is_fleeing=1;
                    }
                    enemies[i].phase=1;
                    break;
                case E_BOSS_BRUTE:
                    enemies[i].hp_max=180;enemies[i].speed=2.0f;
                    enemies[i].damage=28;enemies[i].size=1.3f;
                    enemies[i].atk_range=2.4f;enemies[i].atk_cd_max=1.8f;
                    enemies[i].phase=1;
                    break;
                case E_BOSS_YOUNG:
                    enemies[i].hp_max=180;enemies[i].speed=2.2f;
                    enemies[i].damage=24;enemies[i].size=1.2f;
                    enemies[i].atk_range=2.0f;enemies[i].atk_cd_max=1.5f;
                    enemies[i].phase=1;
                    break;
            }
            enemies[i].hp=enemies[i].hp_max;
            enemies[i].hp_show=1.0f;
            enemies[i].angle=atan2f(-x,-z);
            alive_count++;
            return;
        }
    }
}
