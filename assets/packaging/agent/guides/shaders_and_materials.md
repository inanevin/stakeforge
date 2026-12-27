# Stakeforge Shaders, Materials & Custom Shader Cooking Guide

All Stakeforge shaders are compiled with **DXC targeting Shader Model 6.6** (`vs_6_6`, `ps_6_6`, `cs_6_6`), **HLSL 2021** (`-HV 2021`), and **`-WX` (warnings treated as errors)**. Unused variables or implicit truncations will fail shader cooking.

---

## 1. Global Root Signature, Bindless Access & Includes

Every built-in graphics and compute pipeline shares one global bind layout (`render_globals_t::get_global_bind_layout()` / `get_global_compute_bind_layout()`):

### Root Constants (`param_index = 0`, `b0, space0`)

Declared in `"layout_defines.hlsl"` (and pulled in automatically by `"stock_renderer/definitions/definitions.hlsl"`):

```hlsl
cbuffer sfg_constants : register(b0, space0)
{
    uint sfg_constant_global0; // slot 0: bindless CBV index of sfg_globals
    uint sfg_constant_rp0;     // slot 1: SFG_SCENE_CBV (sfg_gpu_scene)
    uint sfg_constant_rp1;     // slot 2: SFG_VIEW_INDEX (0 = main camera)
    uint sfg_constant_rp2;     // slot 3: SFG_DRAW_ID (draw/material/instance index)
    uint sfg_constant_rp3;     // slot 4: SFG_PASS0
    uint sfg_constant_rp4;     // slot 5: SFG_PASS1
    uint sfg_constant_rp5;     // slot 6: SFG_PASS2
    uint sfg_constant_rp6;     // slot 7: SFG_PASS3
};

struct sfg_globals
{
    float sfg_global_delta;
    float sfg_global_elapsed;
};
```

### Immutable Static Samplers (`space0`)

| Register | Alias (`layout_defines.hlsl`) | Mode | Stages |
| --- | --- | --- | --- |
| `s0` | `sfg_smp_linear` | Clamped trilinear | Pixel / Compute |
| `s1` | `sfg_smp_nearest` | Clamped point | Pixel / Compute |
| `s2` | `static_sampler_nearest_repeat` | Repeat point | Pixel / Compute |
| `s3` | `sfg_smp_shadow` | Clamped linear comparison `lequal`, white border | Graphics pixel only |
| `s4` | `sfg_smp_shadow_cube` | Clamped linear comparison `lequal`, white border | Graphics pixel only |

### Bindless Descriptor Heap Helpers

- `sfg_get_cbv<T>(uint index)` / `sfg_get_cbv_non_uniform<T>(uint index)` -> `ConstantBuffer<T>`
- `sfg_get_ssbo<T>(uint index)` -> `StructuredBuffer<T>`
- `sfg_get_rws_buffer<T>(uint index)` -> `RWStructuredBuffer<T>`
- `sfg_get_texture<T>(uint index)` / `sfg_get_texture_non_uniform<T>(uint index)` -> `Texture2D`/`RWTexture2D`/`TextureCube`
- `sfg_get_sampler_state_non_uniform(uint index)` -> `SamplerDescriptorHeap[NonUniformResourceIndex(index)]`
- `sfg_sample_material_tex2d(mat, slot, uv)` / `sfg_get_material_sampler_index(mat, slot)` (in `"stock_renderer/definitions/definitions.hlsl"`)
- Invalid descriptor sentinel: `SFG_INVALID_GPU_INDEX` (`0xffffffffu`).

### Standard Include Paths

