/* Native models of Nintendo 64 games. tools/n64 makes them from display lists on a computer.
 * The console gets GPU state and meshes. It does not read a display list.
 * This file has C types, because the source of most N64 games is C. */
#ifndef CITROGX_N64_H
#define CITROGX_N64_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pixel tests and blends of the render modes. The depth bias of a decal is part of the state. */
typedef enum N64Mode {
    N64_OPAQUE,          /* No depth buffer. */
    N64_EDGE,            /* No depth buffer. Pixels with low alpha do not show. */
    N64_CLEAR,           /* No depth buffer. Source alpha mixes the colors. */
    N64_OPAQUE_Z,        /* Test and write depth. */
    N64_OPAQUE_DECAL_Z,  /* On a surface with the same depth. */
    N64_EDGE_Z,
    N64_CLEAR_Z,         /* Test depth. Do not write it. */
    N64_CLEAR_DECAL_Z,
    N64_CLEAR_WRITE_Z,   /* Test and write depth, and mix the colors. */
    N64_CLEAR_EDGE_Z,    /* N64_CLEAR_Z without the pixels of zero alpha. */
    N64_MODES,           /* The numbers from here on are the pixel states of the tables. */
    N64_BY_LAYER = 0xFF  /* Use the mode of the caller. */
} N64Mode;

/* Pixel tests and blend of a port with its own rules. The words have the form of
 * citrogx::native::PixelState. The bias moves the surface nearer by this part of its distance. */
typedef struct N64Pixel {
    uint32_t alphaTest, blend, depth;
    float bias;
} N64Pixel;

/* The color that a combiner stage reads from its constant. */
typedef enum N64Constant {
    N64_ZERO,            /* For both color and alpha: the constant in the words of the combiner. */
    N64_ONE,
    N64_PRIMITIVE,
    N64_ENVIRONMENT,
    N64_PRIMITIVE_ALPHA, /* Alpha in the three color components. */
    N64_ENVIRONMENT_ALPHA,
    N64_FOG
} N64Constant;

/* All six stages, as commands for the GPU. The constants change, thus they are not in the words. */
#define N64_COMBINER_WORDS 48
typedef struct N64Combiner {
    uint32_t words[N64_COMBINER_WORDS];
    uint8_t count;                   /* Words in use. */
    uint8_t stages;                  /* Stages that can have a constant. */
    uint8_t color[6], alpha[6];      /* N64Constant of each stage. */
    uint8_t reserved[2];
} N64Combiner;

enum N64MaterialFlag {
    N64_LIT = 1,          /* The vertices have normals. */
    N64_REFLECT = 2,      /* The normal gives the texture coordinates. */
    N64_FOGGED = 4,       /* The vertex alpha is the fog. */
    N64_OWN_PRIMITIVE = 8,/* The material sets these colors. If not, they come from the state. */
    N64_OWN_ENVIRONMENT = 16,
    N64_OWN_LIGHT = 32,
    N64_OWN_FOG = 64,
    N64_POINTS = 128,     /* No texture filter. */
    N64_WORLD_LIGHT = 256,/* The direction to the light is in the space of the world, not of the camera. */
    N64_WORLD_REFLECT = 512, /* The reflection does not turn with the camera. */
    N64_REFLECT_TURNED = 1024, /* The up side of the normal gives s and the right side gives t. */
    N64_PICTURE = 2048    /* A place in the last citrogx::copyPicture() of Copy::Soft. See N64State::picture. */
};
enum N64Cull { N64_CULL_NONE, N64_CULL_BACK, N64_CULL_FRONT, N64_CULL_BOTH };

#define N64_SCROLLS 4
typedef struct N64Material {
    uint16_t image;       /* Number in the pack, or 0xFFFF. */
    uint8_t combiner;
    uint8_t mode;         /* N64Mode, or N64_MODES + the number of an N64Pixel. */
    uint16_t flags;
    uint8_t cull;
    uint8_t scroll;       /* 1 to N64_SCROLLS: the entry of N64State::scroll that moves the image. */
    uint8_t wrapS, wrapT; /* 0 clamp, 1 repeat, 2 mirror. */
    uint8_t pictureS, pictureT; /* For N64_PICTURE. Low four bits: the place of the image in the picture
                                 * from the left or the top. High four bits: the number of places. */
    float uv[4];          /* Scale and offset from the vertex to the stored image. */
    float scrollBy[2];    /* Image sizes for each unit of N64State::scroll. */
    uint8_t primitive[4], environment[4], fog[4];
    uint8_t ambient[4], light[4];
    int8_t direction[4];  /* To the light, in the space of the camera. See N64_WORLD_LIGHT. */
    float fogScale, fogStart; /* Fog = depth * scale + start. Depth is z / w after the projection. */
} N64Material;

