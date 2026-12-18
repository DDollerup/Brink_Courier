#include "mesh.h"
#include "mining.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PIXELS=SCENE_WIDTH*SCENE_HEIGHT, MAX_POINTS=8192, MAX_FACES=16384 };
enum { TRAFFIC_GRID=4, TRAFFIC_CELLS=TRAFFIC_GRID*TRAFFIC_GRID*TRAFFIC_GRID };
enum { TRAFFIC_LOD_DIAMETER=16, FREIGHTER_LOD_DIAMETER=20 };
static const float near_plane=8;
static const char *names[MESH_COUNT]={"cutter","raider","barge","station","cache","beacon",
                                      "pulse","needle","kite","planet","moon","station_core","tug","lighter",
                                      "cruise_gate","jump_gate","cinder_works","lark_prospector","mule_excavator",
                                      "survey_laser","deep_cut_laser","shipyard_bay","line_freighter",
                                      "ore_shuttle","dock_tender","bellwether_array","kiln_depot",
                                      "yard_lorry","freight_trailer","pod_rivet","pod_halcyon","pod_thread"};

typedef struct { uint16_t index[3]; int8_t normal[3]; uint8_t rgb[3]; } Face;
typedef struct {
    Vec *points;
    Face *faces;
    unsigned count,face_count;
    float radius;
    Vec bounds_center,bounds_half;
} Mesh;
typedef struct { float x,y,z; } Projected;
typedef struct { Vec view; Projected screen; } Vertex;

typedef struct { Vec direction; uint32_t color; } SkyStar;

struct MeshScene {
    Mesh meshes[MESH_COUNT];
    Mesh traffic_lod[DOCK_TENDER_MESH-LINE_FREIGHTER_MESH+1];
    Vertex *vertices;
    uint32_t *sky;
    uint32_t *sky_cache;
    SkyStar *stars;
    unsigned sky_size,star_count;
    Camera cached_camera;
    Lens cached_lens;
    bool sky_cached;
    uint32_t *port_runs;
    unsigned port_offset[PORT_FRAMES+1];
    uint32_t color[PIXELS];
    float depth[PIXELS];
};

static uint32_t little(const unsigned char *p, unsigned bytes) {
    uint32_t value=0;
    for (unsigned i=0;i<bytes;i++) value|=(uint32_t)p[i]<<(8*i);
    return value;
}

static float coefficient(const unsigned char *p) {
    uint32_t bits=little(p,4);
    float number;
    memcpy(&number,&bits,4);
    return number;
}

static bool load_mesh(FILE *file, Mesh *mesh, const char *name) {
    unsigned char header[20];
    if (fread(header,1,20,file)!=20 ||
        strncmp((const char *)header,name,16)!=0) return false;
    mesh->count=little(header+16,2);
    mesh->face_count=little(header+18,2);
    if (!mesh->count || mesh->count>MAX_POINTS ||
        !mesh->face_count || mesh->face_count>MAX_FACES) return false;
    mesh->points=calloc(mesh->count,sizeof(*mesh->points));
    mesh->faces=calloc(mesh->face_count,sizeof(*mesh->faces));
    if (!mesh->points || !mesh->faces) return false;
    unsigned char bytes[12];
    float radius_squared=0;
    Vec low=vec(INFINITY,INFINITY,INFINITY),high=vec(-INFINITY,-INFINITY,-INFINITY);
    for (unsigned i=0;i<mesh->count;i++) {
        if (fread(bytes,1,12,file)!=12) return false;
        Vec p=vec(coefficient(bytes),coefficient(bytes+4),coefficient(bytes+8));
        float distance=dot(p,p);
        if (!isfinite(distance) || distance>1e8f) return false;
        mesh->points[i]=p;
        low=vec(fminf(low.x,p.x),fminf(low.y,p.y),fminf(low.z,p.z));
        high=vec(fmaxf(high.x,p.x),fmaxf(high.y,p.y),fmaxf(high.z,p.z));
        if (distance>radius_squared) radius_squared=distance;
    }
    mesh->radius=sqrtf(radius_squared);
    mesh->bounds_center=scale(add(low,high),.5f);
    mesh->bounds_half=scale(sub(high,low),.5f);
    for (unsigned i=0;i<mesh->face_count;i++) {
        if (fread(bytes,1,12,file)!=12) return false;
        Face *face=&mesh->faces[i];
        for (int j=0;j<3;j++) {
            face->index[j]=little(bytes+2*j,2);
            if (face->index[j]>=mesh->count) return false;
        }
        memcpy(face->normal,bytes+6,3);
        memcpy(face->rgb,bytes+9,3);
    }
    return true;
}

static unsigned traffic_cell(Vec point,Vec low,Vec scale_to_grid) {
    Vec p=sub(point,low);
    unsigned x=(unsigned)clamp(p.x*scale_to_grid.x+.5f,0,TRAFFIC_GRID-1);
    unsigned y=(unsigned)clamp(p.y*scale_to_grid.y+.5f,0,TRAFFIC_GRID-1);
    unsigned z=(unsigned)clamp(p.z*scale_to_grid.z+.5f,0,TRAFFIC_GRID-1);
    return x+TRAFFIC_GRID*(y+TRAFFIC_GRID*z);
}

