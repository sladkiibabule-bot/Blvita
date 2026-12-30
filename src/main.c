#include <vitaGL.h>
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
/* Ранние объявления аудио для update() */
static volatile int audio_track=0;
static volatile int audio_sfx=0;
static volatile float audio_sfx_t=0;
static void box3d(const float*view,const float*proj,
                  float x,float y,float z,float sx,float sy,float sz,float ry,
                  float r,float g,float b,float flash);
static void box3da(const float*view,const float*proj,
                   float x,float y,float z,float sx,float sy,float sz,float ry,
                   float r,float g,float b,float alpha,float flash);
static void wedge3d(const float*view,const float*proj,
                    float x,float y,float z,float sx,float sy,float sz,float ry,
                    float r,float g,float b,float flash);
static void pyramid3d(const float*view,const float*proj,
                      float x,float y,float z,float sx,float sy,float sz,float ry,
                      float r,float g,float b,float flash);
static void prism3d(const float*view,const float*proj,
                    float x,float y,float z,float sx,float sy,float sz,float ry,
                    float r,float g,float b,float flash);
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
/* ---------- Сброс ---------- */
static void reset(void){
    memset(&player,0,sizeof(player));
    memset(enemies,0,sizeof(enemies));
    memset(parts,0,sizeof(parts));
    memset(decals,0,sizeof(decals));
    killed=0; alive_count=0; boss_spawned=0;
    lock_target=-1; blood_vials=5; bullets=10; vial_timer=0;
    trick_mode=0; last_attack_time=-10; intro_timer=0;
    pa_state=PA_IDLE; pa_t=0; pa_type=0; pa_backstab=0;
    t_now=0; shake_t=0; shake_amp=0; flash_screen=0;
    paused=0; state_timer=0;
    boss_defeated=0; portal_glow=0;
    insight=0; music_box=1; music_box_used=0;
    echo=0; upgrade=0;
    secret_opened[0]=0; secret_opened[1]=0;
    secret_opened[2]=0; secret_opened[3]=0;
    secret_opened[4]=0; secret_opened[5]=0;
    lantern_lit=0; npc_near=0;
    title_angle=0;
    insight_speed_applied=0;
    part_n=0; decal_n=0;
    for(int i=0;i<N_ENEMY;i++) enemies[i].alive=0;

    player.x=0; player.z=-4.0f; player.angle=0;
    player.hp=100.0f; player.hp_max=100.0f;
    player.stam=100.0f; player.stam_max=100.0f;
    player.rally_hp=0; player.rally_timer=0;
    player.hp_show=1.0f; player.hit_flash=0;
    player.dodge_anim=0; player.dodge_cd=0; player.atk_cd=0;
    player.dodge_dx=0; player.dodge_dz=0;
    player.stam_delay=0;
    player.size=1.0f; player.speed=5.0f;
    player.alive=1;
    player.damage=30.0f;
    cam_x=0; cam_y=3.2f; cam_z=-8.0f;
    glClearColor(0.02f,0.02f,0.03f,1.0f);
}

/* ---------- Урон ---------- */
static void damage_player(float dmg){
    if(player.dodge_cd>0.35f) return;
    if(vial_timer>0){ vial_timer=0; return; }
    player.hp-=dmg;
    float room=player.hp_max-player.hp;
    player.rally_hp=fminf(player.rally_hp+dmg,room);
    player.rally_timer=2.5f;
    player.hit_flash=0.25f;
    shake(0.2f,0.2f);
    flash_screen=0.15f;
}

static void damage_enemy(Actor*e,float dmg){
    e->hp-=dmg;
    e->hit_flash=0.25f;
    for(int k=0;k<8&&part_n<MAX_PART;k++){
        Part*p=&parts[part_n++];
        p->x=e->x; p->y=1.0f; p->z=e->z;
        p->vx=(rand()%200-100)/40.0f;
        p->vy=(rand()%100+80)/25.0f;
        p->vz=(rand()%200-100)/40.0f;
        p->life=0.7f; p->yellow=0; p->ember=0; p->rain=0; p->gold=0;
    }
    shake(0.12f,0.12f);
    if(e->hp<=0){
        e->alive=0; killed++; alive_count--;
        e->vx=0; e->vz=0;
        insight++;
        echo+=12;
        if(decal_n<MAX_DECAL){
            decals[decal_n].x=e->x; decals[decal_n].z=e->z;
            decals[decal_n].r=1.0f; decal_n++;
        }
        shake(0.35f,0.35f);
        if(e->type==E_BOSS || e->type==E_BOSS_BRUTE || e->type==E_BOSS_YOUNG){
            boss_defeated=1;
            flash_screen=0.8f;
            portal_glow=1.0f;
        }
    }
}

/* ---------- Пропсы (лабиринт) ---------- */
static void setup_props(int level){
    memset(props,0,sizeof(props));
    if(level==0){
        for(int i=0;i<15;i++){
            float z=2.0f + i*2.5f;
            if(i==4||i==8||i==12) continue;
            props[i][0]=-7;props[i][1]=z;
            props[i][2]=7.0f+((i%3)*1.0f);
            props[i][3]=2.8f+((i%2)*0.4f);
            props[i][4]=6;props[i][5]=i%4;
        }
        for(int i=0;i<15;i++){
            float z=2.0f + i*2.5f;
            if(i==4||i==8||i==12) continue;
            props[15+i][0]=7;props[15+i][1]=z;
            props[15+i][2]=7.0f+((i%3)*1.0f);
            props[15+i][3]=2.8f+((i%2)*0.4f);
            props[15+i][4]=6;props[15+i][5]=i%4;
        }
        for(int i=0;i<10;i++){
            float z=6.0f + i*3.5f;
            float x=(i%2==0)?-3.0f:3.0f;
            props[30+i][0]=x;props[30+i][1]=z;
            props[30+i][2]=5.0f;props[30+i][3]=2.5f;
            props[30+i][4]=6;props[30+i][5]=i%4;
        }
        for(int i=0;i<10;i++){
            float x=(i%2==0)?-10.0f:10.0f;
            float z=8.0f + (i/2)*6.0f;
            props[40+i][0]=x;props[40+i][1]=z;
            props[40+i][2]=6.0f;props[40+i][3]=2.5f;
            props[40+i][4]=6;props[40+i][5]=i%4;
        }
        for(int i=0;i<10;i++){
            float x=(i%2==0)?-5.0f:5.0f;
            float z=6.0f + i*4.0f;
            props[50+i][0]=x;props[50+i][1]=z;
            props[50+i][2]=2.5f;props[50+i][3]=0.2f;
            props[50+i][4]=3;props[50+i][5]=0;
        }
        props[60][0]=-14;props[60][1]=10;props[60][2]=14;props[60][3]=2.0f;props[60][4]=1;props[60][5]=0;
        props[61][0]= 14;props[61][1]=10;props[61][2]=14;props[61][3]=2.0f;props[61][4]=1;props[61][5]=0;
        props[62][0]=-14;props[62][1]=30;props[62][2]=16;props[62][3]=2.2f;props[62][4]=1;props[62][5]=0;
        props[63][0]= 14;props[63][1]=30;props[63][2]=16;props[63][3]=2.2f;props[63][4]=1;props[63][5]=0;
        props[64][0]=-3;props[64][1]=-2;props[64][2]=5;props[64][3]=0.8f;props[64][4]=4;props[64][5]=0;
        props[65][0]= 3;props[65][1]=-2;props[65][2]=5;props[65][3]=0.8f;props[65][4]=4;props[65][5]=0;
    } else if(level==1){
        for(int i=0;i<8;i++){
            float z=6.0f+i*4.0f;
            props[i][0]=-6;props[i][1]=z;
            props[i][2]=8;props[i][3]=1.5f;props[i][4]=0;props[i][5]=0;
            props[8+i][0]= 6;props[8+i][1]=z;
            props[8+i][2]=8;props[8+i][3]=1.5f;props[8+i][4]=0;props[8+i][5]=0;
        }
        for(int i=0;i<8;i++){
            float z=10.0f+i*4.0f;
            props[16+i][0]=(i%2==0)?-3.0f:3.0f;
            props[16+i][1]=z;
            props[16+i][2]=0.4f;props[16+i][3]=1.5f;props[16+i][4]=10;props[16+i][5]=0;
        }
        props[24][0]=0;props[24][1]=38;props[24][2]=1.2f;props[24][3]=2.0f;props[24][4]=11;props[24][5]=0;
        props[25][0]=0;props[25][1]=42;props[25][2]=4.0f;props[25][3]=2.0f;props[25][4]=5;props[25][5]=0;
        for(int i=0;i<6;i++){
            props[26+i][0]=(i%2==0)?-4.0f:4.0f;
            props[26+i][1]=8.0f+i*6.0f;
            props[26+i][2]=3;props[26+i][3]=0.2f;props[26+i][4]=3;props[26+i][5]=0;
        }
        for(int i=0;i<4;i++){
            props[32+i][0]=(i%2==0)?-6.0f:6.0f;
            props[32+i][1]=12.0f+i*14.0f;
            props[32+i][2]=2.5f;props[32+i][3]=0.5f;props[32+i][4]=8;props[32+i][5]=0;
        }
        props[36][0]=-12;props[36][1]=10;props[36][2]=18;props[36][3]=2.5f;props[36][4]=1;props[36][5]=0;
        props[37][0]= 12;props[37][1]=10;props[37][2]=18;props[37][3]=2.5f;props[37][4]=1;props[37][5]=0;
        props[38][0]=-4;props[38][1]=0;props[38][2]=6;props[38][3]=0.8f;props[38][4]=4;props[38][5]=0;
        props[39][0]= 4;props[39][1]=0;props[39][2]=6;props[39][3]=0.8f;props[39][4]=4;props[39][5]=0;
    } else {
        for(int i=0;i<10;i++){
            float z=4.0f+i*3.5f;
            props[i][0]=-8;props[i][1]=z;
            props[i][2]=8+((i%2)*2);props[i][3]=3.0f;props[i][4]=6;props[i][5]=1+i%3;
            props[10+i][0]= 8;props[10+i][1]=z;
            props[10+i][2]=7+((i%2)*3);props[10+i][3]=3.0f;props[10+i][4]=6;props[10+i][5]=1+i%3;
        }
        for(int i=0;i<8;i++){
            props[20+i][0]=(i%2==0)?-6.0f:6.0f;
            props[20+i][1]=6.0f+i*4.0f;
            props[20+i][2]=3;props[20+i][3]=0.1f;props[20+i][4]=11;props[20+i][5]=0;
        }
        props[28][0]=-7;props[28][1]=14;props[28][2]=2.0f;props[28][3]=0.9f;props[28][4]=11;props[28][5]=1;
        props[29][0]= 7;props[29][1]=24;props[29][2]=2.0f;props[29][3]=0.9f;props[29][4]=11;props[29][5]=1;
        for(int i=0;i<4;i++){
            props[30+i][0]=(i%2==0)?-4.0f:4.0f;
            props[30+i][1]=10.0f+i*8.0f;
            props[30+i][2]=2.5f;props[30+i][3]=0.2f;props[30+i][4]=3;props[30+i][5]=0;
        }
        props[34][0]=-12;props[34][1]=10;props[34][2]=12;props[34][3]=2.0f;props[34][4]=1;props[34][5]=0;
        props[35][0]= 12;props[35][1]=10;props[35][2]=15;props[35][3]=2.2f;props[35][4]=1;props[35][5]=0;
        props[36][0]=-12;props[36][1]=28;props[36][2]=14;props[36][3]=2.1f;props[36][4]=1;props[36][5]=0;
        props[37][0]= 12;props[37][1]=28;props[37][2]=11;props[37][3]=2.0f;props[37][4]=1;props[37][5]=0;
        props[38][0]=-3;props[38][1]=0;props[38][2]=5;props[38][3]=0.8f;props[38][4]=4;props[38][5]=0;
        props[39][0]= 3;props[39][1]=0;props[39][2]=5;props[39][3]=0.8f;props[39][4]=4;props[39][5]=0;
    }
}

