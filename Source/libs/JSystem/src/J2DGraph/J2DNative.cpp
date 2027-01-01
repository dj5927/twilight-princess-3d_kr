// Native PICA 2D (J2DNative.h). Built into DUSK_PICA_GAME_DRAW games only.
#include "JSystem/JSystem.h" // IWYU pragma: keep
#if defined(DUSK_PICA_GAME_DRAW)
#include "JSystem/J2DGraph/J2DNative.h"
#include "JSystem/J2DGraph/J2DMaterial.h"
#include "JSystem/J2DGraph/J2DMatBlock.h"
#include "JSystem/J2DGraph/J2DPictureEx.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "JSystem/JUtility/JUTPalette.h"
#include "m_Do/m_Do_graphic.h"
#include "../../../../platforms/3ds/native/game_draw_api.hpp"
#include "../../../../platforms/3ds/native/flat_programs.hpp"
#include "../../../../platforms/3ds/native/particle_batch.hpp"
#include "../../../../platforms/3ds/runtime/font_batch.hpp"
#include "../../../../platforms/3ds/runtime/kr_menu_font.hpp"
#include "d/d_com_inf_game.h"
#include "helpers/kr_text_scope.h"
#include "../../../../platforms/3ds/runtime/ui_trace.hpp"
#include "../../../../platforms/3ds/native/model_profile.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace j2dnative {
bool krMenuFontEnabled();
namespace {
namespace pica = dusk::pica;
struct Port {
    f32 viewport[4]{0, 0, f32(FB_WIDTH), f32(FB_HEIGHT)};
    f32 scissor[4]{0, 0, f32(FB_WIDTH), f32(FB_HEIGHT)};
    pica::Matrix projection{};
    bool projectionSet{}, dirty{true}, valid{};
    pica::game::FlatDraw flat{};
};
Port port;
Statistics stats{};
bool switchedOn = true;
Program textProgram;
bool textProgramSet = false;
Mtx loaded = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
u8 inheritedCull = 0;
// Vertex/index scratch of one draw (2D draws are a few corners; the long
// ones are strips of text and window frames).
constexpr u32 maxCorners = 1024;
std::array<pica::Vertex, maxCorners> vertices;
std::array<u16, maxCorners * 3> indices;

bool preparePort() {
    if (!port.dirty) {
        return port.valid;
    }
    port.dirty = false;
    port.valid = false;
    if (!port.projectionSet) {
        return false;
    }
    const pica::CameraRegion viewport{f32(FB_WIDTH), f32(FB_HEIGHT), port.viewport[0], port.viewport[1],
                                      port.viewport[2], port.viewport[3], 0.0f, 1.0f};
    const pica::CameraRegion scissor{f32(FB_WIDTH), f32(FB_HEIGHT), port.scissor[0], port.scissor[1],
                                     port.scissor[2], port.scissor[3], 0.0f, 1.0f};
    port.valid = pica::game::prepareFlat(port.projection, viewport, scissor, port.flat);
    return port.valid;
}
inline void unpack(u32 rgba, std::array<std::uint8_t, 4>& out) {
    out = {std::uint8_t(rgba >> 24), std::uint8_t(rgba >> 16), std::uint8_t(rgba >> 8), std::uint8_t(rgba)};
}
#if defined(DUSK_GAME_DIAGNOSTICS)
// Who asked for a corner the renderer cannot take: the caller of the draw,
// its first image and the numbers, the first times.
const void* drawCaller;
void badCorner(const char* what, const Corner& c, f32 a, f32 b, f32 d) {
    static unsigned said;
    if (++said <= 8 || said % 2000 == 0) {
        OSReport("Native flat corner refused: %s %g %g %g of corner %g %g %g, drawn from %p (%u in all)\n", what, a, b,
                 d, c.x, c.y, c.z, drawCaller, said);
    }
}
#define DUSK_BAD_CORNER(...) badCorner(__VA_ARGS__)
#define DUSK_DRAW_CALLER() (drawCaller = __builtin_return_address(0))
#else
#define DUSK_BAD_CORNER(...) (void)0
#define DUSK_DRAW_CALLER() (void)0
#endif
// A corner through the position matrix. False outside what the renderer
// accepts (contracts.cpp vertexValid): refused here, counted, instead of
// failing the queued draw on the drawing side.
inline bool place(const f32 (*position)[4], const Corner& c, pica::Vertex& v) {
    v.position = {position[0][0] * c.x + position[0][1] * c.y + position[0][2] * c.z + position[0][3],
                  position[1][0] * c.x + position[1][1] * c.y + position[1][2] * c.z + position[1][3],
                  position[2][0] * c.x + position[2][1] * c.y + position[2][2] * c.z + position[2][3]};
    for (int a = 0; a < 3; a++) {
        const f32 x = v.position[a];
        if (!(x > -1048576.0f && x < 1048576.0f)) {
            ++stats.badGeometry;
            DUSK_BAD_CORNER("place", c, v.position[0], v.position[1], v.position[2]);
            return false;
        }
    }
    return true;
}
// Raster colour of channel 0 for a corner.
struct Channel {
    u8 channels;
    bool vertexRgb, vertexAlpha;
};
inline void shade(const Channel& channel, u32 color, const std::array<std::uint8_t, 4>& material, pica::Vertex& v) {
    if (channel.channels == 0) {
        v.color = {0, 0, 0, 0};
        return;
    }
    std::array<std::uint8_t, 4> vertex;
    unpack(color, vertex);
    v.color = {channel.vertexRgb ? vertex[0] : material[0], channel.vertexRgb ? vertex[1] : material[1],
               channel.vertexRgb ? vertex[2] : material[2], channel.vertexAlpha ? vertex[3] : material[3]};
}
// GX texture-coordinate generation on the CPU: input (s, t, 1, 1) for a
// texture coordinate source, (x, y, z, 1) for the position.
void generate(const Generator& g, const Corner& c, f32& s, f32& t) {
    f32 in[4] = {c.s, c.t, 1.0f, 1.0f};
    if (g.source == 0) {
        in[0] = c.x;
        in[1] = c.y;
        in[2] = c.z;
    }
    if (g.matrix == NULL) {
        s = in[0];
        t = in[1];
        return;
    }
    const f32(*m)[4] = g.matrix;
    s = m[0][0] * in[0] + m[0][1] * in[1] + m[0][2] * in[2] + m[0][3] * in[3];
    t = m[1][0] * in[0] + m[1][1] * in[1] + m[1][2] * in[2] + m[1][3] * in[3];
    if (g.type == 0) {
        const f32 q = m[2][0] * in[0] + m[2][1] * in[1] + m[2][2] * in[2] + m[2][3] * in[3];
        if (q != 0.0f && q != 1.0f) {
            s /= q;
            t /= q;
        }
    }
}
}  // namespace

void setViewport(f32 x, f32 y, f32 width, f32 height) {
    if (port.viewport[0] != x || port.viewport[1] != y || port.viewport[2] != width || port.viewport[3] != height) {
        port.viewport[0] = x;
        port.viewport[1] = y;
        port.viewport[2] = width;
        port.viewport[3] = height;
        port.dirty = true;
    }
}
void setScissor(f32 x, f32 y, f32 width, f32 height) {
    if (port.scissor[0] != x || port.scissor[1] != y || port.scissor[2] != width || port.scissor[3] != height) {
        port.scissor[0] = x;
        port.scissor[1] = y;
        port.scissor[2] = width;
        port.scissor[3] = height;
        port.dirty = true;
    }
}
void setProjection(const f32 (*projection)[4]) {
    pica::Matrix m;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            m[r][c] = projection[r][c];
        }
    }
    if (!port.projectionSet || m != port.projection) {
        port.projection = m;
        port.projectionSet = true;
        port.dirty = true;
    }
}
void resetPort() {
    port.dirty = true;
}
void getScissor(f32 out[4]) {
    for (int i = 0; i < 4; i++) {
        out[i] = port.scissor[i];
    }
}
void setPosition(const f32 (*position)[4]) {
    std::memcpy(loaded, position, sizeof(loaded));
}
const f32 (*position())[4] {
    return loaded;
}
void noteCull(u8 cull) {
    inheritedCull = cull;
}
u8 cull() {
    return inheritedCull;
}

// The GX texels and sampler of a warp image (a BTI, or raw texels of a
// texture record). Framebuffer copies and palette images have no warp texels.
static bool warpImage(const Map& m, pica::warp::Image& out) {
    out = pica::warp::Image{};
    if (m.captured) {
        return false;
    }
    if (m.image != NULL) {
        const ResTIMG* h = m.image;
        out.format = h->format;
        out.width = h->width;
        out.height = h->height;
        out.mipCount = h->mipmapCount != 0 ? h->mipmapCount : 1;
        out.minLod = f32(h->minLOD) / 8.0f;
        out.maxLod = f32(h->maxLOD) / 8.0f;
        out.lodBias = f32(s16(h->LODBias)) / 100.0f;
        const u8* texels = reinterpret_cast<const u8*>(h) + s32(h->imageOffset);
        std::size_t bytes = 0;
        for (unsigned level = 0; level < out.mipCount && level < 8; level++) {
            bytes += pica::warp::levelBytes(out.format, std::max(1u, unsigned(out.width) >> level),
                                            std::max(1u, unsigned(out.height) >> level));
        }
        out.texels = {texels, bytes};
    } else if (m.raw != NULL) {
        out.format = u8(m.rawFormat);
        out.width = m.rawWidth;
        out.height = m.rawHeight;
        out.texels = {static_cast<const u8*>(m.raw), pica::warp::levelBytes(out.format, out.width, out.height)};
    } else {
        return false;
    }
    out.wrapS = m.wrapS;
    out.wrapT = m.wrapT;
    out.minFilter = m.minFilter;
    out.magFilter = m.magFilter;
    return pica::warp::valid(out);
}