static void build_traffic_lod(Mesh *lod,const Mesh *source,MeshId id) {
    Vec half=source->bounds_half;
    Vec low=sub(source->bounds_center,half);
    // Sample all three axes independently so a wide, shallow hull keeps its height.
    float steps=(TRAFFIC_GRID-1)*.5f;
    Vec scale_to_grid=vec(steps/fmaxf(half.x,.001f),steps/fmaxf(half.y,.001f),
                          steps/fmaxf(half.z,.001f));
    Vec sums[TRAFFIC_CELLS]={0};
    unsigned counts[TRAFFIC_CELLS]={0};
    uint16_t indices[TRAFFIC_CELLS]={0};
    for (unsigned i=0;i<source->count;i++) {
        Vec p=source->points[i];
        unsigned cell=traffic_cell(p,low,scale_to_grid);
        sums[cell]=add(sums[cell],p);
        counts[cell]++;
    }

    bool ore_shuttle=id==ORE_SHUTTLE_MESH;
    lod->points=calloc(TRAFFIC_CELLS+(ore_shuttle ? source->count : 0),sizeof(*lod->points));
    lod->faces=calloc(source->face_count,sizeof(*lod->faces));
    if (!lod->points || !lod->faces) return;
    for (unsigned cell=0;cell<TRAFFIC_CELLS;cell++) {
        if (!counts[cell]) continue;
        indices[cell]=lod->count++;
        lod->points[indices[cell]]=scale(sums[cell],1.f/counts[cell]);
    }

    unsigned cover_start=lod->count;
    static const uint8_t hopper_cover[]={239,183,106};
    // Merge geometry from the packed Solid Craft hull. Keep winding and the
    // source material, dropping collapsed faces and same-facing duplicates.
    for (unsigned i=0;i<source->face_count;i++) {
        Face face=source->faces[i];
        // The narrow Hopper_cover's top and bottom share cluster cells.
        // Preserve its original corners and lighting in the simplified hull.
        bool cover=ore_shuttle && !memcmp(face.rgb,hopper_cover,sizeof(hopper_cover));
        uint16_t corner[3];
        unsigned first=0;
        for (unsigned j=0;j<3;j++) {
            Vec p=source->points[face.index[j]];
            if (cover) {
                unsigned vertex=cover_start;
                while (vertex<lod->count && memcmp(&lod->points[vertex],&p,sizeof(p))) vertex++;
                if (vertex==lod->count) lod->points[lod->count++]=p;
                corner[j]=vertex;
            } else {
                unsigned cell=traffic_cell(p,low,scale_to_grid);
                corner[j]=indices[cell];
            }
            if (corner[j]<corner[first]) first=j;
        }
        if (corner[0]==corner[1] || corner[1]==corner[2] || corner[2]==corner[0]) continue;
        for (unsigned j=0;j<3;j++) face.index[j]=corner[(first+j)%3];
        unsigned j=0;
        while (j<lod->face_count && memcmp(lod->faces[j].index,face.index,sizeof(face.index))) j++;
        if (j==lod->face_count) lod->faces[lod->face_count++]=face;
    }
}

MeshScene *mesh_scene_open(const char *path) {
    FILE *file=fopen(path,"rb");
    if (!file) return NULL;
    MeshScene *scene=calloc(1,sizeof(*scene));
    unsigned char header[8];
    bool good=scene && fread(header,1,8,file)==8 && !memcmp(header,"BCM1",4)
                    && little(header+4,4)==MESH_COUNT;
    unsigned largest=0;
    for (int i=0;good && i<MESH_COUNT;i++) {
        good=load_mesh(file,&scene->meshes[i],names[i]);
        if (scene->meshes[i].count>largest) largest=scene->meshes[i].count;
    }
    if (good && fgetc(file)==EOF) {
        for (unsigned id=LINE_FREIGHTER_MESH;id<=DOCK_TENDER_MESH;id++) {
            Mesh *lod=&scene->traffic_lod[id-LINE_FREIGHTER_MESH];
            build_traffic_lod(lod,&scene->meshes[id],id);
            if (lod->count>largest) largest=lod->count;
        }
        scene->vertices=calloc(largest,sizeof(*scene->vertices));
    }
    fclose(file);
    if (scene && scene->vertices) return scene;
    mesh_scene_close(scene);
    return NULL;
}

void mesh_scene_close(MeshScene *scene) {
    if (!scene) return;
    for (int i=0;i<MESH_COUNT;i++) {
        free(scene->meshes[i].points);
        free(scene->meshes[i].faces);
    }
    for (unsigned i=0;i<sizeof(scene->traffic_lod)/sizeof(*scene->traffic_lod);i++) {
        free(scene->traffic_lod[i].points);
        free(scene->traffic_lod[i].faces);
    }
    free(scene->port_runs);
    free(scene->vertices);
    free(scene->sky);
    free(scene->sky_cache);
    free(scene->stars);
    free(scene);
}

// The station and sky use the same camera path every time. Each opaque
// run stores RGB plus a length minus one in the otherwise unused alpha byte.
bool mesh_load_port_frames(MeshScene *scene,const char *path) {
    FILE *f=fopen(path,"rb");
    if (!f) return false;
    uint32_t header[3];
    bool ok=fread(header,sizeof(header),1,f)==1 && header[0]==0x314b4344 &&
            header[1]==PORT_FRAMES && header[2]>0 && header[2]<=4194304;
    uint32_t *runs=ok ? malloc(header[2]*sizeof(*runs)) : NULL;
    ok=runs && fread(runs,sizeof(*runs),header[2],f)==header[2] && fgetc(f)==EOF;
    fclose(f);
    unsigned offsets[PORT_FRAMES+1]={0},index=0;
    for (unsigned frame=0;ok && frame<PORT_FRAMES;frame++) {
        unsigned pixels=0;
        while (pixels<PIXELS && index<header[2]) pixels+=1+(runs[index++]>>24);
        ok=pixels==PIXELS;
        offsets[frame+1]=index;
    }
    if (!ok || index!=header[2]) { free(runs); return false; }
    free(scene->port_runs);
    scene->port_runs=runs;
    memcpy(scene->port_offset,offsets,sizeof(offsets));
    return true;
}

bool mesh_begin_port_frame(MeshScene *scene,unsigned frame) {
    if (!scene->port_runs || frame>=PORT_FRAMES) return false;
    uint32_t *dst=scene->color;
    for (unsigned i=scene->port_offset[frame];i<scene->port_offset[frame+1];i++) {
        uint32_t run=scene->port_runs[i],color=run|0xff000000u;
        unsigned n=(run>>24)+1;
        do { *dst++=color; } while (--n);
    }
    // The approach stops inside the open mouth, ahead of the back wall.
    // The moving ship and its current fittings still use their own depth pass.
    memset(scene->depth,0,sizeof(scene->depth));
    return true;
}