The cooker always searches the shader's own directory first, then `cook_options.include_dirs` (default `["assets/shaders/"]`, resolved relative to the editor/game running directory). For IDE navigation and reference, the editor also mirrors the engine shader includes (read-only) to `Intermediate/Shaders/` and registers it in `shadertoolsconfig.json` and `.vscode/settings.json`:
- Core utilities: `"layout_defines.hlsl"`, `"packing_utils.hlsl"`, `"depth.hlsl"`, `"normal.hlsl"`, `"cubemap.hlsl"`
- Stock renderer defs: `"stock_renderer/definitions/definitions.hlsl"`
- Pass includes:
  - Objects: `"stock_renderer/object/surface_common.hlsl"`, `"stock_renderer/object/lit_pass.hlsl"`, `"stock_renderer/object/unlit_pass.hlsl"`
  - Sprites: `"stock_renderer/sprite/sprite_common.hlsl"`, `"stock_renderer/sprite/sprite_lit_pass.hlsl"`, `"stock_renderer/sprite/sprite_unlit_pass.hlsl"`
  - Particles: `"stock_renderer/sprite/particle_common.hlsl"`, `"stock_renderer/sprite/particle_pass.hlsl"`, `"stock_renderer/sprite/particle_lit_pass.hlsl"`
  - Decals: `"stock_renderer/decal/decal_common.hlsl"`, `"stock_renderer/decal/decal_pass.hlsl"`
  - Lines: `"stock_renderer/line/line_common.hlsl"`, `"stock_renderer/line/line_pass.hlsl"`
  - Skybox: `"stock_renderer/sky/skybox_pass.hlsl"`
  - UI Canvas: `"canvas/ui.hlsl"`

---

## 2. Authoring Material Shaders (Pass Structure & Hooks)

Stock material shaders do **not** write `VSMain` / `PSMain` from scratch. Instead, they declare `SFG_MATERIAL_*` metadata, define `struct material_data`, implement the pass evaluation hook(s), and `#include` the stock pass template at the bottom of the file:

```hlsl
SFG_MATERIAL_TEXTURE("albedo_map", sfg_texture2d)
SFG_MATERIAL_SAMPLER("albedo_sampler")
SFG_MATERIAL_PARAM_VEC4("base_color", sfg_color, 1.0, 1.0, 1.0, 1.0)
SFG_MATERIAL_PARAM_F32("roughness", 0.5, 0.0, 1.0)
SFG_MATERIAL_PARAM_F32("alpha_cutoff", 0.5, 0.0, 1.0)

#include "stock_renderer/object/surface_common.hlsl"

struct material_data
{
    float4 base_color;
    float  roughness;
    float  alpha_cutoff;
};

float sfg_eval_alpha_test(float2 uv, sfg_gpu_material mat, material_data mat_data)
{
    float alpha = sfg_sample_material_tex2d(mat, 0, uv).a * mat_data.base_color.a;
    return alpha - mat_data.alpha_cutoff; // < 0.0 discards in USE_ALPHA_CUTOFF pass
}

sfg_surface_output sfg_eval_surface(sfg_surface_input input, sfg_gpu_material mat, material_data mat_data)
{
    sfg_surface_output o = sfg_default_surface_output();
    float4 tex = sfg_sample_material_tex2d(mat, 0, input.uv);
    o.albedo = tex.rgb * mat_data.base_color.rgb;
    o.alpha = tex.a * mat_data.base_color.a;
    o.normal = normalize(input.world_normal);
    o.roughness = mat_data.roughness;
    return o;
}

#include "stock_renderer/object/lit_pass.hlsl"
```

### Optional Custom Vertex Deformation (`object_shader`)

Before `#include "stock_renderer/object/lit_pass.hlsl"` (or `unlit_pass.hlsl`), define `SFG_CUSTOM_VERTEX` and implement `sfg_modify_vertex`:

```hlsl
#define SFG_CUSTOM_VERTEX
void sfg_modify_vertex(inout sfg_vertex_data v, sfg_gpu_entity entity, sfg_gpu_material mat, material_data mat_data)
{
    sfg_globals globals = sfg_get_cbv<sfg_globals>(sfg_constant_global0);
    v.local_pos.y += sin(globals.sfg_global_elapsed + v.local_pos.x) * 0.1;
}
```