typedef struct N64Part {
    const N64Material* material; /* Null if the program has the vertices of these indices. */
    uint32_t firstIndex;  /* In the 16-bit indices of the pack. */
    uint32_t indexCount;
} N64Part;

enum N64ListFlag {
    N64_SETS_PRIMITIVE = 1, /* The colors stay in the state after the list. */
    N64_SETS_ENVIRONMENT = 2,
    N64_LOOSE = 4           /* The first part has indices for vertices of the program. */
};
/* One display list with all the lists that it called. */
typedef struct N64List {
    const N64Part* parts;
    uint16_t partCount;
    uint16_t flags;
    uint32_t firstVertex;
    float center[3], extent[3]; /* Box around the vertices. */
    uint8_t primitive[4], environment[4];
} N64List;

/* The GPU data of a game, or of one level. Put it in linear memory, aligned to 128 bytes.
 * citrogx::native::Image records start at imageStart. Vertices and indices follow.
 * The tables are in the program, or in the pack too. Such a pack can load from a card. */
typedef struct N64Pack {
    uint32_t magic; /* "N64P" */
    uint32_t version;
    uint32_t size;
    uint32_t key;   /* The tables in the program must have the same key. */
    uint32_t imageStart, imageCount;
    uint32_t vertexStart, vertexCount;
    uint32_t indexStart, indexCount;
    uint32_t combinerStart, combinerCount; /* N64Combiner */
    uint32_t pixelStart, pixelCount;       /* N64Pixel */
    uint32_t materialStart, materialCount; /* N64Material */
    uint32_t partStart, partCount;         /* N64FilePart */
    uint32_t listStart, listCount;         /* N64FileList */
    uint32_t extraStart, extraSize;        /* Bytes for the program. */
    uint32_t reserved[10];
} N64Pack;
#define N64_PACK_MAGIC 0x5034364Eu
#define N64_PACK_VERSION 2u

/* N64Part and N64List without addresses. open() makes the records of the program from them. */
typedef struct N64FilePart {
    uint32_t material, firstIndex, indexCount;
} N64FilePart;
typedef struct N64FileList {
    uint32_t firstPart;
    uint16_t partCount, flags;
    uint32_t firstVertex;
    float center[3], extent[3];
    uint8_t primitive[4], environment[4];
} N64FileList;

/* The tables that the program contains. */
typedef struct N64Tables {
    uint32_t key;
    const N64Combiner* combiners;
    uint32_t combinerCount;
    const N64Pixel* pixels; /* Optional. */
    uint32_t pixelCount;
} N64Tables;

/* One texture that the program uses by name. */
typedef struct N64Texture {
    uint16_t image;
    uint16_t left, top;     /* Its place in the image, in texels. Small textures share an image. */
    uint16_t width, height;
    uint16_t reserved;
} N64Texture;

/* A vertex has 16 bytes, as on the N64. */
typedef struct N64Vertex {
    int16_t x, y, z;
    int16_t matrix;  /* Three times the number in the pose. */
    int16_t s, t;    /* In the units of the display list. */
    uint8_t color[4];/* RGBA. For a lit material: the normal in signed bytes and half of the alpha. */
} N64Vertex;

/* Colors that a display list can keep from the lists before it. */
typedef struct N64State {
    uint8_t primitive[4], environment[4], fog[4];
    uint8_t ambient[4], light[4];
    int8_t direction[4];
    float fogScale, fogStart;
    float offset[2];               /* Moves each image, in image sizes. */
    float scroll[N64_SCROLLS][2];  /* Moves the images of the materials with a scroll number. */
    uint8_t mode;      /* For the materials with N64_BY_LAYER. */
    uint8_t mirrored;  /* The matrix turns the triangles over. */
    uint8_t picture;   /* Materials with N64_PICTURE show the picture, not their image. */
    uint8_t unlit;     /* Lit materials show the bytes of the normals as colors. */
} N64State;

#ifdef __cplusplus
}
#endif
#endif
