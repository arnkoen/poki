#include "poki.h"
#include "shaders/gen_mips.glsl.h"
#include "deps/hashmap.h"
#include <string.h>

#ifndef PK_NO_SAPP
#include "deps/sokol_app.h"
#endif


#define SOKOL_IMPL
#define SOKOL_NO_DEPRECATED
#include "deps/sokol_gfx.h"
#include "deps/sokol_fetch.h"
#define CUTE_PNG_IMPLEMENTATION
#include "deps/cute_png.h"
#define QOI_IMPLEMENTATION
#include "deps/qoi.h"
#define DDSKTX_IMPLEMENT
#include "deps/dds-ktx.h"
#define twp_IMPLEMENTATION
#include "deps/tiny_webp.h"
#define M3D_IMPLEMENTATION
#define M3D_NO_EXPORTER
#include "deps/m3d.h"
#define CGLTF_IMPLEMENTATION
#include "deps/cgltf.h"
#define STS_VERTEX_CACHE_OPTIMIZER_IMPLEMENTATION
#include "deps/sts_vertex_cache_optimizer.h"
#include "deps/cro_mipmap.h"

#define PK_DEF(val, def) ((val == 0) ? def : val)

//sokol_gfx no longer exposes SG_MAX_MIPMAPS publicly, this mirrors its internal limit
#define PK_MAX_MIPMAPS (16)


//---------------------------------------------------------------------------------
//--ALLOCATOR----------------------------------------------------------------------
//---------------------------------------------------------------------------------

void* pk_alloc(pk_allocator* alloc, size_t size) {
    if (alloc && alloc->alloc) {
        return alloc->alloc(size, alloc->udata);
    }
    return NULL;
}

void pk_free(pk_allocator* alloc, void* ptr) {
    if (alloc && alloc->free) {
        alloc->free(ptr, alloc->udata);
    }
}

static void* _default_alloc(size_t size, void* udata) {
    (void)udata;
    return malloc(size);
}

static void _default_free(void* udata, void* ptr) {
    (void)udata;
    free(ptr);
}

pk_allocator pk_default_allocator() {
    pk_allocator alloc = {0};
    alloc.alloc = _default_alloc;
    alloc.free = _default_free;
    return alloc;
}

//---------------------------------------------------------------------------------
//--INIT*SHUTDOWN------------------------------------------------------------------
//---------------------------------------------------------------------------------


void pk_setup(const pk_desc* desc) {
    sg_setup(&desc->gfx);
    sfetch_setup(&desc->fetch);
}

void pk_shutdown(void) {
    sfetch_shutdown();
    sg_shutdown();
}


//---------------------------------------------------------------------------------
//--CAMERA-------------------------------------------------------------------------
//---------------------------------------------------------------------------------


#define CAM_DEF_MIN_DIST (2.0f)
#define CAM_DEF_MAX_DIST (50.0f)
#define CAM_DEF_MIN_LAT (-85.0f)
#define CAM_DEF_MAX_LAT (85.0f)
#define CAM_DEF_DIST (10.0f)
#define CAM_DEF_ASPECT (60.0f)
#define CAM_DEF_NEARZ (1.0f)
#define CAM_DEF_FARZ (1000.0f)
#define CAM_DEF_SENSITIVITY (30.0f)

static HMM_Vec3 _cam_euclidean(float latitude, float longitude) {
    const float lat = latitude * HMM_DegToRad;
    const float lng = longitude * HMM_DegToRad;
    return HMM_V3(cosf(lat) * sinf(lng), sinf(lat), cosf(lat) * cosf(lng));
}

void pk_init_cam(pk_cam* cam, const pk_cam_desc* desc) {
    pk_assert(desc && cam);
    cam->mindist = PK_DEF(desc->mindist, CAM_DEF_MIN_DIST);
    cam->maxdist = PK_DEF(desc->maxdist, CAM_DEF_MAX_DIST);
    cam->minlat = PK_DEF(desc->minlat, CAM_DEF_MIN_LAT);
    cam->maxlat = PK_DEF(desc->maxlat, CAM_DEF_MAX_LAT);
    cam->distance = PK_DEF(desc->distance, CAM_DEF_DIST);
    cam->center = desc->center;
    cam->latitude = desc->latitude;
    cam->longitude = desc->longitude;
    cam->aspect = PK_DEF(desc->aspect, CAM_DEF_ASPECT);
    cam->nearz = PK_DEF(desc->nearz, CAM_DEF_NEARZ);
    cam->farz = PK_DEF(desc->farz, CAM_DEF_FARZ);
    cam->sensitivity = PK_DEF(desc->sensitivity, CAM_DEF_SENSITIVITY);
}

void pk_orbit_cam(pk_cam* cam, float dx, float dy) {
    pk_assert(cam);
    cam->longitude -= dx;
    if (cam->longitude < 0.0f) {
        cam->longitude += 360.0f;
    }
    if (cam->longitude > 360.0f) {
        cam->longitude -= 360.0f;
    }
    cam->latitude = HMM_Clamp(cam->minlat, cam->latitude + dy, cam->maxlat);
}

void pk_zoom_cam(pk_cam* cam, float d) {
    pk_assert(cam);
    cam->distance = HMM_Clamp(cam->mindist, cam->distance + d, cam->maxdist);
}

void pk_update_cam(pk_cam* cam, int fb_width, int fb_height) {
    pk_assert(cam);
    const float w = (float)fb_width;
    const float h = (float)fb_height;

    cam->eyepos =  HMM_AddV3(cam->center, HMM_MulV3F(_cam_euclidean(cam->latitude, cam->longitude), cam->distance));
    cam->view = HMM_LookAt_RH(cam->eyepos, cam->center, HMM_V3(0.0f, 1.0f, 0.0f));
    cam->proj = HMM_Perspective_RH_ZO(cam->aspect * HMM_DegToRad, w / h, 0.1f, 1000.f);
    cam->viewproj = HMM_MulM4(cam->proj, cam->view);
}