### Other Material Shader Hooks

- **Sprites** (`sprite_lit_shader` / `sprite_unlit_shader`): define `sfg_eval_sprite(sfg_sprite_input, sfg_gpu_material, material_data)` then include `sprite_lit_pass.hlsl` or `sprite_unlit_pass.hlsl`.
- **Particles** (`particle_shader`): define `sfg_eval_particle(...)` then include `particle_pass.hlsl` (unlit), or define `sfg_eval_particle_lit(sfg_particle_lit_input, sfg_gpu_material, material_data)` returning `sfg_particle_lit_surface` then include `particle_lit_pass.hlsl` (forward-lit).
- **Decals** (`decal_shader`): define decal surface eval then include `decal_pass.hlsl`.
- **Lines** (`line_shader`): define `sfg_eval_line(...)` then include `line_pass.hlsl`.
- **Skybox** (`skybox_shader`): define `sfg_eval_sky(float3 direction, sfg_gpu_material mat, material_data mat_data)` then include `skybox_pass.hlsl`.

---

## 3. Material Metadata Macros & Packing Rules

The shader cooker scans raw HLSL for these macros (and prepends empty `#define` stubs before invoking DXC):

| Macro | Arguments | Limits / Notes |
| --- | --- | --- |
| `SFG_MATERIAL_TEXTURE("name", kind)` | `kind`: `sfg_texture2d` or `sfg_texturecube` | Max **8** textures (`SFG_MATERIAL_MAX_TEXTURES`), name < 64B |
| `SFG_MATERIAL_SAMPLER("name")` | Name only | Max **8** samplers. If fewer samplers than textures, extra texture slots reuse the last sampler (or default linear clamp if 0 samplers). |
| `SFG_MATERIAL_PARAM_F32("name", def, min, max)` | Exactly 4 args | 4 bytes (`float`) |
| `SFG_MATERIAL_PARAM_U32("name", def, min, max [, sfg_toggle])` | 4 or 5 args | 4 bytes (`uint`); `sfg_toggle` renders as a checkbox in inspector |
| `SFG_MATERIAL_PARAM_VEC2("name")` | **Exactly 1 arg** | 8 bytes (`float2`); does not accept defaults/min/max |
| `SFG_MATERIAL_PARAM_VEC4("name" [, hint [, d0, d1, d2, d3]])` | 1, 2, or 6 args | 16 bytes (`float4`), **except** `sfg_pack_uint2` = **8 bytes (`uint2`)**. Hints: `sfg_color`, `sfg_color_hdr`, `sfg_pack_uint2`, `sfg_toggle`. |

### Critical Material Metadata Gotchas

1. **Comments & `#if 0` are NOT stripped by the metadata parser**: Commented-out `SFG_MATERIAL_*` lines are still parsed into the material interface. Delete them instead of commenting them out.
2. **Main file only**: `SFG_MATERIAL_*` macros must be in the main `.hlsl` file, not inside `#include`d headers.
3. **Exact HLSL cbuffer packing order**: Parameters are packed in declaration order with HLSL 16-byte register alignment (`if (reg_offset + size > 16) align_to_16`). Your `struct material_data` must match exact declaration order and types — especially `uint2` for `sfg_pack_uint2` parameters (otherwise every following field shifts out of alignment).
4. **Zero-parameter shaders**: If a shader declares **zero** `SFG_MATERIAL_PARAM_*` entries, `material_loader_t` does not allocate a parameter CBV; never read `mat.parameter_buffer_index` in that shader.
5. **No duplicate names**: Duplicate texture, sampler, or parameter name hashes fail material cooking.

---

## 4. Built-In Pass Formats, Variants & Conventions

