/*
 * CRT filter for nfs2glide.dll: Hyllian's CRT shader, ported to HLSL (Direct3D 11) for ultnfs2se.
 *
 * This file is NOT under the project's CC0 dedication. It is a derived work of crt-hyllian.glsl from
 * DOSBox Staging (resources/shaders/crt/crt-hyllian.glsl), itself ported from libretro's crt-hyllian,
 * and is distributed under the MIT licence below, as that file is:
 *
 *   SPDX-FileCopyrightText:  2020-2026 The DOSBox Staging Team
 *   SPDX-FileCopyrightText:  2020-2021 Hyllian <sergiogdb@gmail.com>   (written "2021-2020" in the original)
 *   SPDX-FileCopyrightText:  2020-2020 Tyrells
 *   SPDX-License-Identifier: MIT
 *
 * The phosphor mask function (mask_weights) is by hunterk, public domain.
 * Changes for ultnfs2se: GLSL to HLSL; texels read with Load at their centres; the parameters come from
 * the wrapper's constant buffer (the shader's own defaults, not DOSBox Staging's presets); only the mask layouts
 * the original keeps enabled; the game's gamma applied before the CRT gamma.
 *
 * MIT License
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
 * associated documentation files (the "Software"), to deal in the Software without restriction,
 * including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT
 * LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN
 * NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#ifndef NFS2_CRT_HYLLIAN_H
#define NFS2_CRT_HYLLIAN_H

/* Constant buffer (the wrapper's full-screen pass layout):
 *   c0 = (source width, source height, picture left x, picture top y)   source = the whole render target
 *   c1 = (mask intensity, 1 / game gamma, source u scale, source u offset) u scale/offset: the 4:3 box in menus
 *   c2 = (scanline strength, beam min width, beam max width, colour boost)
 *   c3 = (phosphor layout, horizontal filter 0 Hermite / 1 Catmull-Rom, input gamma, output gamma) */