// An indirect stage the GX build drew by its vertex route (gx_indirect.hpp
// planVertexIndirect): eight-bit samples, a static matrix, no bump alpha,
// wrap, LOD or previous-coordinate accumulation, and a textured stage.
// Recorded for drawPass; false leaves the material refused as before.
static bool warpOf(J2DMaterial& material, const J2DIndTevStage& ind, u8 stage, Program& out) {
    J2DIndBlock* block = material.getIndBlock();
    const u32 flags = ind.nativeFlags();
    const u8 indStage = flags & 3, matrix = (flags >> 16) & 15;
    const auto& s = out.combiner.stages[stage];
    // Format, wrap, add-previous, LOD and alpha all zero.
    if (block == NULL || (flags & (0x0cu | 0x3f00u | 0xf00000u)) != 0 || matrix < 1 || matrix > 3 ||
        indStage >= block->getIndTexStageNum() || !s.textureEnabled || s.coordinate >= out.combiner.texgenCount ||
        out.warpCount >= 4) {
        return false;
    }
    J2DIndTexOrder* order = block->getIndTexOrder(indStage);
    J2DIndTexCoordScale* scale = block->getIndTexCoordScale(indStage);
    J2DIndTexMtx* mtx = block->getIndTexMtx(matrix - 1u);
    if (order == NULL || scale == NULL || mtx == NULL) {
        return false;
    }
    const J2DIndTexOrderInfo& source = order->nativeInfo();
    const J2DIndTexCoordScaleInfo& sourceScale = scale->nativeInfo();
    if (source.mTexMapID >= 8 || source.mTexCoordID >= out.combiner.texgenCount || sourceScale.mScaleS > 8 ||
        sourceScale.mScaleT > 8) {
        return false;
    }
    const J2DIndTexMtxInfo& info = mtx->nativeInfo();
    Mtx23 host;
    info.mMtx.to_host(host);
    float rows[2][3];
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < 3; c++) {
            rows[r][c] = host[r][c];
        }
    }
    Warp& w = out.warps[out.warpCount];
    w = Warp{};
    if (!dusk::pica::warp::hardwareMatrix(rows, info.mScaleExp, w.effect.matrix)) {
        return false;
    }
    w.effect.sourceScale = {std::ldexp(1.0f, -int(sourceScale.mScaleS)), std::ldexp(1.0f, -int(sourceScale.mScaleT))};
    w.effect.bias = (flags >> 4) & 7;
    w.sourceMap = source.mTexMapID;
    w.sourceCoordinate = source.mTexCoordID;
    out.stageWarp[stage] = u8(++out.warpCount);
    return true;
}

void mapOf(const JUTTexture& texture, Map& out) {
    out.image = texture.getTexInfo();
    out.palette = texture.nativeExternalPalette();
    out.wrapS = texture.nativeWrapS();
    out.wrapT = texture.nativeWrapT();
    out.minFilter = texture.nativeMinFilter();
    out.magFilter = texture.nativeMagFilter();
    out.captured = texture.getCaptureFlag();
}

// The matrix a texture-coordinate generator applies; null: the identity.
static const f32 (*generatorMatrix(J2DTexGenBlock& texgen, u32 i))[4] {
    const u8 mtx = texgen.getTexCoord(i).getTexGenMtx();
    if (mtx < 30 || mtx >= 60 || (mtx - 30) % 3 != 0) {
        return NULL;
    }
    const J2DTexMtx* m = texgen.nativeTexMtx((mtx - 30) / 3);
    return m != NULL ? m->nativeMtx() : NULL;
}

bool fromMaterial(J2DMaterial& material, Program& out) {
    std::memset(&out, 0, sizeof(out));
    J2DTevBlock* tev = material.getTevBlock();
    J2DColorBlock* color = material.getColorBlock();
    J2DTexGenBlock* texgen = material.getTexGenBlock();
    J2DPEBlock* pe = material.getPEBlock();
    if (tev == NULL || color == NULL || texgen == NULL || pe == NULL) {
        return false;
    }
    auto& c = out.combiner;
    const u8 stages = tev->getTevStageNum();
    if (stages == 0 || stages > 16) {
        return false;
    }
    c.stageCount = stages;
    c.texgenCount = u8(texgen->getTexGenNum());
    c.channelCount = color->nativeColorChanNum();
    for (u8 i = 0; i < stages; i++) {
        const J2DTevOrder* order = tev->getTevOrder(i);
        const J2DTevStage* stage = tev->getTevStage(i);
        if (order == NULL || stage == NULL) {
            return false;
        }
        auto& s = c.stages[i];
        s.color = {stage->getColorA(), stage->getColorB(), stage->getColorC(), stage->getColorD()};
        s.alpha = {stage->getAlphaA(), stage->getAlphaB(), stage->getAlphaC(), stage->getAlphaD()};
        const u8 cop = stage->getCOp(), aop = stage->getAOp();
        s.colorOp = {cop, u8(cop >= 8 ? 0 : stage->getCBias()), u8(cop >= 8 ? 0 : stage->getCScale()), stage->getCClamp(),
                     stage->getCReg()};
        s.alphaOp = {aop, u8(aop >= 8 ? 0 : stage->getABias()), u8(aop >= 8 ? 0 : stage->getAScale()), stage->getAClamp(),
                     stage->getAReg()};
        const u8 map = order->getTexMap(), coord = order->getTexCoord(), chan = order->getColor();
        s.textureEnabled = map < 8;
        s.texture = map < 8 ? map : 0;
        s.coordinate = coord < 8 ? coord : 0;
        // Authored channel id to the hardware raster selector.
        static const u8 raster[9] = {0, 1, 0, 1, 0, 1, 7, 5, 6};
        s.raster = chan < 9 ? raster[chan] : 7;
        s.rasterSwap = stage->getRasSel();
        s.textureSwap = stage->getTexSel();
        const u8 kc = tev->getTevKColorSel(i), ka = tev->getTevKAlphaSel(i);
        s.konstColor = kc != 0xff ? kc : 0;  // GX_TEV_KCSEL_1
        s.konstAlpha = ka != 0xff ? ka : 0;  // GX_TEV_KASEL_1
        const J2DIndTevStage* ind = tev->getIndTevStage(i);
        if (ind != NULL && !ind->nativeDirect() && !warpOf(material, *ind, i, out)) {
            ++stats.indirect;
            return false;
        }
    }
    for (int i = 0; i < 4; i++) {
        // Registers 0..2 from colours 0..2, PREV from colour 3 (J2DTevBlock::setGX).
        const J2DGXColorS10* reg = tev->getTevColor(i);
        if (reg != NULL) {
            c.colors[i != 3 ? i + 1 : 0] = {reg->r, reg->g, reg->b, reg->a};
            c.colorValid |= 1u << (i != 3 ? i + 1 : 0);
        }
        const JUtility::TColor* k = tev->getTevKColor(i);
        if (k != NULL) {
            c.konst[i] = {k->r, k->g, k->b, k->a};
            c.konstValid |= 1u << i;
        }
        const J2DTevSwapModeTable* swap = tev->getTevSwapModeTable(i);
        if (swap != NULL) {
            c.swaps[i] = {swap->getR(), swap->getG(), swap->getB(), swap->getA()};
            c.swapValid |= 1u << i;
        }
    }
    // Maps.
    const u8 maxMaps = tev->getMaxStage() < 8 ? tev->getMaxStage() : 8;
    for (u8 i = 0; i < maxMaps; i++) {
        JUTTexture* texture = tev->getTexture(i);
        if (texture != NULL && texture->getTexInfo() != NULL) {
            mapOf(*texture, out.maps[i]);
            out.mapCount = i + 1;
        }
    }
    // Generators.
    for (u32 i = 0; i < texgen->getTexGenNum() && i < 8; i++) {
        J2DTexCoord& coord = texgen->getTexCoord(i);
        auto& g = out.generators[i];
        g.type = coord.getTexGenType();
        g.source = coord.getTexGenSrc();
        g.matrix = generatorMatrix(*texgen, i);
    }
    // Colour channel 0.
    out.channels = color->nativeColorChanNum();
    out.vertexRgb = color->getColorChan(0)->getMatSrc() == 1;
    out.vertexAlpha = color->getColorChan(1)->getMatSrc() == 1;
    out.materialColor = *color->getMatColor(0);
    // Pixel operations.
    auto& p = out.pixel;
    const J2DBlend& blend = pe->nativeBlend();
    const J2DAlphaComp& alpha = pe->nativeAlphaComp();
    p.blendType = blend.getType();
    p.blendSource = blend.getSrcFactor();
    p.blendDestination = blend.getDstFactor();
    p.logicOp = blend.getOp();
    p.alphaCompare0 = alpha.getComp0();
    p.alphaReference0 = alpha.getRef0();
    p.alphaOp = alpha.getOp();
    p.alphaCompare1 = alpha.getComp1();
    p.alphaReference1 = alpha.getRef1();
    p.depthTest = false;
    p.depthWrite = false;
    p.depthCompare = 3;
    p.cull = color->nativeCullMode();
    inheritedCull = p.cull;  // what the material's setGX leaves
    p.colorWrite = true;
    p.alphaWrite = false;
    return true;
}
// Everything fromMaterial and J2DPictureEx read of a material: from its index
// to its pixel operations, with the pointers to its TEV block and its texture
// matrices, then those. An indirect block only matters to draws that are not
// kept, and the textures are asked for (repeatPicture).
constexpr u32 materialWords = (sizeof(J2DMaterial) - 3 * sizeof(void*) - 4) / 4;
static bool materialReads(J2DMaterial& material, KeptReads& reads) {
    const u8* const first = reinterpret_cast<const u8*>(&material.mIndex);
    if (!reads(first, u32(reinterpret_cast<const u8*>(&material.mAnmPointer) - first) / 4)) {
        return false;
    }
    J2DTevBlock* const tev = material.getTevBlock();
    if (tev == NULL) {
        return false;
    }
    // J2DMaterial::createTevBlock
    const u8 stages = tev->getMaxStage();
    const u32 bytes = stages == 1 ? sizeof(J2DTevBlock1) : stages == 2 ? sizeof(J2DTevBlock2) : stages == 4 ? sizeof(J2DTevBlock4)
                      : stages == 8 ? sizeof(J2DTevBlock8) : sizeof(J2DTevBlock16);
    if (!reads(tev, bytes / 4)) {
        return false;
    }
    J2DTexGenBlock& texgen = *material.getTexGenBlock();
    for (u32 i = 0; i < texgen.getTexGenNum() && i < 8; i++) {
        const f32(*const matrix)[4] = generatorMatrix(texgen, i);
        if (matrix != NULL && !reads(matrix, 12)) {
            return false;
        }
    }
    return true;
}

