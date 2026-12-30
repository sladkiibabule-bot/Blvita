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