/* ---------- Уровни ---------- */
static void spawn_level(void){
    for(int i=0;i<N_ENEMY;i++) enemies[i].alive=0;
    alive_count=0; killed=0; boss_spawned=0; boss_defeated=0;
    portal_glow=0; decal_n=0; part_n=0;
    music_box=1; music_box_used=0;
    for(int i=0;i<N_SECRET;i++) secret_opened[i]=0;
    setup_props(current_level);

    if(current_level==0){
        for(int i=0;i<10;i++) spawn_enemy(E_BEAST,(i%2==0)?-5.0f:5.0f,6.0f+i*3.0f);
        for(int i=0;i<6;i++) spawn_enemy(E_HUNTER,(i%2==0)?-6.0f:6.0f,12.0f+i*4.0f);
        spawn_enemy(E_BRUTE,-9,14);
        spawn_enemy(E_BRUTE, 9,14);
        spawn_enemy(E_SPIDER,-8,20);
        spawn_enemy(E_SPIDER, 8,20);
    } else if(current_level==1){
        for(int i=0;i<8;i++) spawn_enemy(E_HUNTER,(i%2==0)?-5.0f:5.0f,8.0f+i*3.0f);
        for(int i=0;i<6;i++) spawn_enemy(E_BRUTE,(i%2==0)?-7.0f:7.0f,14.0f+i*4.0f);
        for(int i=0;i<4;i++) spawn_enemy(E_SPIDER,(i%2==0)?-4.0f:4.0f,22.0f+i*5.0f);
        spawn_enemy(E_SHADE,-6,32);
        spawn_enemy(E_SHADE, 6,32);
    } else {
        for(int i=0;i<8;i++) spawn_enemy(E_SPIDER,(i%2==0)?-6.0f:6.0f,6.0f+i*2.5f);
        for(int i=0;i<6;i++) spawn_enemy(E_SHADE,(i%2==0)?-7.0f:7.0f,12.0f+i*3.5f);
        for(int i=0;i<4;i++) spawn_enemy(E_BRUTE,(i%2==0)?-5.0f:5.0f,24.0f+i*4.0f);
        spawn_enemy(E_HUNTER,-4,34);
        spawn_enemy(E_HUNTER, 4,34);
    }
    alive_count=0;
    for(int i=0;i<N_ENEMY;i++) if(enemies[i].alive) alive_count++;
}