void fromPicture(Program& out, JUTTexture* const* textures, u8 count, u32 blendColor, u32 blendAlpha, u32 black,
                 u32 white, bool colorStage, u8 cull) {
    std::memset(&out, 0, sizeof(out));
    auto& c = out.combiner;
    c.swaps = {{{0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 3}}};
    c.swapValid = 15;
    c.channelCount = 1;
    c.texgenCount = count;
    // J2DPicture::setTevMode, stage by stage.
    c.colors[3] = {255, 255, 255, 255};  // REG2 = white
    c.colorValid |= 8;
    c.konst[0] = {u8(blendColor >> 24), u8(blendColor >> 16), u8(blendColor >> 8), u8(blendColor)};
    c.konst[2] = {u8(blendAlpha >> 24), u8(blendAlpha >> 16), u8(blendAlpha >> 8), u8(blendAlpha)};
    c.konstValid |= 5;
    u8 i = 0;
    for (; i < count; i++) {
        auto& s = c.stages[i];
        s.textureEnabled = true;
        s.texture = i;
        s.coordinate = i;
        s.raster = 7;
        const bool transparent = textures[i] != NULL && textures[i]->getTransparency();
        if (i == 0) {
            s.color = {8, 15, 15, 15};                              // TEXC
            s.alpha = {u8(transparent ? 4 : 3), 7, 7, 7};           // TEXA or A2
        } else {
            s.konstColor = u8(0x20 - i * 4);
            s.konstAlpha = u8(0x22 - i * 4);
            s.color = {0, 8, 14, 15};                               // CPREV, TEXC, KONST
            s.alpha = {0, u8(transparent ? 4 : 3), 6, 7};           // APREV, TEXA/A2, KONST
        }
        s.colorOp = {0, 0, 0, 1, 0};
        s.alphaOp = {0, 0, 0, 1, 0};
    }
    if (count == 0) {
        auto& s = c.stages[0];
        s.raster = 7;
        s.color = {15, 15, 15, 8};
        s.alpha = {3, 7, 7, 7};
        s.colorOp = {0, 0, 0, 1, 0};
        s.alphaOp = {0, 0, 0, 1, 0};
        i = 1;
    }
    if (black != 0 || white != 0xffffffff) {
        auto& s = c.stages[i];
        s.raster = 7;
        c.colors[1] = {s16(black >> 24), s16((black >> 16) & 0xff), s16((black >> 8) & 0xff), s16(black & 0xff)};
        c.colors[2] = {s16(white >> 24), s16((white >> 16) & 0xff), s16((white >> 8) & 0xff), s16(white & 0xff)};
        c.colorValid |= 6;
        s.color = {2, 4, 0, 15};  // C0, C1, CPREV
        s.alpha = {1, 2, 0, 7};   // A0, A1, APREV
        s.colorOp = {0, 0, 0, 1, 0};
        s.alphaOp = {0, 0, 0, 1, 0};
        i++;
    }
    if (colorStage) {
        auto& s = c.stages[i];
        s.raster = 0;
        s.color = {15, 0, 10, 15};  // CPREV * RASC
        s.alpha = {7, 0, 5, 7};     // APREV * RASA
        s.colorOp = {0, 0, 0, 1, 0};
        s.alphaOp = {0, 0, 0, 1, 0};
        i++;
    }
    c.stageCount = i;
    // The same look converted offline (flat_programs.inc); the colours above
    // travel as its parameters.
    u8 transparentMask = 0;
    for (u8 n = 0; n < count && n < 3; n++) {
        if (textures[n] != NULL && textures[n]->getTransparency()) {
            transparentMask |= u8(1u << n);
        }
    }
    out.native = pica::flat::picture(count, transparentMask, black != 0 || white != 0xffffffff, colorStage);
    out.parameters = pica::flat::pictureParameters(blendColor, blendAlpha, black, white);
    for (u8 n = 0; n < count && n < 8; n++) {
        if (textures[n] != NULL) {
            mapOf(*textures[n], out.maps[n]);
        }
        out.generators[n] = {1, u8(4), NULL};  // MTX2x4, TEX0, identity
    }
    out.mapCount = count;
    out.channels = 1;
    out.vertexRgb = out.vertexAlpha = true;
    out.materialColor = 0xffffffff;
    out.pixel = pica::blendedPixel();
    // The contexts' setup leaves alpha GREATER 0 OR GREATER 0 for the panes.
    out.pixel.alphaCompare0 = 4;
    out.pixel.alphaOp = 1;
    out.pixel.alphaCompare1 = 4;
    out.pixel.cull = cull;
}

void fromFill(Program& out, u8 blendType, u8 sourceFactor, u8 destinationFactor, u8 logicOp) {
    std::memset(&out, 0, sizeof(out));
    out.combiner = pica::passColor();
    out.native = &pica::flat::fill();
    out.channels = 1;
    out.vertexRgb = out.vertexAlpha = true;
    out.materialColor = 0xffffffff;
    out.pixel = pica::blendedPixel();
    out.pixel.blendType = blendType;
    out.pixel.blendSource = sourceFactor;
    out.pixel.blendDestination = destinationFactor;
    out.pixel.logicOp = logicOp;
    // J2DGrafContext::setup: alpha GREATER 0 OR GREATER 0.
    out.pixel.alphaCompare0 = 4;
    out.pixel.alphaReference0 = 0;
    out.pixel.alphaOp = 1;
    out.pixel.alphaCompare1 = 4;
    out.pixel.alphaReference1 = 0;
}

bool bindMap(const Map& m, pica::images::View& view, pica::Sampler& sampler, bool intensity) {
    // A framebuffer copy has no CPU pixels; the native frame snapshot stands
    // for the one copy image it is registered for (game_draw takeSnapshot).
    if ((m.captured && !pica::game::isSnapshot(m.image)) || (m.image == NULL && m.raw == NULL)) {
        return false;
    }
    if (m.image == NULL) {
        pica::images::Palette rawPalette;
        if (m.rawPalette != NULL) {
            rawPalette.entries = {static_cast<const std::uint8_t*>(m.rawPalette), std::size_t(m.rawPaletteCount) * 2};
            rawPalette.format = m.rawPaletteFormat;
            rawPalette.count = m.rawPaletteCount;
        }
        if (!pica::game::flatRawImage(m.raw, m.rawFormat, m.rawWidth, m.rawHeight, view, m.rawMutable,
                                      m.rawPalette != NULL ? &rawPalette : NULL)) {
            return false;
        }
    } else {
        pica::images::Palette palette;
        const pica::images::Palette* external = NULL;
        if (m.palette != NULL && m.palette->getColorTable() != NULL) {
            palette.entries = {reinterpret_cast<const std::uint8_t*>(m.palette->getColorTable()),
                               std::size_t(m.palette->getNumColors()) * 2};
            palette.format = u8(m.palette->getFormat());
            palette.count = m.palette->getNumColors();
            external = &palette;
        }
        if (!pica::game::flatImage(m.image, view, external, false, intensity)) {
            return false;
        }
    }
    sampler = pica::images::sampler(view, m.wrapS, m.wrapT, m.minFilter, m.magFilter);
    return true;
}

// The run in progress (beginRun): the resolved draw of its first quad, that
// quad's corners before and after building, and its quads so far, built into
// the scratch array.
static struct Run {
    bool open, held;
    u32 quads;
    pica::game::FlatDraw flat;
    Channel channel;
    std::array<Corner, 4> corners;
    std::array<pica::Vertex, 4> first;
} run{};
// Quads one flat record carries.
constexpr u32 maxRunQuads = pica::particleBatchQuads;
static_assert(maxRunQuads * 4 <= maxCorners);