void mesh_scene_clear(MeshScene *scene) {
    memset(scene->color,0,sizeof(scene->color));
    memset(scene->depth,0,sizeof(scene->depth));
}

bool mesh_load_sky(MeshScene *scene,const char *path) {
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    unsigned char header[8];
    bool good=fread(header,1,8,file)==8 && !memcmp(header,"BCS2",4);
    unsigned size=good?little(header+4,2):0;
    unsigned star_count=good?little(header+6,2):0;
    uint32_t *pixels=NULL;
    SkyStar *stars=NULL;
    if (size>=16 && size<=256 && star_count>0 && star_count<=4096) {
        size_t count=6u*size*size;
        pixels=malloc(count*sizeof(*pixels));
        stars=calloc(star_count,sizeof(*stars));
        good=pixels && stars && fread(pixels,sizeof(*pixels),count,file)==count;
        for (unsigned i=0;good && i<star_count;i++) {
            unsigned char bytes[16];
            good=fread(bytes,1,16,file)==16;
            if (good) {
                Vec v=vec(coefficient(bytes),coefficient(bytes+4),coefficient(bytes+8));
                float magnitude=dot(v,v);
                good=magnitude>.99f && magnitude<1.01f;
                stars[i]=(SkyStar){v,little(bytes+12,4)};
            }
        }
        good=good && fgetc(file)==EOF;
    } else good=false;
    fclose(file);
    if (!good) { free(pixels); free(stars); return false; }
    free(scene->sky);
    free(scene->stars);
    scene->sky=pixels;
    scene->stars=stars;
    scene->sky_size=size;
    scene->star_count=star_count;
    if (!scene->sky_cache) scene->sky_cache=malloc(sizeof(scene->color));
    scene->sky_cached=false;
    return true;
}

static uint32_t sample_sky(const MeshScene *scene,Vec ray) {
    float x=fabsf(ray.x), y=fabsf(ray.y), z=fabsf(ray.z), u,v,dominant;
    unsigned face;
    if (x>=y && x>=z) {
        face=ray.x>0?0:1; u=ray.x>0?-ray.z:ray.z; v=-ray.y; dominant=x;
    } else if (y>=z) {
        face=ray.y>0?2:3; u=ray.x; v=ray.y>0?ray.z:-ray.z; dominant=y;
    } else {
        face=ray.z>0?4:5; u=ray.z>0?ray.x:-ray.x; v=-ray.y; dominant=z;
    }
    unsigned size=scene->sky_size;
    float factor=(size*.5f)/dominant;
    int col=(int)(u*factor+size*.5f);
    int row=(int)(v*factor+size*.5f);
    if (col<0) col=0;
    if (row<0) row=0;
    if ((unsigned)col>=size) col=(int)size-1;
    if ((unsigned)row>=size) row=(int)size-1;
    return scene->sky[(face*size+row)*size+col];
}

static void paint_sky(MeshScene *scene,Camera camera,Lens lens) {
    // Paint the diffuse cube at quarter resolution and project the authored stars
    // individually so points of light stay sharp through a loop.
    Vec across=scale(camera.right,4/lens.focal);
    Vec row=add(camera.forward,add(scale(camera.right,(2-lens.x)/lens.focal),
                                  scale(camera.up,(lens.y-2)/lens.focal)));
    Vec down=scale(camera.up,-4/lens.focal);
    int block_width=lens.right&~3;
    for (int y=0;y<lens.bottom;y+=4) {
        Vec ray=row;
        uint32_t *line=scene->color+y*SCENE_WIDTH;
        for (int x=0;x<block_width;x+=4) {
            uint32_t pixel=sample_sky(scene,ray);
            line[x]=pixel;
            line[x+1]=pixel;
            line[x+2]=pixel;
            line[x+3]=pixel;
            ray.x+=across.x;
            ray.y+=across.y;
            ray.z+=across.z;
        }
        if (block_width<lens.right) {
            uint32_t pixel=sample_sky(scene,ray);
            for (int x=block_width;x<lens.right;x++) line[x]=pixel;
        }
        for (int offset=1;offset<4 && y+offset<lens.bottom;offset++)
            memcpy(line+offset*SCENE_WIDTH,line,(size_t)lens.right*sizeof(*line));
        row.x+=down.x;
        row.y+=down.y;
        row.z+=down.z;
    }
    for (unsigned i=0;i<scene->star_count;i++) {
        const SkyStar *star=&scene->stars[i];
        Vec v=star->direction;
        float z=v.x*camera.forward.x+v.y*camera.forward.y+v.z*camera.forward.z;
        if (z<.45f) continue;
        float ratio=lens.focal/z;
        float x=lens.x+(v.x*camera.right.x+v.y*camera.right.y+v.z*camera.right.z)*ratio;
        float y=lens.y-(v.x*camera.up.x+v.y*camera.up.y+v.z*camera.up.z)*ratio;
        if (x>=0 && x<lens.right && y>=0 && y<lens.bottom)
            scene->color[(int)y*SCENE_WIDTH+(int)x]=star->color;
    }
}

void mesh_draw_sky(MeshScene *scene,Camera camera,Lens lens) {
    if (!scene->sky) return;
    const Camera *cached=&scene->cached_camera;
    const Lens *cached_lens=&scene->cached_lens;
    if (scene->sky_cached && lens.focal==cached_lens->focal &&
        lens.x==cached_lens->x && lens.y==cached_lens->y &&
        lens.right==cached_lens->right && lens.bottom==cached_lens->bottom &&
        !memcmp(&camera.forward,&cached->forward,sizeof(Vec)) &&
        !memcmp(&camera.right,&cached->right,sizeof(Vec)) &&
        !memcmp(&camera.up,&cached->up,sizeof(Vec))) {
        memcpy(scene->color,scene->sky_cache,(size_t)lens.bottom*SCENE_WIDTH*sizeof(*scene->color));
        return;
    }
    paint_sky(scene,camera,lens);
    if (scene->sky_cache) {
        memcpy(scene->sky_cache,scene->color,(size_t)lens.bottom*SCENE_WIDTH*sizeof(*scene->color));
        scene->cached_camera=camera;
        scene->cached_lens=lens;
        scene->sky_cached=true;
    }
}