static void next_level(void){
    if(current_level<2){
        current_level++;
        spawn_level();
        state=3; state_timer=0; intro_timer=2.5f;
        player.x=0; player.z=-4.0f;
    } else {
        state=4; state_timer=0;
    }
}
/* ---------- Update ---------- */
static void update(float dt,const SceCtrlData*pad,const SceCtrlData*prev){
    t_now+=dt; title_pulse+=dt;
    flash_screen *= expf(-dt*6.0f);
    if(flash_screen<0.01f) flash_screen=0;
    if(portal_glow>0) portal_glow=fmaxf(portal_glow-dt*0.5f,0.0f);

    int c_cross=(pad->buttons&SCE_CTRL_CROSS)&&!(prev->buttons&SCE_CTRL_CROSS);
    int c_circ =(pad->buttons&SCE_CTRL_CIRCLE)&&!(prev->buttons&SCE_CTRL_CIRCLE);
    int c_sq   =(pad->buttons&SCE_CTRL_SQUARE)&&!(prev->buttons&SCE_CTRL_SQUARE);
    int c_tri  =(pad->buttons&SCE_CTRL_TRIANGLE)&&!(prev->buttons&SCE_CTRL_TRIANGLE);
    int c_lt   =(pad->buttons&SCE_CTRL_LTRIGGER)&&!(prev->buttons&SCE_CTRL_LTRIGGER);
    int c_rt   =(pad->buttons&SCE_CTRL_RTRIGGER)&&!(prev->buttons&SCE_CTRL_RTRIGGER);
    int c_sel  =(pad->buttons&SCE_CTRL_SELECT)&&!(prev->buttons&SCE_CTRL_SELECT);
    int c_start=(pad->buttons&SCE_CTRL_START)&&!(prev->buttons&SCE_CTRL_START);

    /* ---- TITLE ---- */
    if(state==0){
        g_fog[0]=0.02f; g_fog[1]=0.02f; g_fog[2]=0.04f;
        g_fog_start=12.0f; g_fog_end=40.0f;
        title_angle+=dt*0.3f;
        if(c_cross){ reset(); state=3; state_timer=0; }
        return;
    }

    /* ---- BOSS INTRO ---- */
    if(state==3){
        state_timer+=dt;
        g_fog[0]=0.10f; g_fog[1]=0.02f; g_fog[2]=0.02f;
        g_fog_start=10.0f; g_fog_end=30.0f;
        audio_track=4;
        if(state_timer>2.5f) state=1;
        return;
    }

    /* ---- WIN ---- */
    if(state==4){
        state_timer+=dt;
        float t=fminf(state_timer*0.3f,1.0f);
        g_fog[0]=0.02f + t*0.35f;
        g_fog[1]=0.02f + t*0.20f;
        g_fog[2]=0.03f + t*0.05f;
        g_fog_start=15.0f - t*10.0f;
        g_fog_end=45.0f - t*25.0f;
        audio_track=5;
        if(c_cross && state_timer>3.0f){ reset(); state=0; }
        return;
    }

    /* ---- LOSE ---- */
    if(state==2){
        state_timer+=dt;
        g_fog[0]=0.12f; g_fog[1]=0.0f; g_fog[2]=0.0f;
        audio_track=6;
        if(c_cross){ reset(); state=1; state_timer=0; }
        return;
    }

    /* ---- PAUSE ---- */
    if(c_start){ paused=!paused; return; }
    if(paused) return;

    /* ---- PLAY ---- */
    audio_track=current_level+1;
    if(intro_timer>0){ intro_timer-=dt; audio_track=4; }

    if(player.atk_cd>0) player.atk_cd-=dt;
    if(player.dodge_cd>0) player.dodge_cd-=dt;
    if(player.hit_flash>0) player.hit_flash-=dt;
    if(player.rally_timer>0){
        player.rally_timer-=dt;
        if(player.rally_timer<=0) player.rally_hp=0;
    }
    if(shake_t>0){ shake_t-=dt; if(shake_t<=0) shake_amp=0; }
    if(vial_timer>0){
        vial_timer-=dt;
        if(vial_timer<=0){
            player.hp=fminf(player.hp+60.0f,player.hp_max);
            player.hit_flash=0.35f;
        }
    }
    if(player.stam_delay>0) player.stam_delay-=dt;
    else player.stam=fminf(player.stam+28.0f*dt,player.stam_max);

    /* активация врагов по радиусу */
    for(int i=0;i<N_ENEMY;i++){
        if(!enemies[i].alive) continue;
        float d=d2(player.x,player.z,enemies[i].x,enemies[i].z);
        if(d<25.0f) enemies[i].active=1;
        else if(d>30.0f) enemies[i].active=0;
    }

    float lx=(pad->lx-128.0f)/128.0f, ly=(pad->ly-128.0f)/128.0f;
    if(fabsf(lx)<0.15f) lx=0;
    if(fabsf(ly)<0.15f) ly=0;
    float llen=sqrtf(lx*lx+ly*ly);
    if(llen>1.0f){ lx/=llen; ly/=llen; llen=1.0f; }

    /* lock-on */
    if(c_lt){
        if(lock_target>=0) lock_target=-1;
        else{
            float best=999; int bi=-1;
            for(int i=0;i<N_ENEMY;i++) if(enemies[i].alive && enemies[i].active){
                float d=d2(player.x,player.z,enemies[i].x,enemies[i].z);
                if(d<best){ best=d; bi=i; }
            }
            lock_target=bi;
        }
    }
    if(lock_target>=0 && (!enemies[lock_target].alive || !enemies[lock_target].active)){
        float best=999; int bi=-1;
        for(int i=0;i<N_ENEMY;i++) if(enemies[i].alive && enemies[i].active){
            float d=d2(player.x,player.z,enemies[i].x,enemies[i].z);
            if(d<best){ best=d; bi=i; }
        }
        lock_target=bi;
    }

    /* dodge */
    if(c_circ && player.dodge_cd<=0 && player.stam>=25
       && pa_state==PA_IDLE && vial_timer<=0){
        player.stam-=25; player.stam_delay=0.55f;
        player.dodge_cd=0.45f; player.dodge_anim=0.45f;
        float dx,dz;
        if(llen>0.1f){ dx=lx/llen; dz=-ly/llen; }
        else          { dx=sinf(player.angle); dz=-cosf(player.angle); }
        player.dodge_dx=dx; player.dodge_dz=dz;
    }
    if(player.dodge_anim>0) player.dodge_anim-=dt;

    /* движение */
    if(player.dodge_anim>0.10f){
        player.x+=player.dodge_dx*15.0f*dt;
        player.z+=player.dodge_dz*15.0f*dt;
    } else if(pa_state==PA_IDLE){
        player.x+=lx*player.speed*dt;
        player.z-=ly*player.speed*dt;
    }

    /* поворот */
    if(pa_state==PA_IDLE){
        if(lock_target>=0){
            float dx=enemies[lock_target].x-player.x;
            float dz=enemies[lock_target].z-player.z;
            float ta=atan2f(dx,-dz);
            float diff=ta-player.angle;
            while(diff>3.14159f) diff-=6.28318f;
            while(diff<-3.14159f) diff+=6.28318f;
            player.angle+=diff*fminf(dt*14.0f,1.0f);
        } else if(llen>0.1f){
            float ta=atan2f(lx,-ly);
            float diff=ta-player.angle;
            while(diff>3.14159f) diff-=6.28318f;
            while(diff<-3.14159f) diff+=6.28318f;
            player.angle+=diff*fminf(dt*12.0f,1.0f);
        }
    }

    /* AABB-коллизии с домами */
    for(int i=0;i<N_PROP;i++){
        if((int)props[i][4]!=6) continue;
        float px=props[i][0], pz=props[i][1];
        float ps=props[i][3];
        float half=ps*1.0f;
        if(player.x>px-half && player.x<px+half
           && player.z>pz-half && player.z<pz+half){
            float dx=player.x-px;
            float dz=player.z-pz;
            if(fabsf(dx)>fabsf(dz)){
                if(dx>0) player.x=px+half; else player.x=px-half;
            } else {
                if(dz>0) player.z=pz+half; else player.z=pz-half;
            }
        }
    }

    /* границы арены */
    if(player.x<-16) player.x=-16;
    if(player.x> 16) player.x= 16;
    if(player.z< -6) player.z= -6;
    if(player.z> 44) player.z= 44;

    /* атака */
    if(c_cross && pa_state==PA_IDLE && player.stam>=20 && player.dodge_anim<=0){
        pa_state=PA_WINDUP; pa_t=0; pa_type=trick_mode;
        player.stam-=20; player.stam_delay=0.55f;
        last_attack_time=t_now; vial_timer=0;
    }
    if(pa_state==PA_WINDUP){
        pa_t+=dt;
        float windup = pa_type ? 0.20f : 0.10f;
        if(pa_t>=windup){
            pa_state=PA_ACTIVE; pa_t=0;
            float range = pa_type ? 3.8f : 2.2f;
            float dmg   = player.damage * (pa_type ? 1.5f : 0.73f);
            float stag  = pa_type ? 15.0f : 25.0f;
            float fx=sinf(player.angle), fz=-cosf(player.angle);
            for(int i=0;i<N_ENEMY;i++){
                if(!enemies[i].alive || !enemies[i].active) continue;
                float dx=enemies[i].x-player.x;
                float dz=enemies[i].z-player.z;
                float d=sqrtf(dx*dx+dz*dz);
                if(d<range+enemies[i].size){
                    float dot=(dx*fx+dz*fz)/(d+0.001f);
                    float dmg_final=dmg;
                    if(dot<-0.5f && enemies[i].windup_timer<=0 && enemies[i].stagger_timer<=0){
                        dmg_final=dmg*2.5f;
                        pa_backstab=1;
                    }
                    if(dot>0.15f || pa_backstab){
                        damage_enemy(&enemies[i],dmg_final);
                        enemies[i].stagger_meter+=stag;
                        if(enemies[i].stagger_meter>=100.0f && enemies[i].stagger_timer<=0){
                            enemies[i].stagger_timer=1.2f;
                            enemies[i].stagger_meter=0;
                            enemies[i].hit_flash=0.4f;
                        }
                        if(player.rally_timer>0 && player.rally_hp>0){
                            float h=fminf(player.rally_hp,10.0f);
                            player.hp=fminf(player.hp+h,player.hp_max);
                            player.rally_hp-=h;
                        }
                    }
                }
            }
            audio_sfx=1; audio_sfx_t=0;
        }
    }
    if(pa_state==PA_ACTIVE){ pa_state=PA_RECOVER; pa_t=0; }
    if(pa_state==PA_RECOVER){
        pa_t+=dt;
        float recover = pa_type ? 0.34f : 0.14f;
        if(pa_t>=recover) pa_state=PA_IDLE;
    }

    /* Select — смена оружия */
    if(c_sel){ trick_mode++; if(trick_mode>2) trick_mode=0; }

    /* парирование */
    if(c_rt && player.atk_cd<=0 && bullets>0 && pa_state==PA_IDLE){
        bullets-=1; player.atk_cd=0.35f;
        float fx=sinf(player.angle), fz=-cosf(player.angle);
        audio_sfx=2; audio_sfx_t=0;
        for(int i=0;i<N_ENEMY;i++){
            if(!enemies[i].alive || !enemies[i].active) continue;
            float dx=enemies[i].x-player.x;
            float dz=enemies[i].z-player.z;
            float d=sqrtf(dx*dx+dz*dz);
            if(d<4.5f){
                float dot=(dx*fx+dz*fz)/(d+0.001f);
                if(dot>0.4f && enemies[i].windup_timer>0){
                    enemies[i].stagger_timer=2.5f;
                    enemies[i].windup_timer=0;
                    enemies[i].hit_flash=0.4f;
                    flash_screen=0.4f;
                    shake(0.2f,0.2f);
                }
            }
        }
    }

    /* visceral */
    if(c_tri && player.atk_cd<=0 && player.stam>=20){
        for(int i=0;i<N_ENEMY;i++){
            if(!enemies[i].alive || enemies[i].stagger_timer<=0) continue;
            float dx=enemies[i].x-player.x, dz=enemies[i].z-player.z;
            float d=sqrtf(dx*dx+dz*dz);
            if(d<3.0f){
                player.stam-=20; player.stam_delay=0.55f;
                player.atk_cd=0.6f;
                enemies[i].stagger_timer=0.3f;
                damage_enemy(&enemies[i],130.0f);
                player.hp=fminf(player.hp+25.0f,player.hp_max);
                player.rally_hp=0;
                flash_screen=0.4f;
                shake(0.5f,0.5f);
                audio_sfx=3; audio_sfx_t=0;
                break;
            }
        }
    }

    /* склянка */
    if(c_sq && blood_vials>0 && player.hp<player.hp_max && vial_timer<=0){
        blood_vials-=1; vial_timer=0.45f;
    }

    /* шкатулка */
    if(current_level==1 && music_box>0 && !music_box_used
       && (pad->buttons&SCE_CTRL_SQUARE) && (pad->buttons&SCE_CTRL_TRIANGLE)){
        for(int i=0;i<N_ENEMY;i++){
            if(!enemies[i].alive || enemies[i].type!=E_BOSS) continue;
            float d=d2(player.x,player.z,enemies[i].x,enemies[i].z);
            if(d<5.0f){
                enemies[i].stagger_timer=1.8f;
                enemies[i].phase=3;
                enemies[i].speed=3.2f;
                enemies[i].damage=38;
                enemies[i].atk_cd_max=0.9f;
                music_box=0; music_box_used=1;
                flash_screen=0.5f; shake(0.4f,0.4f);
                audio_sfx=6; audio_sfx_t=0;
                break;
            }
        }
    }

    /* NPC */
    npc_near=0;
    float dn=d2(player.x,player.z,npc_x,npc_z);
    if(dn<2.5f){
        npc_near=1;
        if(c_tri && echo>=60 && upgrade<5){
            echo-=60; upgrade++;
            player.damage=30.0f*(1.0f+0.08f*upgrade);
            flash_screen=0.3f; shake(0.2f,0.2f);
        }
    }

    /* фонарь */
    float dl=d2(player.x,player.z,lantern_x,lantern_z);
    if(dl<2.5f && c_tri && !lantern_lit){
        lantern_lit=1; flash_screen=0.3f;
        player.hp=player.hp_max;
        player.rally_hp=0; player.rally_timer=0;
        player.stam_delay=0; player.dodge_cd=0; player.atk_cd=0;
        pa_state=PA_IDLE; pa_t=0; vial_timer=0; lock_target=-1;
        blood_vials=5; bullets=10;
        spawn_level();
    }

    /* секреты */
    for(int i=0;i<N_SECRET;i++){
        if(secret_opened[i]) continue;
        float ds=d2(player.x,player.z,secret_pos[i][0],secret_pos[i][1]);
        if(ds<4.0f && c_cross){
            secret_opened[i]=1;
            blood_vials+=2;
            flash_screen=0.3f;
        }
    }

    /* настройка secret_pos */
    if(current_level==0){
        secret_pos[0][0]=-15;secret_pos[0][1]=12;
        secret_pos[1][0]= 15;secret_pos[1][1]=24;
        secret_pos[2][0]=-12;secret_pos[2][1]=32;
        secret_pos[3][0]= 12;secret_pos[3][1]=32;
        secret_pos[4][0]=-14;secret_pos[4][1]=20;
        secret_pos[5][0]= 14;secret_pos[5][1]=20;
    } else if(current_level==1){
        secret_pos[0][0]=-14;secret_pos[0][1]=20;
        secret_pos[1][0]= 14;secret_pos[1][1]=32;
        secret_pos[2][0]=-12;secret_pos[2][1]=12;
        secret_pos[3][0]= 12;secret_pos[3][1]=12;
        secret_pos[4][0]=-10;secret_pos[4][1]=40;
        secret_pos[5][0]= 10;secret_pos[5][1]=40;
    } else {
        secret_pos[0][0]=-14;secret_pos[0][1]=20;
        secret_pos[1][0]= 14;secret_pos[1][1]=30;
        secret_pos[2][0]=-12;secret_pos[2][1]=14;
        secret_pos[3][0]= 12;secret_pos[3][1]=14;
        secret_pos[4][0]=-10;secret_pos[4][1]=38;
        secret_pos[5][0]= 10;secret_pos[5][1]=38;
    }

    /* ИИ врагов */
    for(int i=0;i<N_ENEMY;i++){
        Actor*e=&enemies[i];
        if(!e->alive || !e->active) continue;
        if(e->atk_cd>0) e->atk_cd-=dt;
        if(e->hit_flash>0) e->hit_flash-=dt;
        if(e->aoe_flash>0) e->aoe_flash-=dt;
        if(e->teleport_cd>0) e->teleport_cd-=dt;
        e->hp_show+=((e->hp/e->hp_max)-e->hp_show)*(1.0f-expf(-dt*8.0f));
        if(e->stagger_timer>0){
            e->stagger_timer-=dt;
            e->vx=0; e->vz=0;
            continue;
        }

        /* фазы Гаскойна */
        if(e->type==E_BOSS && current_level==1){
            if(e->phase==1 && e->hp<=e->hp_max*0.60f){
                e->phase=2; e->speed=3.0f; e->damage=34; e->atk_cd_max=1.3f;
                e->stagger_timer=0.7f;
                shake(0.6f,0.6f); flash_screen=0.5f;
            }
            if(e->phase==2 && e->hp<=e->hp_max*0.30f){
                e->phase=3; e->speed=3.2f; e->damage=38; e->atk_cd_max=0.9f;
                e->stagger_timer=0.7f;
                shake(0.9f,0.9f); flash_screen=0.7f;
            }
        }

        float dx=player.x-e->x, dz=player.z-e->z;
        float d=sqrtf(dx*dx+dz*dz);
        e->angle=atan2f(dx,dz);

        /* slamming */
        if(e->type==E_BOSS && e->phase>=2 && !e->is_slamming
           && d<4.0f && e->atk_cd<=0 && e->windup_timer<=0){
            e->is_slamming=1;
            e->windup_timer=0.9f;
            e->atk_cd=2.2f;
            e->slam_x=e->x; e->slam_z=e->z;
            e->hit_flash=0.5f;
        }
        if(e->is_slamming){
            e->vx=0; e->vz=0;
            if(e->windup_timer>0){
                e->windup_timer-=dt;
                if(e->windup_timer<=0){
                    float sd=d2(player.x,player.z,e->slam_x,e->slam_z);
                    if(sd<6.0f) damage_player(e->damage*1.5f);
                    shake(0.7f,0.5f); flash_screen=0.4f;
                    e->is_slamming=0;
                }
            }
            continue;
        }

        /* charge */
        if(e->type==E_BOSS && e->phase==3 && e->charge_timer<=0
           && d>4.0f && d<10.0f && e->atk_cd<=0){
            e->charge_dx=dx/(d+0.001f);
            e->charge_dz=dz/(d+0.001f);
            e->charge_timer=0.55f;
            e->atk_cd=1.8f;
            e->hit_flash=0.35f;
        }
        if(e->charge_timer>0){
            e->x+=e->charge_dx*14.0f*dt;
            e->z+=e->charge_dz*14.0f*dt;
            e->charge_timer-=dt;
            e->vx=0; e->vz=0;
            if(d<2.2f) damage_player(e->damage);
            continue;
        }

        /* Миколаш — телепорт */
        if(e->type==E_BOSS && current_level==2 && e->teleport_cd<=0
           && d<6.0f && e->is_fleeing){
            e->x = (rand()%2==0)?-8.0f:8.0f;
            e->z = 10.0f + (rand()%20);
            e->teleport_cd=3.5f;
            e->hit_flash=0.4f;
            flash_screen=0.2f;
            e->vx=0; e->vz=0;
            audio_sfx=2; audio_sfx_t=0;
        }

        /* Augur / A Call Beyond */
        if(e->type==E_BOSS && current_level==2 && e->atk_cd<=0 && d<4.0f){
            e->aoe_flash=0.2f;
            damage_player(e->damage);
            e->atk_cd=e->atk_cd_max;
            flash_screen=0.2f;
        }
        if(e->type==E_BOSS && current_level==2 && !e->aoe_active
           && d>4.0f && d<10.0f && e->atk_cd<=0){
            e->aoe_active=1; e->aoe_timer=1.2f;
            e->aoe_x=e->x; e->aoe_z=e->z;
            e->atk_cd=2.5f; e->hit_flash=0.5f;
        }
        if(e->aoe_active){
            e->aoe_timer-=dt;
            e->vx=0; e->vz=0;
            if(e->aoe_timer<=0){
                float sd=d2(player.x,player.z,e->aoe_x,e->aoe_z);
                if(sd<4.5f) damage_player(e->damage*1.2f);
                e->aoe_flash=0.2f;
                shake(0.7f,0.5f); flash_screen=0.4f;
                e->aoe_active=0;
            }
            continue;
        }

        /* lunge охотника */
        if(e->type==E_HUNTER && !e->is_lunging && e->lunge_timer<=0
           && d>3.0f && d<6.0f && e->atk_cd<=0){
            e->lunge_dx=dx/(d+0.001f);
            e->lunge_dz=dz/(d+0.001f);
            e->lunge_timer=0.6f;
            e->is_lunging=2;
            e->atk_cd=1.5f;
            e->hit_flash=0.5f;
        }
        if(e->is_lunging==2){
            e->lunge_timer-=dt;
            e->vx=0; e->vz=0;
            e->hit_flash=0.6f;
            if(e->lunge_timer<=0){ e->is_lunging=1; e->lunge_timer=0.5f; }
            continue;
        }
        if(e->is_lunging==1){
            e->x+=e->lunge_dx*12.0f*dt;
            e->z+=e->lunge_dz*12.0f*dt;
            e->lunge_timer-=dt;
            e->vx=0; e->vz=0;
            if(e->lunge_timer<=0||d<1.8f){
                if(d<2.0f) damage_player(e->damage);
                e->is_lunging=0;
            }
            continue;
        }

        if(d>e->atk_range){
            if(e->windup_timer>0){
                e->windup_timer-=dt;
                if(e->windup_timer<=0.0f){
                    if(d<e->atk_range+1.2f) damage_player(e->damage);
                }
            } else {
                float target_vx=(dx/d)*e->speed;
                float target_vz=(dz/d)*e->speed;
                e->vx+=(target_vx-e->vx)*fminf(dt*6.0f,1.0f);
                e->vz+=(target_vz-e->vz)*fminf(dt*6.0f,1.0f);
                e->x+=e->vx*dt;
                e->z+=e->vz*dt;
            }
        } else {
            if(e->atk_cd<=0 && e->windup_timer<=0){
                e->windup_timer=0.5f;
                e->atk_cd=e->atk_cd_max;
                e->hit_flash=0.4f;
            }
        }
    }

    /* separation */
    for(int i=0;i<N_ENEMY;i++){
        if(!enemies[i].alive || !enemies[i].active) continue;
        for(int j=i+1;j<N_ENEMY;j++){
            if(!enemies[j].alive || !enemies[j].active) continue;
            float dx=enemies[j].x-enemies[i].x;
            float dz=enemies[j].z-enemies[i].z;
            float dd=dx*dx+dz*dz;
            float mind=1.2f;
            if(dd<mind*mind && dd>0.0001f){
                float d=sqrtf(dd);
                float push=(mind-d)*0.5f*dt*4.0f;
                float nx=dx/d, nz=dz/d;
                enemies[i].x-=nx*push; enemies[i].z-=nz*push;
                enemies[j].x+=nx*push; enemies[j].z+=nz*push;
            }
        }
    }

    /* частицы */
    for(int i=0;i<part_n;i++){
        Part*p=&parts[i];
        p->x+=p->vx*dt; p->y+=p->vy*dt; p->z+=p->vz*dt;
        if(!p->ember && !p->rain) p->vy-=15.0f*dt;
        p->life-=dt;
    }
    int j=0;
    for(int i=0;i<part_n;i++) if(parts[i].life>0) parts[j++]=parts[i];
    part_n=j;

        if(current_level==0 && (rand()%100)<5){
        if(part_n<MAX_PART){
            Part*p=&parts[part_n++];
            p->x=player.x+(rand()%400-200)/20.0f;
            p->y=14.0f;
            p->z=player.z+(rand()%400-200)/20.0f;
            p->vx=0; p->vy=-18.0f; p->vz=0;
            p->life=1.5f; p->yellow=0; p->ember=0; p->rain=1; p->gold=0;
        }
    }
    if((rand()%100)<2 && part_n<MAX_PART){
        Part*p=&parts[part_n++];
        p->x=(rand()%200-100)/15.0f;
        p->y=0.5f;
        p->z=(rand()%200-100)/15.0f;
        p->vx=(rand()%40-20)/40.0f;
        p->vy=0.8f+(rand()%100)/150.0f;
        p->vz=(rand()%40-20)/40.0f;
        p->life=3.0f; p->yellow=1; p->ember=1; p->rain=0; p->gold=0;
    }

    if(player.hp<=0){ state=2; state_timer=0; flash_screen=0.6f; audio_sfx=4; audio_sfx_t=0; }

    if(alive_count<=0 && !boss_spawned){
        boss_spawned=1;
        if(current_level==0) spawn_enemy(E_BOSS_YOUNG,0,34);
        else if(current_level==1) spawn_enemy(E_BOSS,0,40);
        else spawn_enemy(E_BOSS,0,42);
        intro_timer=2.5f;
        state=3; state_timer=0;
        shake(0.8f,0.8f);
        flash_screen=0.6f;
    }

    if(boss_defeated && portal_glow>0){
        if(d2(player.x,player.z,0,34)<3.0f && current_level==0) next_level();
        if(d2(player.x,player.z,0,40)<3.0f && current_level==1) next_level();
        if(d2(player.x,player.z,0,42)<3.0f && current_level==2) next_level();
    }
}
/* ---------- Модели ---------- */
static void draw_player(const float*view,const float*proj){
    float x=player.x, z=player.z, a=player.angle;
    float fx=sinf(a), fz=-cosf(a);
    float rx=cosf(a), rz=sinf(a);
    float CR=0.55f,CG=0.06f,CB=0.08f;
    float DR=0.28f,DG=0.03f,DB=0.04f;
    float KR=0.04f,KG=0.02f,KB=0.02f;
    float SR=0.62f,SG=0.62f,SB=0.66f;
    if(trick_mode==2){ SR=0.85f; SG=0.55f; SB=0.15f; }

    float bob=0.0f;
    if(player.dodge_anim<=0.10f && pa_state==PA_IDLE)
        bob=sinf(t_now*6.0f)*0.04f;

    float atk_dx=0, atk_lean=0, atk_rot=0;
    if(pa_state==PA_WINDUP){ atk_dx=0.12f; atk_lean=-0.04f; atk_rot=-0.4f; }
    else if(pa_state==PA_ACTIVE){ atk_dx=0.50f; atk_lean=0.08f; atk_rot=0.6f; }
    else if(player.dodge_anim>0.10f){ atk_lean=-0.12f; }

    float flash=player.hit_flash>0?0.6f:0.0f;
    if(pa_state==PA_WINDUP){ CR=0.95f; CG=0.30f; CB=0.10f; }
    else if(pa_state==PA_ACTIVE){ CR=1.0f; CG=0.50f; CB=0.18f; }

    draw_shadow(view,proj,x,z,0.75f);
    prism3d(view,proj, x-rx*0.12f,0.18f+bob,z-rz*0.12f,0.14f,0.32f,0.16f,a,KR,KG,KB,0);
    prism3d(view,proj, x+rx*0.12f,0.18f+bob,z+rz*0.12f,0.14f,0.32f,0.16f,a,KR,KG,KB,0);
    wedge3d(view,proj, x+fx*atk_lean,0.44f+bob,z+fz*atk_lean,0.72f,0.48f,0.50f,a,DR,DG,DB,flash);
    prism3d(view,proj, x+fx*atk_lean,0.80f+bob,z+fz*atk_lean,0.38f,0.46f,0.28f,a,CR,CG,CB,flash);
    prism3d(view,proj, x+fx*atk_lean,1.10f+bob,z+fz*atk_lean,0.22f,0.22f,0.22f,a,KR,KG,KB,0);
    pyramid3d(view,proj, x+fx*atk_lean,1.26f+bob,z+fz*atk_lean,0.74f,0.16f,0.64f,a,KR,KG,KB,0);
    prism3d(view,proj, x-rx*0.36f,0.76f+bob,z-rz*0.36f,0.14f,0.52f,0.14f,a,DR,DG,DB,0);
    prism3d(view,proj, x+rx*0.36f,0.76f+bob,z+rz*0.36f,0.14f,0.52f,0.14f,a,DR,DG,DB,0);

    float wx=x+rx*0.36f + fx*(0.35f+atk_dx);
    float wz=z+rz*0.36f + fz*(0.35f+atk_dx);
    float wa=a+atk_rot;
    float wlen=(pa_state==PA_ACTIVE)?0.80f:0.60f;
    prism3d(view,proj, wx,0.76f+bob,wz,0.06f,0.06f,0.40f,wa,SR,SG,SB,flash);
    wedge3d(view,proj, wx+fx*0.30f,0.76f+bob,wz+fz*0.30f,0.08f,0.12f,wlen,wa,SR,SG,SB,flash);
    if(pa_state==PA_ACTIVE)
        pyramid3d(view,proj, wx+fx*0.60f,0.76f+bob,wz+fz*0.60f,0.12f,0.16f,0.12f,wa,1,0.9f,0.4f,0.4f);

    if(player.hp < player.hp_max*0.5f)
        box3d(view,proj, x,0.7f,z,0.3f,0.3f,0.3f,a,0.4f,0.02f,0.02f,0.3f);
}