static void sendRun() {
    if (run.quads == 0) {
        return;
    }
    u32 k = 0;
    for (u32 b = 0; b < run.quads * 4; b += 4) {
        indices[k++] = u16(b); indices[k++] = u16(b + 1); indices[k++] = u16(b + 2);
        indices[k++] = u16(b); indices[k++] = u16(b + 2); indices[k++] = u16(b + 3);
    }
    if (!pica::game::drawFlat(run.flat, {vertices.data(), run.quads * 4}, {indices.data(), k})) {
        ++stats.queueRefused;
    }
    run.quads = 0;
}
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
static bool quadRuns = true;
void setQuadRuns(bool on) {
    quadRuns = on;
}
#endif
void beginRun() {
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
    if (!quadRuns) {
        return;
    }
#endif
    run.open = true;
}
void endRun() {
    sendRun();
    run.open = run.held = false;
}
bool runHeld() {
    return run.held;
}
void runQuad(const f32 (*position)[4], const u32 (&color)[4], u32 materialColor) {
    if (run.quads == maxRunQuads) {
        sendRun();
    }
    DUSK_PAINT_COUNT(parts.j2dCorners += 4);
    std::array<std::uint8_t, 4> material;
    unpack(materialColor, material);
    pica::Vertex* out = &vertices[run.quads * 4];
    for (int i = 0; i < 4; i++) {
        out[i] = run.first[i];
        shade(run.channel, color[i], material, out[i]);
        if (!place(position, run.corners[i], out[i])) {
            return;
        }
    }
    ++run.quads;
    ++stats.drawn;
}

// The kept draws of picture panes (repeatPicture), one place a pane.
constexpr u32 keptPlaces = 64;
// Words a draw may read to be kept: the pane's (J2DPictureEx::drawnFrom), and
// a material of up to four stages and three texture matrices.
constexpr u32 keptWords = 37 + materialWords + sizeof(J2DTevBlock4) / 4 + 3 * 12;
constexpr u8 notKept = 0xff;
struct alignas(32) KeptPicture {
    // In the order they are compared, then what is sent.
    std::array<u32, keptWords> reads;
    pica::LookPlace look;
    u8 units;  // texture units; notKept: no draw here
    std::array<std::uint8_t, 3> maps;
    pica::game::FlatDraw flat;
    std::array<pica::Vertex, 4> corners;
};
#if defined(__3DS__)
static_assert(sizeof(KeptPicture) == 35 * 32);  // 70 KB of them
#endif
static KeptPicture* keptPictures_ = NULL;
// Whose each place is, and the picture it was last drawn in.
struct KeptUse {
    const void* pane;
    u32 picture;
};
static std::array<KeptUse, keptPlaces> keptUse{};
// Between repeatPicture and keepPicture: where drawPass leaves the draw.
static KeptPicture* making = NULL;
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
static struct {
    unsigned way, again, made, different;
    KeptPicture* checking;  // compared with the draw now made
} keptTrial{};
#endif

// A kept draw to the queue, new or again: its corners are the renderer's.
static bool sendKept(const KeptPicture& kept) {
    static const std::array<u16, 6> quad = {0, 1, 2, 0, 2, 3};
    auto corners = [&](pica::Vertex* out) {
        std::memcpy(static_cast<void*>(out), kept.corners.data(), sizeof(kept.corners));
        return true;
    };
    return pica::game::drawFlatWith(kept.flat, kept.corners.size(), quad, corners, true);
}

// A place for a pane that has none: the one unused for the longest. While all
// were drawn in this picture or the last one, a pane more is drawn without
// one, and the places are not searched again in this picture.
static KeptPicture* takePlace(const void* pane, u32 picture, u8& place) {
    static u32 allInUse = ~0u;
    if (allInUse == picture) {
        return NULL;
    }
    u32 longest = 1, found = keptPlaces;
    for (u32 i = 0; i < keptPlaces; i++) {
        const u32 unused = keptUse[i].pane != NULL ? picture - keptUse[i].picture : ~0u;
        if (unused > longest) {
            longest = unused;
            found = i;
        }
    }
    if (found == keptPlaces) {
        allInUse = picture;
        return NULL;
    }
    keptUse[found] = {pane, picture};
    place = u8(found);
    return &keptPictures_[found];
}

// Whether the caches answer for a kept draw what they answered when it was
// made. The look and every image are asked for as for a new draw: that is what
// keeps them there, and what notices that an image was written again.
static bool sameAnswers(const KeptPicture& kept, J2DTevBlock& tev) {
    if (!preparePort() || port.flat.scissor != kept.flat.scissor ||
        std::memcmp(&port.flat.viewProjection, &kept.flat.viewProjection, sizeof(kept.flat.viewProjection)) != 0 ||
        !pica::askLook(kept.look)) {
        return false;
    }
    for (u8 u = 0; u < kept.units; u++) {
        Map map{};
        mapOf(*tev.getTexture(kept.maps[u]), map);
        pica::images::View view;
        pica::Sampler sampler;
        if (!bindMap(map, view, sampler) || view.texture.value != kept.flat.textures[u].value || sampler != kept.flat.samplers[u]) {
            return false;
        }
    }
    return true;
}

bool repeatPicture(J2DPictureEx& pane, J2DMaterial& material, u8& place, const f32 (*context)[4]) {
    making = NULL;
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
    keptTrial.checking = NULL;
    if (keptTrial.way == 1) {
        return false;
    }
#endif
    // A quad of a run goes with the others (beginRun).
    if (run.open || !material.isVisible()) {
        return false;
    }
    static bool asked = false;
    if (!asked) {
        asked = true;
        keptPictures_ = static_cast<KeptPicture*>(std::aligned_alloc(alignof(KeptPicture), keptPlaces * sizeof(KeptPicture)));
    }
    if (keptPictures_ == NULL) {
        return false;
    }
    const u32 picture = pica::game::pictureNumber();
    if (place < keptPlaces && keptUse[place].pane == &pane) {
        DUSK_PAINT_SPAN(fxSpan, j2dDraw);
        KeptPicture& kept = keptPictures_[place];
        keptUse[place].picture = picture;
        KeptReads reads(kept.reads.data(), keptWords, false);
        if (kept.units != notKept && pane.drawnFrom(context, reads) && materialReads(material, reads) &&
            sameAnswers(kept, *material.getTevBlock())) {
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
            if (keptTrial.way == 2) {
                static KeptPicture anew;
                anew.units = notKept;
                making = &anew;
                keptTrial.checking = &kept;
                ++keptTrial.again;
                return false;
            }
#endif
            if (sendKept(kept)) {
                // What the material and the pane leave behind (fromMaterial, nativeDraw).
                inheritedCull = material.getColorBlock()->nativeCullMode();
                MTXConcat(context, pane.mGlobalMtx, loaded);
                ++stats.drawn;
                DUSK_PAINT_COUNT(++parts.j2dDraws; parts.j2dCorners += 4);
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
                ++keptTrial.again;
#endif
                return true;
            }
        }
        making = &kept;
    } else {
        making = takePlace(&pane, picture, place);
    }
    if (making != NULL) {
        making->units = notKept;
    }
    return false;
}

#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
void setKeptPictures(unsigned way) {
    keptTrial.way = way;
}
void keptPictures(unsigned (&totals)[3]) {
    totals[0] = keptTrial.again;
    totals[1] = keptTrial.made;
    totals[2] = keptTrial.different;
}
// The draw just made against the kept one that would have been sent.
static bool sameDraw(const KeptPicture& a, const KeptPicture& b) {
    const auto handles = [](const pica::game::FlatDraw& d) {
        return std::array<std::uint32_t, 4>{d.material.value, d.textures[0].value, d.textures[1].value, d.textures[2].value};
    };
    const auto& p = a.flat.parameters;
    const auto& q = b.flat.parameters;
    return a.units == b.units && handles(a.flat) == handles(b.flat) && a.flat.samplers == b.flat.samplers &&
           a.flat.samplerMask == b.flat.samplerMask && a.flat.scissor == b.flat.scissor &&
           std::memcmp(&a.flat.viewProjection, &b.flat.viewProjection, sizeof(a.flat.viewProjection)) == 0 &&
           p.colors == q.colors && p.registers == q.registers && p.suppliedMask == q.suppliedMask &&
           p.belowZero == q.belowZero && p.pattern == q.pattern && !a.flat.fog.supplied && !b.flat.fog.supplied &&
           std::memcmp(a.corners.data(), b.corners.data(), sizeof(a.corners)) == 0;
}
#endif

void keepPicture(J2DPictureEx& pane, J2DMaterial& material, const f32 (*context)[4]) {
    KeptPicture* const made = making;
    making = NULL;
#if !defined(__3DS__) || defined(DUSK_GAME_DIAGNOSTICS)
    if (const KeptPicture* const kept = keptTrial.checking) {
        keptTrial.checking = NULL;
        Mtx position;
        MTXConcat(context, pane.mGlobalMtx, position);
        keptTrial.different += made == NULL || !sameDraw(*made, *kept) ||
                               inheritedCull != material.getColorBlock()->nativeCullMode() ||
                               std::memcmp(position, loaded, sizeof(loaded)) != 0;
        return;
    }
    ++keptTrial.made;
#endif
    if (made == NULL || made->units == notKept) {
        return;
    }
    KeptReads reads(made->reads.data(), keptWords, true);
    if (!pane.drawnFrom(context, reads) || !materialReads(material, reads)) {
        made->units = notKept;  // more than a place holds
    }
}

static bool drawPass(const pica::game::FlatDraw& pass, const Program& program, const f32 (*position)[4],
                     const Corner* corners, u32 count, Primitive primitive, const pica::LinearFog* fog,
                     const u16* given = NULL, u32 givenCount = 0);

bool draw(const Program& program, const f32 (*position)[4], const Corner* corners, u32 count, Primitive primitive) {
    DUSK_DRAW_CALLER();
    if (count == 0) {
        return true;
    }
    if (!preparePort()) {
        ++stats.noPort;
        return false;
    }
    return drawPass(port.flat, program, position, corners, count, primitive, NULL);
}