void mesh_begin_flight(MeshScene *scene,Camera camera,Lens lens) {
    memset(scene->depth,0,(size_t)lens.bottom*SCENE_WIDTH*sizeof(*scene->depth));
    if (scene->sky) mesh_draw_sky(scene,camera,lens);
    else memset(scene->color,0,sizeof(scene->color));
}

const uint32_t *mesh_pixels(const MeshScene *scene) { return scene->color; }

static Projected project_vertex(Vec view, Lens lens) {
    float depth=1/view.z;
    float scale=lens.focal*depth;
    return (Projected){lens.x+view.x*scale,lens.y-view.y*scale,depth};
}

void mesh_draw_stencil(MeshScene *scene,Camera camera,Lens lens,Vec center,Attitude axes,
                       float width,float height,const uint32_t rows[5],unsigned columns) {
    Vec relative=sub(center,camera.origin);
    float plane=dot(relative,axes.up);
    if (plane>=0) return;
    Vec horizontal=scale(axes.right,width*.5f),vertical=scale(axes.forward,height*.5f);
    float min_x=INFINITY,max_x=-INFINITY,min_y=INFINITY,max_y=-INFINITY;
    for (int x=-1;x<=1;x+=2) for (int y=-1;y<=1;y+=2) {
        Vec corner=add(relative,add(scale(horizontal,x),scale(vertical,y)));
        float depth=dot(corner,camera.forward);
        if (depth<=near_plane) return;
        Projected p=project_vertex(vec(dot(corner,camera.right),dot(corner,camera.up),depth),lens);
        min_x=fminf(min_x,p.x); max_x=fmaxf(max_x,p.x);
        min_y=fminf(min_y,p.y); max_y=fmaxf(max_y,p.y);
    }
    if (max_x-min_x<6 || max_y-min_y<2) return;
    int left=(int)fmaxf(lens.left,floorf(min_x)),right=(int)fminf(lens.right,ceilf(max_x));
    int top=(int)fmaxf(lens.top,floorf(min_y)),bottom=(int)fminf(lens.bottom,ceilf(max_y));
    for (int y=top;y<bottom;y++) {
        Vec ray_start=add(camera.forward,scale(camera.up,(lens.y-y-.5f)/lens.focal));
        for (int x=left;x<right;x++) {
            Vec ray=add(ray_start,scale(camera.right,(x+.5f-lens.x)/lens.focal));
            float ray_plane=dot(ray,axes.up);
            if (ray_plane>=0) continue;
            float depth=plane/ray_plane;
            unsigned pixel=(unsigned)(y*SCENE_WIDTH+x);
            if (depth<=near_plane || 1/depth<scene->depth[pixel]) continue;
            Vec offset=sub(scale(ray,depth),relative);
            float u=.5f+dot(offset,axes.right)/width;
            float v=.5f-dot(offset,axes.forward)/height;
            if (u>=0 && u<1 && v>=0 && v<1 && (rows[(unsigned)(5*v)]&(1u<<(unsigned)(columns*u))))
                scene->color[pixel]=0xffbcdff0u;
        }
    }
}

static void draw_world_line(MeshScene *scene,Camera camera,Lens lens,Vec head,Vec tail,
                            uint32_t color,bool trail) {
    Vec a=sub(head,camera.origin), b=sub(tail,camera.origin);
    float z=dot(a,camera.forward), end_z=dot(b,camera.forward);
    if (z<near_plane || end_z<near_plane) return;
    Projected start=project_vertex(vec(dot(a,camera.right),dot(a,camera.up),z),lens);
    Projected end=project_vertex(vec(dot(b,camera.right),dot(b,camera.up),end_z),lens);
    float dx=end.x-start.x,dy=end.y-start.y;
    float span=fmaxf(fabsf(dx),fabsf(dy));
    int steps=(int)fminf(span,trail ? 42 : SCENE_WIDTH);
    float step=1/fmaxf(1,trail ? span : steps);
    unsigned opacity=color>>24;
    for (int i=0;i<=steps;i++) {
        float t=i*step;
        int x=(int)(start.x+dx*t),y=(int)(start.y+dy*t);
        if (x<lens.left || x>=lens.right || y<lens.top || y>=lens.bottom) continue;
        int pixel=y*SCENE_WIDTH+x;
        if (start.z+(end.z-start.z)*t<=scene->depth[pixel]) continue;
        unsigned alpha=trail ? (unsigned)(opacity*(1-.80f*i/(steps+1))) : opacity;
        uint32_t base=scene->color[pixel];
        uint32_t rb=(((color&0xff00ffu)*alpha+(base&0xff00ffu)*(256-alpha))>>8)&0xff00ffu;
        uint32_t green=(((color&0xff00u)*alpha+(base&0xff00u)*(256-alpha))>>8)&0xff00u;
        scene->color[pixel]=0xff000000u|rb|green;
    }
}

void mesh_draw_streak(MeshScene *scene,Camera camera,Lens lens,Vec head,Vec tail,uint32_t color) {
    draw_world_line(scene,camera,lens,head,tail,color,true);
}

