/*******************************************************************
  CPS511 A1 – Carnival Target Shoot (macOS / GLUT) – v10.5
  Jasmine Jawanda
  501109702
********************************************************************/
#include <cmath>
#include <vector>
#include <algorithm>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <iostream>   // for fallback beep

#define GL_SILENCE_DEPRECATION
#ifdef __APPLE__
  #include <OpenGL/gl.h>
  #include <OpenGL/glu.h>
  #include <GLUT/glut.h>
#else
  #include <GL/gl.h>
  #include <GL/glu.h>
  #include <GL/glut.h>
#endif

// ------------ Prototypes ------------
void init(int w, int h);
void display(void);
void reshape(int w, int h);
void keyboard(unsigned char key, int, int);
void specialKeys(int key, int, int);
void mouse(int button, int state, int x, int y);
void motion(int x, int y);
void timer(int);

// ------------ Lighting ------------
GLfloat model_ambient[]   = { 0.05f, 0.05f, 0.05f, 1.0f };
GLfloat light_position0[] = { -6.0f,  6.0f,  8.0f, 1.0f };
GLfloat light_position1[] = {  6.0f,  6.0f,  8.0f, 1.0f };
GLfloat light_diffuse[]   = {  1.0f,  1.0f,  1.0f, 1.0f };
GLfloat light_specular[]  = {  0.0f,  0.0f,  0.0f, 1.0f };

// ------------ Camera ------------
float camDist = 16.0f;
float camYaw  = 0.0f;
float camPitch= 15.0f;
int lastX=0,lastY=0; bool leftDown=false,rightDown=false;
static inline float clampf(float v,float lo,float hi){ return std::max(lo,std::min(v,hi)); }

// ------------ Booth / Track geometry ------------
const float L = -5.0f;
const float R =  5.0f;

const float TRACK_Y   =  2.3f;        // top path baseline (sine centerline)
const float ARC_RADIUS=  2.4f;        // quarter-circle radius
const float BOTTOM_Y  =  TRACK_Y - ARC_RADIUS;

const float TOP_BAR_Y = TRACK_Y + 1.8f + 0.55f;

float CURTAIN_TOP_Y = TOP_BAR_Y;
float CURTAIN_BOT_OFFSET = 0.35f;

const float BACK_Z   = -0.9f;
const float GROUND_Y = -2.8f;

// -------- Water (sine) --------
float WAVE_A = 0.38f;
float WAVE_K = 0.95f;
inline float waterY_at(float x){ return TRACK_Y + WAVE_A * std::sinf(WAVE_K * x); }
const float WATER_THICKNESS_Y = 0.55f;
inline float waterTopY_at(float x){ return waterY_at(x) + WATER_THICKNESS_Y; }

// ------------ Depth ordering ------------
const float WATER_FRONT_Z = 0.18f;
const float HIDER_Z       = 0.17f;
const float PANEL_DECOR_Z = 0.40f;    // pulled in front so title is clearly visible
const float DUCK_Z_TOP    = 0.19f;    // in front of water
const float DUCK_Z_UNDER  = -0.45f;   // behind panel when under

// ------------ Duck motion ------------
enum Phase { LR_TOP, DROP_RIGHT, RL_BOTTOM, RISE_LEFT };

// Each duck has its own phase / x / arc parameter
const int NUM_DUCKS = 5;
Phase duckPhase[NUM_DUCKS];
float duckTargetX[NUM_DUCKS];
float duckVertT[NUM_DUCKS];      // 0..1 for arc phases

// duck hit / fall state
bool  duckFallen[NUM_DUCKS];

float speed        = 2.0f;
float vertDuration = 0.85f;      // slower to make arc visible

// F-key flip state (extra tilt around X for all ducks together, optional)
float flipOffsetDeg = 0.0f;       // animated to −90 or back to 0
bool  flipAnimating = false;
float flipT = 0.0f;
float flipStart = 0.0f, flipEnd = 0.0f;
float flipDuration = 1.2f;

// ------------ Gun + bullets ------------
const float DEG2RAD = 3.1415926f / 180.0f;

// gun pivot (where your "hand" is)
const float gunPivotX = 0.0f;
const float gunPivotY = GROUND_Y + 2.0f;
const float gunPivotZ = 10.0f;

float gunYawDeg   = 0.0f;        // swivel left/right
float gunPitchDeg = -5.0f;       // slight downward

const float gunYawMin   = -35.0f;
const float gunYawMax   =  35.0f;
const float gunPitchMin = -25.0f;
const float gunPitchMax =  40.0f;

// bullets
struct Bullet {
    bool  active;
    float x,y,z;
    float vx,vy,vz;
};
const int MAX_BULLETS = 32;
Bullet bullets[MAX_BULLETS];

// helpers
static inline void fireBullet();

// ------------ Misc helpers ------------
static inline float smooth01(float x){ x=clampf(x,0.f,1.f); return x*x*(3-2*x); }
inline void color3f(float r,float g,float b){ glColor3f(r,g,b); }

// Forward declaration for custom duck reset
void resetDucksInitial();