bool drawWorld(const Program& program, const f32 (*view)[4], const Corner* corners, u32 count, Primitive primitive,
               const pica::LinearFog* fog) {
    DUSK_DRAW_CALLER();
    if (count == 0) {
        return true;
    }
    pica::game::FlatDraw pass;
    if (!pica::game::prepareFlatCamera(pass)) {
        ++stats.noPort;
        return false;
    }
    pass.skyAtInfinity = program.skyAtInfinity;
    return drawPass(pass, program, view, corners, count, primitive, fog);
}

bool drawWorldIndexed(const Program& program, const f32 (*view)[4], const Corner* corners, u32 count,
                      const u16* list, u32 indexCount, const pica::LinearFog* fog) {
    DUSK_DRAW_CALLER();
    if (count == 0 || indexCount == 0) {
        return true;
    }
    if (list == NULL || count > maxCorners || indexCount % 3 != 0 || indexCount > 0xffff) {
        ++stats.badGeometry;
        return false;
    }
    for (u32 i = 0; i < indexCount; i++) {
        if (list[i] >= count) {
            ++stats.badGeometry;
            return false;
        }
    }
    pica::game::FlatDraw pass;
    if (!pica::game::prepareFlatCamera(pass)) {
        ++stats.noPort;
        return false;
    }
    return drawPass(pass, program, view, corners, count, Primitive::triangles, fog, list, indexCount);
}

bool drawProjected(const Program& program, const f32 (*projection)[4], const f32* viewport, const f32* scissor,
                   const f32 (*position)[4], const Corner* corners, u32 count, Primitive primitive) {
    DUSK_DRAW_CALLER();
    if (count == 0) {
        return true;
    }
    pica::Matrix clip;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            clip[r][c] = projection[r][c];
        }
    }
    const pica::CameraRegion port{f32(FB_WIDTH), f32(FB_HEIGHT), viewport[0], viewport[1],
                                  viewport[2], viewport[3], viewport[4], viewport[5]};
    const pica::CameraRegion clipRegion{f32(FB_WIDTH), f32(FB_HEIGHT), scissor[0], scissor[1],
                                        scissor[2], scissor[3], 0.0f, 1.0f};
    pica::game::FlatDraw pass;
    if (!pica::game::prepareFlat(clip, port, clipRegion, pass)) {
        ++stats.noPort;
        return false;
    }
    return drawPass(pass, program, position, corners, count, primitive, NULL);
}

static bool drawPass(const pica::game::FlatDraw& pass, const Program& program, const f32 (*position)[4],
                     const Corner* corners, u32 count, Primitive primitive, const pica::LinearFog* fog,
                     const u16* given, u32 givenCount) {
    DUSK_PAINT_SPAN(fxSpan, j2dDraw);
    DUSK_PAINT_COUNT(++parts.j2dDraws; parts.j2dCorners += count);
    DUSK_UI_BEGIN("pane");
    pica::CompiledSource compiled;
    pica::SourceError error;
    // The fixed looks carry their own native program; every other program is
    // a key into the look banks, which also give its parameters.
    pica::MaterialParameters lookParameters;
    const bool compiledOk = program.native != NULL
        ? pica::game::compileFlatNative(*program.native, program.pixel, compiled, &error)
        : pica::game::compileFlatLook(program.combiner, program.pixel, compiled, lookParameters, &error);
    DUSK_UI_LAP("material",count,program.native!=NULL);
    if (!compiledOk) {
        if (error == pica::SourceError::pixel) {
            ++stats.pixelRefused;
        } else {
            ++stats.combinerRefused;
        }
        return false;
    }
    if (compiled.nothing) {
        ++stats.invisible;
        return true;
    }
    pica::game::FlatDraw flat = pass;
    flat.material = compiled.material;
    flat.parameters = program.native != NULL ? program.parameters : lookParameters;
    if (program.pixel.perDrawFog) {
        if (fog == NULL) {
            ++stats.pixelRefused;
            return false;
        }
        flat.fog = *fog;
        flat.fog.supplied = true;
        // The canvas and viewport widths the radial fog needs come from the
        // camera (prepareFlatCamera), not from the caller's fog.
        flat.fog.canvasWidth = pass.fog.canvasWidth;
        flat.fog.viewportWidth = pass.fog.viewportWidth;
    }
    flat.samplerMask = 0;
    std::array<pica::images::View, 3> views{};
    std::array<const Generator*, 3> generators{};
    static const Generator identity = {1, 4, NULL};
    for (u8 u = 0; u < compiled.units; u++) {
        const u8 map = compiled.maps[u];
        if (map >= 8 || (program.maps[map].image == NULL && program.maps[map].raw == NULL)) {
            ++stats.imageRefused;
            return false;
        }
        const bool bound=bindMap(program.maps[map], views[u], flat.samplers[u]);
        DUSK_UI_LAP("image",u,bound?views[u].width:0,bound?views[u].height:0);
        if (!bound) {
            ++stats.imageRefused;
            return false;
        }
        flat.textures[u] = views[u].texture;
        flat.samplerMask |= u8(1u << u);
        const u8 coord = compiled.coordinates[u];
        generators[u] = coord < 8 && coord < program.combiner.texgenCount ? &program.generators[coord] : &identity;
        if (making != NULL && (program.maps[map].captured || pica::game::isSnapshot(program.maps[map].image))) {
            making = NULL;  // the copy of the picture changes size under the same handle
        }
    }
    // Indirect stages (fromMaterial warpOf): the unit of a warped stage
    // moves its coordinate per vertex. A unit shared by a warped and another
    // stage cannot be both; such a draw stays refused.
    std::array<const Warp*, 3> warps{};
    std::array<pica::warp::Image, 3> warpImages{};
    std::array<const Generator*, 3> warpSources{};
    if (program.warpCount != 0) {
        for (u8 u = 0; u < compiled.units; u++) {
            int found = -1;
            for (u8 i = 0; i < program.combiner.stageCount && i < 16; i++) {
                const auto& st = program.combiner.stages[i];
                if (!st.textureEnabled || st.texture != compiled.maps[u] || st.coordinate != compiled.coordinates[u]) {
                    continue;
                }
                const int w = program.stageWarp[i];
                if (found >= 0 && found != w) {
                    ++stats.indirect;
                    return false;
                }
                found = w;
            }
            if (found <= 0) {
                continue;
            }
            const Warp& w = program.warps[found - 1];
            if (!warpImage(program.maps[w.sourceMap], warpImages[u])) {
                ++stats.indirect;
                return false;
            }
            warps[u] = &w;
            warpSources[u] = &program.generators[w.sourceCoordinate];
        }
    }
    u32 n = count < maxCorners ? count : maxCorners;
    const Channel channel = {program.channels, program.vertexRgb, program.vertexAlpha};
    std::array<std::uint8_t, 4> material;
    unpack(program.materialColor, material);
    // The corners in the renderer's vertex form: into the record itself when
    // flat draws are written in place (pica::game::drawFlatWith), else into
    // the scratch array drawFlat copies. False: refused (counted here).
    auto build = [&](pica::Vertex* out) -> bool {
        for (u32 i = 0; i < n; i++) {
            const Corner& c = corners[i];
            pica::Vertex& v = out[i];
            v = pica::Vertex{};
            shade(channel, c.color, material, v);
            if (!place(position, c, v)) {
                return false;
            }
            for (u8 u = 0; u < compiled.units; u++) {
                f32 s, t;
                generate(*generators[u], c, s, t);
                if (warps[u] != NULL) {
                    f32 ws, wt;
                    generate(*warpSources[u], c, ws, wt);
                    if (!pica::warp::evaluate(warps[u]->effect, warpImages[u], ws, wt, s, t, views[u].width,
                                              views[u].height, s, t)) {
                        ++stats.indirect;
                        return false;
                    }
                }
                if (!(s > -32768.0f && s < 32768.0f && t > -32768.0f && t < 32768.0f)) {
                    ++stats.badGeometry;
                    DUSK_BAD_CORNER("texture", c, s, t, f32(u));
                    return false;
                }
                // PICA storage keeps the first row at t = 1 (the translator's
                // 1 - v * scaleV, gx_pica.cpp).
                v.uv[u] = {s * views[u].scaleU, 1.0f - t * views[u].scaleV};
            }
        }
        return true;
    };
    if (run.open) {
        // The first quad of a run is held for the others; a draw a run cannot
        // hold keeps its place after the quads before it.
        sendRun();
        run.held = primitive == Primitive::quads && n == 4 && program.warpCount == 0;
        if (run.held) {
            run.held = build(vertices.data());
            if (!run.held) {
                return false;
            }
            run.flat = flat;
            run.channel = channel;
            std::copy_n(corners, 4, run.corners.begin());
            std::copy_n(vertices.begin(), 4, run.first.begin());
            run.quads = 1;
            ++stats.drawn;
            return true;
        }
    }
    if (making != NULL && program.warpCount == 0) {
        // A picture pane's quad (keepPicture): made in its place, sent from there.
        KeptPicture& kept = *making;
        if (!build(kept.corners.data())) {
            return false;
        }
        for (pica::Vertex& v : kept.corners) {
            for (f32& x : v.position) {
                x = pica::game::settleFlat(x);
            }
            for (auto& uv : v.uv) {
                uv = {pica::game::settleFlat(uv[0]), pica::game::settleFlat(uv[1])};
            }
        }
        kept.flat = flat;
        kept.look = pica::lastLook();
        kept.maps = compiled.maps;
        DUSK_UI_LAP("geometry",n,6);
        const bool sent = sendKept(kept);
        DUSK_UI_LAP("submit",n,6);
        if (!sent) {
            ++stats.queueRefused;
            return false;
        }
        kept.units = compiled.units;
        ++stats.drawn;
        return true;
    }
    // Triangles in the authored winding: the caller's (drawWorldIndexed,
    // checked there against `count`, which fits the scratch) or the
    // primitive's.
    u32 k = 0;
    const u16* list = indices.data();
    if (given != NULL) {
        list = given;
        k = givenCount;
    } else switch (primitive) {
    case Primitive::quads:
        for (u32 q = 0; q + 3 < n && k + 6 <= indices.size(); q += 4) {
            const u16 b = u16(q);
            indices[k++] = b; indices[k++] = u16(b + 1); indices[k++] = u16(b + 2);
            indices[k++] = b; indices[k++] = u16(b + 2); indices[k++] = u16(b + 3);
        }
        break;
    case Primitive::triangleStrip:
        for (u32 i = 2; i < n && k + 3 <= indices.size(); i++) {
            if (i & 1) {
                indices[k++] = u16(i - 1); indices[k++] = u16(i - 2); indices[k++] = u16(i);
            } else {
                indices[k++] = u16(i - 2); indices[k++] = u16(i - 1); indices[k++] = u16(i);
            }
        }
        break;
    case Primitive::triangleFan:
        for (u32 i = 2; i < n && k + 3 <= indices.size(); i++) {
            indices[k++] = 0; indices[k++] = u16(i - 1); indices[k++] = u16(i);
        }
        break;
    case Primitive::triangles:
        for (u32 i = 0; i + 2 < n && k + 3 <= indices.size(); i += 3) {
            indices[k++] = u16(i); indices[k++] = u16(i + 1); indices[k++] = u16(i + 2);
        }
        break;
    case Primitive::lines:
    case Primitive::lineStrip:
        // Lines are drawn by the callers as thin quads (J2DGrafContext).
        build(vertices.data());
        return false;
    }
    if (k == 0) {
        return build(vertices.data());
    }
    if (pica::game::flatInPlace()) {
        bool built = false;
        auto filled = [&](pica::Vertex* out) { return built = build(out); };
        DUSK_UI_LAP("geometry",n,k);
        const bool sent = pica::game::drawFlatWith(flat, n, {list, k}, filled);
        DUSK_UI_LAP("submit",n,k);
        if (!sent) {
            // A refused corner was counted by build; anything else is the queue's.
            if (built) {
                ++stats.queueRefused;
            }
            return false;
        }
        ++stats.drawn;
        return true;
    }
    if (!build(vertices.data())) {
        return false;
    }
    DUSK_UI_LAP("geometry",n,k);
    const bool sent=pica::game::drawFlat(flat, {vertices.data(), n}, {list, k});
    DUSK_UI_LAP("submit",n,k);
    if (!sent) {
        ++stats.queueRefused;
        return false;
    }
    ++stats.drawn;
    return true;
}