void mesh_draw_gate_guide(MeshScene *scene,Camera camera,Lens lens,Vec center,Vec axis) {
    enum { SEGMENTS=48 };
    Vec right=unit(cross(vec(0,1,0),axis)),up=cross(axis,right);
    float radius=CRUISE_GATE_CAPTURE_RADIUS;
    Vec previous=add(center,scale(right,radius));
    for (unsigned i=1;i<=SEGMENTS;i++) {
        float angle=i*(6.2831853f/SEGMENTS);
        Vec next=add(center,add(scale(right,radius*cosf(angle)),scale(up,radius*sinf(angle))));
        draw_world_line(scene,camera,lens,previous,next,0xe9f9e98bu,false);
        previous=next;
    }
}

typedef struct { float x,y,c; } Edge;

static Edge edge(Projected a, Projected b) {
    float x=a.y-b.y, y=b.x-a.x;
    return (Edge){x,y,-x*a.x-y*a.y};
}

static float evaluate(Edge edge,float x,float y) { return edge.x*x+edge.y*y+edge.c; }

static int pixel_bound(float coordinate) {
    float edge_at_center=coordinate-.5f;
    int whole=(int)edge_at_center;
    return whole+(edge_at_center>whole);
}

static uint32_t shade_face(const Face *face,Vec light) {
    float diffuse=light.x*face->normal[0]+light.y*face->normal[1]+light.z*face->normal[2];
    float level=.47f+.58f*(diffuse>0 ? diffuse : 0);
    float red=face->rgb[0]*level,green=face->rgb[1]*level,blue=face->rgb[2]*level;
    return 0xff000000u|((unsigned)(blue<255 ? blue : 255)<<16)|
           ((unsigned)(green<255 ? green : 255)<<8)|(unsigned)(red<255 ? red : 255);
}

typedef struct { float x,step; } SpanEdge;

static void raster_spans(MeshScene *scene,int x0,int x1,int y0,int y1,const Edge *edges,
                         const float *weights,float depth,float depth_dx,float depth_dy,uint32_t color) {
    SpanEdge left[3],right[3];
    unsigned left_count=0,right_count=0;
    for (unsigned i=0;i<3;i++) {
        Edge e=edges[i];
        if (e.x==0) continue;
        float inverse=1/e.x;
        SpanEdge boundary={(-.001f-weights[i])*inverse,-e.y*inverse};
        if (e.x>0) left[left_count++]=boundary;
        else right[right_count++]=boundary;
    }
    int width=x1-x0;
    for (int y=y0;y<y1;y++) {
        float start=0,end=width-1;
        for (unsigned i=0;i<left_count;i++) {
            if (left[i].x>start) start=left[i].x;
            left[i].x+=left[i].step;
        }
        for (unsigned i=0;i<right_count;i++) {
            if (right[i].x<end) end=right[i].x;
            right[i].x+=right[i].step;
        }
        if (start<=end) {
            int first=(int)start;
            first+=start>first;
            int last=(int)end;
            int row=y*SCENE_WIDTH+x0;
            float value=depth+first*depth_dx;
            for (int x=first;x<=last;x++) {
                if (value>scene->depth[row+x]) {
                    scene->depth[row+x]=value;
                    scene->color[row+x]=color;
                }
                value+=depth_dx;
            }
        }
        depth+=depth_dy;
    }
}

static void triangle(MeshScene *scene,Lens lens,Projected a,Projected b,Projected c,
                     const Face *face,Vec light) {
    Edge e0=edge(b,c),e1=edge(c,a),e2=edge(a,b);
    float area=evaluate(e0,a.x,a.y);
    if (area<0.015f) return;
    float left=a.x<b.x ? a.x : b.x, right=a.x>b.x ? a.x : b.x;
    float top=a.y<b.y ? a.y : b.y, bottom=a.y>b.y ? a.y : b.y;
    if (c.x<left) left=c.x;
    if (c.x>right) right=c.x;
    if (c.y<top) top=c.y;
    if (c.y>bottom) bottom=c.y;
    if (left<lens.left) left=lens.left;
    if (right>lens.right) right=lens.right;
    if (top<lens.top) top=lens.top;
    if (bottom>lens.bottom) bottom=lens.bottom;
    if (right<=left || bottom<=top) return;
    int x0=pixel_bound(left),x1=pixel_bound(right);
    int y0=pixel_bound(top),y1=pixel_bound(bottom);
    if (x0>=x1 || y0>=y1) return;
    float w0=evaluate(e0,x0+.5f,y0+.5f),w1=evaluate(e1,x0+.5f,y0+.5f);
    float w2=evaluate(e2,x0+.5f,y0+.5f);
    bool single_pixel=x1-x0==1 && y1-y0==1;
    if (single_pixel && (w0<-.001f || w1<-.001f || w2<-.001f)) return;
    float d0=a.z/area,d1=b.z/area,d2=c.z/area;
    float base_depth=w0*d0+w1*d1+w2*d2;
    if (single_pixel) {
        int pixel=y0*SCENE_WIDTH+x0;
        if (base_depth>scene->depth[pixel]) {
            scene->depth[pixel]=base_depth;
            scene->color[pixel]=shade_face(face,light);
        }
        return;
    }
    uint32_t color=shade_face(face,light);
    float depth_dx=e0.x*d0+e1.x*d1+e2.x*d2;
    float depth_dy=e0.y*d0+e1.y*d1+e2.y*d2;
    // Wide triangles benefit from solving edge coverage once per scanline.
    // Short triangles stay on the low-overhead pixel path.
    if (x1-x0>=12 && y1-y0>=2) {
        const Edge edges[]={e0,e1,e2};
        const float weights[]={w0,w1,w2};
        raster_spans(scene,x0,x1,y0,y1,edges,weights,base_depth,depth_dx,depth_dy,color);
        return;
    }
    for (int y=y0;y<y1;y++) {
        int pixel=y*SCENE_WIDTH+x0;
        float a0=w0,a1=w1,a2=w2,depth=base_depth;
        for (int x=x0;x<x1;x++,pixel++) {
            if (a0>=-.001f && a1>=-.001f && a2>=-.001f && depth>scene->depth[pixel]) {
                scene->depth[pixel]=depth;
                scene->color[pixel]=color;
            }
            a0+=e0.x;
            a1+=e1.x;
            a2+=e2.x;
            depth+=depth_dx;
        }
        w0+=e0.y;
        w1+=e1.y;
        w2+=e2.y;
        base_depth+=depth_dy;
    }
}