// ===== helper: compute duck center for collision =====
void getDuckCenter(int idx, float &cx, float &cy, float &cz){
    Phase ph = duckPhase[idx];
    float x = duckTargetX[idx];
    float y = 0.0f;

    if (ph == LR_TOP){
        y  = waterTopY_at(x) + 0.02f;
        cz = DUCK_Z_TOP;
    }
    else if (ph == DROP_RIGHT){
        float t   = smooth01(duckVertT[idx]);
        float th  = (0.0f + 90.0f * t) * (3.1415926f/180.f);
        float cx0 = R - ARC_RADIUS, cy0 = TRACK_Y;
        x  = cx0 + ARC_RADIUS * std::cosf(th);
        y  = cy0 - ARC_RADIUS * std::sinf(th);
        cz = DUCK_Z_UNDER;
    }
    else if (ph == RL_BOTTOM){
        y  = BOTTOM_Y + 0.06f;
        cz = DUCK_Z_UNDER;
    }
    else { // RISE_LEFT
        float t   = smooth01(duckVertT[idx]);
        float th  = (90.0f - 90.0f * t) * (3.1415926f/180.f);
        float cx0 = L + ARC_RADIUS, cy0 = TRACK_Y;
        x  = cx0 - ARC_RADIUS * std::cosf(th);
        y  = cy0 - ARC_RADIUS * std::sinf(th);
        cz = DUCK_Z_UNDER;
    }
    cx = x;
    cy = y;
}

// ======================= Shader (ground-only – not used for texture now) =========================
static const char* kVS =
"#version 120\n"
"void main(){ gl_Position = ftransform(); }\n";
static const char* kFS =
"#version 120\n"
"uniform vec3 uColor;\n"
"void main(){ gl_FragColor = vec4(uColor,1.0); }\n";

GLuint groundProgram=0, groundVS=0, groundFS=0;
GLint  groundColorLoc = -1;
GLuint groundVBO=0;

// ======================= Shader (bullseye rings) ======================
static const char* kBullVS =
"#version 120\n"
"varying vec2 vPos;\n"
"void main(){\n"
"  gl_Position = ftransform();\n"
"  vPos = gl_Vertex.xy;\n"
"}\n";

static const char* kBullFS =
"#version 120\n"
"varying vec2 vPos;\n"
"void main(){\n"
"  float r = length(vPos);\n"
"  vec3 col;\n"
"  if      (r < 0.14)      col = vec3(1.0, 1.0, 1.0);\n"
"  else if (r < 0.24)      col = vec3(1.0, 0.0, 0.0);\n"
"  else if (r < 0.33)      col = vec3(1.0, 1.0, 1.0);\n"
"  else if (r < 0.42)      col = vec3(1.0, 0.0, 0.0);\n"
"  else if (r < 0.44)      col = vec3(0.0, 0.0, 0.0);\n"
"  else                    discard;\n"
"  gl_FragColor = vec4(col, 1.0);\n"
"}\n";

GLuint bullProgram=0, bullVS=0, bullFS=0;

// ------------ Shader helpers ------------
bool checkShader(GLuint obj, const char* label){
    GLint ok=GL_FALSE; glGetShaderiv(obj, GL_COMPILE_STATUS, &ok);
    if(!ok){
        GLint len=0; glGetShaderiv(obj, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len+1,0);
        glGetShaderInfoLog(obj, len, NULL, log.data());
        fprintf(stderr, "[Shader Compile Error %s]:\n%s\n", label, log.data());
        return false;
    }
    return true;
}
bool checkProgram(GLuint prog){
    GLint ok=GL_FALSE; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if(!ok){
        GLint len=0; glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len+1,0);
        glGetProgramInfoLog(prog, len, NULL, log.data());
        fprintf(stderr, "[Program Link Error]:\n%s\n", log.data());
        return false;
    }
    return true;
}
void buildGroundShader(){
    groundVS = glCreateShader(GL_VERTEX_SHADER);
    groundFS = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(groundVS, 1, &kVS, NULL);
    glShaderSource(groundFS, 1, &kFS, NULL);
    glCompileShader(groundVS);  checkShader(groundVS, "Ground VS");
    glCompileShader(groundFS);  checkShader(groundFS, "Ground FS");
    groundProgram = glCreateProgram();
    glAttachShader(groundProgram, groundVS);
    glAttachShader(groundProgram, groundFS);
    glLinkProgram(groundProgram); checkProgram(groundProgram);
    groundColorLoc = glGetUniformLocation(groundProgram, "uColor");
}

void buildBullseyeShader(){
    bullVS = glCreateShader(GL_VERTEX_SHADER);
    bullFS = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(bullVS, 1, &kBullVS, NULL);
    glShaderSource(bullFS, 1, &kBullFS, NULL);
    glCompileShader(bullVS);  checkShader(bullVS, "Bullseye VS");
    glCompileShader(bullFS);  checkShader(bullFS, "Bullseye FS");
    bullProgram = glCreateProgram();
    glAttachShader(bullProgram, bullVS);
    glAttachShader(bullProgram, bullFS);
    glLinkProgram(bullProgram); checkProgram(bullProgram);
}