bool drawWorldBillboards(const Program& program, const f32* axisX, const f32* axisY, const f32* axisZ,
                         const f32 (*st)[2], const f32 (*corner)[4], const pica::Billboard* quads, u32 count,
                         const pica::LinearFog* fog) {
    if (count == 0) {
        return true;
    }
    // drawPass's corner colour and coordinates for these programs: the
    // vertex colour, and TEX0 itself (a generator without a matrix).
    if (program.channels == 0 || !program.vertexRgb || !program.vertexAlpha || program.warpCount != 0 ||
        count > pica::maxBillboards) {
        return false;
    }
    pica::game::FlatDraw pass;
    if (!pica::game::prepareFlatCamera(pass)) {
        return false;
    }
    // drawPass's binding (its refusals are counted there, by the caller's
    // corners).
    pica::CompiledSource compiled;
    pica::MaterialParameters lookParameters;
    const bool compiledOk = program.native != NULL
        ? pica::game::compileFlatNative(*program.native, program.pixel, compiled, NULL)
        : pica::game::compileFlatLook(program.combiner, program.pixel, compiled, lookParameters, NULL);
    if (!compiledOk) {
        return false;
    }
    if (compiled.nothing) {
        ++stats.invisible;
        return true;
    }
    pica::game::FlatDraw flat = pass;
    flat.material = compiled.material;
    flat.parameters = program.native != NULL ? program.parameters : lookParameters;
    if (program.pixel.perDrawFog) {
        if (fog == NULL) {
            return false;
        }
        flat.fog = *fog;
        flat.fog.supplied = true;
        flat.fog.canvasWidth = pass.fog.canvasWidth;
        flat.fog.viewportWidth = pass.fog.viewportWidth;
    }
    flat.samplerMask = 0;
    pica::BillboardFrame frame;
    for (u8 u = 0; u < compiled.units; u++) {
        const u8 map = compiled.maps[u];
        if (map >= 8 || (program.maps[map].image == NULL && program.maps[map].raw == NULL)) {
            return false;
        }
        pica::images::View view;
        if (!bindMap(program.maps[map], view, flat.samplers[u])) {
            return false;
        }
        flat.textures[u] = view.texture;
        flat.samplerMask |= u8(1u << u);
        const u8 coord = compiled.coordinates[u];
        if (coord < 8 && coord < program.combiner.texgenCount) {
            const Generator& g = program.generators[coord];
            if (g.matrix != NULL || g.source == 0) {
                return false;
            }
        }
        for (int k = 0; k < 4; k++) {
            if (!(st[k][0] > -32768.0f && st[k][0] < 32768.0f && st[k][1] > -32768.0f && st[k][1] < 32768.0f)) {
                return false;
            }
            frame.uv[k][u] = {st[k][0] * view.scaleU, 1.0f - st[k][1] * view.scaleV};
        }
    }
    for (int i = 0; i < 3; i++) {
        frame.axisX[i] = axisX[i];
        frame.axisY[i] = axisY[i];
        frame.axisZ[i] = axisZ[i];
    }
    if (corner != NULL) {
        for (int k = 0; k < 4; k++) {
            frame.corner[k] = {corner[k][0], corner[k][1], corner[k][2], corner[k][3]};
        }
    }
    if (!pica::billboards::prepare(frame) || !pica::game::drawBillboards(flat, frame, {quads, count})) {
        return false;
    }
    ++stats.drawn;
    return true;
}