- **Depth / Shadow (`USE_ZPREPASS`, `d32_sfloat`)**:
  - Main depth prepass is **Reversed-Z** (`gequal`, near = `1.0`, far = `0.0`; skybox outputs `clip.z = 0.0`).
  - Shadow passes use **Standard-Z** (`lequal`, slope depth bias `2.0`).
  - `object_shader` Z-prepass without `USE_ALPHA_CUTOFF` has no pixel shader.
- **GBuffer (`USE_GBUFFER`, opaque materials)**:
  - `SV_Target0` (`r8g8b8a8_srgb`): `float4(albedo.rgb, 1.0)`
  - `SV_Target1` (`r10g10b10a2_unorm`): `float4(oct_encode(world_normal), 0, 0)`
  - `SV_Target2` (`r8g8b8a8_unorm`): `float4(ao, roughness, metallic, unlit_flag)` — **`orm.a >= 0.5`** marks the pixel unlit (deferred lighting skips PBR and outputs `albedo + emissive + fog`).
  - `SV_Target3` (`r11g11b10_sfloat`): `float4(emissive.rgb, 1.0)`
  - `SV_Target4` (`r16g16_sfloat`, only when `SFG_GI_FEEDBACK` is defined): `float2` motion vector.
- **Decals (`decal_shader`)**: Cull **front** (works when camera is inside decal box), no depth test/write, writes RT0 (albedo), RT1 (ORM), RT2 (emissive) with **`ccf_rgb` color write mask** so `orm.a` (the unlit bit) is never clobbered.
- **Forward / Transparent**: Single HDR RT (`r16g16b16a16_sfloat`), depth test `gequal`, no depth write.
  - **Gotcha**: On `object_shader`, all non-opaque `material_blend_mode_e` values use standard alpha blend (only `particle_shader` and `line_shader` compile separate `premultiplied_alpha` and `additive` PSOs).
- **Editor Picking & Selection**: `WRITE_ID` writes `uint` to `r32_uint` (`(material_slot << 24) | (entity_id & 0x00FFFFFF)` for meshes); `USE_SELECTION` writes `float4(1,1,1,1)` to `r8g8b8a8_unorm` with no depth attachment.
- **Shader-type strictness in `stock_world_renderer_t`**: Mesh renderers accept `custom_shader` materials, **but** sprites, decals, lines, particles, and skyboxes strictly require their exact built-in `shader_type_e`.
- **Unlit object shader + GI note**: `object_shader` compiles `USE_GBUFFER + SFG_GI_FEEDBACK` with 5 RTs (`SV_Target4` motion); when writing custom unlit object shaders intended for GI scenes, emit `SV_Target4` under `#ifdef SFG_GI_FEEDBACK`.

---

## 5. Custom Shaders (`shader_type_e::custom_shader`)

Use `shader_type_e::custom_shader` when you need custom compile variants, custom PSO state (e.g., additive object blending, stencil, custom post-process, or compute passes), or shaders consumed by a custom `world_renderer_t`.

### Step 1 — Create & Tag the Shader Asset
Create a shader asset (`asset_create` with `type: "shader"`, `variant: "custom"`), and set `cook_options.custom_type_name` (e.g., `"my_post_effect"` or `"my_additive_object"`).

### Step 2 — Implement `cook_custom_shader` in Your Game Plugin
Hook `callbacks.cook_custom_shader` in `sfg_get_game_plugin_callbacks` (`<sfg/core/runtime/resources/shader_cook.hpp>` and `<sfg/core/runtime/resources/shader_cook_variants.hpp>`):