void buildGroundVBO(){
    const float s = 30.f;
    struct V { float x,y,z; };
    V verts[6] = {
        {-s, GROUND_Y, -s},
        { s, GROUND_Y, -s},
        { s, GROUND_Y,  s},
        {-s, GROUND_Y, -s},
        { s, GROUND_Y,  s},
        {-s, GROUND_Y,  s},
    };
    glGenBuffers(1, &groundVBO);
    glBindBuffer(GL_ARRAY_BUFFER, groundVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// ------------- Texture objects -------------
GLuint groundTex = 0;
GLuint boothTex  = 0;

// helper to convert float[3] to unsigned char[3]
static void floatColorToU8(const float in[3], unsigned char out[3]){
    out[0] = (unsigned char)std::round(clampf(in[0],0.f,1.f)*255.0f);
    out[1] = (unsigned char)std::round(clampf(in[1],0.f,1.f)*255.0f);
    out[2] = (unsigned char)std::round(clampf(in[2],0.f,1.f)*255.0f);
}

// create checkerboard texture (used for ground)
void createCheckerTexture(GLuint &texID, int w, int h,
                          const float c0[3], const float c1[3],
                          int checkSize)
{
    std::vector<unsigned char> data(w*h*3);
    unsigned char C0[3], C1[3];
    floatColorToU8(c0, C0);
    floatColorToU8(c1, C1);

    for(int j=0;j<h;++j){
        for(int i=0;i<w;++i){
            int cx = i / checkSize;
            int cy = j / checkSize;
            bool use0 = ((cx + cy) % 2 == 0);
            unsigned char* p = &data[3*(j*w + i)];
            if(use0){
                p[0]=C0[0]; p[1]=C0[1]; p[2]=C0[2];
            }else{
                p[0]=C1[0]; p[1]=C1[1]; p[2]=C1[2];
            }
        }
    }

    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, data.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

// create vertical stripe texture (used for booth banner)
void createStripeTexture(GLuint &texID, int w, int h,
                         const float c0[3], const float c1[3],
                         int stripeWidth)
{
    std::vector<unsigned char> data(w*h*3);
    unsigned char C0[3], C1[3];
    floatColorToU8(c0, C0);
    floatColorToU8(c1, C1);

    for(int j=0;j<h;++j){
        for(int i=0;i<w;++i){
            int sx = i / stripeWidth;
            bool use0 = (sx % 2 == 0);
            unsigned char* p = &data[3*(j*w + i)];
            if(use0){
                p[0]=C0[0]; p[1]=C0[1]; p[2]=C0[2];
            }else{
                p[0]=C1[0]; p[1]=C1[1]; p[2]=C1[2];
            }
        }
    }

    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, data.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

// build all textures
void buildTextures(){
    // Ground: green checkerboard
    float g0[3] = {0.25f, 0.55f, 0.25f};
    float g1[3] = {0.12f, 0.30f, 0.12f};
    createCheckerTexture(groundTex, 128, 128, g0, g1, 8);

    // Booth banner: red/white stripes
    float b0[3] = {0.85f, 0.08f, 0.12f};
    float b1[3] = {1.00f, 1.00f, 1.00f};
    createStripeTexture(boothTex, 128, 64, b0, b1, 8);
}

// ------------- Textured ground quadmesh -------------
void drawGroundTextured(){
    if(groundTex == 0) return;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, groundTex);
    glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    color3f(1.0f, 1.0f, 1.0f);

    const int NX = 80;
    const int NZ = 80;
    const float s = 30.0f;
    const float x0 = -s, x1 = s;
    const float z0 = -s, z1 = s;
    const float dx = (x1 - x0) / NX;
    const float dz = (z1 - z0) / NZ;

    const float texRepeatX = 8.0f;
    const float texRepeatZ = 8.0f;

    for(int i=0;i<NX;++i){
        float xA = x0 + i*dx;
        float xB = x0 + (i+1)*dx;
        float sA = texRepeatX * (float)i / NX;
        float sB = texRepeatX * (float)(i+1) / NX;

        glBegin(GL_TRIANGLE_STRIP);
        for(int j=0;j<=NZ;++j){
            float z = z0 + j*dz;
            float t = texRepeatZ * (float)j / NZ;

            glTexCoord2f(sB, t);
            glVertex3f(xB, GROUND_Y, z);

            glTexCoord2f(sA, t);
            glVertex3f(xA, GROUND_Y, z);
        }
        glEnd();
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

// ---------- Flat, unlit GRAY panel ONLY between bars ----------
void drawBackPanelBetweenBars(){
    glDisable(GL_LIGHTING);
    color3f(0.40f, 0.40f, 0.40f);
    float x0 = L-1.4f, x1 = R+1.4f;
    float y0 = BOTTOM_Y;
    float y1 = TOP_BAR_Y;
    glBegin(GL_QUADS);
        glVertex3f(x0, y0, BACK_Z);
        glVertex3f(x1, y0, BACK_Z);
        glVertex3f(x1, y1, BACK_Z);
        glVertex3f(x0, y1, BACK_Z);
    glEnd();
    glEnable(GL_LIGHTING);
}

// Booth frame (white) + textured front banner
void drawBoothFrame(){
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);

    color3f(1.0f, 1.0f, 1.0f);
    const float postZ   = -0.6f;
    const float postW   = 0.30f;
    const float postD   = 1.0f;
    const float footY   = GROUND_Y + 0.9f;
    const float headY   = TOP_BAR_Y + 0.18f;
    const float postH   = (headY - footY);
    const float postCY  = (headY + footY)*0.5f;

    // side posts
    glPushMatrix(); glTranslatef(L-0.9f, postCY, postZ); glScalef(postW, postH, postD); glutSolidCube(1.0f); glPopMatrix();
    glPushMatrix(); glTranslatef(R+0.9f, postCY, postZ); glScalef(postW, postH, postD); glutSolidCube(1.0f); glPopMatrix();

    // top bar
    glPushMatrix(); glTranslatef(0.0f, TOP_BAR_Y, -0.7f); glScalef((R-L)+3.2f, 0.35f, 1.6f); glutSolidCube(1.0f); glPopMatrix();

    // lower bar behind ducks
    glPushMatrix(); glTranslatef(0.0f, BOTTOM_Y, -0.4f); glScalef((R-L)+2.2f, 0.18f, 0.8f); glutSolidCube(1.0f); glPopMatrix();

    // -------- Textured lower front banner of the booth --------
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, boothTex);
    glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    color3f(1.0f, 1.0f, 1.0f);

    const float bannerHeight = 0.60f;
    const float bannerYMid   = GROUND_Y + 0.9f;
    const float bannerYTop   = bannerYMid + 0.5f*bannerHeight;
    const float bannerYBot   = bannerYMid - 0.5f*bannerHeight;
    const float bannerZ      = -0.10f;
    const float bannerXLeft  = L - 1.6f;
    const float bannerXRight = R + 1.6f;

    glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(bannerXLeft,  bannerYBot, bannerZ);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(bannerXRight, bannerYBot, bannerZ);
        glTexCoord2f(1.0f, 1.0f); glVertex3f(bannerXRight, bannerYTop, bannerZ);
        glTexCoord2f(0.0f, 1.0f); glVertex3f(bannerXLeft,  bannerYTop, bannerZ);
    glEnd();

    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
}

// Red/White curtains
void drawCurtains(){
    const int PANELS = 18;
    float x0 = L-1.0f, x1 = R+1.0f;
    float width = (x1 - x0) / PANELS;

    glDisable(GL_LIGHTING);
    for(int i=0;i<PANELS;++i){
        bool red = (i % 2 == 0);
        if(red) color3f(0.85f, 0.08f, 0.12f);
        else    color3f(1.00f, 1.00f, 1.00f);

        float xL = x0 + i*width;
        float xR = xL + width;

        glBegin(GL_POLYGON);
            glVertex3f(xL, CURTAIN_TOP_Y, -0.75f);
            glVertex3f(xR, CURTAIN_TOP_Y, -0.75f);
            const int steps=6;
            for(int s=0;s<=steps;++s){
                float u = (float)s/steps;
                float x = xR - u*(xR-xL);
                float dip = 0.10f * (1.0f - std::cosf(3.14159f * u));
                float y  = CURTAIN_TOP_Y - CURTAIN_BOT_OFFSET - dip;
                glVertex3f(x, y, -0.75f);
            }
        glEnd();
    }
    glEnable(GL_LIGHTING);
}

// 3D water ribbon – solid light blue
void drawWater3D(){
    const int STEPS = 160;
    const float WATER_SIDE_PAD = 0.35f;
    float x0 = L - WATER_SIDE_PAD;
    float x1 = R + WATER_SIDE_PAD;
    float zF =  WATER_FRONT_Z;
    float zB = -0.18f;

    std::vector<float> xs(STEPS+1), yTop(STEPS+1);
    for(int i=0;i<=STEPS;++i){
        float u=(float)i/STEPS;
        xs[i]   = x0 + (x1-x0)*u;
        yTop[i] = waterTopY_at(xs[i]);
    }

    glDisable(GL_LIGHTING);
    color3f(0.60f, 0.80f, 1.00f);

    for(int i=0;i<STEPS;++i){
        glBegin(GL_QUADS); // front
            glVertex3f(xs[i],   TRACK_Y, zF);
            glVertex3f(xs[i],   yTop[i], zF);
            glVertex3f(xs[i+1], yTop[i+1], zF);
            glVertex3f(xs[i+1], TRACK_Y, zF);
        glEnd();
        glBegin(GL_QUADS); // back
            glVertex3f(xs[i+1], TRACK_Y, zB);
            glVertex3f(xs[i+1], yTop[i+1], zB);
            glVertex3f(xs[i],   yTop[i], zB);
            glVertex3f(xs[i],   TRACK_Y, zB);
        glEnd();
        glBegin(GL_QUADS); // top
            glVertex3f(xs[i],   yTop[i], zF);
            glVertex3f(xs[i],   yTop[i], zB);
            glVertex3f(xs[i+1], yTop[i+1], zB);
            glVertex3f(xs[i+1], yTop[i+1], zF);
        glEnd();
        glBegin(GL_QUADS); // bottom (at TRACK_Y)
            glVertex3f(xs[i+1], TRACK_Y, zF);
            glVertex3f(xs[i+1], TRACK_Y, zB);
            glVertex3f(xs[i],   TRACK_Y, zB);
            glVertex3f(xs[i],   TRACK_Y, zF);
        glEnd();
    }
    // end caps
    glBegin(GL_QUADS);
        glVertex3f(xs.front(), TRACK_Y, zF);
        glVertex3f(xs.front(), yTop.front(), zF);
        glVertex3f(xs.front(), yTop.front(), zB);
        glVertex3f(xs.front(), TRACK_Y, zB);
    glEnd();
    glBegin(GL_QUADS);
        glVertex3f(xs.back(), TRACK_Y, zB);
        glVertex3f(xs.back(), yTop.back(), zB);
        glVertex3f(xs.back(), yTop.back(), zF);
        glVertex3f(xs.back(), TRACK_Y, zF);
    glEnd();

    glEnable(GL_LIGHTING);
}

// ------------------- Under-water hider (single rectangle) --------------------
void drawUnderWaterHiders(){
    glDisable(GL_LIGHTING);
    color3f(1.0f, 1.0f, 1.0f);
    const float x0 = L - 1.0f;
    const float x1 = R + 1.0f;
    const float yTop = TRACK_Y - 0.02f;
    const float yBot = GROUND_Y + 0.90f + 0.02f;
    glBegin(GL_QUADS);
        glVertex3f(x0, yBot, HIDER_Z);
        glVertex3f(x1, yBot, HIDER_Z);
        glVertex3f(x1, yTop, HIDER_Z);
        glVertex3f(x0, yTop, HIDER_Z);
    glEnd();
    glEnable(GL_LIGHTING);
}

// --------- lower red/white flags under the water line ----------
void drawLowerFlags(){
    const int PANELS = 18;
    const float x0 = L - 1.0f;
    const float x1 = R + 1.0f;
    const float width = (x1 - x0) / PANELS;

    const float topY = TRACK_Y - 0.06f;
    const float drop = 0.16f;

    glDisable(GL_LIGHTING);
    for(int i=0;i<PANELS;++i){
        bool red = (i % 2 == 0);
        if(red) color3f(0.85f, 0.08f, 0.12f);
        else    color3f(1.00f, 1.00f, 1.00f);

        float xL = x0 + i*width;
        float xR = xL + width;

        glBegin(GL_POLYGON);
            glVertex3f(xL, topY, PANEL_DECOR_Z);
            glVertex3f(xR, topY, PANEL_DECOR_Z);
            const int steps = 6;
            for(int s=0; s<=steps; ++s){
                float u = (float)s/steps;
                float x = xR - u*(xR-xL);
                float y = topY - drop * (1.0f - std::cosf(3.14159f * u)) * 0.5f;
                glVertex3f(x, y, PANEL_DECOR_Z);
            }
        glEnd();
    }
    glEnable(GL_LIGHTING);
}

// ---------------- Bullseye disk (XY plane, facing +Z) via fragment shader ----
void drawBullseye(float scale=1.0f){
    glUseProgram(bullProgram);
    glDisable(GL_LIGHTING);

    glPushMatrix();
      glScalef(scale, scale, 1.0f);

      const int STEPS = 96;
      glBegin(GL_TRIANGLE_FAN);
        glVertex3f(0.0f, 0.0f, 0.0f); // center
        for(int i=0;i<=STEPS;++i){
            float ang = (2.0f * 3.1415926f * i) / STEPS;
            float x = std::cosf(ang);
            float y = std::sinf(ang);
            glVertex3f(x, y, 0.0f);
        }
      glEnd();
    glPopMatrix();

    glEnable(GL_LIGHTING);
    glUseProgram(0);
}

// ===== basic title helper: string width in stroke units =====
static float strokeStringWidth(const std::string& s, void* font){
    float w = 0.0f;
    for(char c: s){
        int ch = static_cast<unsigned char>(c);
        w += glutStrokeWidth(font, ch);
    }
    return w;
}

// ===== New, simpler title: 3D, always visible from front =====
void drawPanelTitleWithTargets(){
    const std::string msg = "SHOOT THE DUCK";
    void* FONT = GLUT_STROKE_ROMAN;

    // size + placement
    const float sx = 0.0070f;
    const float sy = 0.0070f;
    float strokeW = strokeStringWidth(msg, FONT);
    float worldW  = strokeW * sx;

    float baseY = BOTTOM_Y + 0.60f;               // vertical position on panel
    float z     = PANEL_DECOR_Z + 0.05f;          // in front of panel

    float xStart = -0.5f * worldW;                // centered over x=0

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_CURRENT_BIT);

    glDisable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);                      // normal depth behaviour
    glLineWidth(4.0f);

    color3f(0.85f, 0.08f, 0.12f);                 // bright red

    float penX = xStart;

    glPushMatrix();
      glTranslatef(0.0f, baseY, z);
      for(size_t i=0;i<msg.size();++i){
          char c = msg[i];
          int ch = static_cast<unsigned char>(c);
          float chStrokeW = glutStrokeWidth(FONT, ch);
          float chWorldW  = chStrokeW * sx;

          glPushMatrix();
            glTranslatef(penX, 0.0f, 0.0f);
            glScalef(sx, sy, 1.0f);
            glutStrokeCharacter(FONT, c);
          glPopMatrix();

          penX += chWorldW;
      }
    glPopMatrix();

    glPopAttrib();
}

// ---------------- Rubber duck (yellow) + FRONT bullseye ----------------
void drawRubberDuck(){
    const float THICKNESS = 0.18f; // small Z thickness for the whole duck

    glDisable(GL_LIGHTING);

    glPushMatrix();
    glScalef(1.0f, 1.0f, THICKNESS);

    // --- Body ---
    color3f(1.0f, 0.92f, 0.10f);
    glPushMatrix();
        glScalef(1.25f, 0.88f, 1.0f);
        glutSolidSphere(0.50f, 28, 24);
    glPopMatrix();

    // --- Head + beak + eyes ---
    glPushMatrix();
        glTranslatef(0.46f, 0.32f, 0.0f);
        glutSolidSphere(0.26f, 24, 20);

        // Beak
        color3f(1.0f, 0.56f, 0.10f);
        glPushMatrix();
            glTranslatef(0.24f, -0.02f, 0.0f);
            glRotatef(90.f, 0, 1, 0);
            glScalef(0.80f, 0.80f, 0.80f);
            glutSolidCone(0.12f, 0.28f, 18, 2);
        glPopMatrix();

        // Eyes
        color3f(0.0f, 0.0f, 0.0f);
        glPushMatrix();
            glTranslatef(0.09f, 0.07f,  0.18f);
            glutSolidSphere(0.05f, 10, 8);
        glPopMatrix();
        glPushMatrix();
            glTranslatef(0.09f, 0.07f, -0.18f);
            glutSolidSphere(0.05f, 10, 8);
        glPopMatrix();
    glPopMatrix();

    // --- Tail / wings ---
    color3f(1.0f, 0.92f, 0.10f);
    glPushMatrix();
        glTranslatef(-0.48f, 0.10f, 0.0f);
        glRotatef(38.f, 0, 0, 1);
        glScalef(0.26f, 0.08f, 0.28f);
        glutSolidCube(1.0f);
    glPopMatrix();

    glPushMatrix();
        glTranslatef(-0.08f, 0.05f,  0.36f);
        glScalef(0.36f, 0.06f, 0.22f);
        glutSolidCube(1.0f);
    glPopMatrix();

    glPushMatrix();
        glTranslatef(-0.08f, 0.05f, -0.36f);
        glScalef(0.36f, 0.06f, 0.22f);
        glutSolidCube(1.0f);
    glPopMatrix();

    // --- Chest bullseye target (shader-based) ---
    glPushMatrix();
        glTranslatef(0.05f, 0.08f, 0.53f);
        drawBullseye(0.70f);
    glPopMatrix();

    glPopMatrix(); // end global flatten

    glEnable(GL_LIGHTING);
}

// ============ draw one duck instance by index ============
void drawDuckInstance(int idx){
    Phase ph = duckPhase[idx];
    float x   = 0.0f;
    float y   = 0.0f;
    float pathPitchDeg = 0.0f;

    glPushMatrix();

    if (ph == LR_TOP){
        x = duckTargetX[idx];
        y = waterTopY_at(x) + 0.02f;
        glTranslatef(x, y, DUCK_Z_TOP);

        float bob = 0.04f * std::sinf(2.2f * x + 1.7f);
        glTranslatef(0.0f, bob, 0.0f);
        glRotatef(3.0f * std::sinf(1.3f * x), 0,0,1);

        pathPitchDeg = 0.0f;
    }
    else if (ph == DROP_RIGHT){
        float t   = smooth01(duckVertT[idx]);
        float th  = (0.0f + 90.0f * t) * (3.1415926f/180.f);
        float cx  = R - ARC_RADIUS, cy = TRACK_Y;
        x   = cx + ARC_RADIUS * std::cosf(th);
        y   = cy - ARC_RADIUS * std::sinf(th);
        glTranslatef(x, y, DUCK_Z_UNDER);

        pathPitchDeg = 180.0f * t;
    }
    else if (ph == RL_BOTTOM){
        x = duckTargetX[idx];
        y = BOTTOM_Y + 0.06f;
        glTranslatef(x, y, DUCK_Z_UNDER);
        pathPitchDeg = 180.0f;
    }
    else if (ph == RISE_LEFT){
        float t   = smooth01(duckVertT[idx]);
        float th  = (90.0f - 90.0f * t) * (3.1415926f/180.f);
        float cx  = L + ARC_RADIUS, cy = TRACK_Y;
        x  = cx - ARC_RADIUS * std::cosf(th);
        y  = cy - ARC_RADIUS * std::sinf(th);
        glTranslatef(x, y, DUCK_Z_UNDER);

        pathPitchDeg = 180.0f * (1.0f - t);
    }

    // Path pitch + global flip
    glRotatef(pathPitchDeg + flipOffsetDeg, 1,0,0);

    // If this duck has been hit, topple it sideways
    if (duckFallen[idx]){
        glRotatef(-90.0f, 0,0,1);
    }

    drawRubberDuck();
    glPopMatrix();
}

// ----- Gun model -----
void drawGun(){
    glPushMatrix();
      glTranslatef(gunPivotX, gunPivotY, gunPivotZ);
      glRotatef(-gunYawDeg,   0,1,0);
      glRotatef(gunPitchDeg, 1,0,0);

      // make the gun a bit bigger
      glScalef(1.3f, 1.3f, 1.3f);

      glEnable(GL_LIGHTING);
      glEnable(GL_COLOR_MATERIAL);

      // main body
      color3f(0.25f, 0.25f, 0.28f);
      glPushMatrix();
        glTranslatef(0.0f, 0.02f, -0.45f);
        glScalef(0.40f, 0.20f, 1.10f);
        glutSolidCube(1.0f);
      glPopMatrix();

      // muzzle block
      color3f(0.80f, 0.80f, 0.82f);
      glPushMatrix();
        glTranslatef(0.0f, 0.04f, -1.0f);
        glScalef(0.24f, 0.18f, 0.30f);
        glutSolidCube(1.0f);
      glPopMatrix();

      // handle
      color3f(0.18f, 0.18f, 0.20f);
      glPushMatrix();
        glTranslatef(0.0f, -0.20f, 0.10f);
        glRotatef(-15.0f, 1,0,0);
        glScalef(0.24f, 0.32f, 0.22f);
        glutSolidCube(1.0f);
      glPopMatrix();

      // simple sight on top
      color3f(0.90f, 0.10f, 0.10f);
      glPushMatrix();
        glTranslatef(0.0f, 0.18f, -0.40f);
        glScalef(0.10f, 0.08f, 0.20f);
        glutSolidCube(1.0f);
      glPopMatrix();

    glPopMatrix();
}

// ===== unified helper: muzzle ray (start + direction) =====
void getGunMuzzleRay(float &sx,float &sy,float &sz, float &dx,float &dy,float &dz){
    float yawRad   = gunYawDeg   * DEG2RAD;
    float pitchRad = gunPitchDeg * DEG2RAD;

    // forward vector: start from (0,0,-1), pitch around X, then yaw around Y
    float cp = std::cos(pitchRad);
    float sp = std::sin(pitchRad);
    float cyLocal = std::cos(yawRad);
    float syLocal = std::sin(yawRad);

    dx =  syLocal * cp;   // horizontal
    dy =  sp;             // vertical (positive pitch = up)
    dz = -cyLocal * cp;   // mostly toward negative Z

    const float muzzleOffset = 1.1f;
    sx = gunPivotX + dx * muzzleOffset;
    sy = gunPivotY + 0.05f + dy * muzzleOffset;
    sz = gunPivotZ + dz * muzzleOffset;
}

// ----- Laser sight from gun muzzle -----
void drawLaserSight(){
    float sx,sy,sz, fx,fy,fz;
    getGunMuzzleRay(sx,sy,sz,fx,fy,fz);

    const float maxLen = 40.0f;

    // Clamp laser so it doesn't go through the back panel or ground
    float useLen = maxLen;

    // intersect with back panel z = BACK_Z (if pointing toward negative Z)
    if (fz < 0.0f){
        float tBack = (BACK_Z - sz) / fz;
        if (tBack > 0.0f && tBack < useLen){
            useLen = tBack;
        }
    }
    // intersect with ground y = GROUND_Y (if pointing downward)
    if (fy < 0.0f){
        float tGround = (GROUND_Y - sy) / fy;
        if (tGround > 0.0f && tGround < useLen){
            useLen = tGround;
        }
    }

    float ex = sx + fx * useLen;
    float ey = sy + fy * useLen;
    float ez = sz + fz * useLen;

    glDisable(GL_LIGHTING);
    glLineWidth(3.0f);
    color3f(1.0f, 0.0f, 0.0f);  // bright red laser

    glBegin(GL_LINES);
        glVertex3f(sx, sy, sz);
        glVertex3f(ex, ey, ez);
    glEnd();

    glEnable(GL_LIGHTING);
}

// ----- Bullets -----
void drawBullets(){
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    color3f(1.0f, 0.95f, 0.20f);

    for(int i=0;i<MAX_BULLETS;++i){
        if(!bullets[i].active) continue;
        glPushMatrix();
          glTranslatef(bullets[i].x, bullets[i].y, bullets[i].z);
          glutSolidSphere(0.14f, 10, 8);
        glPopMatrix();
    }
}

// ===== Sound helper: play doink on duck hit =====
void playDoink(){
#ifdef __APPLE__
    // Use a built-in macOS system sound (change Pop.aiff to another if you like)
    std::system("afplay /System/Library/Sounds/Pop.aiff &");
#else
    // Fallback: simple terminal beep
    std::cout << '\a' << std::flush;
#endif
}

static inline void fireBullet(){
    float sx,sy,sz, fx,fy,fz;
    getGunMuzzleRay(sx,sy,sz,fx,fy,fz);

    const float bulletSpeed = 22.0f;

    for(int i=0;i<MAX_BULLETS;++i){
        if(!bullets[i].active){
            bullets[i].active = true;
            bullets[i].x = sx; bullets[i].y = sy; bullets[i].z = sz;
            bullets[i].vx = fx * bulletSpeed;
            bullets[i].vy = fy * bulletSpeed;
            bullets[i].vz = fz * bulletSpeed;
            break;
        }
    }
}

// Apply camera
void applyCamera(){
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0, 0, -camDist);
    glRotatef(camPitch, 1,0,0);
    glRotatef(camYaw,   0,1,0);
}