void setTextFont(u32 black, u32 white) {
    // JUTResFont::setGX: one MODULATE stage, or the black/white ramp then
    // the vertex colour.
    Program& p = textProgram;
    std::memset(&p, 0, sizeof(p));
    auto& c = p.combiner;
    c.swaps = {{{0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 3}}};
    c.swapValid = 15;
    c.channelCount = 1;
    c.texgenCount = 1;
    if (black == 0 && white == 0xffffffff) {
        auto& s = c.stages[0];
        s.textureEnabled = true;
        s.raster = 0;
        s.color = {15, 8, 10, 15};  // TEXC * RASC
        s.alpha = {7, 4, 5, 7};     // TEXA * RASA
        s.colorOp = {0, 0, 0, 1, 0};
        s.alphaOp = {0, 0, 0, 1, 0};
        c.stageCount = 1;
    } else {
        c.colors[1] = {s16(black >> 24), s16((black >> 16) & 0xff), s16((black >> 8) & 0xff), s16(black & 0xff)};
        c.colors[2] = {s16(white >> 24), s16((white >> 16) & 0xff), s16((white >> 8) & 0xff), s16(white & 0xff)};
        c.colorValid = 6;
        auto& s0 = c.stages[0];
        s0.textureEnabled = true;
        s0.raster = 7;
        s0.color = {2, 4, 8, 15};  // lerp(C0, C1, TEXC)
        s0.alpha = {1, 2, 4, 7};   // lerp(A0, A1, TEXA)
        s0.colorOp = {0, 0, 0, 1, 0};
        s0.alphaOp = {0, 0, 0, 1, 0};
        auto& s1 = c.stages[1];
        s1.raster = 0;
        s1.color = {15, 0, 10, 15};  // CPREV * RASC
        s1.alpha = {7, 0, 5, 7};     // APREV * RASA
        s1.colorOp = {0, 0, 0, 1, 0};
        s1.alphaOp = {0, 0, 0, 1, 0};
        c.stageCount = 2;
    }
    p.native = &pica::flat::font(black != 0 || white != 0xffffffff);
    p.parameters = pica::flat::fontParameters(black, white);
    p.generators[0] = {1, 4, NULL};
    p.mapCount = 1;
    p.channels = 1;
    p.vertexRgb = p.vertexAlpha = true;
    p.materialColor = 0xffffffff;
    p.pixel = pica::blendedPixel();
    p.pixel.alphaCompare0 = 4;
    p.pixel.alphaOp = 1;
    p.pixel.alphaCompare1 = 4;
    p.pixel.cull = inheritedCull;
    textProgramSet = true;
}
void setTextProgram(const Program& program) {
    textProgram = program;
    textProgramSet = true;
}
namespace {
// Experimental filter for the JP cache font's one 24x24 I4 glyph per page.
// Prefilter coverage at 12x12, pad the 16x16 GX image with edge texels, and
// preserve the original glyph UV rectangle. No change to the font code map.
struct AreaPage {
    const void* source = nullptr;
    std::array<u8,288> original{};
    alignas(32) std::array<u8,128> filtered{};
};
std::array<AreaPage,128> areaPages{};
unsigned areaNext = 0;
bool fontSwitch(const char* path) {
    if (auto* f = std::fopen(path, "rb")) { std::fclose(f); return true; }
    return false;
}
unsigned i4At(unsigned width, unsigned x, unsigned y) {
    return ((y/8)*(width/8)+x/8)*32+(y%8)*4+(x%8)/2;
}
const void* areaFontImage(const dusk::native::FontImage& image) {
    if (!image.texels || image.format != GX_TF_I4 || image.width != 24 || image.height != 24 || !image.mutablePixels) return nullptr;
    AreaPage* page = nullptr;
    for (auto& p : areaPages) {
        if (p.source == image.texels) { page = &p; break; }
        if (!p.source && !page) page = &p;
    }
    if (!page) page = &areaPages[areaNext++ % areaPages.size()];
    if (page->source == image.texels && !std::memcmp(page->original.data(),image.texels,288)) return page->filtered.data();
    // Resource retirement is already the native font cache's normal path.
    pica::game::forgetFlatImage(page->filtered.data());
    page->source = image.texels;
    std::memcpy(page->original.data(),image.texels,288);
    auto sample = [&](unsigned x,unsigned y) {
        const unsigned byte=page->original[i4At(24,x,y)];
        return (x&1)?byte&15:byte>>4;
    };
    auto coverage = [&](unsigned x,unsigned y) {
        x=std::min(x,11u)*2; y=std::min(y,11u)*2;
        const unsigned sum=sample(x,y)+sample(x+1,y)+sample(x,y+1)+sample(x+1,y+1);
        const unsigned avg=(sum+2)/4;
        // A one-step midtone lift counters the small-screen contrast loss.
        return std::min(15u,avg+((avg*(15-avg)+30)/60));
    };
    for (unsigned y=0;y<16;++y) for (unsigned x=0;x<16;x+=2)
        page->filtered[i4At(16,x,y)]=u8((coverage(x,y)<<4)|coverage(x+1,y));
    return page->filtered.data();
}
// A separate bounded cache for pixel-font glyphs. The source game font and
// its metrics never change; fitted UI and layout-preserving dialogue use it.
using KrAtlasGlyph=dusk::native::krmenu::AtlasGlyph;
std::array<dusk::native::krmenu::PixelAtlas<8>,dusk::native::krmenu::pixelAtlasGroups> krAtlas8{};
std::array<dusk::native::krmenu::PixelAtlas<12>,dusk::native::krmenu::pixelAtlasGroups> krAtlas12{};
std::array<dusk::native::krmenu::PixelAtlas<15>,dusk::native::krmenu::pixelAtlasGroups> krAtlas15{};
KrTextScope krTextScope=KrTextScope::normal;
bool krMenuLayout=true;
bool krNameLayout=false;
unsigned krMenuFace=0;
// JUTCacheFont uses a small, constantly reused set of page addresses. The
// name keyboard visits ~65 glyphs every picture, so invalidate-on-rewrite
// alone can churn native textures faster than the queued draws complete.
// Keep bounded immutable copies indexed by their actual bitmap bytes.
struct StableKrPage {
    std::uint64_t hash=0;
    bool valid=false;
    alignas(32) std::array<u8,dusk::native::krmenu::originalPageBytes> bytes{};
};
std::array<StableKrPage,128> stableKrPages{};
unsigned stableKrNext=0;
const void* stableKrFontImage(const dusk::native::FontImage& image){
    if(!image.mutablePixels||!image.texels||image.format!=GX_TF_I4||
       image.width!=24||image.height!=24||!dusk::native::krmenu::registry.count)return nullptr;
    const auto hash=dusk::native::krmenu::hash(image.texels,dusk::native::krmenu::originalPageBytes);
    StableKrPage* free=nullptr;
    for(auto& page:stableKrPages){
        if(!page.valid){if(!free)free=&page;continue;}
        if(page.hash==hash&&std::memcmp(page.bytes.data(),image.texels,page.bytes.size())==0)
            return page.bytes.data();
    }
    if(!free)free=&stableKrPages[stableKrNext++%stableKrPages.size()];
    if(free->valid)pica::game::forgetFlatImage(free->bytes.data());
    static bool logged=false;
    if(!logged){logged=true;OSReport("Native KR font: immutable source page cache active\n");}
    free->hash=hash;free->valid=true;
    std::memcpy(free->bytes.data(),image.texels,free->bytes.size());
    return free->bytes.data();
}
float menuPixel(float x,float y,unsigned axis) {
    const float v[4]={loaded[0][0]*x+loaded[0][1]*y+loaded[0][3],
                      loaded[1][0]*x+loaded[1][1]*y+loaded[1][3],
                      loaded[2][0]*x+loaded[2][1]*y+loaded[2][3],1};
    float clip=0,w=0;
    for(unsigned i=0;i<4;++i){clip+=port.projection[axis][i]*v[i];w+=port.projection[3][i]*v[i];}
    if(std::abs(w)<0.0001f)return 0;
    const float scale=axis?240.0f/FB_HEIGHT:400.0f/FB_WIDTH;
    return (port.viewport[axis]+(clip/w+1.0f)*0.5f*port.viewport[axis+2])*scale;
}
float menuPixelHeight(const dusk::native::FontQuad& q) {
    return std::abs(menuPixel(q.left,q.bottom,1)-menuPixel(q.left,q.top,1));
}
bool pixelAxes(float& dx,float& dy) {
    if(std::abs(port.projection[3][0])+std::abs(port.projection[3][1])+
       std::abs(port.projection[3][2])>0.0001f)return false;
    const float x0=menuPixel(0,0,0),y0=menuPixel(0,0,1);
    dx=menuPixel(1,0,0)-x0;dy=menuPixel(0,1,1)-y0;
    return std::abs(dx)>=0.001f&&std::abs(dy)>=0.001f&&
           std::abs(menuPixel(0,1,0)-x0)<=0.001f&&
           std::abs(menuPixel(1,0,1)-y0)<=0.001f;
}
void snapMenuQuad(dusk::native::FontQuad& q,unsigned side) {
    // Place each chosen bitmap at its exact native physical size. The
    // print layout uses the same size for advance before emitting quads.
    float dx=0,dy=0;
    if(!pixelAxes(dx,dy))return;
    const float x0=menuPixel(q.left,q.top,0),y0=menuPixel(q.left,q.top,1);
    const float x1=menuPixel(q.right,q.top,0),y1=menuPixel(q.left,q.bottom,1);
    if(std::abs(x1-x0)<2||std::abs(y1-y0)<2)return;
    const float left=std::round(x0),top=std::round(y0);
    const float right=left+std::copysign(float(side),x1-x0);
    const float bottom=top+std::copysign(float(side),y1-y0);
    q.left+=(left-x0)/dx;q.right+=(right-x1)/dx;
    q.top+=(top-y0)/dy;q.bottom+=(bottom-y1)/dy;
}
bool fullGlyphPage(const dusk::native::FontImage& image,const dusk::native::FontQuad* quads,unsigned count){
    if(!image.texels||image.format!=GX_TF_I4||image.width!=24||image.height!=24||!count)return false;
    for(unsigned i=0;i<count;++i)
        if(quads[i].uv[0]!=0||quads[i].uv[1]!=0||quads[i].uv[2]!=32768||quads[i].uv[3]!=32768)return false;
    return true;
}
struct FixedGlyphAnchor {
    dusk::native::krmenu::InkBounds source{},target{};
    bool valid()const{return source.valid()&&target.valid();}
};
void snapFixedQuad(dusk::native::FontQuad& q,unsigned side,const FixedGlyphAnchor& anchor){
    // Align the replacement's ink centre and baseline inside the authored
    // cell, at integer output coordinates and exactly side x side pixels.
    // No scaling of bitmap strokes, no changed pen/line advances.
    float dx=0,dy=0;if(!pixelAxes(dx,dy))return;
    const float x0=menuPixel(q.left,q.top,0),y0=menuPixel(q.left,q.top,1);
    const float x1=menuPixel(q.right,q.top,0),y1=menuPixel(q.left,q.bottom,1);
    const float sx=std::copysign(1.f,x1-x0),sy=std::copysign(1.f,y1-y0);
    const float left=std::round(x0+(x1-x0)*float(anchor.source.left+anchor.source.right)/48.f-
                                sx*float(anchor.target.left+anchor.target.right)*0.5f);
    const float top=std::round(y0+(y1-y0)*float(anchor.source.bottom)/24.f-
                               sy*float(anchor.target.bottom));
    q.left+=(left-x0)/dx;q.right+=(left+sx*float(side)-x1)/dx;
    q.top+=(top-y0)/dy;q.bottom+=(top+sy*float(side)-y1)/dy;
}
KrAtlasGlyph krMenuFontImage(const dusk::native::FontImage& image,
                            const dusk::native::FontQuad* quads,unsigned count,unsigned& side,FixedGlyphAnchor& anchor) {
    if (!image.texels || image.format!=GX_TF_I4 || image.width!=24 || image.height!=24 ||
        !count || !dusk::native::krmenu::registry.count) return {};
    static const bool disabled=fontSwitch("sdmc:/3ds/zeldatp/kr-menu-font-off.txt");
    if(disabled||(!krMenuLayout&&!krNameLayout))return {};
    const bool fixed=krTextScope!=KrTextScope::normal;
    const bool dialogue=krTextScope==KrTextScope::dialogue;
    if(!krMenuFontEnabled()&&!fixed&&!krNameLayout)return {};
    if(!dusk::native::krmenu::registry.count)return {};
    float dx=0,dy=0;if(!pixelAxes(dx,dy))return {};
    // Only whole, single-glyph pages from the recognized Korean BFN.
    for(unsigned i=0;i<count;++i)
        if(quads[i].uv[0]!=0 || quads[i].uv[1]!=0 || quads[i].uv[2]!=32768 || quads[i].uv[3]!=32768)return {};
    const int id=dusk::native::krmenu::registry.find(image.texels);
    if(id<0)return {};
    // Names keep the original cell positions and animation; only Hangul
    // gets a fitted Galmuri mask. The key grid and END use stable originals.
    if(krNameLayout&&id>=int(dusk::native::krmenu::hangulCount))return {};
    side=krMenuFace;
    // printReturn may select a 15px dialogue face after measuring the
    // complete text in its pane. It has already budgeted the larger pen
    // advance and line spacing, so render exactly the selected face.
    const bool fittedDialogue=dialogue&&krMenuFace==15;
    const bool authoredFixed=fixed&&!krNameLayout&&!fittedDialogue;
    if(authoredFixed){
        float width=1000.f,height=1000.f;
        for(unsigned i=0;i<count;++i){
            const auto& q=quads[i];
            width=std::min(width,std::abs(menuPixel(q.right,q.top,0)-menuPixel(q.left,q.top,0)));
            height=std::min(height,menuPixelHeight(q));
        }
        side=dusk::native::krmenu::fixedFace(width,height,dialogue);
        // Compact prompts and labels may not have enough space for even
        // the smallest exact face. Preserve the original in that case.
        if(!side)return {};
        static bool logged[4][3]{};
        const unsigned slot=side==15?2:side==12?1:0;
        auto& said=logged[unsigned(krTextScope)][slot];
        if(!said){said=true;OSReport("Native KR fixed text: scope=%u face=%u authored cell=%0.1fx%0.1f\n",
            unsigned(krTextScope),side,double(width),double(height));}
    }
    if(krNameLayout&&!side){
        // Keep name-entry positions fixed and fit the compact face once
        // per glyph; preserve the name/keyboard behavior from Test5.
        float room=1000.f;
        for(unsigned i=0;i<count;++i){
            const auto& q=quads[i];
            const float width=std::abs(menuPixel(q.right,q.top,0)-menuPixel(q.left,q.top,0));
            room=std::min(room,std::min(menuPixelHeight(q),width*(id<int(dusk::native::krmenu::hangulCount)?0.75f:1.f)));
        }
        side=room>=11.5f?12u:room>=7.5f?8u:0u;
    }
    if(!side)return {};
    static bool said8=false,said12=false,said15=false;
    bool& said=side==8?said8:side==12?said12:said15;
    if(!said){said=true;OSReport("Native KR UI font: exact %u px pixel face active\n",side);}
    const auto glyph=side==8?krAtlas8[unsigned(id)/64].glyph(unsigned(id)):
                     side==12?krAtlas12[unsigned(id)/64].glyph(unsigned(id)):
                              krAtlas15[unsigned(id)/64].glyph(unsigned(id));
    if(authoredFixed){
        using namespace dusk::native::krmenu;
        anchor.source=inkBounds(static_cast<const std::uint8_t*>(image.texels),24,0,0,24);
        anchor.target=inkBounds(glyph.image,glyph.dimension,glyph.x,glyph.y,glyph.extent);
        if(!anchor.valid())return {};
    }
    return glyph;
}
// FontBatch::flush (font_batch.cpp): the glyph quads of one page.
bool drawGlyphs(const dusk::native::FontQuad* quads, unsigned count, const dusk::native::FontImage& image) {
    if (!enabled()) {
        return false;
    }
    ++stats.textRuns;
    if (!textProgramSet) {
        ++stats.textRefused;
        return true;
    }
    // Map 0 is the page the glyphs were loaded from (JUTResFont::loadFont).
    Map& m = textProgram.maps[0];
    m = Map{};
    m.raw = image.texels;
    m.rawFormat = u16(image.format);
    m.rawWidth = u16(image.width);
    m.rawHeight = u16(image.height);
    m.rawMutable = image.mutablePixels;
    m.wrapS = m.wrapT = 0;
    // Optional font-only A/B experiment. The original game texture and mapping
    // remain unchanged. No effect on scene textures or the lower companion.
    static const bool nearest = fontSwitch("sdmc:/3ds/zeldatp/font-nearest.txt");
    static const bool area = fontSwitch("sdmc:/3ds/zeldatp/font-area.txt");
    unsigned menuSide=0;
    FixedGlyphAnchor anchor{};
    const auto replacement=krMenuFontImage(image,quads,count,menuSide,anchor);
    const void* smaller = !replacement && area ? areaFontImage(image) : nullptr;
    const auto original=!replacement&&!smaller&&fullGlyphPage(image,quads,count)
        ?dusk::native::krmenu::registry.originalGlyph(image.texels):KrAtlasGlyph{};
    const auto atlas=replacement?replacement:original;
    const void* stable=!atlas&&!smaller?stableKrFontImage(image):nullptr;
    if (atlas) {
        m.raw=atlas.image; m.rawWidth=m.rawHeight=atlas.dimension; m.rawMutable=false;
    } else if (smaller) {
        m.raw=smaller; m.rawWidth=m.rawHeight=16; m.rawMutable=true;
    } else if(stable){m.raw=stable;m.rawMutable=false;}
    m.minFilter = m.magFilter = (replacement || nearest) ? 0 : 1;
    if (textProgram.mapCount == 0) {
        textProgram.mapCount = 1;
    }
    static Corner corners[4 * 32];
    const f32 k = (smaller ? 0.75f : 1.0f) / 32768.0f;  // GXTexCoord2u16, 15 fraction bits
    unsigned n = 0;
    for (unsigned i = 0; i < count && n + 4 <= 4 * 32; i++) {
        auto q = quads[i];
        if(replacement){
            if(anchor.valid())snapFixedQuad(q,menuSide,anchor);
            else snapMenuQuad(q,menuSide);
        }
        const auto uv=[&](unsigned coord,unsigned origin){
            return atlas?(float(origin)+float(coord)*float(atlas.extent)/32768.f)/float(atlas.dimension):coord*k;
        };
        const f32 u0=uv(q.uv[0],atlas.x),v0=uv(q.uv[1],atlas.y),u1=uv(q.uv[2],atlas.x),v1=uv(q.uv[3],atlas.y);
        corners[n++] = {q.left, q.top, 0.0f, q.colors[0], u0, v0};
        corners[n++] = {q.right, q.top, 0.0f, q.colors[1], u1, v0};
        corners[n++] = {q.right, q.bottom, 0.0f, q.colors[3], u1, v1};
        corners[n++] = {q.left, q.bottom, 0.0f, q.colors[2], u0, v1};
    }
    if (!draw(textProgram, loaded, corners, n, Primitive::quads)) {
        ++stats.textRefused;
        // A bounded diagnostic for future name/option regressions. Never
        // include entered names or game dialogue in logs.
        static unsigned refusals=0;
        if(krNameLayout&&refusals++<8)OSReport("Native KR name glyph draw refused: atlas=%u image=%s\n",
            unsigned(bool(atlas)),dusk::pica::images::failure());
    }
    return true;
}
void fontChanged(const void* texels) {
    pica::game::forgetFlatImage(texels);
}
}  // namespace