#ifndef PK_NO_SAPP
void pk_cam_input(pk_cam* cam, const sapp_event* ev) {
    pk_assert(cam);
    switch (ev->type) {
    case SAPP_EVENTTYPE_MOUSE_DOWN:
        if (ev->mouse_button == SAPP_MOUSEBUTTON_RIGHT) {
            sapp_lock_mouse(true);
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_UP:
        if (ev->mouse_button == SAPP_MOUSEBUTTON_RIGHT) {
            sapp_lock_mouse(false);
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_SCROLL:
        pk_zoom_cam(cam, ev->scroll_y * (cam->sensitivity * 0.005f));
        break;
    case SAPP_EVENTTYPE_MOUSE_MOVE:
        if (sapp_mouse_locked()) {
            pk_orbit_cam(cam, ev->mouse_dx * 0.25f, ev->mouse_dy * 0.25f);
        }
        break;
    default:
        break;
    }
}
#endif //PK_NO_SAPP


//---------------------------------------------------------------------------------
//--TEXTURES-----------------------------------------------------------------------
//---------------------------------------------------------------------------------

bool pk_init_mipgen(pk_mipgen* mipgen) {
    pk_assert(mipgen);
    if (mipgen->pipeline.id != SG_INVALID_ID) {
        return sg_query_pipeline_state(mipgen->pipeline) == SG_RESOURCESTATE_VALID;
    }
    if (!sg_query_features().compute) {
        return false;
    }
    mipgen->shader = sg_make_shader(generate_mip_shader_desc(sg_query_backend()));
    mipgen->pipeline = sg_make_pipeline(&(sg_pipeline_desc) {
        .shader = mipgen->shader,
        .compute = true,
    });
    if ((sg_query_shader_state(mipgen->shader) != SG_RESOURCESTATE_VALID) ||
        (sg_query_pipeline_state(mipgen->pipeline) != SG_RESOURCESTATE_VALID))
    {
        pk_release_mipgen(mipgen);
        return false;
    }
    return true;
}

void pk_release_mipgen(pk_mipgen* mipgen) {
    pk_assert(mipgen);
    sg_destroy_pipeline(mipgen->pipeline);
    sg_destroy_shader(mipgen->shader);
    *mipgen = (pk_mipgen){0};
}

sg_image pk_gen_mipmaps_gpu(pk_mipgen* mipgen, const sg_image_desc* src, int mip_levels) {
    pk_assert(src);
    pk_assert(src->pixel_format == _SG_PIXELFORMAT_DEFAULT || src->pixel_format == SG_PIXELFORMAT_RGBA8);
    pk_assert(src->data.ptr && src->data.size > 0);

    const int width = src->width;
    const int height = src->height;
    //src->data holds all mip levels tightly packed, only the base level is needed here
    const size_t base_size = (size_t)sg_query_surface_pitch(SG_PIXELFORMAT_RGBA8, width, height, 1);
    pk_assert(src->data.size >= base_size);

    int levels = 0;
    if (mip_levels <= 0) {
        levels = cro_GetMipMapLevels(width, height);
    } else {
        levels = mip_levels;
    }
    if (levels > PK_MAX_MIPMAPS) {
        levels = PK_MAX_MIPMAPS;
    }
    pk_assert(levels > 0);

    if (!pk_init_mipgen(mipgen)) {
        return (sg_image){0};
    }

    //storage images can't be created with initial content, so mip level 0 is written
    //into the image while it is still unsealed
    sg_image img = sg_make_image(&(sg_image_desc) {
        .width = width,
        .height = height,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .num_mipmaps = levels,
        .usage = {
            .storage_image = true,
            .write_unsealed = true,
        },
    });
    sg_write_image_unsealed(&(sg_write_image_desc) {
        .src.data = { .ptr = src->data.ptr, .size = base_size },
        .dst.image = img,
    });
    sg_seal_image(img);

    //one view per mip level
    sg_view mip_view[PK_MAX_MIPMAPS] = {0};
    for (int mip = 0; mip < levels; mip++) {
        mip_view[mip] = sg_make_view(&(sg_view_desc) {
            .storage_image.image = img,
            .storage_image.mip_level = mip,
        });
    }

    sg_begin_pass(&(sg_pass) {
        .compute = true,
    });
    sg_apply_pipeline(mipgen->pipeline);

    for (int mip = 1; mip < levels; mip++) {
        int mip_width = width >> mip;
        int mip_height = height >> mip;

        if (mip_width < 1) mip_width = 1;
        if (mip_height < 1) mip_height = 1;

        sg_apply_bindings(&(sg_bindings) {
            .views[0] = mip_view[mip - 1],
            .views[1] = mip_view[mip],
        });
        sg_dispatch((mip_width + 7) / 8, (mip_height + 7) / 8, 1);
    }

    sg_end_pass();

    for (int mip = 0; mip < levels; mip++) {
        sg_destroy_view(mip_view[mip]);
    }
    return img;
}

sg_image_desc pk_gen_mipmaps_cpu(pk_allocator *allocator, const sg_image_desc *src, int mip_levels) {
    pk_assert(src);
    pk_assert(src->pixel_format == _SG_PIXELFORMAT_DEFAULT || src->pixel_format == SG_PIXELFORMAT_RGBA8);
    pk_assert(src->data.ptr && src->data.size > 0);

    int levels = 0;
    if (mip_levels <= 0) {
        levels = cro_GetMipMapLevels(src->width, src->height);
    } else {
        levels = mip_levels;
    }
    if (levels > PK_MAX_MIPMAPS) {
        levels = PK_MAX_MIPMAPS;
    }
    if (levels < 1) {
        levels = 1;
    }

    // Figure out how many levels actually fit
    size_t mip_offset[PK_MAX_MIPMAPS] = {0};
    unsigned int mip_width[PK_MAX_MIPMAPS] = {0};
    unsigned int mip_height[PK_MAX_MIPMAPS] = {0};
    size_t total_size = 0;
    int num_levels = 0;
    unsigned int w = (unsigned int)src->width;
    unsigned int h = (unsigned int)src->height;
    for (int i = 0; i < levels; i++) {
        if (w == 0 || h == 0) {
            break;
        }
        mip_offset[i] = total_size;
        mip_width[i] = w;
        mip_height[i] = h;
        total_size += (size_t)w * h * 4; // 4 bytes per pixel for RGBA8
        num_levels++;
        cro_GetMipMapSize(w, h, &w, &h);
    }

    sg_image_desc ret = {0};
    ret.width = src->width;
    ret.height = src->height;
    ret.pixel_format = src->pixel_format;
    ret.num_mipmaps = num_levels;
    ret.usage = src->usage;

    uint8_t* data = (uint8_t*)pk_alloc(allocator, total_size);
    pk_assert(data);

    //copy base mip level from source
    const size_t base_size = (size_t)mip_width[0] * mip_height[0] * 4;
    pk_assert(src->data.size >= base_size);
    memcpy(data, src->data.ptr, base_size);

    //generate subsequent mip levels
    for (int i = 1; i < num_levels; i++) {
        cro_GenMipMapAvgI(
            (const int*)(data + mip_offset[i - 1]), mip_width[i - 1], mip_height[i - 1],
            (int*)(data + mip_offset[i]));
    }

    ret.data = (sg_range){ .ptr = data, .size = total_size };
    return ret;
}

static const uint32_t _checker_pixels[4 * 4] = {
    0xFFAAAAAA, 0xFF555555, 0xFFAAAAAA, 0xFF555555,
    0xFF555555, 0xFFAAAAAA, 0xFF555555, 0xFFAAAAAA,
    0xFFAAAAAA, 0xFF555555, 0xFFAAAAAA, 0xFF555555,
    0xFF555555, 0xFFAAAAAA, 0xFF555555, 0xFFAAAAAA,
};

static sg_image_desc _pk_checker_image_desc(void) {
    sg_image_desc desc = { 0 };
    desc.width = 4;
    desc.height = 4;
    desc.data = SG_RANGE(_checker_pixels);
    return desc;
}

void pk_checker_texture(pk_texture* tex) {
    pk_assert(tex);
    sg_image_desc img = _pk_checker_image_desc();
    tex->image = sg_make_image(&img);
    tex->sampler = sg_make_sampler(&(sg_sampler_desc) { 0 });
}

void pk_release_texture(pk_texture* tex) {
    pk_assert(tex);
    sg_destroy_image(tex->image);
    sg_destroy_sampler(tex->sampler);
}


//----------------------------------------------------------------------------
//--RENDERTARGET--------------------------------------------------------------
//----------------------------------------------------------------------------


void pk_init_rendertarget(pk_rendertarget* rt, const pk_rendertarget_desc* desc) {
    pk_assert(rt && desc);

    sg_image_desc img_desc = { 0 };
    img_desc.usage.color_attachment = true;
    img_desc.width = desc->width;
    img_desc.height = desc->height;
    img_desc.pixel_format = desc->color_format;

    for (uint16_t i = 0; i < desc->color_attachment_count; ++i) {
        rt->color_images[i] = sg_make_image(&img_desc);
        rt->pass.attachments.colors[i] = sg_make_view(&(sg_view_desc) {
            .color_attachment.image = rt->color_images[i]
        });
    }

    if (desc->depth_format != SG_PIXELFORMAT_NONE) {
        img_desc.pixel_format = desc->depth_format;
        img_desc.usage.color_attachment = false;
        img_desc.usage.depth_stencil_attachment = true;
        rt->depth_image = sg_make_image(&img_desc);
        rt->pass.attachments.depth_stencil = sg_make_view(&(sg_view_desc) {
            .depth_stencil_attachment.image = rt->depth_image
        });
    } else {
        rt->depth_image.id = SG_INVALID_ID;
    }

    rt->pass.action = desc->action;
}

void pk_release_rendertarget(pk_rendertarget* rt) {
    pk_assert(rt);
    for (int i = 0; i < SG_MAX_COLOR_ATTACHMENTS; ++i) {
        sg_destroy_view(rt->pass.attachments.colors[i]);
        sg_destroy_image(rt->color_images[i]);
    }
    sg_destroy_view(rt->pass.attachments.depth_stencil);
    sg_destroy_image(rt->depth_image);
}

void pk_begin_rendertarget(const pk_rendertarget* rt) {
    pk_assert(rt);
    sg_begin_pass(&rt->pass);
}

void pk_end_rendertarget(void) {
    sg_end_pass();
}


//---------------------------------------------------------------------------------
//--PRIMITIVE----------------------------------------------------------------------
//---------------------------------------------------------------------------------


sg_vertex_layout_state pk_pnt_layout() {
    return (sg_vertex_layout_state) {
        .buffers[0].stride = sizeof(pk_vertex_pnt),
        .attrs = {
            [0].format = SG_VERTEXFORMAT_FLOAT3,
            [1].format = SG_VERTEXFORMAT_FLOAT3,
            [2].format = SG_VERTEXFORMAT_FLOAT2,
        },
    };
}

sg_vertex_layout_state pk_skinned_layout() {
    return (sg_vertex_layout_state) {
        .buffers = {
            [0].stride = sizeof(pk_vertex_pnt),
            [1].stride = sizeof(pk_vertex_skin),
        },
        .attrs = {
            [0] = {.buffer_index = 0, .format = SG_VERTEXFORMAT_FLOAT3},
            [1] = {.buffer_index = 0, .format = SG_VERTEXFORMAT_FLOAT3},
            [2] = {.buffer_index = 0, .format = SG_VERTEXFORMAT_FLOAT2},
            [3] = {.buffer_index = 1, .format = SG_VERTEXFORMAT_UBYTE4},
            [4] = {.buffer_index = 1, .format = SG_VERTEXFORMAT_FLOAT4},
        }
    };
}

void pk_alloc_primitive(pk_primitive* primitive, uint16_t vbuf_count, uint16_t view_count) {
    pk_assert(primitive &&
        vbuf_count < SG_MAX_VERTEXBUFFER_BINDSLOTS &&
        view_count < SG_MAX_VIEW_BINDSLOTS
    );

    primitive->bindings.index_buffer = sg_alloc_buffer();

    for (uint16_t i = 0; i < vbuf_count; ++i) {
        if (i > SG_MAX_VERTEXBUFFER_BINDSLOTS) break;
        primitive->bindings.vertex_buffers[i] = sg_alloc_buffer();
    }

    for (uint16_t i = 0; i < view_count; ++i) {
        if (i > SG_MAX_VIEW_BINDSLOTS) break;
        primitive->bindings.views[i] = sg_alloc_view();
    }
}

void pk_init_primitive(pk_primitive* primitive, const pk_primitive_desc* desc) {
    pk_assert(primitive && desc);
    pk_release_primitive(primitive);

    sg_buffer_desc bufdesc = { 0 };
    bufdesc.usage.vertex_buffer = true;
    if (desc->is_mutable) {
        bufdesc.usage.write_transient = true;
        bufdesc.size = desc->vertices.size;
    } else {
        bufdesc.data = desc->vertices;
    }
    primitive->bindings.vertex_buffers[0] = sg_make_buffer(&bufdesc);

    if (desc->indices.size != 0) {
        bufdesc.usage.vertex_buffer = false;
        bufdesc.usage.index_buffer = true;
        if (desc->is_mutable) {
            bufdesc.size = desc->indices.size;
        } else {
            bufdesc.data = desc->indices;
        }
        primitive->bindings.index_buffer = sg_make_buffer(&bufdesc);
    }

    primitive->base_element = 0;
    primitive->num_elements = desc->num_elements;
}

static bool _pk_hashmap_init(pk_allocator* alloc, hashmap* map, size_t key_size, size_t value_size, size_t capacity) {
    map->key_size = key_size;
    map->value_size = value_size;
    map->capacity = capacity;
    map->count = 0;
    map->hash = hashmap_default_hash;
    map->eq = hashmap_default_eq;
    map->keys = pk_alloc(alloc, key_size * capacity);
    map->values = pk_alloc(alloc, value_size * capacity);
    map->used = (uint8_t*)pk_alloc(alloc, capacity);
    if (!map->keys || !map->values || !map->used) {
        pk_free(alloc, map->keys); pk_free(alloc, map->values); pk_free(alloc, map->used);
        return false;
    }
    memset(map->used, 0, capacity);
    return true;
}

bool pk_load_m3d(pk_allocator* allocator, pk_primitive* prim, pk_node* node, m3d_t* m3d) {
    pk_assert(m3d && prim);
    sg_resource_state bones_state = sg_query_buffer_state(prim->bindings.vertex_buffers[0]);
    bool has_skin = (m3d->numbone > 0 && m3d->numskin > 0 && bones_state == SG_RESOURCESTATE_ALLOC);

    typedef struct {
        uint32_t vertex_idx;
        uint32_t normal_idx;
        uint32_t texcoord_idx;
    } vertex_key;

    uint32_t max_vertices = m3d->numface * 3;
    pk_vertex_pnt* unique_pnt = pk_alloc(allocator, max_vertices * sizeof(pk_vertex_pnt));
    pk_vertex_skin* unique_skin = has_skin ? pk_alloc(allocator, max_vertices * sizeof(pk_vertex_skin)) : NULL;
    uint32_t* indices = pk_alloc(allocator, m3d->numface * 3 * sizeof(uint32_t));
    pk_assert(unique_pnt && indices);
    if (has_skin) pk_assert(unique_skin);

    size_t map_capacity = max_vertices * 2;
    hashmap vertex_map = {0};
    bool ok = _pk_hashmap_init(allocator, &vertex_map, sizeof(vertex_key), sizeof(uint32_t), map_capacity);
    pk_assert(ok);
    uint32_t vertex_count = 0;
    uint32_t index_count = 0;

    for (unsigned int i = 0; i < m3d->numface; i++) {
        m3d_face_t* face = &m3d->face[i];
        for (unsigned int j = 0; j < 3; j++) {
            vertex_key key = {
                .vertex_idx = face->vertex[j],
                .normal_idx = face->normal[j],
                .texcoord_idx = (m3d->tmap && face->texcoord[j] < m3d->numtmap) ? face->texcoord[j] : UINT32_MAX
            };

            uint32_t* existing_idx = (uint32_t*)hashmap_find(&vertex_map, &key);

            if (existing_idx) {
                indices[index_count++] = *existing_idx;
            } else {
                pk_vertex_pnt vtx;
                memcpy(&vtx.pos.X, &m3d->vertex[face->vertex[j]].x, 3 * sizeof(float));
                memcpy(&vtx.nrm.X, &m3d->vertex[face->normal[j]].x, 3 * sizeof(float));
                if (m3d->tmap && face->texcoord[j] < m3d->numtmap) {
                    vtx.uv.U = m3d->tmap[face->texcoord[j]].u;
                    vtx.uv.V = 1.0f - m3d->tmap[face->texcoord[j]].v;
                } else {
                    vtx.uv = HMM_V2(0.f, 0.f);
                }

                unique_pnt[vertex_count] = vtx;

                if (has_skin) {
                    pk_vertex_skin vskin = {0};
                    unsigned int s = m3d->vertex[face->vertex[j]].skinid;
                    if (s != M3D_UNDEF) {
                        for (int b = 0; b < 4; b++) {
                            vskin.indices[b] = (uint8_t)m3d->skin[s].boneid[b];
                            vskin.weights[b] = m3d->skin[s].weight[b];
                        }
                    } else {
                        vskin.indices[0] = 0;
                        vskin.weights[0] = 1.0f;
                        for (int b = 1; b < 4; b++) {
                            vskin.indices[b] = 0;
                            vskin.weights[b] = 0.0f;
                        }
                    }
                    unique_skin[vertex_count] = vskin;
                }

                hashmap_insert(&vertex_map, &key, &vertex_count);
                indices[index_count++] = vertex_count;
                vertex_count++;
            }
        }
    }

    pk_free(allocator, vertex_map.keys);
    pk_free(allocator, vertex_map.values);
    pk_free(allocator, vertex_map.used);

    sg_buffer_desc bd = { 0 };
    bd.usage.vertex_buffer = true;
    bd.data = (sg_range){ unique_pnt, vertex_count * sizeof(pk_vertex_pnt) };
    sg_init_buffer(prim->bindings.vertex_buffers[0], &bd);

    if (has_skin) {
        bd.usage.vertex_buffer = true;
        bd.data = (sg_range){ unique_skin, vertex_count * sizeof(pk_vertex_skin) };
        sg_init_buffer(prim->bindings.vertex_buffers[1], &bd);
    }

    stsvco_optimize(indices, index_count, vertex_count, 32);

    bd.usage.vertex_buffer = false;
    bd.usage.index_buffer = true;
    bd.data = (sg_range){ indices, index_count * sizeof(uint32_t) };
    sg_init_buffer(prim->bindings.index_buffer, &bd);

    if (node) {
        node->scale.X = m3d->scale;
        node->scale.Y = m3d->scale;
        node->scale.Z = m3d->scale;
    }

    prim->base_element = 0;
    prim->num_elements = index_count;

    pk_free(allocator, unique_pnt);
    pk_free(allocator, indices);
    if (unique_skin != NULL) { pk_free(allocator, unique_skin); }
    pk_printf("Loaded pk_primitive %s\n", m3d->name);
    return true;
}

void pk_release_primitive(pk_primitive* primitive) {
    pk_assert(primitive);
    for (int i = 0; i < SG_MAX_VERTEXBUFFER_BINDSLOTS; ++i) {
        sg_destroy_buffer(primitive->bindings.vertex_buffers[i]);
    }
    for (int i = 0; i < SG_MAX_VIEW_BINDSLOTS; ++i) {
        sg_destroy_view(primitive->bindings.views[i]);
    }
    sg_destroy_buffer(primitive->bindings.index_buffer);
}

void pk_texture_primitive(pk_primitive* primitive, const pk_texture* tex, int slot) {
    pk_assert(primitive && tex && slot < SG_MAX_TEXTURE_SAMPLER_PAIRS);
    primitive->bindings.samplers[slot] = tex->sampler;
    primitive->bindings.views[slot] = sg_make_view(&(sg_view_desc) {
        .texture.image = tex->image,
    });
}

void pk_draw_primitive(const pk_primitive* primitive, int num_instances) {
    pk_assert(primitive);
    sg_apply_bindings(&primitive->bindings);
    sg_draw(primitive->base_element, primitive->num_elements, num_instances);
}


//---------------------------------------------------------------------------------
//--NODE---------------------------------------------------------------------------
//---------------------------------------------------------------------------------


void pk_init_node(pk_node* node) {
    pk_assert(node);
    strncpy(node->name, "UNNAMED", PK_MAX_NAME_LEN - 1);
    node->name[PK_MAX_NAME_LEN - 1] = '\0';
    node->parent = NULL;
    node->position = HMM_V3(0, 0, 0);
    node->scale = HMM_V3(1, 1, 1);
    node->rotation = HMM_Q(0, 0, 0, 1);
}

HMM_Mat4 pk_node_transform(const pk_node* node) {
    pk_assert(node);

    HMM_Mat4 pos = HMM_Translate(node->position);
    HMM_Mat4 rot = HMM_QToM4(node->rotation);
    HMM_Mat4 scl = HMM_Scale(node->scale);

    HMM_Mat4 ret = HMM_MulM4(pos, HMM_MulM4(rot, scl));

    if (node->parent != NULL) {
        HMM_Mat4 parent_transform = pk_node_transform(node->parent);
        ret = HMM_MulM4(parent_transform, ret);
    }
    return ret;
}


//---------------------------------------------------------------------------------
//--MESH---------------------------------------------------------------------------
//---------------------------------------------------------------------------------


void pk_release_mesh(pk_mesh* mesh) {
    pk_assert(mesh);
    for (uint16_t i = 0; i < mesh->primitive_count; ++i) {
        pk_release_primitive(&mesh->primitives[i]);
    }
}

void pk_draw_mesh(pk_mesh* mesh, pk_vs_params_t* vs_params) {
    pk_assert(mesh && vs_params);
    vs_params->model = pk_node_transform(mesh->node);
    sg_apply_uniforms(UB_pk_vs_params, &(sg_range){vs_params, sizeof(pk_vs_params_t)});
    for (uint16_t i = 0; i < mesh->primitive_count; ++i) {
        pk_draw_primitive(&mesh->primitives[i], 1);
    }
}


//---------------------------------------------------------------------------------
//--MODEL/GLTF---------------------------------------------------------------------
//---------------------------------------------------------------------------------


static uint32_t* load_indices(pk_allocator* allocator, const cgltf_primitive* prim, size_t* index_count) {
    if (!prim->indices) {
        pk_printf("No indices found in model!\n");
        return NULL;
    }

    const cgltf_accessor* index_accessor = prim->indices;
    size_t gltf_index_count = index_accessor->count;
    *index_count = gltf_index_count;
    uint32_t* indices = pk_alloc(allocator, gltf_index_count * sizeof(uint32_t));
    pk_assert(indices);

    for (size_t i = 0; i < gltf_index_count; ++i) {
        uint32_t index = 0;
        cgltf_accessor_read_uint(index_accessor, i, &index, 1);
        indices[i] = index;
    }

    return indices;
}

static pk_vertex_pnt* interleave_attributes(pk_allocator* allocator, const cgltf_primitive* primitive, size_t* vertex_count) {
    cgltf_accessor* position_accessor = NULL;
    cgltf_accessor* normal_accessor = NULL;
    cgltf_accessor* uv_accessor = NULL;

    for (size_t i = 0; i < primitive->attributes_count; ++i) {
        const cgltf_attribute* attribute = &primitive->attributes[i];

        switch (attribute->type) {
        case cgltf_attribute_type_position:
            position_accessor = attribute->data;
            break;
        case cgltf_attribute_type_normal:
            normal_accessor = attribute->data;
            break;
        case cgltf_attribute_type_texcoord:
            uv_accessor = attribute->data;
            break;
        default:
            break;
        }
    }

    //This should fail, if there is not at least a position attribute...
    if (!position_accessor) {
        pk_printf("No position attribute found in gltf primitive!\n");
        return NULL;
    }

    size_t gltf_vertex_count = position_accessor->count;
    *vertex_count = gltf_vertex_count;

    pk_vertex_pnt* interleaved = pk_alloc(allocator, gltf_vertex_count * sizeof(pk_vertex_pnt));

    for (size_t i = 0; i < gltf_vertex_count; ++i) {
        pk_vertex_pnt vertex = {0};

        if (position_accessor) {
            cgltf_accessor_read_float(position_accessor, i, vertex.pos.Elements, 3);
        }
        if (normal_accessor) {
            cgltf_accessor_read_float(normal_accessor, i, vertex.nrm.Elements, 3);
        }
        if (uv_accessor) {
            cgltf_accessor_read_float(uv_accessor, i, vertex.uv.Elements, 2);
        }

        interleaved[i] = vertex;
    }

    return interleaved;
}

// keep as reminder for skinning
/*
static array_t<pk_vertex_skin> interleave_attributes_skin(const cgltf_primitive& primitive) {
    array_t<pk_vertex_skin> interleaved = {};

    const cgltf_accessor* jointsAccessor = nullptr;
    const cgltf_accessor* weightsAccessor = nullptr;

    // Find the accessors for joints and weights
    for (size_t i = 0; i < primitive.attributes_count; ++i) {
        const cgltf_attribute& attribute = primitive.attributes[i];
        switch (attribute.type) {
        case cgltf_attribute_type_joints:
            jointsAccessor = attribute.data;
            break;
        case cgltf_attribute_type_weights:
            weightsAccessor = attribute.data;
            break;
        default:
            break;
        }
    }

    if (weightsAccessor == nullptr || jointsAccessor == nullptr) {
        fprintf(stderr, "Missing skinning attributes (joints or weights) in primitive.\n");
        return interleaved;
    }

    size_t vertex_count = weightsAccessor->count;
    interleaved.resize(vertex_count);

    for (size_t i = 0; i < vertex_count; ++i) {
        pk_vertex_skin vertex = {};

        // Read joint indices (uint8_t)
        uint32_t joints[4] = { 0 };
        cgltf_accessor_read_uint(jointsAccessor, i, (uint32_t*)joints, 4);
        vertex.joints = pack_u32(joints[0], joints[1], joints[2], joints[3]);

        // Read weights (float), normalize to uint8_t range
        float weights[4] = { 0.0f };
        cgltf_accessor_read_float(weightsAccessor, i, weights, 4);
        vertex.weights = pack_f4_ubyte4n(weights[0], weights[1], weights[2], weights[3]);

        interleaved.insert(i, vertex);  // Assign the constructed vertex
    }

    return interleaved;
}
*/

static pk_node* load_scene_nodes(pk_allocator* allocator, cgltf_data* data, size_t* node_count) {
    pk_node* nodes = (pk_node*)pk_alloc(allocator, sizeof(pk_node) * data->nodes_count);
    pk_assert(nodes);
    *node_count = data->nodes_count;

    for (size_t i = 0; i < data->nodes_count; i++) {
        const cgltf_node* gl_node = &data->nodes[i];

        // Set node properties
        const char* nodeName = gl_node->name ? gl_node->name : "UNNAMED";
        strncpy(nodes[i].name, nodeName, PK_MAX_NAME_LEN - 1);
        nodes[i].name[sizeof(nodes[i].name) - 1] = '\0';

        if (gl_node->has_translation) {
            nodes[i].position = HMM_V3(gl_node->translation[0], gl_node->translation[1], gl_node->translation[2]);
        }
        else {
            nodes[i].position = HMM_V3(0.f, 0.f, 0.f);
        }

        if (gl_node->has_scale) {
            nodes[i].scale = HMM_V3(gl_node->scale[0], gl_node->scale[1], gl_node->scale[2]);
        }
        else {
            nodes[i].scale = HMM_V3(1.0f, 1.0f, 1.0f);
        }

        if (gl_node->has_rotation) {
            nodes[i].rotation = HMM_Q(
                gl_node->rotation[0],
                gl_node->rotation[1],
                gl_node->rotation[2],
                gl_node->rotation[3]
            );
        }
        else {
            nodes[i].rotation = HMM_Q(0.f, 0.f, 0.f, 1.0f);
        }
    }
    return nodes;
}

static void organize_nodes(pk_allocator* allocator, cgltf_data* data, pk_node* nodes) {
    size_t map_capacity = data->nodes_count * 2;
    hashmap node_map = {0};
    bool ok = _pk_hashmap_init(allocator, &node_map, sizeof(cgltf_node*), sizeof(pk_node), map_capacity);
    pk_assert(ok);

    for (size_t i = 0; i < data->nodes_count; ++i) {
        const cgltf_node* gl_node = &data->nodes[i];
        pk_node* current_node = &nodes[i];
        hashmap_insert(&node_map, &gl_node, &current_node);
    }
    for (size_t i = 0; i < data->nodes_count; ++i) {
        const cgltf_node* gl_node = &data->nodes[i];
        pk_node* current_node = &nodes[i];
        if (gl_node->parent) {
            pk_node** parent_ptr = (pk_node**)hashmap_find(&node_map, &gl_node->parent);
            current_node->parent = parent_ptr ? *parent_ptr : NULL;
        } else {
            current_node->parent = NULL;
        }
    }

    pk_free(allocator, node_map.keys);
    pk_free(allocator, node_map.values);
    pk_free(allocator, node_map.used);
}

static pk_primitive create_primitive(
    pk_vertex_pnt* vertices, size_t vertex_count,
    uint32_t* indices, size_t index_count) {

    stsvco_optimize(indices, (unsigned int)index_count, (unsigned int)vertex_count, 32);

    pk_primitive prim = {0};
    pk_primitive_desc desc = {0};
    desc.is_mutable = false;
    desc.num_elements = (int)index_count;
    desc.vertices = (sg_range){ vertices, vertex_count * sizeof(pk_vertex_pnt) };
    desc.indices = (sg_range){ indices, index_count * sizeof(uint32_t) };
    pk_init_primitive(&prim, &desc);
    return prim;
}

//--PUBLIC----------------------

bool pk_load_gltf(pk_allocator* allocator, pk_model* model, cgltf_data* data) {
    pk_assert(model && data);
    size_t node_count;
    pk_node* nodes = load_scene_nodes(allocator, data, &node_count);
    organize_nodes(allocator, data, nodes);

    model->nodes = nodes;
    model->node_count = (uint16_t)node_count;

    pk_printf("Scene node info:");
    for (uint16_t i = 0; i < model->node_count; ++i) {
        pk_printf("Node: %s\n", model->nodes[i].name);
        if (model->nodes[i].parent) {
            pk_printf("Parent: %s\n", model->nodes[i].parent->name);
        }
    }

    pk_mesh* meshes = pk_alloc(allocator, data->meshes_count * sizeof(pk_mesh));
    pk_assert(meshes);
    size_t mesh_idx = 0;

    //process nodes and assign meshes/models in one loop
    for (size_t i = 0; i < data->nodes_count; ++i) {
        const cgltf_node* gl_node = &data->nodes[i];
        pk_node* current_node = &model->nodes[i];

        //process meshes attached to this node
        if (gl_node->mesh) {

            const cgltf_mesh* gl_mesh = gl_node->mesh;
            pk_primitive* primitives = pk_alloc(allocator, gl_node->mesh->primitives_count * sizeof(pk_primitive));
            pk_assert(primitives);
            //bool is_skinned = (gl_node->skin != NULL);

            for (size_t j = 0; j < gl_mesh->primitives_count; ++j) {
                const cgltf_primitive* primitive = &gl_mesh->primitives[j];

                size_t vertex_count;
                pk_vertex_pnt* vertices = interleave_attributes(allocator, primitive, &vertex_count);
                size_t index_count;
                uint32_t* indices = load_indices(allocator, primitive, &index_count);

                if (vertex_count > 0 && index_count > 0) {
                    primitives[j] = create_primitive(vertices, vertex_count, indices, index_count);
                    pk_free(allocator, vertices);
                    pk_free(allocator, indices);
                    /*
                    if (is_skinned) {
                        array_t<pk_vertex_skin> skin_verts = interleave_attributes_skin(primitive);
                        sg_buffer_desc skin = {};
                        skin.type = SG_BUFFERTYPE_VERTEXBUFFER;
                        skin.usage = SG_USAGE_IMMUTABLE;
                        skin.data = sg_range{ skin_verts.data, skin_verts.count * sizeof(pk_vertex_skin) };
                        prim.bindings.vertex_buffers[1] = sg_make_buffer(skin);
                    }
                    */
                }
                else {
                    pk_printf("No vertices or indices found for mesh '%s'\n", gl_mesh->name ? gl_mesh->name : "Unnamed");
                }

            }

            meshes[mesh_idx].node = current_node;
            meshes[mesh_idx].primitives = primitives;
            meshes[mesh_idx].primitive_count = (uint16_t)gl_mesh->primitives_count;
            mesh_idx++;
        }
    }

    model->meshes = meshes;
    model->mesh_count = (uint16_t)data->meshes_count;
    return true;
}

pk_node* pk_find_model_node(const pk_model* model, const char* name) {
    pk_assert(model);
    for (int i = 0; i < model->node_count; ++i) {
        pk_node* node = &model->nodes[i];
        if (strcmp(node->name, name) == 0) {
            return node;
        }
    }
    return NULL;
}

void pk_set_model_texture(pk_model* model, const pk_texture* tex, int slot) {
    pk_assert(model && tex);
    for (uint16_t i = 0; i < model->mesh_count; ++i) {
        pk_mesh* mesh = &model->meshes[i];
        for (uint16_t j = 0; j < mesh->primitive_count; j++) {
            pk_texture_primitive(&mesh->primitives[j], tex, slot);
        }
    }
}

void pk_draw_model(pk_model* model, pk_vs_params_t* vs_params) {
    pk_assert(model && vs_params);
    for (uint16_t i = 0; i < model->mesh_count; ++i) {
        pk_mesh* mesh = &model->meshes[i];
        vs_params->model = pk_node_transform(mesh->node);
        pk_draw_mesh(mesh, vs_params);
    }
}

void pk_release_model(pk_allocator* allocator, pk_model* model) {
    pk_assert(model);
    for (uint16_t i = 0; i < model->mesh_count; ++i) {
        pk_mesh* mesh = &model->meshes[i];
        pk_release_mesh(mesh);
    }
    pk_free(allocator, model->meshes);
    pk_free(allocator, model->nodes);
}


//---------------------------------------------------------------------------------
//--GLTF_ANIM----------------------------------------------------------------------
//---------------------------------------------------------------------------------


static pk_gltf_anim_interp_type get_interpolation_type(cgltf_interpolation_type interpolation) {
    switch (interpolation) {
    case cgltf_interpolation_type_linear:
        return PK_ANIM_INTERP_LINEAR;
    case cgltf_interpolation_type_step:
        return PK_ANIM_INTERP_STEP;
    case cgltf_interpolation_type_cubic_spline:
        //force cubic spline to linear
        return PK_ANIM_INTERP_LINEAR;
    default:
        return PK_ANIM_INTERP_LINEAR;
    }
}

static void extract_animation_channel(
    pk_allocator* allocator,
    cgltf_animation_channel* gltf_channel,
    pk_gltf_anim_channel* pk_channel,
    pk_model* model, cgltf_data* data) {

    pk_channel->target_node = pk_find_model_node(model, gltf_channel->target_node->name);
    if (!pk_channel->target_node)
        return;

    //Determine which property is animated.
    switch (gltf_channel->target_path) {
    case cgltf_animation_path_type_translation:
        pk_channel->path = PK_ANIM_PATH_TRANSLATION;
        break;
    case cgltf_animation_path_type_rotation:
        pk_channel->path = PK_ANIM_PATH_ROTATION;
        break;
    case cgltf_animation_path_type_scale:
        pk_channel->path = PK_ANIM_PATH_SCALE;
        break;
    default:
        return;
    }

    int num_keyframes = (int)gltf_channel->sampler->input->count;
    pk_channel->num_keyframes = num_keyframes;

    pk_channel->keyframes = (pk_gltf_keyframe*)pk_alloc(allocator, sizeof(pk_gltf_keyframe) * num_keyframes);
    pk_assert(pk_channel->keyframes);

    //Determine the number of components expected.
    //Even if the sampler is cubic spline, we force linear so we expect
    //3 for translation/scale and 4 for rotation.
    cgltf_size components = (pk_channel->path == PK_ANIM_PATH_ROTATION) ? 4 : 3;

    for (int i = 0; i < num_keyframes; ++i) {
        pk_channel->keyframes[i].time = 0.0f;

        cgltf_accessor_read_float(gltf_channel->sampler->input, i,
            &pk_channel->keyframes[i].time, 1);

        pk_channel->keyframes[i].value = (float*)pk_alloc(allocator, sizeof(float) * components);
        pk_assert(pk_channel->keyframes[i].value);
        cgltf_accessor_read_float(gltf_channel->sampler->output, i,
            pk_channel->keyframes[i].value, components);

    }

    pk_channel->interpolation = get_interpolation_type(gltf_channel->sampler->interpolation);
}

static void load_gltf_animations(pk_allocator* allocator, cgltf_data* data, pk_gltf_anim* target, pk_model* model) {
    target->num_channels = 0;
    target->duration = 0;

    //Count total animation channels.
    for (int i = 0; i < data->animations_count; ++i) {
        cgltf_animation* anim = &data->animations[i];
        target->num_channels += (int)anim->channels_count;
    }

    target->channels = (pk_gltf_anim_channel*)pk_alloc(allocator, target->num_channels * sizeof(pk_gltf_anim_channel));
    pk_assert(target->channels);

    int channel_index = 0;
    for (int i = 0; i < data->animations_count; ++i) {
        cgltf_animation* anim = &data->animations[i];
        for (int j = 0; j < anim->channels_count; ++j) {
            cgltf_animation_channel* gltf_channel = &anim->channels[j];
            pk_gltf_anim_channel* pk_channel = &target->channels[channel_index++];
            extract_animation_channel(allocator, gltf_channel, pk_channel, model, data);
            //Update the overall duration.
            for (int k = 0; k < pk_channel->num_keyframes; ++k) {
                if (pk_channel->keyframes[k].time > target->duration) {
                    target->duration = pk_channel->keyframes[k].time;
                }
            }
        }
    }

    target->elapsed_time = 0.0f;
    target->loop = true;
    target->ready = true;
}

bool pk_load_gltf_anim(pk_allocator* allocator, pk_gltf_anim* anim, pk_model* model, cgltf_data* data) {
    if (data->animations_count > 0) {
        load_gltf_animations(allocator, data, anim, model);
        return true;
    }
    else {
        pk_printf("No animations found in gltf file.\n");
        return false;
    }
}

static void find_keyframes(float time, pk_gltf_anim_channel* channel, int* key1, int* key2, float* t) {
    int num_keyframes = channel->num_keyframes;
    for (int i = 0; i < num_keyframes - 1; ++i) {
        if (time >= channel->keyframes[i].time && time <= channel->keyframes[i + 1].time) {
            *key1 = i;
            *key2 = i + 1;
            float time1 = channel->keyframes[i].time;
            float time2 = channel->keyframes[i + 1].time;
            *t = (time - time1) / (time2 - time1);
            return;
        }
    }
    //Clamp to the last keyframe if time is beyond the range.
    *key1 = num_keyframes - 1;
    *key2 = num_keyframes - 1;
    *t = 0.0f;
}

static void interpolate_animation(pk_gltf_anim_channel* channel, float current_time) {
    pk_assert(channel);
    int key1 = 0, key2 = 0;
    float t = 0.f;
    find_keyframes(current_time, channel, &key1, &key2, &t);

    //For STEP interpolation, use the first keyframe's value.
    if (channel->interpolation == PK_ANIM_INTERP_STEP) {
        t = 0.0f;
    }

    pk_gltf_keyframe* kf1 = &channel->keyframes[key1];
    pk_gltf_keyframe* kf2 = &channel->keyframes[key2];


    switch(channel->path) {
        case PK_ANIM_PATH_TRANSLATION: {
            float result[3] = { 0  };
            for (int i = 0; i < 3; ++i) {
                result[i] = HMM_Lerp(kf1->value[i], t, kf2->value[i]);
            }
            channel->target_node->position = HMM_V3(result[0], result[1], result[2]);
        } break;
        case PK_ANIM_PATH_ROTATION: {
                HMM_Quat rot1 = HMM_Q(kf1->value[0], kf1->value[1], kf1->value[2], kf1->value[3]);
                HMM_Quat rot2 = HMM_Q(kf2->value[0], kf2->value[1], kf2->value[2], kf2->value[3]);
                channel->target_node->rotation = HMM_SLerp(rot1, t, rot2);
            } break;
        case PK_ANIM_PATH_SCALE: {
            float result[3] = { 0 };
            for (int i = 0; i < 3; ++i) {
                result[i] = HMM_Lerp(kf1->value[i], t, kf2->value[i]);
            }
            channel->target_node->scale = HMM_V3(result[0], result[1], result[2]);
        } break;
        default: break;
    }
}

//--PUBLIC--------------------------------------------------

void pk_play_gltf_anim(pk_gltf_anim* animation, float dt) {
    pk_assert(animation);
    if (!animation->ready) return;
    animation->elapsed_time += dt;
    if (animation->loop) {
        animation->elapsed_time = fmodf(animation->elapsed_time, animation->duration);
    }
    else if (animation->elapsed_time > animation->duration) {
        animation->elapsed_time = animation->duration;
    }

    for (int i = 0; i < animation->num_channels; ++i) {
        pk_gltf_anim_channel* channel = &animation->channels[i];
        if (channel->target_node) {
            interpolate_animation(channel, animation->elapsed_time);
        }
    }
}

void pk_release_gltf_anim(pk_allocator* allocator, pk_gltf_anim* anim) {
    pk_assert(anim);
    for (int i = 0; i < anim->num_channels; ++i) {
        pk_gltf_anim_channel* channel = &anim->channels[i];
        pk_assert(channel);
        for (int j = 0; j < channel->num_keyframes; ++j) {
            if (channel->keyframes[j].value != NULL) {
                pk_free(allocator, channel->keyframes[j].value);
            }
        }
        if (channel->keyframes != NULL) {
            pk_free(allocator, channel->keyframes);
        }
    }
    pk_free(allocator, anim->channels);
}


//---------------------------------------------------------------------------------
//--BONE_ANIM----------------------------------------------------------------------
//---------------------------------------------------------------------------------

static HMM_Mat4 HMM_TRS(HMM_Vec3 pos, HMM_Quat rotation, HMM_Vec3 scale) {
    HMM_Mat4 T = HMM_Translate(pos);
    HMM_Mat4 R = HMM_QToM4(rotation);
    HMM_Mat4 S = HMM_Scale(scale);
    return HMM_MulM4(HMM_MulM4(T, R), S);
}

static HMM_Vec3 HMM_RotateVec3(HMM_Vec3 v, HMM_Quat q) {
    //extract vector part of the quaternion
    HMM_Vec3 qv = HMM_V3(q.X, q.Y, q.Z);
    //compute cross product of qv and v
    HMM_Vec3 uv = HMM_Cross(qv, v);
    //compute cross product of qv and uv
    HMM_Vec3 uuv = HMM_Cross(qv, uv);
    //scale the first cross product by 2*w
    uv = HMM_MulV3F(uv, 2.0f * q.W);
    //scale the second cross product by 2
    uuv = HMM_MulV3F(uuv, 2.0f);
    //add components to the original vector
    return HMM_AddV3(v, HMM_AddV3(uv, uuv));
}

bool pk_load_bone_anims(pk_allocator* allocator, pk_bone_anim_set* set, m3d_t* m3d) {
    pk_assert(set && m3d);
    int i = 0, j = 0;

    memset(set, 0, sizeof(pk_bone_anim_set));

    if (!m3d->numbone) {
        pk_printf("M3d data does not contain bones!\n");
        return false;
    }

    set->bone_count = m3d->numbone + 1;
    set->bones = pk_alloc(allocator, set->bone_count * sizeof(pk_bone));
    pk_assert(set->bones);
    memset(set->bones, 0, sizeof(pk_bone) * set->bone_count);
    set->inv_bind_matrices = pk_alloc(allocator, set->bone_count * sizeof(HMM_Mat4));
    assert(set->inv_bind_matrices);
    set->anim_count = m3d->numaction;
    set->anims = pk_alloc(allocator, set->anim_count * sizeof(pk_bone_anim));
    pk_assert(set->anims);
    memset(set->anims, 0, set->anim_count * sizeof(pk_bone_anim));

    pk_transform* bind_poses = pk_alloc(allocator, set->bone_count * sizeof(pk_transform));
    pk_assert(bind_poses);
    memset(bind_poses, 0, sizeof(pk_transform) * set->bone_count);

    for (i = 0; i < (int)m3d->numbone; i++) {
        set->bones[i].parent = m3d->bone[i].parent;
        strncpy(set->bones[i].name, m3d->bone[i].name, PK_MAX_NAME_LEN - 1);
        set->bones[i].name[PK_MAX_NAME_LEN - 1] = '\0';

        bind_poses[i].pos.X = m3d->vertex[m3d->bone[i].pos].x * m3d->scale;
        bind_poses[i].pos.Y = m3d->vertex[m3d->bone[i].pos].y * m3d->scale;
        bind_poses[i].pos.Z = m3d->vertex[m3d->bone[i].pos].z * m3d->scale;
        bind_poses[i].rot.X = m3d->vertex[m3d->bone[i].ori].x;
        bind_poses[i].rot.Y = m3d->vertex[m3d->bone[i].ori].y;
        bind_poses[i].rot.Z = m3d->vertex[m3d->bone[i].ori].z;
        bind_poses[i].rot.W = m3d->vertex[m3d->bone[i].ori].w;

        bind_poses[i].rot = HMM_NormQ(bind_poses[i].rot);
        bind_poses[i].scale.X = bind_poses[i].scale.Y = bind_poses[i].scale.Z = 1.0f;

        // Child bones are stored in parent bone relative space, convert that into model space
        if (set->bones[i].parent >= 0) {
            bind_poses[i].rot = HMM_MulQ(bind_poses[set->bones[i].parent].rot, bind_poses[i].rot);
            bind_poses[i].pos = HMM_RotateVec3(bind_poses[i].pos, bind_poses[set->bones[i].parent].rot);
            bind_poses[i].pos = HMM_AddV3(bind_poses[i].pos, bind_poses[set->bones[i].parent].pos);
            bind_poses[i].scale = HMM_MulV3(bind_poses[i].scale, bind_poses[set->bones[i].parent].scale);
        }
    }

    // Add a "no bone" bone
    set->bones[i].parent = -1;
    strncpy(set->bones[i].name, "NO BONE", PK_MAX_NAME_LEN - 1);
    set->bones[i].name[PK_MAX_NAME_LEN - 1] = '\0';
    bind_poses[i].pos = HMM_V3(0.f, 0.f, 0.f);
    bind_poses[i].rot = HMM_Q(0.f, 0.f, 0.f, 1.0f);
    bind_poses[i].scale = HMM_V3(1.f, 1.f, 1.f);

    //pre-compute inverse bind pose matrices
    for (i = 0; i < set->bone_count; i++) {
        HMM_Mat4 bind_mat = HMM_TRS(bind_poses[i].pos, bind_poses[i].rot, bind_poses[i].scale);
        set->inv_bind_matrices[i] = HMM_InvGeneralM4(bind_mat);
    }

    pk_free(allocator, bind_poses);

    // Load animations
    for (unsigned int a = 0; a < m3d->numaction; a++) {
        int keyframe_count = (int)m3d->action[a].numframe;
        set->anims[a].keyframe_count = keyframe_count;
        set->anims[a].keyframes = pk_alloc(allocator, keyframe_count * sizeof(pk_bone_keyframe));

        for (int k = 0; k < keyframe_count; k++) {
            set->anims[a].keyframes[k].time = (float)m3d->action[a].frame[k].msec;
            set->anims[a].keyframes[k].pose = pk_alloc(allocator, set->bone_count * sizeof(pk_transform));

            m3db_t* pose = m3d_pose(m3d, a, m3d->action[a].frame[k].msec);
            if (pose != NULL) {
                for (j = 0; j < (int)m3d->numbone; j++) {
                    set->anims[a].keyframes[k].pose[j].pos.X = m3d->vertex[pose[j].pos].x * m3d->scale;
                    set->anims[a].keyframes[k].pose[j].pos.Y = m3d->vertex[pose[j].pos].y * m3d->scale;
                    set->anims[a].keyframes[k].pose[j].pos.Z = m3d->vertex[pose[j].pos].z * m3d->scale;
                    HMM_Quat rot = HMM_Q(
                        m3d->vertex[pose[j].ori].x,
                        m3d->vertex[pose[j].ori].y,
                        m3d->vertex[pose[j].ori].z,
                        m3d->vertex[pose[j].ori].w
                    );

                    set->anims[a].keyframes[k].pose[j].rot = HMM_NormQ(rot);
                    set->anims[a].keyframes[k].pose[j].scale.X = set->anims[a].keyframes[k].pose[j].scale.Y = set->anims[a].keyframes[k].pose[j].scale.Z = 1.0f;
                }
                // "no bone" default
                set->anims[a].keyframes[k].pose[j].pos = HMM_V3(0.f, 0.f, 0.f);
                set->anims[a].keyframes[k].pose[j].rot = HMM_Q(0.f, 0.f, 0.f, 1.0f);
                set->anims[a].keyframes[k].pose[j].scale = HMM_V3(1.f, 1.f, 1.f);
                M3D_FREE(pose);
            }
        }
    }
    return true;
}

void pk_sample_bone_anim(pk_transform* pose, pk_bone_anim_set* set, pk_bone_anim_state* state, float dt) {
    if (!pose || !set || !state || !set->anims || state->anim < 0 || state->anim >= set->anim_count) {
        return;
    }

    pk_bone_anim* anim = &set->anims[state->anim];

    state->time += dt * 1000.0f;
    int kf_count = anim->keyframe_count;
    if (kf_count < 2) return;

    float duration = anim->keyframes[kf_count-1].time;

    if (state->loop) {
        while (state->time >= duration) state->time -= duration;
        while (state->time < 0) state->time += duration;
    } else {
        if (state->time >= duration) state->time = duration - 1;
        if (state->time < 0) state->time = 0;
    }

    int k0 = 0, k1 = 1;
    for (int k = 0; k < kf_count - 1; ++k) {
        if (state->time >= anim->keyframes[k].time && state->time < anim->keyframes[k+1].time) {
            k0 = k;
            k1 = k+1;
            break;
        }
    }

    //If looping and time is past last keyframe, interpolate between last and first...
    if (state->loop && state->time >= anim->keyframes[kf_count-1].time) {
        k0 = kf_count - 1;
        k1 = 0;
    }
    float t0 = anim->keyframes[k0].time;
    float t1 = anim->keyframes[k1].time;
    float time_delta = (k1 == 0 && state->loop) ? (duration - t0 + t1) : (t1 - t0);

    //Avoid division by zero if keyframes have same timestamp
    float alpha = (time_delta > 0.0f) ? ((state->time - t0) / time_delta) : 0.0f;

    for (int id = 0; id < set->bone_count; id++) {
        pk_transform* pose0 = &anim->keyframes[k0].pose[id];
        pk_transform* pose1 = &anim->keyframes[k1].pose[id];
        pose[id].pos = HMM_LerpV3(pose0->pos, alpha, pose1->pos);
        pose[id].rot = HMM_SLerp(pose0->rot, alpha, pose1->rot);
        pose[id].scale = HMM_LerpV3(pose0->scale, alpha, pose1->scale);
    }
}

void pk_blend_poses(pk_transform* pose_a, const pk_transform* pose_b, float weight, int bone_count) {
    if (!pose_a || !pose_b) return;
    for (int i = 0; i < bone_count; i++) {
        pose_a[i].pos = HMM_LerpV3(pose_a[i].pos, weight, pose_b[i].pos);
        pose_a[i].rot = HMM_SLerp(pose_a[i].rot, weight, pose_b[i].rot);
        pose_a[i].scale = HMM_LerpV3(pose_a[i].scale, weight, pose_b[i].scale);
    }
}

void pk_local_to_model_pose(pk_transform* model_pose, const pk_transform* local_pose, pk_bone_anim_set* set) {
    if (!model_pose || !local_pose || !set) return;

    for (int i = 0; i < set->bone_count; i++) {
        model_pose[i] = local_pose[i];
        if (set->bones[i].parent >= 0) {
            int parent = set->bones[i].parent;
            model_pose[i].rot = HMM_MulQ(model_pose[parent].rot, local_pose[i].rot);
            model_pose[i].pos = HMM_RotateVec3(local_pose[i].pos, model_pose[parent].rot);
            model_pose[i].pos = HMM_AddV3(model_pose[i].pos, model_pose[parent].pos);
            model_pose[i].scale = HMM_MulV3(local_pose[i].scale, model_pose[parent].scale);
        }
    }
}

void pk_apply_pose(HMM_Mat4* trs, const pk_transform* pose, pk_bone_anim_set* set) {
    if (!trs || !pose || !set) return;

    pk_transform model_pose[PK_MAX_BONES] = {0};
    pk_local_to_model_pose(model_pose, pose, set);
    for (int id = 0; id < set->bone_count; id++) {
        HMM_Mat4 anim_mat = HMM_TRS(model_pose[id].pos, model_pose[id].rot, model_pose[id].scale);
        trs[id] = HMM_MulM4(anim_mat, set->inv_bind_matrices[id]);
    }
}

void pk_play_bone_anim(HMM_Mat4* trs, pk_bone_anim_set* set, pk_bone_anim_state* state, float dt){
    if (!trs || !set || !state || !set->anims || state->anim < 0 || state->anim >= set->anim_count) {
        return;
    }

    pk_transform pose[PK_MAX_BONES] = {0};
    pk_sample_bone_anim(pose, set, state, dt);
    pk_apply_pose(trs, pose, set);
}

void pk_release_bone_anims(pk_allocator* allocator, pk_bone_anim_set* set) {
    if (!set) return;

    if (set->anims) {
        for (int a = 0; a < set->anim_count; ++a) {
            if (set->anims[a].keyframes) {
                for (int k = 0; k < set->anims[a].keyframe_count; ++k) {
                    if (set->anims[a].keyframes[k].pose) {
                        pk_free(allocator, set->anims[a].keyframes[k].pose);
                    }
                }
                pk_free(allocator, set->anims[a].keyframes);
            }
        }
        pk_free(allocator, set->anims);
    }

    if (set->inv_bind_matrices) {
        pk_free(allocator, set->inv_bind_matrices);
    }

    if (set->bones) {
        pk_free(allocator, set->bones);
    }
}


//--------------------------------------------------------------------------
//--IMAGE-LOADING-----------------------------------------------------------
//--------------------------------------------------------------------------

typedef struct {
    pk_image_loaded_callback loaded_cb;
    pk_fail_callback fail_cb;
    void* udata;
} image_request_data;

// from https://github.com/phoboslab/qoi/blob/master/qoiconv.c
#define ENDS_WITH(str, end) (strcmp(str + strlen(str) - (sizeof(end)-1), end) == 0)

static sg_pixel_format _pk_dds_to_sg_pixelformt(ddsktx_format fmt) {
    switch(fmt) {
        case DDSKTX_FORMAT_BC1:     return SG_PIXELFORMAT_BC1_RGBA; break;
        case DDSKTX_FORMAT_BC2:     return SG_PIXELFORMAT_BC2_RGBA; break;
        case DDSKTX_FORMAT_BC3:     return SG_PIXELFORMAT_BC3_RGBA; break;
        case DDSKTX_FORMAT_BC4:     return SG_PIXELFORMAT_BC4_R; break;
        case DDSKTX_FORMAT_BC5:     return SG_PIXELFORMAT_BC5_RG; break;
        case DDSKTX_FORMAT_BC6H:    return SG_PIXELFORMAT_BC6H_RGBF; break;
        case DDSKTX_FORMAT_BC7:     return SG_PIXELFORMAT_BC7_RGBA; break;
        case DDSKTX_FORMAT_A8:
        case DDSKTX_FORMAT_R8:      return SG_PIXELFORMAT_R8; break;
        case DDSKTX_FORMAT_RGBA8:
        case DDSKTX_FORMAT_RGBA8S:  return SG_PIXELFORMAT_RGBA8; break;
        case DDSKTX_FORMAT_RG16:    return SG_PIXELFORMAT_RG16; break;
        case DDSKTX_FORMAT_RGB8:    return SG_PIXELFORMAT_RGBA8; break;
        case DDSKTX_FORMAT_R16:     return SG_PIXELFORMAT_R16; break;
        case DDSKTX_FORMAT_R32F:    return SG_PIXELFORMAT_R32F; break;
        case DDSKTX_FORMAT_R16F:    return SG_PIXELFORMAT_R16F; break;
        case DDSKTX_FORMAT_RG16F:   return SG_PIXELFORMAT_RG16F; break;
        case DDSKTX_FORMAT_RG16S:   return SG_PIXELFORMAT_RG16; break;
        case DDSKTX_FORMAT_RGBA16F: return SG_PIXELFORMAT_RGBA16F; break;
        case DDSKTX_FORMAT_RGBA16:  return SG_PIXELFORMAT_RGBA16; break;
        case DDSKTX_FORMAT_BGRA8:   return SG_PIXELFORMAT_BGRA8; break;
        case DDSKTX_FORMAT_RGB10A2: return SG_PIXELFORMAT_RGB10A2; break;
        case DDSKTX_FORMAT_RG11B10F:return SG_PIXELFORMAT_RG11B10F; break;
        case DDSKTX_FORMAT_RG8:     return SG_PIXELFORMAT_RG8; break;
        case DDSKTX_FORMAT_RG8S:    return SG_PIXELFORMAT_RG8; break;
        default: return SG_PIXELFORMAT_NONE;
    }
}

static sg_image_type _pk_dds_to_sg_image_type(const ddsktx_texture_info* tc) {
    if (tc->flags & DDSKTX_TEXTURE_FLAG_CUBEMAP) {
        return SG_IMAGETYPE_CUBE;
    }
    if (tc->flags & DDSKTX_TEXTURE_FLAG_VOLUME) {
        return SG_IMAGETYPE_3D;
    }
    if (tc->num_layers > 1) {
        return SG_IMAGETYPE_ARRAY;
    }
    return SG_IMAGETYPE_2D;
}

static int _pk_dds_num_subs(const ddsktx_texture_info* tc, int mip) {
    if (tc->flags & DDSKTX_TEXTURE_FLAG_CUBEMAP) {
        return DDSKTX_CUBE_FACE_COUNT;
    }
    if (tc->flags & DDSKTX_TEXTURE_FLAG_VOLUME) {
        const int depth = tc->depth >> mip;
        return depth < 1 ? 1 : depth;
    }
    return tc->num_layers;
}

static void _pk_dds_get_sub(const ddsktx_texture_info* tc, ddsktx_sub_data* sub, const sfetch_response_t* response, int idx, int mip) {
    const bool is_layered = !(tc->flags & (DDSKTX_TEXTURE_FLAG_CUBEMAP | DDSKTX_TEXTURE_FLAG_VOLUME));
    ddsktx_get_sub(tc, sub, response->buffer.ptr, (int)response->buffer.size,
        is_layered ? idx : 0, is_layered ? 0 : idx, mip);
}

static void _pk_log_fetch_error(const sfetch_response_t* response) {
    switch (response->error_code) {
    case SFETCH_ERROR_FILE_NOT_FOUND: pk_printf("File not found: %s\n", response->path); break;
    case SFETCH_ERROR_NO_BUFFER: pk_printf("No buffer provided for: %s\n", response->path); break;
    case SFETCH_ERROR_BUFFER_TOO_SMALL: pk_printf("Buffer too small: %s\n", response->path); break;
    case SFETCH_ERROR_UNEXPECTED_EOF: pk_printf("Unexpected EOF for: %s\n", response->path); break;
    case SFETCH_ERROR_INVALID_HTTP_STATUS: pk_printf("Invalid HTTP status for: %s\n", response->path); break;
    case SFETCH_ERROR_CANCELLED: pk_printf("Fetch cancelled for: %s\n", response->path); break;
    case SFETCH_ERROR_JS_OTHER: pk_printf("JavaScript error for: %s\n", response->path); break;
    default: break;
    }
}

static void _pk_try_image_fail(const sfetch_response_t* response, image_request_data data) {
    if (data.fail_cb != NULL) {
        data.fail_cb(response, data.udata);
    } else {
        sg_image_desc desc = _pk_checker_image_desc();
        data.loaded_cb(&desc, data.udata);
    }
}

static void _pk_img_fetch_callback(const sfetch_response_t* response) {
    image_request_data data = *(image_request_data*)response->user_data;

    sg_image_desc desc = { 0 };

    if (response->fetched) {
        if (ENDS_WITH(response->path, ".png")) {
            cp_image_t result = cp_load_png_mem(response->buffer.ptr, (int)response->buffer.size);
            if (!result.pix) {
                _pk_try_image_fail(response, data);
                return;
            }
            desc.data = (sg_range){result.pix, result.w * result.h * 4};
            desc.width = result.w;
            desc.height = result.h;
            desc.pixel_format = SG_PIXELFORMAT_RGBA8;
            data.loaded_cb(&desc, data.udata);
        }
        else if (ENDS_WITH(response->path, ".qoi")) {
            qoi_desc qoi = { 0 };
            void* pix = qoi_decode(response->buffer.ptr, (int)response->buffer.size, &qoi, 4);
            if(!pix) {
                _pk_try_image_fail(response, data);
                return;
            }
            desc.data = (sg_range){pix, qoi.width * qoi.height * 4};
            desc.width = qoi.width;
            desc.height = qoi.height;
            desc.pixel_format = SG_PIXELFORMAT_RGBA8;
            data.loaded_cb(&desc, data.udata);
        } else if (ENDS_WITH(response->path, ".webp")) {
            int width, height;
            unsigned char* pix = twp_read_from_memory((void*)response->buffer.ptr, (int)response->buffer.size, &width, &height, twp_FORMAT_RGBA, 0);
            if (!pix) {
                _pk_try_image_fail(response, data);
                return;
            }
            desc.data = (sg_range){pix, width * height * 4};
            desc.width = width;
            desc.height = height;
            desc.pixel_format = SG_PIXELFORMAT_RGBA8;
            data.loaded_cb(&desc, data.udata);
        } else if (ENDS_WITH(response->path, ".dds")) {
            ddsktx_texture_info tc = {0};
            if (ddsktx_parse(&tc, (const void*)response->buffer.ptr, (int)response->buffer.size, NULL)) {
                desc.type = _pk_dds_to_sg_image_type(&tc);
                desc.num_mipmaps = tc.num_mips;
                desc.num_slices = _pk_dds_num_subs(&tc, 0);
                desc.pixel_format = _pk_dds_to_sg_pixelformt(tc.format);
                desc.width = tc.width;
                desc.height = tc.height;

                //sokol_gfx wants every mip level (and every slice/face within a level)
                //packed into one continuous block, so measure first, then copy
                size_t total_size = 0;
                for (int mip = 0; mip < tc.num_mips; mip++) {
                    for (int sub = 0; sub < _pk_dds_num_subs(&tc, mip); sub++) {
                        ddsktx_sub_data sub_data;
                        _pk_dds_get_sub(&tc, &sub_data, response, sub, mip);
                        total_size += (size_t)sub_data.size_bytes;
                    }
                }

                pk_allocator allocator = pk_default_allocator();
                uint8_t* ptr = pk_alloc(&allocator, total_size);
                pk_assert(ptr);
                size_t offset = 0;
                for (int mip = 0; mip < tc.num_mips; mip++) {
                    for (int sub = 0; sub < _pk_dds_num_subs(&tc, mip); sub++) {
                        ddsktx_sub_data sub_data;
                        _pk_dds_get_sub(&tc, &sub_data, response, sub, mip);
                        memcpy(ptr + offset, sub_data.buff, (size_t)sub_data.size_bytes);
                        offset += (size_t)sub_data.size_bytes;
                    }
                }
                desc.data = (sg_range){ ptr, total_size };
                data.loaded_cb(&desc, data.udata);
            } else {
                pk_printf("Failed to parse DDS image: %s\n", response->path);
                _pk_try_image_fail(response, data);
            }
        }
        else {
            pk_printf("Unsupported image format: %s\n", response->path);
            _pk_try_image_fail(response, data);
        }
    }
    else if (response->failed) {
        _pk_log_fetch_error(response);
        _pk_try_image_fail(response, data);
    }
}

void pk_release_image_desc(pk_allocator* allocator, sg_image_desc *desc) {
    pk_assert(desc);
    if (desc->data.ptr && desc->data.ptr != (const void*)_checker_pixels) {
        pk_free(allocator, (void*)desc->data.ptr);
    }
    desc->data = (sg_range){0};
}

sfetch_handle_t pk_load_image_data(const pk_image_request* req) {
    image_request_data data = {
        .loaded_cb = req->loaded_cb,
        .fail_cb = req->fail_cb,
        .udata = req->udata,
    };

    return sfetch_send(&(sfetch_request_t) {
        .path = req->path,
        .callback = _pk_img_fetch_callback,
        .buffer = req->buffer,
        .user_data = SFETCH_RANGE(data),
    });
}


//-----------------------------------------------------------------------
//--M3D-LOADING----------------------------------------------------------
//-----------------------------------------------------------------------


typedef struct {
    pk_m3d_loaded_callback loaded_cb;
    pk_fail_callback fail_cb;
    void* udata;
} m3d_request_data;

void pk_release_m3d_data(m3d_t* data) {
    m3d_free(data);
}

static void _m3d_fetch_callback(const sfetch_response_t* response) {
    m3d_request_data data = *(m3d_request_data*)response->user_data;

    if (response->fetched) {
        m3d_t* m3d = m3d_load((unsigned char*)response->buffer.ptr, NULL, NULL, NULL);
        if (m3d != NULL && data.loaded_cb != NULL) {
            data.loaded_cb(m3d, data.udata);
        }
        if (!m3d) {
            data.fail_cb(response, data.udata);
        }
    }
    else if (response->failed) {
        _pk_log_fetch_error(response);
        if (data.fail_cb != NULL) {
            data.fail_cb(response, data.udata);
        }
    }
}

sfetch_handle_t pk_load_m3d_data(const pk_m3d_request* req) {
    m3d_request_data data = {
        .loaded_cb = req->loaded_cb,
        .fail_cb = req->fail_cb,
    };

    return sfetch_send(&(sfetch_request_t) {
        .path = req->path,
        .callback = _m3d_fetch_callback,
        .buffer = req->buffer,
        .user_data = SFETCH_RANGE(data),
    });
}


//-------------------------------------------------------------------------
//--GLTF_LOADING-----------------------------------------------------------
//-------------------------------------------------------------------------


typedef struct {
    pk_gltf_loaded_callback loaded_cb;
    pk_fail_callback fail_cb;
    void* udata;
} gltf_request_data;

static void _gltf_fetch_callback(const sfetch_response_t* response) {
    gltf_request_data data = *(gltf_request_data*)response->user_data;

    if (response->fetched) {
        cgltf_options options = {0};
        cgltf_data* gltf = NULL;
        cgltf_result result = cgltf_parse(
            &options,
            response->buffer.ptr,
            response->buffer.size,
            &gltf
        );

        if (result != cgltf_result_success) {
            pk_printf("Failed to load glTF file: %s", response->path);
            return;
        }

        result = cgltf_load_buffers(&options, gltf, response->path);
        if (result != cgltf_result_success) {
            pk_printf("Failed to load glTF buffers: %s", response->path);
            cgltf_free(gltf);
            return;
        }

        if (gltf != NULL && data.loaded_cb != NULL) {
            data.loaded_cb(gltf, data.udata);
        }

    }
    else if (response->failed) {
        _pk_log_fetch_error(response);
        if (data.fail_cb != NULL) {
            data.fail_cb(response, data.udata);
        }
    }
}

sfetch_handle_t pk_load_gltf_data(const pk_gltf_request* req) {
    gltf_request_data data = {0};
    data.loaded_cb = req->loaded_cb;
    data.fail_cb = req->fail_cb;
    data.udata = req->udata;

    sfetch_request_t r = {0};
    r.path = req->path;
    r.callback = _gltf_fetch_callback;
    r.buffer = req->buffer;
    r.user_data = SFETCH_RANGE(data);
    return sfetch_send(&r);
}

void pk_release_gltf_data(cgltf_data* data) {
    cgltf_free(data);
}