// ------------ Custom initial duck layout ------------
// 3 ducks on top path, 2 ducks underneath, all spaced further apart
void resetDucksInitial(){
    const float spacing = 2.5f;  // wider spacing → -5, -2.5, 0, 2.5, 5

    for(int i = 0; i < NUM_DUCKS; ++i){
        duckVertT[i]   = 0.0f;
        duckFallen[i]  = false;
    }

    int topIdx[3] = {0, 2, 4};
    for(int k = 0; k < 3; ++k){
        int i = topIdx[k];
        duckPhase[i]   = LR_TOP;
        duckTargetX[i] = L + i * spacing;
    }

    int bottomIdx[2] = {1, 3};
    for(int k = 0; k < 2; ++k){
        int i = bottomIdx[k];
        duckPhase[i]   = RL_BOTTOM;
        duckTargetX[i] = L + i * spacing;
    }
}

// ------------ GLUT hooks ------------
void init(int w, int h){
    glClearColor(0.40f, 0.65f, 1.00f, 1.0f);
    glViewport(0,0,(GLsizei)w,(GLsizei)h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60.0, (double)w/(double)h, 0.1, 80.0);
    glMatrixMode(GL_MODELVIEW);

    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, model_ambient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE,  light_diffuse);
    glLightfv(GL_LIGHT0, GL_SPECULAR, light_specular);
    glLightfv(GL_LIGHT0, GL_POSITION, light_position0);
    glLightfv(GL_LIGHT1, GL_DIFFUSE,  light_diffuse);
    glLightfv(GL_LIGHT1, GL_SPECULAR, light_specular);
    glLightfv(GL_LIGHT1, GL_POSITION, light_position1);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);
    glEnable(GL_DEPTH_TEST);
    glShadeModel(GL_SMOOTH);

    buildGroundShader();
    buildGroundVBO();
    buildBullseyeShader();
    buildTextures();

    resetDucksInitial();

    for(int i=0;i<MAX_BULLETS;++i) bullets[i].active = false;
}