static void draw_beast(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float fx=sinf(a),fz=-cosf(a),rx=cosf(a),rz=sinf(a);
    float R=0.68f,G=0.18f,B=0.12f,DR=R*0.55f,DG=G*0.55f,DB=B*0.55f;
    if(e->hit_flash>0){ R=1;G=0.45f;B=0.25f; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    float bob=sinf(t_now*12.0f)*0.02f;
    draw_shadow(view,proj,x,z,0.95f);
    prism3d(view,proj,x-rx*0.20f-fx*0.15f,0.28f+bob,z-rz*0.20f-fz*0.15f,0.16f,0.42f,0.20f,a,DR,DG,DB,0);
    prism3d(view,proj,x+rx*0.20f-fx*0.15f,0.28f+bob,z+rz*0.20f-fz*0.15f,0.16f,0.42f,0.20f,a,DR,DG,DB,0);
    wedge3d(view,proj,x,0.55f+bob,z,0.62f,0.50f,0.50f,a,R,G,B,e->hit_flash>0?0.6f:0);
    pyramid3d(view,proj,x-fx*0.15f,0.82f+bob,z-fz*0.15f,0.44f,0.30f,0.42f,a,DR,DG,DB,0);
    pyramid3d(view,proj,x-fx*0.30f,0.88f+bob,z-fz*0.30f,0.16f,0.10f,0.16f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    pyramid3d(view,proj,x-fx*0.15f,0.92f+bob,z-fz*0.15f,0.16f,0.10f,0.16f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    wedge3d(view,proj,x+fx*0.48f,0.62f+bob,z+fz*0.48f,0.36f,0.30f,0.48f,a,R*1.15f,G*1.15f,B*1.15f,0);
    pyramid3d(view,proj,x+fx*0.42f-rx*0.14f,0.80f+bob,z+fz*0.42f-rz*0.14f,0.10f,0.14f,0.10f,a,DR,DG,DB,0);
    pyramid3d(view,proj,x+fx*0.42f+rx*0.14f,0.80f+bob,z+fz*0.42f+rz*0.14f,0.10f,0.14f,0.10f,a,DR,DG,DB,0);
    float ep=sinf(t_now*8.0f)*0.5f+0.5f;
    pyramid3d(view,proj,x+fx*0.52f-rx*0.10f,0.72f+bob,z+fz*0.52f-rz*0.10f,0.06f,0.06f,0.06f,a,1,0.9f,0.3f,0.3f+ep*0.4f);
    pyramid3d(view,proj,x+fx*0.52f+rx*0.10f,0.72f+bob,z+fz*0.52f+rz*0.10f,0.06f,0.06f,0.06f,a,1,0.9f,0.3f,0.3f+ep*0.4f);
    wedge3d(view,proj,x+fx*0.62f,0.52f+bob,z+fz*0.62f,0.26f,0.12f,0.32f,a,0.05f,0.01f,0.01f,0);
    pyramid3d(view,proj,x+fx*0.64f-rx*0.10f,0.56f+bob,z+fz*0.64f-rz*0.10f,0.06f,0.12f,0.06f,a,0.9f,0.9f,0.85f,0.1f);
    pyramid3d(view,proj,x+fx*0.64f+rx*0.10f,0.56f+bob,z+fz*0.64f+rz*0.10f,0.06f,0.12f,0.06f,a,0.9f,0.9f,0.85f,0.1f);
    prism3d(view,proj,x+fx*0.30f-rx*0.22f,0.35f+bob,z+fz*0.30f-rz*0.22f,0.14f,0.44f,0.50f,a,DR,DG,DB,0);
    prism3d(view,proj,x+fx*0.30f+rx*0.22f,0.35f+bob,z+fz*0.30f+rz*0.22f,0.14f,0.44f,0.50f,a,DR,DG,DB,0);
    pyramid3d(view,proj,x+fx*0.55f-rx*0.22f,0.30f+bob,z+fz*0.55f-rz*0.22f,0.08f,0.10f,0.08f,a,DR*0.5f,DG*0.5f,DB*0.5f,0);
    pyramid3d(view,proj,x+fx*0.55f+rx*0.22f,0.30f+bob,z+fz*0.55f+rz*0.22f,0.08f,0.10f,0.08f,a,DR*0.5f,DG*0.5f,DB*0.5f,0);
}

static void draw_hunter(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float fx=sinf(a),fz=-cosf(a),rx=cosf(a),rz=sinf(a);
    float R=0.60f,G=0.50f,B=0.35f,DR=0.28f,DG=0.22f,DB=0.15f;
    if(e->hit_flash>0){ R=1;G=0.75f;B=0.45f; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    float bob=sinf(t_now*8.0f)*0.03f;
    draw_shadow(view,proj,x,z,0.85f);
    prism3d(view,proj,x-rx*0.12f,0.16f+bob,z-rz*0.12f,0.14f,0.32f,0.18f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    prism3d(view,proj,x+rx*0.12f,0.16f+bob,z+rz*0.12f,0.14f,0.32f,0.18f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    wedge3d(view,proj,x,0.58f+bob,z,0.40f,0.48f,0.30f,a,R,G,B,e->hit_flash>0?0.6f:0);
    prism3d(view,proj,x,0.80f+bob,z,0.54f,0.12f,0.34f,a,DR,DG,DB,0);
    pyramid3d(view,proj,x-rx*0.22f,0.88f+bob,z-rz*0.22f,0.18f,0.10f,0.18f,a,DR*0.5f,DG*0.5f,DB*0.5f,0);
    pyramid3d(view,proj,x+rx*0.22f,0.88f+bob,z+rz*0.22f,0.18f,0.10f,0.18f,a,DR*0.5f,DG*0.5f,DB*0.5f,0);
    prism3d(view,proj,x,0.98f+bob,z,0.24f,0.22f,0.24f,a,DR*0.8f,DG*0.8f,DB*0.8f,0);
    pyramid3d(view,proj,x-fx*0.05f,1.10f+bob,z-fz*0.05f,0.30f,0.10f,0.28f,a,DR*0.5f,DG*0.5f,DB*0.5f,0);
    float ep=sinf(t_now*8.0f)*0.5f+0.5f;
    pyramid3d(view,proj,x+fx*0.12f-rx*0.06f,1.00f+bob,z+fz*0.12f-rz*0.06f,0.05f,0.05f,0.05f,a,1,0.2f,0.2f,0.3f+ep*0.4f);
    pyramid3d(view,proj,x+fx*0.12f+rx*0.06f,1.00f+bob,z+fz*0.12f+rz*0.06f,0.05f,0.05f,0.05f,a,1,0.2f,0.2f,0.3f+ep*0.4f);
    prism3d(view,proj,x-rx*0.30f,0.55f+bob,z-rz*0.30f,0.12f,0.60f,0.12f,a,DR,DG,DB,0);
    prism3d(view,proj,x+rx*0.30f,0.55f+bob,z+rz*0.30f,0.12f,0.60f,0.12f,a,DR,DG,DB,0);
    wedge3d(view,proj,x-rx*0.30f+fx*0.36f,0.36f+bob,z-rz*0.30f+fz*0.36f,0.10f,0.10f,0.48f,a,0.90f,0.82f,0.62f,0);
    wedge3d(view,proj,x+rx*0.30f+fx*0.36f,0.36f+bob,z+rz*0.30f+fz*0.36f,0.10f,0.10f,0.48f,a,0.90f,0.82f,0.62f,0);
}

static void draw_brute(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float fx=sinf(a),fz=-cosf(a),rx=cosf(a),rz=sinf(a);
    float R=0.52f,G=0.14f,B=0.52f,DR=0.26f,DG=0.07f,DB=0.26f;
    if(e->hit_flash>0){ R=1;G=0.45f;B=1; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    float bob=sinf(t_now*6.0f)*0.03f;
    draw_shadow(view,proj,x,z,1.10f);
    prism3d(view,proj,x-rx*0.16f,0.15f+bob,z-rz*0.16f,0.16f,0.30f,0.20f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    prism3d(view,proj,x+rx*0.16f,0.15f+bob,z+rz*0.16f,0.16f,0.30f,0.20f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    prism3d(view,proj,x,0.70f+bob,z,0.40f,0.90f,0.32f,a,R,G,B,e->hit_flash>0?0.6f:0);
    prism3d(view,proj,x,1.18f+bob,z,0.62f,0.14f,0.42f,a,DR,DG,DB,0);
    pyramid3d(view,proj,x,1.36f+bob,z,0.24f,0.20f,0.22f,a,DR,DG,DB,0);
    float ep=sinf(t_now*6.0f)*0.5f+0.5f;
    pyramid3d(view,proj,x+fx*0.10f-rx*0.06f,1.36f+bob,z+fz*0.10f-rz*0.06f,0.06f,0.06f,0.06f,a,1,0.9f,0.3f,0.3f+ep*0.4f);
    pyramid3d(view,proj,x+fx*0.10f+rx*0.06f,1.36f+bob,z+fz*0.10f+rz*0.06f,0.06f,0.06f,0.06f,a,1,0.9f,0.3f,0.3f+ep*0.4f);
    if(e->windup_timer>0)
        wedge3d(view,proj,x+fx*0.12f,1.36f+bob,z+fz*0.12f,0.14f,0.16f,0.14f,a,0.05f,0.01f,0.01f,0.3f);
    prism3d(view,proj,x-rx*0.40f,0.72f+bob,z-rz*0.40f,0.12f,0.68f,0.12f,a,DR,DG,DB,0);
    prism3d(view,proj,x+rx*0.40f,0.72f+bob,z+rz*0.40f,0.12f,0.68f,0.12f,a,DR,DG,DB,0);
    wedge3d(view,proj,x-rx*0.40f,0.55f+bob,z-rz*0.40f,0.10f,0.10f,0.55f,a,0.90f,0.90f,0.95f,0.1f);
    wedge3d(view,proj,x+rx*0.40f,0.55f+bob,z+rz*0.40f,0.10f,0.10f,0.55f,a,0.90f,0.90f,0.95f,0.1f);
}

static void draw_spider(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float fx=sinf(a),fz=-cosf(a),rx=cosf(a),rz=sinf(a);
    float R=0.14f,G=0.14f,B=0.22f;
    if(e->hit_flash>0){ R=0.8f;G=0.8f;B=1; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    draw_shadow(view,proj,x,z,0.70f);
    wedge3d(view,proj,x,0.32f,z,0.50f,0.30f,0.40f,a,R,G,B,e->hit_flash>0?0.6f:0);
    prism3d(view,proj,x-rx*0.32f+fx*0.12f,0.16f,z-rz*0.32f+fz*0.12f,0.07f,0.07f,0.50f,a,R*0.6f,G*0.6f,B*0.6f,0);
    prism3d(view,proj,x+rx*0.32f+fx*0.12f,0.16f,z+rz*0.32f+fz*0.12f,0.07f,0.07f,0.50f,a,R*0.6f,G*0.6f,B*0.6f,0);
    prism3d(view,proj,x-rx*0.32f-fx*0.12f,0.16f,z-rz*0.32f-fz*0.12f,0.07f,0.07f,0.50f,a,R*0.6f,G*0.6f,B*0.6f,0);
    prism3d(view,proj,x+rx*0.32f-fx*0.12f,0.16f,z+rz*0.32f-fz*0.12f,0.07f,0.07f,0.50f,a,R*0.6f,G*0.6f,B*0.6f,0);
    pyramid3d(view,proj,x+fx*0.20f-rx*0.08f,0.40f,z+fz*0.20f-rz*0.08f,0.10f,0.10f,0.10f,a,1,0.9f,0.3f,0.3f);
    pyramid3d(view,proj,x+fx*0.20f+rx*0.08f,0.40f,z+fz*0.20f+rz*0.08f,0.10f,0.10f,0.10f,a,1,0.9f,0.3f,0.3f);
}

static void draw_shade(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float rx=cosf(a),rz=sinf(a);
    float R=0.22f,G=0.22f,B=0.28f;
    if(e->hit_flash>0){ R=0.9f;G=0.9f;B=1; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    draw_shadow(view,proj,x,z,0.85f);
    prism3d(view,proj,x-rx*0.12f,0.16f,z-rz*0.12f,0.14f,0.32f,0.18f,a,R*0.4f,G*0.4f,B*0.4f,0);
    prism3d(view,proj,x+rx*0.12f,0.16f,z+rz*0.12f,0.14f,0.32f,0.18f,a,R*0.4f,G*0.4f,B*0.4f,0);
    wedge3d(view,proj,x,0.58f,z,0.42f,0.52f,0.32f,a,R,G,B,e->hit_flash>0?0.6f:0);
    wedge3d(view,proj,x,0.28f,z,0.54f,0.54f,0.40f,a,R*0.65f,G*0.65f,B*0.65f,0);
    prism3d(view,proj,x,1.00f,z,0.24f,0.24f,0.24f,a,R*0.5f,G*0.5f,B*0.5f,0);
    pyramid3d(view,proj,x,1.12f,z,0.40f,0.22f,0.38f,a,R*0.35f,G*0.35f,B*0.35f,0);
    prism3d(view,proj,x-rx*0.28f,0.58f,z-rz*0.28f,0.10f,0.44f,0.10f,a,R*0.5f,G*0.5f,B*0.5f,0);
    prism3d(view,proj,x+rx*0.28f,0.58f,z+rz*0.28f,0.10f,0.44f,0.10f,a,R*0.5f,G*0.5f,B*0.5f,0);
}

static void draw_gascoigne(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float fx=sinf(a),fz=-cosf(a),rx=cosf(a),rz=sinf(a);
    float R,G,B;
    if(e->phase==1){ R=0.38f;G=0.08f;B=0.10f; }
    else if(e->phase==2){ R=0.55f;G=0.08f;B=0.08f; }
    else { R=0.78f;G=0.14f;B=0.04f; }
    float DR=R*0.5f,DG=G*0.5f,DB=B*0.5f;
    if(e->hit_flash>0){ R=1;G=0.55f;B=0.35f; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    draw_shadow(view,proj,x,z,1.65f);
    prism3d(view,proj,x-rx*0.18f,0.20f,z-rz*0.18f,0.18f,0.40f,0.20f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    prism3d(view,proj,x+rx*0.18f,0.20f,z+rz*0.18f,0.18f,0.40f,0.20f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    wedge3d(view,proj,x,0.48f,z,0.68f,0.42f,0.48f,a,DR,DG,DB,0);
    prism3d(view,proj,x,0.95f,z,0.56f,0.80f,0.40f,a,R,G,B,e->hit_flash>0?0.6f:0);
    prism3d(view,proj,x,1.34f,z,0.72f,0.14f,0.42f,a,DR,DG,DB,0);
    prism3d(view,proj,x,1.44f,z,0.52f,0.16f,0.42f,a,0.12f,0.18f,0.45f,0);
    prism3d(view,proj,x,1.58f,z,0.30f,0.28f,0.30f,a,DR*0.8f,DG*0.8f,DB*0.8f,0);
    wedge3d(view,proj,x,1.74f,z,0.68f,0.06f,0.58f,a,0.08f,0.06f,0.06f,0);
    pyramid3d(view,proj,x,1.82f,z,0.36f,0.18f,0.34f,a,0.10f,0.08f,0.08f,0);
    prism3d(view,proj,x-rx*0.46f,0.90f,z-rz*0.46f,0.16f,0.58f,0.16f,a,DR,DG,DB,0);
    prism3d(view,proj,x+rx*0.46f,0.90f,z+rz*0.46f,0.16f,0.58f,0.16f,a,DR,DG,DB,0);
    float ax=x+rx*0.46f+fx*0.45f, az=z+rz*0.46f+fz*0.45f;
    prism3d(view,proj,ax,0.95f,az,0.08f,0.08f,0.95f,a,0.45f,0.40f,0.35f,0);
    wedge3d(view,proj,ax+fx*0.10f,0.95f,az+fz*0.10f,0.32f,0.24f,0.08f,a,0.65f,0.65f,0.70f,0);
    if(e->phase==3){
        wedge3d(view,proj,x-rx*0.46f+fx*0.50f,0.78f,z-rz*0.46f+fz*0.50f,0.10f,0.10f,0.44f,a,1,0.45f,0.20f,0.3f);
        wedge3d(view,proj,x+rx*0.46f+fx*0.50f,0.78f,z+rz*0.46f+fz*0.50f,0.10f,0.10f,0.44f,a,1,0.45f,0.20f,0.3f);
    }
}

static void draw_micolash(const Actor*e,const float*view,const float*proj){
    float x=e->x,z=e->z,a=e->angle;
    float rx=cosf(a),rz=sinf(a);
    float R=0.58f,G=0.26f,B=0.08f,DR=0.28f,DG=0.12f,DB=0.04f;
    if(e->hit_flash>0){ R=1;G=0.65f;B=0.35f; }
    if(e->stagger_timer>0){ R=1;G=0.9f;B=0.2f; }
    draw_shadow(view,proj,x,z,1.75f);
    prism3d(view,proj,x-rx*0.18f,0.18f,z-rz*0.18f,0.18f,0.38f,0.20f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    prism3d(view,proj,x+rx*0.18f,0.18f,z+rz*0.18f,0.18f,0.38f,0.20f,a,DR*0.7f,DG*0.7f,DB*0.7f,0);
    wedge3d(view,proj,x,0.50f,z,0.66f,0.46f,0.46f,a,DR,DG,DB,0);
    prism3d(view,proj,x,0.88f,z,0.58f,0.82f,0.42f,a,R,G,B,e->hit_flash>0?0.6f:0);
    prism3d(view,proj,x,0.88f,z+0.24f,0.30f,0.46f,0.12f,a,0.55f,0.08f,0.08f,0);
    prism3d(view,proj,x,1.28f,z,0.72f,0.12f,0.44f,a,DR,DG,DB,0);
    prism3d(view,proj,x,1.44f,z,0.30f,0.28f,0.30f,a,DR,DG,DB,0);
    float cx=x, cy=1.50f, cz=z, cr=0.26f;
    prism3d(view,proj,cx-cr,cy,cz-cr,0.05f,0.42f,0.05f,a,0.25f,0.20f,0.12f,0);
    prism3d(view,proj,cx+cr,cy,cz-cr,0.05f,0.42f,0.05f,a,0.25f,0.20f,0.12f,0);
        prism3d(view,proj,cx-cr,cy,cz+cr,0.05f,0.42f,0.05f,a,0.25f,0.20f,0.12f,0);
    prism3d(view,proj,cx+cr,cy,cz+cr,0.05f,0.42f,0.05f,a,0.25f,0.20f,0.12f,0);
    wedge3d(view,proj,cx,cy+0.22f,cz,0.60f,0.06f,0.60f,a,0.18f,0.14f,0.10f,0);
    wedge3d(view,proj,cx,cy-0.22f,cz,0.60f,0.06f,0.60f,a,0.18f,0.14f,0.10f,0);
    prism3d(view,proj,x-rx*0.45f,0.78f,z-rz*0.45f,0.14f,0.55f,0.14f,a,DR,DG,DB,0);
    prism3d(view,proj,x+rx*0.45f,0.78f,z+rz*0.45f,0.14f,0.55f,0.14f,a,DR,DG,DB,0);
    prism3d(view,proj,x+rx*0.52f,0.85f,z+rz*0.52f,0.07f,1.15f,0.07f,a,0.35f,0.28f,0.12f,0);
}

static void draw_enemy(const Actor*e,const float*view,const float*proj){
    if(!e->active) return;
    switch(e->type){
        case E_BEAST:  draw_beast(e,view,proj); break;
        case E_HUNTER: draw_hunter(e,view,proj); break;
        case E_BRUTE:  draw_brute(e,view,proj); break;
        case E_SPIDER: draw_spider(e,view,proj); break;
        case E_SHADE:  draw_shade(e,view,proj); break;
        case E_BOSS:
            if(current_level==1) draw_gascoigne(e,view,proj);
            else                 draw_micolash(e,view,proj);
            break;
        case E_BOSS_BRUTE: draw_brute(e,view,proj); break;
        case E_BOSS_YOUNG: draw_gascoigne(e,view,proj); break;
    }
}

/* ---------- Render ---------- */
static void render(void){
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);

    float proj[16],view[16];
    m4_perspective(proj,1.05f,960.0f/544.0f,0.1f,80.0f);

    float shx=0,shz=0;
    if(shake_t>0){
        shx=sinf(t_now*40.0f)*shake_amp*0.5f;
        shz=cosf(t_now*37.0f)*shake_amp*0.5f;
    }

    float fx=sinf(player.angle), fz=-cosf(player.angle);
    float rx=cosf(player.angle), rz=sinf(player.angle);
    float tx=player.x - fx*4.2f + rx*0.8f;
    float ty=3.2f;
    float tz=player.z - fz*4.2f + rz*0.8f;
    if(state==0){
        tx=cosf(title_angle)*6.0f;
        ty=2.5f;
        tz=sinf(title_angle)*6.0f;
    }
    if(state==3||state==4){
        tx=player.x - fx*5.0f;
        ty=3.5f;
        tz=player.z - fz*5.0f;
    }
    float lerp=1.0f-expf(-0.016f*10.0f);
    cam_x+=(tx-cam_x)*lerp;
    cam_y+=(ty-cam_y)*lerp;
    cam_z+=(tz-cam_z)*lerp;

    float ax=player.x, ay=1.0f, az=player.z;
    if(state==0){ ax=0; ay=1.5f; az=0; }
    float eye[3]={cam_x+shx, cam_y+shz, cam_z};
    float at[3]={ax+shx, ay, az};
    float up[3]={0,1,0};
    m4_lookat(view,eye,at,up);

    box3d(view,proj,0,-0.15f,0,60,0.3f,60,0,0.10f,0.10f,0.13f,0);

    for(int i=0;i<decal_n;i++)
        box3da(view,proj,decals[i].x,-0.05f,decals[i].z,
               decals[i].r*1.2f,0.05f,decals[i].r*1.2f,0,0.35f,0.02f,0.02f,1.0f,0);

    for(int i=0;i<N_PROP;i++){
        float px=props[i][0], pz=props[i][1];
        float ph=props[i][2], ps=props[i][3];
        int pt=(int)props[i][4];
        if(pt==0){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps,0,0.14f,0.12f,0.16f,0);
            box3d(view,proj,px,ph+0.2f,pz,ps*1.5f,0.4f,ps*1.5f,0,0.12f,0.10f,0.14f,0);
        } else if(pt==1){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps,0,0.10f,0.08f,0.12f,0);
            box3d(view,proj,px,ph+0.3f,pz,0.15f,0.6f,0.15f,0,0.08f,0.06f,0.10f,0);
            box3d(view,proj,px,ph+0.5f,pz,0.6f,0.15f,0.15f,0,0.08f,0.06f,0.10f,0);
        } else if(pt==2){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps,0,0.12f,0.10f,0.14f,0);
            box3d(view,proj,px+ps*0.5f,ph*0.7f,pz,0.05f,0.8f,0.5f,0,0.02f,0.02f,0.05f,0);
        } else if(pt==3){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps,0,0.15f,0.12f,0.10f,0);
            float p=sinf(t_now*8.0f+i)*0.5f+0.5f;
            box3d(view,proj,px,ph+0.2f,pz,0.25f,0.25f,0.25f,0,1.0f,0.85f,0.3f,0.3f+p*0.5f);
        } else if(pt==4){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps,0,0.10f,0.08f,0.10f,0);
        } else if(pt==5){
            float p=sinf(t_now*2.0f+i)*0.5f+0.5f;
            box3d(view,proj,px,ph,pz,ps*1.2f,2.5f,0.1f,0,0.8f,0.2f,0.2f,0.3f+p*0.4f);
            box3d(view,proj,px,ph,pz,ps*0.6f,1.2f,0.12f,0,0.2f,0.3f,0.9f,0.3f+p*0.4f);
        } else if(pt==6){
            float tilt = (props[i][5]==1||props[i][5]==3) ? 0.15f : 0.0f;
            float ry = (props[i][5]==2||props[i][5]==3) ? tilt : 0.0f;
            box3d(view,proj,px,ph*0.5f,pz,ps*2.0f,ph,ps*0.8f,ry,0.08f,0.07f,0.09f,0);
            for(int w=0;w<3;w++){
                float wy=ph*(0.3f+w*0.25f);
                box3d(view,proj,px,wy,pz+ps*0.4f,0.5f,0.7f,0.05f,ry,0.9f,0.75f,0.3f,0.2f);
            }
            box3d(view,proj,px,1.0f,pz+ps*0.4f,0.7f,1.4f,0.05f,ry,0.02f,0.02f,0.03f,0);
        } else if(pt==7){
            for(int s=0;s<6;s++)
                box3d(view,proj,px,0.15f+s*0.25f,pz+s*0.5f,1.5f,0.2f,0.5f,0,0.14f,0.12f,0.15f,0);
        } else if(pt==8){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps,0,0.18f,0.16f,0.20f,0);
            box3d(view,proj,px,ph+0.2f,pz,ps*0.8f,0.3f,ps*0.8f,0,0.20f,0.18f,0.22f,0);
            box3d(view,proj,px,ph*0.8f,pz,ps*2.2f,0.1f,ps*0.4f,0,0.22f,0.20f,0.24f,0);
        } else if(pt==9){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps*0.3f,0,0.16f,0.14f,0.18f,0);
            box3d(view,proj,px,ph+0.05f,pz,ps*0.6f,0.1f,ps*0.2f,0,0.20f,0.18f,0.22f,0);
        } else if(pt==10){
            box3d(view,proj,px,ph*0.5f,pz,ps,ph,ps*0.4f,0,0.20f,0.14f,0.10f,0);
            box3d(view,proj,px,ph+0.1f,pz,ps,0.1f,ps*0.3f,0,0.24f,0.18f,0.14f,0);
        } else if(pt==11){
            if(props[i][5]==1){
                box3d(view,proj,px-ps,ph,pz-ps,0.05f,2,0.05f,0,0.12f,0.10f,0.08f,0);
                box3d(view,proj,px+ps,ph,pz-ps,0.05f,2,0.05f,0,0.12f,0.10f,0.08f,0);
                box3d(view,proj,px-ps,ph,pz+ps,0.05f,2,0.05f,0,0.12f,0.10f,0.08f,0);
                box3d(view,proj,px+ps,ph,pz+ps,0.05f,2,0.05f,0,0.12f,0.10f,0.08f,0);
                box3d(view,proj,px,ph+1.0f,pz,ps*2.1f,0.05f,ps*2.1f,0,0.14f,0.12f,0.10f,0);
                box3d(view,proj,px,ph-1.0f,pz,ps*2.1f,0.05f,ps*2.1f,0,0.14f,0.12f,0.10f,0);
                box3d(view,proj,px,ph*0.5f,pz,0.3f,0.6f,0.2f,0,0.55f,0.52f,0.48f,0);
            } else {
                box3d(view,proj,px,ph,pz,0.05f,0.05f,2.0f,0,0.35f,0.35f,0.40f,0);
                box3d(view,proj,px,ph,pz,2.0f,0.05f,0.05f,0,0.35f,0.35f,0.40f,0);
                box3d(view,proj,px,ph,pz,0.05f,2.0f,0.05f,0,0.35f,0.35f,0.40f,0);
            }
        }
    }

    /* NPC-кукла */
    {
        float bob=sinf(t_now*4.0f)*0.03f;
        box3d(view,proj,npc_x,0.5f+bob,npc_z,0.4f,1.0f,0.4f,0,0.15f,0.10f,0.20f,0);
        box3d(view,proj,npc_x,1.1f+bob,npc_z,0.5f,0.1f,0.5f,0,0.20f,0.15f,0.30f,0);
        box3d(view,proj,npc_x,1.3f+bob,npc_z,0.3f,0.3f,0.3f,0,0.10f,0.08f,0.15f,0);
    }

    /* Фонарь */
    box3d(view,proj,lantern_x,1.0f,lantern_z,0.4f,2.0f,0.4f,0,0.10f,0.08f,0.06f,0);
    {
        float lp=sinf(t_now*4.0f)*0.5f+0.5f;
        box3d(view,proj,lantern_x,2.2f,lantern_z,0.3f,0.3f,0.3f,0,1.0f,0.85f,0.3f,0.3f+lp*0.5f);
        for(int i=0;i<5;i++){
            float p=sinf(t_now*3.0f+i)*0.5f+0.5f;
            box3d(view,proj,lantern_x+(i-2)*0.1f,2.7f+p*0.3f,lantern_z,0.05f,0.05f,0.05f,0,1,0.85f,0.3f,0.3f+p*0.5f);
        }
    }

    /* Игрок и враги */
    if(state==1) draw_player(view,proj);
    for(int i=0;i<N_ENEMY;i++)
        if(enemies[i].alive && enemies[i].active) draw_enemy(&enemies[i],view,proj);

    /* Вспышки A Call Beyond */
    for(int i=0;i<N_ENEMY;i++){
        if(enemies[i].aoe_flash>0){
            box3da(view,proj,enemies[i].aoe_x,1.0f,enemies[i].aoe_z,
                   5.0f,5.0f,5.0f,0,1,1,1,0.5f,0);
        }
    }

    /* Частицы */
    for(int i=0;i<part_n;i++){
        Part*p=&parts[i];
        float s=p->ember?0.10f:0.15f*(p->life/0.7f);
        if(s>0.01f){
            if(p->yellow) box3d(view,proj,p->x,p->y,p->z,s,s,s,0,1,0.8f,0.25f,0);
            else if(p->rain) box3da(view,proj,p->x,p->y,p->z,0.03f,0.4f,0.03f,0,0.6f,0.7f,0.9f,0.5f,0);
            else box3d(view,proj,p->x,p->y,p->z,s,s,s,0,0.5f,0.05f,0.05f,0);
        }
    }

    /* --- 2D HUD --- */
    glDisable(GL_DEPTH_TEST);
    float ortho[16]; m4_ortho(ortho,0,960,544,0,-1,1);

    if(state==0){
        box2d(ortho,0,0,960,544,0.02f,0.02f,0.04f,0.0f,0);
    } else if(state==1){
        box2d(ortho,0,0,960,30,0,0,0,0.7f,0);
        box2d(ortho,0,514,960,30,0,0,0,0.7f,0);
        box2d(ortho,0,0,30,544,0,0,0,0.7f,0);
        box2d(ortho,930,0,30,544,0,0,0,0.7f,0);
        if(player.hp/player.hp_max<0.3f){
            float a=(0.3f-player.hp/player.hp_max)/0.3f*0.55f;
            box2d(ortho,0,0,960,544,0.6f,0.0f,0.0f,a,0);
        }
        bar2d(ortho,20,20,260,18,player.hp/player.hp_max,0.8f,0.15f,0.15f);
        if(player.rally_hp>0)
            bar2d(ortho,20+260*(player.hp/player.hp_max),20,
                  260*(player.rally_hp/player.hp_max),18,0.95f,0.85f,0.15f);
        float sf=player.stam_delay>0?0.35f:0.9f;
        float sv=player.stam/player.stam_max;
        bar2d(ortho,20,46,200,10,sv,sf,0.75f,0.15f);
        if(player.stam_delay>0){
            float p=sinf(t_now*20.0f)*0.5f+0.5f;
            box2d(ortho,20,46,200*sv,10,1.0f,0.75f,0.15f,0.3f+p*0.3f,0);
        }
        for(int i=0;i<(int)blood_vials;i++)
            box2d(ortho,20+i*18,70,14,14,0.7f,0.15f,0.15f,1.0f,0);
        for(int i=0;i<(int)bullets;i++)
            box2d(ortho,20+i*10,90,6,14,0.85f,0.85f,0.4f,1.0f,0);
        if(trick_mode==2) box2d(ortho,260,20,30,10,0.95f,0.55f,0.1f,1.0f,0);
        else if(trick_mode==1) box2d(ortho,260,20,24,10,0.6f,0.6f,0.7f,1.0f,0);
        else box2d(ortho,260,20,18,10,0.5f,0.5f,0.95f,1.0f,0);

        for(int i=0;i<N_ENEMY;i++){
            if(!enemies[i].alive || !enemies[i].active) continue;
            if(enemies[i].type!=E_BOSS && enemies[i].type!=E_BOSS_BRUTE && enemies[i].type!=E_BOSS_YOUNG){
                float x=620+i*8;
                if(x>920) break;
                bar2d(ortho,x,20,6,4,enemies[i].hp_show,0.8f,0.15f,0.15f);
            } else {
                box2d(ortho,280,500,400,16,0.06f,0.06f,0.08f,1.0f,0);
                box2d(ortho,280,500,400*(enemies[i].hp/enemies[i].hp_max),16,0.8f,0.15f,0.15f,1.0f,0);
            }
        }
    } else if(state==3){
        float p=sinf(state_timer*4.0f)*0.5f+0.5f;
        box2d(ortho,0,250,960,44,0.6f,0.05f,0.05f,0.85f,0);
        box2d(ortho,300,262,360,20,1.0f,0.9f,0.9f,0.5f+p*0.5f,0);
        box2d(ortho,280,240,20,60,0.8f,0.1f,0.1f,1.0f,0);
        box2d(ortho,660,240,20,60,0.8f,0.1f,0.1f,1.0f,0);
    } else if(state==2){
        box2d(ortho,0,0,960,544,0.4f,0,0,0.6f,0);
        box2d(ortho,330,220,300,40,0.5f,0.05f,0.05f,1.0f,0);
        box2d(ortho,380,300,200,8,0.7f,0.5f,0.5f,1.0f,0);
    } else if(state==4){
        float t=fminf(state_timer*0.3f,1.0f);
        box2d(ortho,0,0,960,180,1.0f,0.85f,0.55f,t*0.7f,0);
        box2d(ortho,0,180,960,120,0.95f,0.65f,0.35f,t*0.5f,0);
        float sx=480, sy=200+t*40;
        float sp=sinf(state_timer*1.5f)*0.3f+0.7f;
        box2d(ortho,sx-60,sy-60,120,120,1.0f,0.9f,0.6f,sp*t,0);
        box2d(ortho,sx-30,sy-30,60,60,1.0f,1.0f,0.85f,t,0);
    }

    if(paused){
        box2d(ortho,0,0,960,544,0,0,0,0.7f,0);
        box2d(ortho,380,240,200,60,0.9f,0.9f,0.9f,0.15f,0);
    }
    if(flash_screen>0){
        float a=fminf(flash_screen,1.0f)*0.4f;
        box2d(ortho,0,0,960,544,1.0f,1.0f,1.0f,a,0);
    }

    glEnable(GL_DEPTH_TEST);
    vglSwapBuffers(GL_FALSE);
}
/* ---------- Synth & Audio ---------- */
static float track_step(int track,int ch,int step){
    step=step%16; if(step<0) step+=16;
    if(track==0){
        if(ch==0){ static const float a[16]={NOTE_C2,0,0,0,NOTE_C2,0,0,0,NOTE_C2,0,0,0,NOTE_E2,0,0,0}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4,NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4,NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4,NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4}; return a[step]; }
        if(ch==2) return (step==0||step==8)?1.0f:0.0f;
        if(ch==3){ static const float a[16]={NOTE_C3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}; return a[step]; }
    }
    if(track==1){
        if(ch==0){ static const float a[16]={NOTE_D2,0,NOTE_D2,0,NOTE_F2,0,NOTE_D2,0,NOTE_A2,0,NOTE_G2,0,NOTE_F2,0,NOTE_D2,0}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_D4,NOTE_F4,NOTE_A4,NOTE_F4,NOTE_D4,NOTE_F4,NOTE_A4,NOTE_F4,NOTE_D4,NOTE_F4,NOTE_A4,NOTE_F4,NOTE_D4,NOTE_F4,NOTE_A4,NOTE_F4}; return a[step]; }
        if(ch==2) return (step==0||step==4||step==8||step==12)?1.0f:0.0f;
        if(ch==3){ static const float a[16]={NOTE_D3,0,0,0,NOTE_D3,0,0,0,NOTE_D3,0,0,0,NOTE_D3,0,0,0}; return a[step]; }
    }
    if(track==2){
        if(ch==0){ static const float a[16]={NOTE_E2,0,0,0,NOTE_E2,0,0,0,NOTE_E2,0,0,0,NOTE_B2,0,0,0}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_E4,NOTE_G4,NOTE_B4,NOTE_G4,NOTE_E4,NOTE_G4,NOTE_B4,NOTE_G4,NOTE_E4,NOTE_G4,NOTE_B4,NOTE_G4,NOTE_E4,NOTE_G4,NOTE_B4,NOTE_G4}; return a[step]; }
        if(ch==2) return (step==0||step==8)?1.0f:0.0f;
        if(ch==3){ static const float a[16]={NOTE_E3,0,0,0,NOTE_E3,0,0,0,NOTE_E3,0,0,0,NOTE_E3,0,0,0}; return a[step]; }
    }
    if(track==3){
        if(ch==0){ static const float a[16]={NOTE_F2,NOTE_F2,NOTE_B2,NOTE_F2,NOTE_F2,NOTE_B2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_B2,NOTE_F2,NOTE_F2,NOTE_B2,NOTE_F2,NOTE_F2}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4,NOTE_F4,NOTE_B4}; return a[step]; }
        if(ch==2) return 1.0f;
        if(ch==3){ static const float a[16]={NOTE_B2,0,NOTE_F2,0,NOTE_B2,0,NOTE_F2,0,NOTE_B2,0,NOTE_F2,0,NOTE_B2,0,NOTE_F2,0}; return a[step]; }
    }
    if(track==4){
        if(ch==0){ static const float a[16]={NOTE_A2,NOTE_A2,NOTE_A2,NOTE_A2,NOTE_A2,NOTE_A2,NOTE_A2,NOTE_A2,NOTE_E2,NOTE_E2,NOTE_E2,NOTE_E2,NOTE_E2,NOTE_E2,NOTE_E2,NOTE_E2}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_A4,NOTE_C5,NOTE_E5,NOTE_C5,NOTE_A4,NOTE_C5,NOTE_E5,NOTE_C5,NOTE_A4,NOTE_C5,NOTE_E5,NOTE_C5,NOTE_A4,NOTE_C5,NOTE_E5,NOTE_C5}; return a[step]; }
        if(ch==2) return 1.0f;
        if(ch==3){ static const float a[16]={NOTE_A3,0,NOTE_A3,0,NOTE_A3,0,NOTE_A3,0,NOTE_A3,0,NOTE_A3,0,NOTE_A3,0,NOTE_A3,0}; return a[step]; }
    }
    if(track==5){
        if(ch==0){ static const float a[16]={NOTE_C2,0,0,0,NOTE_C2,0,0,0,NOTE_C2,0,0,0,NOTE_G2,0,0,0}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4,NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4,NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4,NOTE_C4,NOTE_E4,NOTE_G4,NOTE_E4}; return a[step]; }
        if(ch==2) return (step==0||step==8)?1.0f:0.0f;
        if(ch==3){ static const float a[16]={NOTE_C3,0,0,0,NOTE_C3,0,0,0,NOTE_C3,0,0,0,NOTE_G3,0,0,0}; return a[step]; }
    }
    if(track==6){
        if(ch==0){ static const float a[16]={NOTE_F2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_F2,NOTE_C3,NOTE_C3,NOTE_C3,NOTE_C3,NOTE_C3,NOTE_C3,NOTE_C3,NOTE_C3}; return a[step]; }
        if(ch==1){ static const float a[16]={NOTE_F4,NOTE_A4,NOTE_C5,NOTE_A4,NOTE_F4,NOTE_A4,NOTE_C5,NOTE_A4,NOTE_F4,NOTE_A4,NOTE_C5,NOTE_A4,NOTE_F4,NOTE_A4,NOTE_C5,NOTE_A4}; return a[step]; }
        if(ch==2) return (step==0)?1.0f:0.0f;
        if(ch==3){ static const float a[16]={NOTE_F3,0,0,0,NOTE_F3,0,0,0,NOTE_F3,0,0,0,NOTE_F3,0,0,0}; return a[step]; }
    }
    return 0.0f;
}

static float synth_sample(int ch,float freq,int wave,float*phase){
    if(freq<=0.0f) return 0.0f;
    float dt=freq/(float)AUDIO_RATE;
    *phase+=dt; if(*phase>=1.0f) *phase-=1.0f;
    switch(wave){
        case 0: return (*phase<0.5f)?1.0f:-1.0f;
        case 1: return (*phase*2.0f-1.0f);
        case 2: return synth_noise();
        case 3: return (*phase<0.5f)?(*phase*4.0f-1.0f):(3.0f-*phase*4.0f);
        default: return 0.0f;
    }
}

static void reverb_process(float in_l,float in_r,float*out_l,float*out_r){
    float dl=reverb_l[reverb_pos];
    float dr=reverb_r[reverb_pos];
    float fl=in_l+dl*reverb_feedback;
    float fr=in_r+dr*reverb_feedback;
    if(fl>1.0f) fl=1.0f; if(fl<-1.0f) fl=-1.0f;
    if(fr>1.0f) fr=1.0f; if(fr<-1.0f) fr=-1.0f;
    reverb_l[reverb_pos]=fl;
    reverb_r[reverb_pos]=fr;
    reverb_pos=(reverb_pos+1)%REVERB_LEN;
    float ol=in_l+dl*reverb_mix;
    float or=in_r+dr*reverb_mix;
    if(ol>1.0f) ol=1.0f; if(ol<-1.0f) ol=-1.0f;
    if(or>1.0f) or=1.0f; if(or<-1.0f) or=-1.0f;
    *out_l=ol; *out_r=or;
}

static int audio_thread_func(SceSize args,void*argp){
    (void)args; (void)argp;
    short buf[AUDIO_SAMPLES*AUDIO_CHANNELS];
    int step=0;
    float step_timer=0.0f;
    float step_dur=0.125f;
    int last_track=-1;

    while(audio_running){
        if(audio_ch<0) break;
        if(reverb_reset){
            reverb_reset=0;
            memset(reverb_l,0,sizeof(reverb_l));
            memset(reverb_r,0,sizeof(reverb_r));
            memset(synth_phase,0,sizeof(synth_phase));
            memset(synth_freq,0,sizeof(synth_freq));
            memset(synth_vol,0,sizeof(synth_vol));
            reverb_pos=0; reverb_feedback=0.25f; reverb_mix=0.15f;
            step=0; step_timer=0.0f; last_track=-1;
            rng_state=12345; audio_sfx=0; audio_sfx_t=0.0f;
        }
        if(audio_track!=last_track){
            last_track=audio_track;
            step=0; step_timer=0.0f;
            memset(synth_phase,0,sizeof(synth_phase));
            memset(synth_freq,0,sizeof(synth_freq));
            memset(reverb_l,0,sizeof(reverb_l));
            memset(reverb_r,0,sizeof(reverb_r));
            reverb_pos=0;
        }
        if(audio_track==2){ reverb_feedback=0.30f; reverb_mix=0.18f; }
        else if(audio_track==3){ reverb_feedback=0.15f; reverb_mix=0.12f; }
        else if(audio_track==0){ reverb_feedback=0.28f; reverb_mix=0.16f; }
        else { reverb_feedback=0.25f; reverb_mix=0.15f; }

        for(int i=0;i<AUDIO_SAMPLES;i++){
            step_timer+=1.0f/(float)AUDIO_RATE;
            if(step_timer>=step_dur){
                step_timer-=step_dur;
                step=(step+1)%16;
                synth_freq[0]=track_step(audio_track,0,step);
                synth_freq[1]=track_step(audio_track,1,step);
                synth_freq[2]=track_step(audio_track,2,step);
                synth_freq[3]=track_step(audio_track,3,step);
                synth_wave[0]=0; synth_wave[1]=0; synth_wave[2]=2; synth_wave[3]=3;
                synth_vol[0]=0.15f; synth_vol[1]=0.10f; synth_vol[2]=0.12f; synth_vol[3]=0.08f;
            }
            float mixL=0.0f, mixR=0.0f;
            for(int c=0;c<4;c++){
                float s=synth_sample(c,synth_freq[c],synth_wave[c],&synth_phase[c]);
                float v=s*synth_vol[c];
                if(c==0){ mixL+=v*0.5f; mixR+=v*0.5f; }
                else if(c==1){ mixL+=v*0.35f; mixR+=v*0.65f; }
                else if(c==2){ mixL+=v*0.5f; mixR+=v*0.5f; }
                else if(c==3){ mixL+=v*0.65f; mixR+=v*0.35f; }
            }
            if(current_level==0){ float rn=synth_noise()*0.03f; mixL+=rn; mixR+=rn; }
            if(audio_sfx>0){
                float f=0,w=0,v=0.3f,pl=0.5f,pr=0.5f;
                switch(audio_sfx){
                    case 1: f=440; w=0; v=0.35f; break;
                    case 2: f=880; w=1; v=0.30f; pl=0.3f; pr=0.7f; break;
                    case 3: f=220; w=1; v=0.45f; pl=0.7f; pr=0.3f; break;
                    case 4: f=110; w=0; v=0.40f; break;
                    case 5: f=1200; w=2; v=0.10f; break;
                    case 6: f=660; w=0; v=0.35f; break;
                }
                float es=synth_sample(4,f,w,&synth_phase[4]);
                float env=1.0f-(audio_sfx_t/0.15f);
                if(env<0) env=0;
                float ev=es*v*env;
                mixL+=ev*pl; mixR+=ev*pr;
                audio_sfx_t+=1.0f/(float)AUDIO_RATE;
                if(audio_sfx_t>0.15f){ audio_sfx=0; audio_sfx_t=0; }
            }
            float revL,revR;
            reverb_process(mixL,mixR,&revL,&revR);
            mixL=revL; mixR=revR;
            if(mixL>1) mixL=1; if(mixL<-1) mixL=-1;
            if(mixR>1) mixR=1; if(mixR<-1) mixR=-1;
            buf[i*2+0]=(short)(mixL*32767.0f);
            buf[i*2+1]=(short)(mixR*32767.0f);
        }
        sceAudioOutOutput(audio_ch,buf);
    }
    return 0;
}

/* ---------- Text pass ---------- */
static vita2d_pgf* g_pgf=NULL;
static void draw_text_pass(void){
    if(!g_pgf) return;
    vita2d_start_drawing();
    vita2d_clear_screen();
    if(state==0){
        vita2d_pgf_draw_text(g_pgf,380,300,1.0f,0.9f,0.1f,0.1f,"BLOODBORNE");
        vita2d_pgf_draw_text(g_pgf,420,340,0.8f,0.7f,0.6f,0.5f,"DEMAKE");
        vita2d_pgf_draw_text(g_pgf,430,440,0.6f,1.0f,0.9f,0.8f,"PRESS X");
        if(has_save){
            vita2d_pgf_draw_text(g_pgf,360,480,0.6f,1.0f,0.9f,0.2f,"X = NEW");
            vita2d_pgf_draw_text(g_pgf,520,480,0.6f,0.2f,0.6f,1.0f,"TRI = CONTINUE");
        }
    }
    if(state==3){
        const char*name="BOSS";
        if(current_level==0) name="GASCOIGNE (YOUNG)";
        else if(current_level==1) name="FATHER GASCOIGNE";
        else name="MICOLASH";
        vita2d_pgf_draw_text(g_pgf,360,280,1.0f,0.95f,0.9f,0.9f,name);
    }
    if(paused) vita2d_pgf_draw_text(g_pgf,440,280,0.8f,0.95f,0.95f,0.95f,"PAUSED");
    if(state==2){
        vita2d_pgf_draw_text(g_pgf,380,280,1.0f,0.7f,0.2f,0.2f,"YOU DIED");
        vita2d_pgf_draw_text(g_pgf,430,330,0.6f,0.7f,0.5f,0.5f,"PRESS X");
    }
    if(state==4){
        vita2d_pgf_draw_text(g_pgf,340,260,1.0f,0.95f,0.85f,0.7f,"HUNTER'S DREAM");
        if(state_timer>3.0f) vita2d_pgf_draw_text(g_pgf,420,320,0.6f,0.9f,0.85f,0.7f,"PRESS X");
    }
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

/* ---------- main ---------- */
int main(void){
    vglInit(0x800000);
    vita2d_init();
    g_pgf=vita2d_load_default_pgf();
    gl_setup();
    reset();

    sceIoMkdir("ux0:data/bbdemake",0777);
    FILE* f=fopen("ux0:data/bbdemake/save.bin","rb");
    if(f){ has_save=1; fclose(f); }
    else has_save=0;
    current_level=0;

    audio_ch=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,AUDIO_SAMPLES,AUDIO_RATE,2);
    if(audio_ch>=0){
        audio_thread=sceKernelCreateThread("audio",audio_thread_func,0x10000100,0x4000,0,0,NULL);
        if(audio_thread>=0) sceKernelStartThread(audio_thread,0,NULL);
    }

    if(has_save){
        SceCtrlData m,mp;
        memset(&m,0,sizeof(m)); memset(&mp,0,sizeof(mp));
        for(;;){
            sceCtrlPeekBufferPositive(0,&m,1);
            if((m.buttons&SCE_CTRL_CROSS)&&!(mp.buttons&SCE_CTRL_CROSS)){
                current_level=0; echo=0; upgrade=0; insight=0; break;
            }
            if((m.buttons&SCE_CTRL_TRIANGLE)&&!(mp.buttons&SCE_CTRL_TRIANGLE)){
                FILE* f2=fopen("ux0:data/bbdemake/save.bin","rb");
                if(f2){
                    fread(&current_level,sizeof(int),1,f2);
                    fread(&echo,sizeof(int),1,f2);
                    fread(&upgrade,sizeof(int),1,f2);
                    fread(&insight,sizeof(int),1,f2);
                    fclose(f2);
                }
                spawn_level(); state=1; break;
            }
            mp=m;
            sceKernelDelayThread(16000);
        }
    } else {
        state=0;
    }

    SceCtrlData pad,prev;
    memset(&pad,0,sizeof(pad)); memset(&prev,0,sizeof(prev));
    uint32_t t0=sceKernelGetProcessTimeWide();

    for(;;){
        sceCtrlPeekBufferPositive(0,&pad,1);
        uint32_t t1=sceKernelGetProcessTimeWide();
        float dt=(t1-t0)/1000000.0f;
        t0=t1;
        if(dt>0.05f) dt=0.05f;

        update(dt,&pad,&prev);
        render();
        if(state==0||state==3||state==2||state==4||paused) draw_text_pass();

        if((pad.buttons&SCE_CTRL_START)&&(prev.buttons&SCE_CTRL_START)&&paused) break;
        prev=pad;
    }

    audio_running=0;
    if(audio_thread>=0) sceKernelWaitThreadEnd(audio_thread,NULL,1000000);
    if(audio_ch>=0) sceAudioOutReleasePort(audio_ch);
    if(g_pgf) vita2d_free_pgf(g_pgf);
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
/* ---------- Audio variables (final) ---------- */
#define AUDIO_RATE 44100
#define AUDIO_CHANNELS 2
#define AUDIO_SAMPLES 1024
#define REVERB_LEN 2048

static volatile int audio_running=1;
static int audio_ch=-1;
static SceUID audio_thread=-1;

static float synth_phase[5]={0,0,0,0,0};
static float synth_freq[5]={0,0,0,0,0};
static int   synth_wave[5]={0,0,0,0,0};
static float synth_vol[5]={0,0,0,0,0};

static float reverb_l[REVERB_LEN];
static float reverb_r[REVERB_LEN];
static int reverb_pos=0;
static float reverb_feedback=0.25f;
static float reverb_mix=0.15f;
static volatile int reverb_reset=0;
static float last_step_t=0;

#define NOTE_C2 65.41f
#define NOTE_D2 73.42f
#define NOTE_E2 82.41f
#define NOTE_F2 87.31f
#define NOTE_G2 98.00f
#define NOTE_A2 110.00f
#define NOTE_B2 123.47f
#define NOTE_C3 130.81f
#define NOTE_D3 146.83f
#define NOTE_E3 164.81f
#define NOTE_F3 174.61f
#define NOTE_G3 196.00f
#define NOTE_A3 220.00f
#define NOTE_B3 246.94f
#define NOTE_C4 261.63f
#define NOTE_D4 293.66f
#define NOTE_E4 329.63f
#define NOTE_F4 349.23f
#define NOTE_G4 392.00f
#define NOTE_A4 440.00f
#define NOTE_B4 493.88f
#define NOTE_C5 523.25f
#define NOTE_D5 587.33f
#define NOTE_E5 659.25f