static void clip_triangle(MeshScene *scene,Lens lens,const Vertex *a,const Vertex *b,
                          const Vertex *c,const Face *face,Vec light) {
    const Vertex *ordered[]={a,b,c,a};
    Projected poly[4];
    unsigned count=0;
    for (unsigned i=0;i<3;i++) {
        const Vertex *from=ordered[i],*to=ordered[i+1];
        bool in=from->view.z>=near_plane, next_in=to->view.z>=near_plane;
        if (in) poly[count++]=from->screen;
        if (in==next_in) continue;
        Vec delta=sub(to->view,from->view);
        Vec p=add(from->view,scale(delta,(near_plane-from->view.z)/delta.z));
        p.z=near_plane;
        poly[count++]=project_vertex(p,lens);
    }
    for (unsigned i=2;i<count;i++) triangle(scene,lens,poly[0],poly[i-1],poly[i],face,light);
}

Camera flight_camera(const Game *g) {
    Attitude view=flight_camera_attitude(g);
    Camera camera={.forward=view.forward,.right=view.right,.up=view.up,
                   .aim_y=flight_camera_aim_y(g)};
    camera.origin=flight_camera_origin(g);
    return camera;
}

static Vec camera_axes(Camera camera,Vec v) {
    return vec(dot(v,camera.right),dot(v,camera.up),dot(v,camera.forward));
}

static bool outside_plane(Vec point,Vec right,Vec up,Vec forward,Vec half,Vec plane) {
    float support=fabsf(dot(right,plane))*half.x+fabsf(dot(up,plane))*half.y+
                  fabsf(dot(forward,plane))*half.z;
    return dot(point,plane)<-support;
}

void mesh_draw(MeshScene *scene, MeshId id, Camera camera, Lens lens, Vec origin,
               float yaw,float pitch,float roll,float size) {
    mesh_draw_attitude(scene,id,camera,lens,origin,attitude_at(yaw,pitch),roll,size);
}

void mesh_draw_distant_sector(MeshScene *scene,Camera camera,Lens lens) {
    // At orbital distances, moving across the port has no visible parallax.
    // These camera-relative positions encode angular size and bearing.
    camera.origin=vec(0,0,0);
    mesh_draw(scene,PLANET_MESH,camera,lens,vec(5000,1980,10800),.15f,-.30f,.39f,10.5f);
    mesh_draw(scene,MOON_MESH,camera,lens,vec(-5100,1420,9770),-.20f,0,0,7.5f);
}

void mesh_draw_breakwater(MeshScene *scene,Camera camera,Lens lens,Vec berth) {
    mesh_draw(scene,STATION_MESH,camera,lens,berth,0,0,0,1);
    mesh_draw(scene,STATION_CORE_MESH,camera,lens,breakwater_core(berth),0,0,0,1);
}

float mesh_radius(const MeshScene *scene,MeshId id) {
    return scene->meshes[id].radius;
}

MeshId weapon_mesh(ItemId item) {
    switch (item) {
        case PULSE: return PULSE_MESH;
        case NEEDLE: return NEEDLE_MESH;
        case KITE: return KITE_MESH;
        case SURVEY_WEAPON: return SURVEY_LASER_MESH;
        case DEEP_CUT_WEAPON: return DEEP_CUT_LASER_MESH;
        default: return MESH_COUNT;
    }
}

static void mesh_draw_fittings(MeshScene *scene,Camera camera,Lens lens,const Game *g,float size,Vec aim) {
    for (int mount=0;mount<GUN_COUNT;mount++) {
        MeshId mesh=weapon_mesh(mounted_gun(g,mount));
        if (mesh==MESH_COUNT) continue;
        Vec target=mining_weapon_type(mounted_gun(g,mount))==NO_MINING_LASER ? aim :
                   add(g->position,scale(g->attitude.forward,1500));
        if (g->mining_beams[mount].active) target=g->mining_beams[mount].end;
        WeaponPose pose=weapon_pose(g,mount,size,target);
        mesh_draw_attitude(scene,mesh,camera,lens,pose.pivot,pose.axes,0,size);
    }
}

void mesh_draw_cutter(MeshScene *scene,Camera camera,Lens lens,const Game *g,float size,Vec aim) {
    mesh_draw_shielded(scene,CUTTER_MESH,camera,lens,g->position,g->attitude,g->bank,size,g->shield_ripple);
    mesh_draw_fittings(scene,camera,lens,g,size,aim);
}

void mesh_draw_attitude(MeshScene *scene, MeshId id, Camera camera, Lens lens, Vec origin,
                        Attitude axes,float roll,float size) {
    mesh_draw_shielded(scene,id,camera,lens,origin,axes,roll,size,(ShieldRipple){0});
}

static bool mesh_in_view(Lens lens,Vec center,float radius) {
    if (center.z+radius<near_plane || center.z-radius>12500) return false;
    float end=center.z+radius;
    return lens.x+(center.x-radius)*lens.focal/end<=lens.right &&
           lens.x+(center.x+radius)*lens.focal/end>=lens.left &&
           lens.y-(center.y-radius)*lens.focal/end>=lens.top &&
           lens.y-(center.y+radius)*lens.focal/end<=lens.bottom;
}