void display(void){
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    applyCamera();

    drawGroundTextured();
    drawBoothFrame();
    drawBackPanelBetweenBars();
    drawCurtains();
    drawWater3D();
    drawUnderWaterHiders();
    drawLowerFlags();

    for(int i = 0; i < NUM_DUCKS; ++i){
        drawDuckInstance(i);
    }

    drawBullets();
    drawGun();
    drawLaserSight();   // laser after gun

    // Draw title LAST so it’s on top of the booth panel
    drawPanelTitleWithTargets();

    glutSwapBuffers();
}

void reshape(int w, int h){
    if (h==0) h=1;
    glViewport(0,0,(GLsizei)w,(GLsizei)h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60.0, (double)w/(double)h, 0.1, 80.0);
    glMatrixMode(GL_MODELVIEW);
}

// -------- Keyboard: gun motion, shooting, F flip, reset --------
void keyboard(unsigned char key, int, int){
    if (key==27) exit(0);

    // WASD controls gun
    if (key=='a' || key=='A'){
        gunYawDeg = clampf(gunYawDeg - 2.5f, gunYawMin, gunYawMax);
    }
    if (key=='d' || key=='D'){
        gunYawDeg = clampf(gunYawDeg + 2.5f, gunYawMin, gunYawMax);
    }
    if (key=='w' || key=='W'){
        gunPitchDeg = clampf(gunPitchDeg + 2.0f, gunPitchMin, gunPitchMax);
    }
    if (key=='s' || key=='S'){
        gunPitchDeg = clampf(gunPitchDeg - 2.0f, gunPitchMin, gunPitchMax);
    }

    if (key==' '){
        fireBullet();
    }

    if ((key=='f' || key=='F') && !flipAnimating && flipOffsetDeg==0.0f){
        flipAnimating = true;
        flipT = 0.0f;
        flipStart = 0.0f;
        flipEnd   = -90.0f;
    }

    if (key=='r' || key=='R'){
        resetDucksInitial();
        flipAnimating  = false;
        flipT          = 0.0f;
        flipOffsetDeg  = 0.0f;

        gunYawDeg   = 0.0f;
        gunPitchDeg = -5.0f;
        for(int i=0;i<MAX_BULLETS;++i) bullets[i].active = false;
    }

    glutPostRedisplay();
}

