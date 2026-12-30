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