static void draw_mesh(MeshScene *scene,const Mesh *mesh,MeshId id,Camera camera,Lens lens,Vec center,
                      Attitude body,float size,ShieldRipple ripple,bool unclipped_traffic) {
    Vec right=body.right,up=body.up,ahead=body.forward;
    Vec right_view=scale(camera_axes(camera,right),size);
    Vec up_view=scale(camera_axes(camera,up),size);
    Vec forward_view=scale(camera_axes(camera,ahead),size);
    if (id==STATION_CORE_MESH) {
        Vec offset=mesh->bounds_center;
        Vec midpoint=add(center,add(scale(right_view,offset.x),
                         add(scale(up_view,offset.y),scale(forward_view,offset.z))));
        const Vec planes[]={{lens.focal,0,lens.x-lens.left},{-lens.focal,0,lens.right-lens.x},
                            {0,-lens.focal,lens.y-lens.top},{0,lens.focal,lens.bottom-lens.y}};
        for (unsigned i=0;i<sizeof(planes)/sizeof(*planes);i++)
            if (outside_plane(midpoint,right_view,up_view,forward_view,mesh->bounds_half,planes[i])) return;
    }

    const Vec light={-.45f,.79f,-.41f};
    Vec local_light=scale(vec(dot(light,right),dot(light,up),dot(light,ahead)),1.0f/127);
    Vec contact={0};
    float crest=0, inverse_width=0, fade=0;
    if (ripple.remaining>0) {
        contact=scale(ripple.local_hit,1/size);
        float nearest=INFINITY;
        // The collision proxy can sit outside the hull. Start the ring at the nearest hull distance.
        for (unsigned i=0;i<mesh->count;i++) {
            Vec delta=sub(mesh->points[i],contact);
            nearest=fminf(nearest,dot(delta,delta));
        }
        float life=clamp(ripple.remaining/SHIELD_RIPPLE_SECONDS,0,1);
        crest=sqrtf(nearest)+mesh->radius*1.9f*(1-life);
        // A thin band can disappear between pixels on distant hulls.
        float diameter=2*mesh->radius*size*lens.focal/fmaxf(center.z,near_plane);
        float small=clamp((24-diameter)/12,0,1);
        inverse_width=1/(mesh->radius*(.28f+.32f*small));
        fade=fminf(1,life*(.92f+.55f*small));
    }
    for (unsigned i=0;i<mesh->count;i++) {
        Vec p=mesh->points[i];
        Vec view={
            (center.x+right_view.x*p.x)+(up_view.x*p.y+forward_view.x*p.z),
            (center.y+right_view.y*p.x)+(up_view.y*p.y+forward_view.y*p.z),
            (center.z+right_view.z*p.x)+(up_view.z*p.y+forward_view.z*p.z)
        };
        Vertex *v=&scene->vertices[i];
        v->view=view;
        if (unclipped_traffic || view.z>=near_plane) v->screen=project_vertex(view,lens);
    }
    if (unclipped_traffic) {
        // The entire original hull clears the near plane. The simplified hull
        // is inside the same sphere because its vertices are averages.
        for (unsigned i=0;i<mesh->face_count;i++) {
            const Face *f=&mesh->faces[i];
            triangle(scene,lens,scene->vertices[f->index[0]].screen,
                     scene->vertices[f->index[1]].screen,scene->vertices[f->index[2]].screen,
                     f,local_light);
        }
        return;
    }
    for (unsigned i=0;i<mesh->face_count;i++) {
        const Face *f=&mesh->faces[i];
        const Vertex *a=&scene->vertices[f->index[0]], *b=&scene->vertices[f->index[1]];
        const Vertex *c=&scene->vertices[f->index[2]];
        unsigned visible=(a->view.z>=near_plane)+(b->view.z>=near_plane)+(c->view.z>=near_plane);
        Face tinted;
        if (visible && fade>0) {
            Vec midpoint=scale(add(mesh->points[f->index[0]],add(mesh->points[f->index[1]],
                                                                 mesh->points[f->index[2]])),1.f/3);
            float band=1-fabsf(length(sub(midpoint,contact))-crest)*inverse_width;
            if (band>0) {
                static const uint8_t blue[]={53,172,255};
                tinted=*f;
                for (unsigned channel=0;channel<3;channel++)
                    tinted.rgb[channel]=(uint8_t)(f->rgb[channel]+(blue[channel]-f->rgb[channel])*band*fade);
                f=&tinted;
            }
        }
        if (visible==3)
            triangle(scene,lens,a->screen,b->screen,c->screen,f,local_light);
        else if (visible)
            clip_triangle(scene,lens,a,b,c,f,local_light);
    }
}

void mesh_draw_shielded(MeshScene *scene,MeshId id,Camera camera,Lens lens,Vec origin,
                        Attitude axes,float roll,float size,ShieldRipple ripple) {
    const Mesh *mesh=&scene->meshes[id];
    Vec center=camera_axes(camera,sub(origin,camera.origin));
    if (!mesh_in_view(lens,center,mesh->radius*size)) return;
    Attitude body=roll==0 ? axes : bank_attitude(axes,roll);
    draw_mesh(scene,mesh,id,camera,lens,center,body,size,ripple,false);
}

TrafficMeshDetail mesh_draw_traffic(MeshScene *scene,MeshId id,Camera camera,Lens lens,
                                    const TrafficShip *ship) {
    const Mesh *mesh=&scene->meshes[id];
    Vec center=camera_axes(camera,sub(ship->position,camera.origin));
    if (!mesh_in_view(lens,center,mesh->radius)) return TRAFFIC_MESH_CULLED;

    TrafficMeshDetail detail=TRAFFIC_MESH_FULL;
    if (id>=LINE_FREIGHTER_MESH && id<=DOCK_TENDER_MESH) {
        const Mesh *lod=&scene->traffic_lod[id-LINE_FREIGHTER_MESH];
        // Use the nearest extent of the original hull to keep close passes
        // and near-plane intersections on the same full-detail path.
        float nearest=center.z-mesh->radius;
        unsigned diameter=id==LINE_FREIGHTER_MESH ? FREIGHTER_LOD_DIAMETER : TRAFFIC_LOD_DIAMETER;
        if (lod->face_count && nearest>=near_plane &&
            2*mesh->radius*lens.focal<=diameter*nearest) {
            mesh=lod;
            detail=TRAFFIC_MESH_SIMPLIFIED;
        }
    }
    bool unclipped=center.z-scene->meshes[id].radius>near_plane+1;
    draw_mesh(scene,mesh,id,camera,lens,center,attitude_at(ship->yaw,ship->pitch),1,(ShieldRipple){0},unclipped);
    return detail;
}