// -------- Arrow keys: aim the gun (left/right/up/down) --------
void specialKeys(int key, int, int){
    if (key==GLUT_KEY_LEFT){
        gunYawDeg = clampf(gunYawDeg - 2.5f, gunYawMin, gunYawMax);
    }
    if (key==GLUT_KEY_RIGHT){
        gunYawDeg = clampf(gunYawDeg + 2.5f, gunYawMin, gunYawMax);
    }
    if (key==GLUT_KEY_UP){
        gunPitchDeg = clampf(gunPitchDeg + 2.0f, gunPitchMin, gunPitchMax);
    }
    if (key==GLUT_KEY_DOWN){
        gunPitchDeg = clampf(gunPitchDeg - 2.0f, gunPitchMin, gunPitchMax);
    }
    glutPostRedisplay();
}

void mouse(int button, int state, int x, int y){
    if (button==GLUT_LEFT_BUTTON)  leftDown  = (state==GLUT_DOWN);
    if (button==GLUT_RIGHT_BUTTON) rightDown = (state==GLUT_DOWN);
    lastX=x; lastY=y;
}

void motion(int x, int y){
    int dx=x-lastX, dy=y-lastY; lastX=x; lastY=y;
    if (leftDown){
        camYaw += dx*0.35f;
        camPitch = clampf(camPitch - dy*0.25f, -10.0f, 60.0f);
        glutPostRedisplay();
    }
    if (rightDown){
        camDist = clampf(camDist + dy*0.05f, 8.0f, 26.0f);
        glutPostRedisplay();
    }
}