```cpp
bool cook_custom_shader(const sfg::shader_custom_cook_request_t& request,
                        sfg::shader_custom_cook_result_t& result)
{
    if (request.type_name == "my_object_shader")
        return sfg::shader_cook_variants_t::cook_object_shader(
            request.source, request.include_paths, result.compiles, result.psos);

    if (request.type_name == "my_fullscreen_post")
    {
        sfg::span_t<sfg::u8> vs_blob = {};
        sfg::span_t<sfg::u8> ps_blob = {};
        sfg::span_t<sfg::u8> unused_layout = {};
        sfg::gfx_backend_t&  backend = sfg::gfx_backend_t::get();

        const bool vs_ok = backend.compile_shader_vertex_pixel(
            static_cast<sfg::u8>(sfg::shader_stage_e::vertex),
            request.source, {}, request.include_paths, "VSMain", vs_blob, false, unused_layout);
        const bool ps_ok = backend.compile_shader_vertex_pixel(
            static_cast<sfg::u8>(sfg::shader_stage_e::pixel),
            request.source, {}, request.include_paths, "PSMain", ps_blob, false, unused_layout);

        if (!vs_ok || !ps_ok)
        {
            delete[] vs_blob.data;
            delete[] ps_blob.data;
            return false;
        }

        sfg::cook_compile_variant_t variant = {};
        variant.stages.push_back({.stage = sfg::shader_stage_e::vertex, .bytecode = {vs_blob.data, vs_blob.data + vs_blob.size}});
        variant.stages.push_back({.stage = sfg::shader_stage_e::pixel,  .bytecode = {ps_blob.data, ps_blob.data + ps_blob.size}});
        delete[] vs_blob.data;
        delete[] ps_blob.data;

        sfg::shader_desc_t desc = {};
        desc.color_attachments[0].format = sfg::format_e::r8g8b8a8_srgb;
        desc.color_attachment_count      = 1;
        desc.cull_mode                   = sfg::cull_mode_e::none;

        result.compiles.push_back(std::move(variant));
        result.psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
        return result.is_valid();
    }

    return false;
}
```

### Step 3 — Load & Bind at Runtime
- **For mesh materials in `stock_world_renderer_t`**: Assign the shader asset to a material directly (provided its PSO `variant_flags` match `cook_object_shader`).
- **For custom passes / renderers**:
  1. Ensure the shader is loaded via `resource_manager_t::get().load_resource(shader_guid, resource_type_e::shader)`.
  2. Look up `const shader_internals_t* sh = resource_manager_t::get().find_internals<shader_internals_t>(shader_guid)` and fetch `render_resource_handle_t pso_hdl = sh->find_pso(variant_flags)`.
  3. On the render thread, resolve `gfx_handle_t pipeline = render_resources_t::get().get_shader_hw(pso_hdl)`.
  4. Bind `render_globals_t::get_global_bind_layout()` (or `get_global_compute_bind_layout()` for compute), push root constants (`param_index = 0`), bind `pipeline`, and draw/dispatch.

### Custom Shader Cooking Gotchas
1. **Unique `variant_flags` required**: `shader_custom_cook_result_t::is_valid()` rejects duplicate `variant_flags` across `result.psos`. Always assign distinct flag values (`0`, `1`, `2`, ...) if emitting multiple PSOs.
2. **Stage rules**: Compute compile variants must have **exactly 1** stage (`compute`); graphics compile variants **must include `vertex`**; no duplicate stages or empty bytecode blobs. `compile_shader_compute` does not take a `defines` parameter.
3. **Free `span_t<u8>` blobs**: `compile_shader_vertex_pixel` and `compile_shader_compute` allocate with `new u8[]` — always `delete[]` after copying into `cook_stage_blob_t`.
4. **Fallback & auto-recook**: If the plugin isn't loaded yet or returns `false`, the cooker emits a magenta fallback (`custom_fallback = 1`). When the plugin loads, `editor_asset_manager_t::cook_pending_custom_shaders()` automatically re-cooks fallback shaders.
5. **Editing C++ cooker code does NOT invalidate already-cooked custom shaders**: The cache fingerprint hashes `.hlsl` + `#include` mtimes + `custom_type_name`, not the plugin DLL. After changing your C++ `cook_custom_shader` logic, trigger a re-cook (via MCP `asset_recook` or editing the `.hlsl`).