static void world_face(MeshScene *scene,Camera camera,Lens lens,Vec a,Vec b,Vec c,
                       unsigned long color,bool luminous) {
    Vec normal=unit(cross(sub(b,a),sub(c,a)));
    const Vec light={-.45f,.79f,-.41f};
    Vec shade=luminous ? scale(normal,1.0f/127) : scale(light,1.0f/127);
    Face face={.normal={(int8_t)(127*normal.x),(int8_t)(127*normal.y),(int8_t)(127*normal.z)},
               .rgb={(uint8_t)(color>>16),(uint8_t)(color>>8),(uint8_t)color}};
    Vec corners[]={a,b,c};
    Vertex vertices[3]={0};
    unsigned visible=0;
    for (unsigned i=0;i<3;i++) {
        vertices[i].view=camera_axes(camera,sub(corners[i],camera.origin));
        if (vertices[i].view.z>=near_plane) {
            vertices[i].screen=project_vertex(vertices[i].view,lens);
            visible++;
        }
    }
    if (visible==3)
        triangle(scene,lens,vertices[0].screen,vertices[1].screen,vertices[2].screen,&face,shade);
    else if (visible)
        clip_triangle(scene,lens,&vertices[0],&vertices[1],&vertices[2],&face,shade);
}

void mesh_draw_mining_station(MeshScene *scene,Camera camera,Lens lens,Vec dock) {
    mesh_draw(scene,CINDER_WORKS_MESH,camera,lens,dock,0,0,0,1);
}

void mesh_draw_player(MeshScene *scene,Camera camera,Lens lens,const Game *g,float size,Vec aim) {
    if (g->mining.ship==COURIER_SHIP) {
        mesh_draw_cutter(scene,camera,lens,g,size,aim);
        return;
    }
    MeshId hull=g->mining.ship==DRIFTER_SHIP ? MULE_MESH : LARK_MESH;
    mesh_draw_shielded(scene,hull,camera,lens,g->position,g->attitude,g->bank,size,g->shield_ripple);
    mesh_draw_fittings(scene,camera,lens,g,size,aim);
}

static Vec shard_point(Vec at,Vec pivot,Vec shift,Attitude spin) {
    Vec v=sub(at,pivot);
    return add(add(pivot,shift),add(scale(spin.right,v.x),
             add(scale(spin.up,v.y),scale(spin.forward,v.z))));
}

static void asteroid(MeshScene *scene,Camera camera,Lens lens,const Game *g,unsigned rock) {
    Vec center=mining_center(rock);
    if (length(sub(camera.origin,center))>11500) return;
    const QuarryState *state=&g->mining.quarry[rock];
    bool broken=state->veins==MINING_ALL_VEINS;
    if (broken && state->blast>=MINING_BLAST_SECONDS) return;
    static const unsigned long stone[MINING_ROCKS][4]={
        {0x786052,0x684d41,0x8f7664,0x665d59},{0x4d6379,0x6d8294,0x596a76,0x49606e},
        {0x677e73,0x455b52,0x5a6863,0x718475},{0x83624e,0x936b52,0x735447,0xa07a59},
        {0x595970,0x666279,0x494958,0x70677b}
    };
    float time=state->blast;
    for (unsigned face=0;face<MINING_FACES;face++) {
        Vec p[3];
        mining_face(rock,face,p);
        unsigned parent=face/MINING_FACE_PARTS;
        unsigned material=(7*parent+parent/3)%4;
        if (face%MINING_FACE_PARTS==3 && parent%3!=0) material=(material+1)%4;
        unsigned long surface=stone[rock][material];
        if (broken) {
            // Each intact face becomes the outer skin of a solid shard.
            Vec anchor=scale(add(p[0],add(p[1],p[2])),1.0f/3);
            Vec pivot=add(center,scale(sub(anchor,center),.76f));
            Vec shift=scale(mining_shard_offset(rock,face),time*(.54f+.084f*time));
            Attitude spin=bank_attitude(attitude_at(time*(.4f+(face%5)*.24f),time*.3f),time*.53f);
            Vec inner=shard_point(mining_shard_tip(rock,face),pivot,shift,spin);
            for (unsigned i=0;i<3;i++) p[i]=shard_point(p[i],pivot,shift,spin);
            for (unsigned i=0;i<3;i++)
                world_face(scene,camera,lens,p[(i+1)%3],p[i],inner,
                           time<.38f ? 0xffb36b : stone[rock][(face+1)%4],time<.38f);
        }
        world_face(scene,camera,lens,p[0],p[1],p[2],surface,false);
    }
    if (broken) return;
    for (unsigned vein=0;vein<MINING_VEINS;vein++) {
        if (state->veins&(1u<<vein)) continue;
        Vec surface[3];
        mining_vein_surface(rock,vein,surface);
        if (dot(cross(sub(surface[1],surface[0]),sub(surface[2],surface[0])),
                sub(camera.origin,surface[0]))<=0) continue;
        unsigned facets=mining_vein_facets(rock,vein);
        for (unsigned i=0;i<facets;i++) {
            Vec p[3];
            mining_vein_facet(rock,vein,i,p);
            world_face(scene,camera,lens,p[0],p[1],p[2],quarry_rocks[mining_vein_ore(g,rock,vein)].color,true);
        }
    }
}

void mesh_draw_quarry(MeshScene *scene,Camera camera,Lens lens,const Game *g) {
    if (length(sub(camera.origin,system_sites[MAP_QUARRY].position))>14000) return;
    for (unsigned rock=0;rock<MINING_ROCKS;rock++) asteroid(scene,camera,lens,g,rock);
}