void timer(int){
    static int last = glutGet(GLUT_ELAPSED_TIME);
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (now-last)/1000.0f; if(dt<0.0001f) dt=0.0001f; last=now;

    if (flipAnimating){
        flipT = clampf(flipT + dt/flipDuration, 0.f, 1.f);
        float u = smooth01(flipT);
        flipOffsetDeg = flipStart + (flipEnd - flipStart) * u;
        if (flipT>=1.0f) flipAnimating=false;
    }

    // update duck motion (fallen ducks KEEP MOVING; they’re just visually toppled)
    for(int i=0;i<NUM_DUCKS;++i){
        Phase &ph   = duckPhase[i];
        float &x    = duckTargetX[i];
        float &vt   = duckVertT[i];

        switch(ph){
            case LR_TOP:
                x += speed*dt;
                if (x>=R){
                    x = R;
                    ph = DROP_RIGHT;
                    vt = 0.0f;
                    duckFallen[i] = false;
                }
                break;

            case DROP_RIGHT:
                vt += dt/vertDuration;
                if (vt>=1.0f){ vt=1.0f; ph=RL_BOTTOM; x=R; }
                break;

            case RL_BOTTOM:
                x -= speed*dt;
                if (x<=L){
                    x = L;
                    ph = RISE_LEFT;
                    vt = 0.0f;
                    duckFallen[i] = false;
                }
                break;

            case RISE_LEFT:
                vt += dt/vertDuration;
                if (vt>=1.0f){ vt=1.0f; ph=LR_TOP; x=L; }
                break;
        }
    }

    // update bullets + collision with ducks + back panel
    const float duckHitRadius = 0.8f;   // slightly larger to make hits easier
    for(int i=0;i<MAX_BULLETS;++i){
        if(!bullets[i].active) continue;

        bullets[i].x += bullets[i].vx * dt;
        bullets[i].y += bullets[i].vy * dt;
        bullets[i].z += bullets[i].vz * dt;

        bool deactivate = false;

        // 1) Out-of-bounds check
        if (bullets[i].y < GROUND_Y-1.0f ||
            std::fabs(bullets[i].x) > 40.0f ||
            std::fabs(bullets[i].z) > 40.0f)
        {
            deactivate = true;
        }

        // 2) Hit the back gray panel (z <= BACK_Z ⇒ stop the ball)
        if (!deactivate){
            if (bullets[i].z <= BACK_Z){
                deactivate = true;
            }
        }

        // 3) Collision with ducks
        if (!deactivate){
            for(int d=0; d<NUM_DUCKS; ++d){
                if (duckFallen[d]) continue;

                float cx,cy,cz;
                getDuckCenter(d, cx,cy,cz);

                float dx = bullets[i].x - cx;
                float dy = bullets[i].y - cy;
                float dz = bullets[i].z - cz;
                float dist2 = dx*dx + dy*dy + dz*dz;

                if (dist2 <= duckHitRadius * duckHitRadius){
                    duckFallen[d] = true;
                    deactivate    = true;

                    // >>> PLAY DOINK WHEN DUCK IS HIT <<<
                    playDoink();

                    break;
                }
            }
        }

        if (deactivate){
            bullets[i].active = false;
        }
    }

    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);
}

int main(int argc,char** argv){
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(1200, 760);
    glutInitWindowPosition(60, 60);
    glutCreateWindow("CPS511 A1 v10.5 – Textures + Gun + Bullets + Laser + Shader Bullseye + Collisions + Sound");

    init(1200, 760);
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeys);
    glutMouseFunc(mouse);
    glutMotionFunc(motion);
    glutTimerFunc(16, timer, 0);

    glutMainLoop();
    return 0;
}