float menuFontPixelHeight(float logicalHeight) {
    float dx=0,dy=0;
    return pixelAxes(dx,dy)?std::abs(dy)*logicalHeight:0.0f;
}
float menuFontPixelWidth(float logicalWidth) {
    float dx=0,dy=0;
    return pixelAxes(dx,dy)?std::abs(dx)*logicalWidth:0.0f;
}
unsigned krMenuSelectedFace(){return krMenuFace;}
unsigned setKrMenuFace(unsigned face){const auto prior=krMenuFace;krMenuFace=face;return prior;}
bool krMenuFontRecognized(){return dusk::native::krmenu::registry.count!=0;}
KrTextScope setKrTextScope(KrTextScope scope){const auto old=krTextScope;krTextScope=scope;return old;}
bool krFixedFontActive(){return krTextScope!=KrTextScope::normal;}
bool krDialogueFontFitAllowed(){
    static const bool disabled=fontSwitch("sdmc:/3ds/zeldatp/kr-menu-font-off.txt");
    return !disabled&&krMenuFontRecognized()&&krTextScope==KrTextScope::dialogue;
}
bool krMenuFontAvailable() {
    static const bool disabled=fontSwitch("sdmc:/3ds/zeldatp/kr-menu-font-off.txt");
    return !disabled&&krMenuFontRecognized()&&(!krFixedFontActive()||
        (krTextScope==KrTextScope::dialogue&&krMenuFace==15));
}
bool krMenuFontEnabled() {return krMenuLayout&&krMenuFontAvailable();}
bool setKrMenuLayout(bool on) {const bool last=krMenuLayout;krMenuLayout=on;return last;}
bool setKrNameLayout(bool on) {const bool last=krNameLayout;krNameLayout=on;return last;}
bool krMenuHangulCode(unsigned code) {return dusk::native::krmenu::registry.isHangulCode(code);}
float krMenuAsciiAdvance(unsigned code,unsigned side){return dusk::native::krmenu::asciiMinAdvance(code,side);}
const Statistics& statistics() {
    return stats;
}
bool enabled() {
    return switchedOn && pica::game::frameActive();
}
void setEnabled(bool on) {
    switchedOn = on;
    dusk::native::fontBatchNative = on ? drawGlyphs : NULL;
    dusk::native::fontImageChanged = on ? fontChanged : NULL;
}
}  // namespace j2dnative
#endif