static const char k_hlsl_crt[] =
"cbuffer C : register(b0) { float4 c0; float4 c1; float4 c2; float4 c3; };\n"
"Texture2D<float4> S : register(t1);\n"
"struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; };\n"
"VO vs_full(uint id : SV_VertexID) {\n"
"  VO o; float2 t = float2((id << 1) & 2, id & 2);\n"
"  o.pos = float4(t * float2(2, -2) + float2(-1, 1), 0, 1); o.uv = t; return o;\n"
"}\n"
"float3 mask_weights(float2 coord, float mask_intensity, int layout) {\n"
"  float on = 1.0, off = 1.0 - mask_intensity;\n"
"  float3 red = float3(on, off, off), green = float3(off, on, off), blue = float3(off, off, on);\n"
"  float3 magenta = float3(on, off, on), yellow = float3(on, on, off), cyan = float3(off, on, on);\n"
"  float3 black = float3(off, off, off);\n"
"  float3 aperture = lerp(magenta, green, floor(fmod(coord.x, 2.0)));\n"
"  int w = (int)floor(fmod(coord.y, 2.0)), z;\n"
"  if (layout == 1) return aperture;\n"
"  if (layout == 2) return lerp(aperture, lerp(green, magenta, floor(fmod(coord.x, 2.0))), floor(fmod(coord.y, 2.0)));\n"
"  if (layout == 4) return lerp(yellow, blue, floor(fmod(coord.x, 2.0)));\n"
"  if (layout == 9) {\n"
"    z = (int)floor(fmod(coord.x, 4.0));\n"
"    return z == 0 ? red : z == 1 ? yellow : z == 2 ? cyan : blue;\n"
"  }\n"
"  if (layout == 11) {\n"
"    z = (int)floor(fmod(coord.x, 4.0));\n"
"    if (w == 1) return z == 0 ? red : z == 1 ? green : z == 2 ? blue : black;\n"
"    return z == 0 ? blue : z == 1 ? black : z == 2 ? red : green;\n"
"  }\n"
"  if (layout == 14) {\n"
"    w = (int)floor(fmod(coord.y, 3.0)); z = (int)floor(fmod(coord.x, 6.0));\n"
"    if (w == 1) return z == 0 ? magenta : z == 1 ? green : black;\n"
"    if (w == 2) return z == 0 || z == 3 ? magenta : z == 1 || z == 4 ? green : black;\n"
"    return z == 3 ? magenta : z == 4 ? green : black;\n"
"  }\n"
"  return float3(1, 1, 1);\n"
"}\n"
"float4 tex_in(int2 q) {\n"
"  q = clamp(q, int2(0, 0), int2((int)c0.x - 1, (int)c0.y - 1));\n"
"  float3 c = pow(saturate(S.Load(int3(q, 0)).rgb), c1.y);\n"      /* the game's own gamma first */
"  return float4(pow(c, c3.z), 1);\n"                               /* then into linear light */
"}\n"
"float4 ps_crt(VO i) : SV_Target {\n"
"  float bf = 0.0, cf = c3.y > 0.5 ? 0.5 : 0.0;\n"
"  float4 col0 = float4((-bf - 6.0 * cf) / 6.0, (3.0 * bf + 12.0 * cf) / 6.0, (-3.0 * bf - 6.0 * cf) / 6.0, bf / 6.0);\n"
"  float4 col1 = float4((12.0 - 9.0 * bf - 6.0 * cf) / 6.0, (-18.0 + 12.0 * bf + 6.0 * cf) / 6.0, 0.0, (6.0 - 2.0 * bf) / 6.0);\n"
"  float4 col2 = float4(-(12.0 - 9.0 * bf - 6.0 * cf) / 6.0, (18.0 - 15.0 * bf - 12.0 * cf) / 6.0, (3.0 * bf + 6.0 * cf) / 6.0, bf / 6.0);\n"
"  float4 col3 = float4((bf + 6.0 * cf) / 6.0, -cf, 0.0, 0.0);\n"
"  float2 size = c0.xy;\n"
"  float2 uv = float2(i.uv.x * c1.z + c1.w, i.uv.y);\n"
"  float2 pix = uv * size + float2(-0.5, -0.5);\n"   /* D3D: texel centres at +0.5, y down */
"  int2 b = (int2)floor(pix);\n"
"  float2 fp = frac(pix);\n"
"  float4 c00 = tex_in(b + int2(-1, 0)), c01 = tex_in(b), c02 = tex_in(b + int2(1, 0)), c03 = tex_in(b + int2(2, 0));\n"
"  float4 c10 = tex_in(b + int2(-1, 1)), c11 = tex_in(b + int2(0, 1)), c12 = tex_in(b + int2(1, 1)), c13 = tex_in(b + int2(2, 1));\n"
"  float4 v = float4(fp.x * fp.x * fp.x, fp.x * fp.x, fp.x, 1.0);\n"
"  float4 wt = float4(dot(v, col0), dot(v, col1), dot(v, col2), dot(v, col3));\n"
"  float4 color0 = c00 * wt.x + c01 * wt.y + c02 * wt.z + c03 * wt.w;\n"
"  float4 color1 = c10 * wt.x + c11 * wt.y + c12 * wt.z + c13 * wt.w;\n"
"  float4 aux = color0;\n"                                          /* anti-ringing */
"  color0 = clamp(color0, min(c01, c02), max(c01, c02));\n"
"  color0 = lerp(aux, color0, step(0.0, (c00 - c01) * (c02 - c03)));\n"
"  aux = color1;\n"
"  color1 = clamp(color1, min(c11, c12), max(c11, c12));\n"
"  color1 = lerp(aux, color1, step(0.0, (c10 - c11) * (c12 - c13)));\n"
"  float pos0 = fp.y, pos1 = 1.0 - fp.y;\n"
"  float4 lum0 = lerp(c2.yyyy, c2.zzzz, color0), lum1 = lerp(c2.yyyy, c2.zzzz, color1);\n"
"  float4 d0 = 4.0 * c2.x * pos0 / (lum0 + 0.0000001), d1 = 4.0 * c2.x * pos1 / (lum1 + 0.0000001);\n"
"  d0 = exp(-d0 * d0); d1 = exp(-d1 * d1);\n"
"  float4 color = c2.w * (color0 * d0 + color1 * d1);\n"
"  float2 mc = floor(i.pos.xy - c0.zw);\n"
"  color.rgb *= mask_weights(mc, c1.x, (int)c3.x);\n"
"  color.rgb = saturate(pow(max(color.rgb, 0.0), 1.0 / c3.w));\n"
"  return float4(color.rgb, 1);\n"
"}\n";

#endif
