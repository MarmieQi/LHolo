#include "overlay/SelectionBoxOverlay.h"

#include "render/BoxWireframeMesh.h"
#include "render/OverlayMaterials.h"
#include "render/RenderCamera.h"
#include "render/ScopedShaderColor.h"

#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/RenderMaterialGroup.h"
#include "mc/client/renderer/game/ItemInHandRenderer.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/renderer/RenderMaterialInfo.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/minecraft_renderer/framebuilder/dragon/RenderMetadata.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/renderer/RenderMaterial.h"
#include "mc/deps/renderer/Camera.h"

#include <algorithm>
#include <array>

namespace lholo::overlay {
namespace {

// Coordinated selection palette: soft translucent shells paired with crisp outlines.
constexpr std::array<std::array<float, 4>, 3> kAxisEdgeColors{{
    {1.0f, 0.36f, 0.38f, 1.0f}, // X: coral red
    {0.34f, 0.92f, 0.52f, 1.0f}, // Y: mint green
    {0.36f, 0.66f, 1.0f, 1.0f}, // Z: sky blue
}};
constexpr std::array<float, 4> kShellIdleColor{0.88f, 0.94f, 1.0f, 0.14f};
constexpr std::array<float, 4> kShellReadyColor{0.26f, 0.92f, 0.52f, 0.16f};
constexpr mce::Color kOutlineReadyColor{0.45f, 1.0f, 0.65f, 1.0f};

constexpr mce::Color kCorner1Color{1.0f, 0.32f, 0.32f, 1.0f};
constexpr mce::Color kCorner2Color{0.30f, 0.68f, 1.0f, 1.0f};
constexpr mce::Color kOverlapColor{0.96f, 0.42f, 1.0f, 1.0f};
constexpr std::array<float, 4> kCorner1ShellColor{1.0f, 0.30f, 0.30f, 0.26f};
constexpr std::array<float, 4> kCorner2ShellColor{0.28f, 0.64f, 1.0f, 0.26f};
constexpr std::array<float, 4> kOverlapShellColor{0.96f, 0.38f, 1.0f, 0.28f};
constexpr std::array<float, 4> kCapturedChunkShellColor{0.22f, 0.90f, 0.48f, 0.22f};
constexpr std::array<float, 4> kPendingChunkShellColor{1.0f, 0.22f, 0.22f, 0.22f};

std::array<float, 4> const& shellColor(SelectionVisualState state) {
    return state == SelectionVisualState::Ready ? kShellReadyColor : kShellIdleColor;
}

mce::RenderMaterial* tryRenderMaterial(mce::MaterialPtr const& material) {
    auto* info = material.mRenderMaterialInfoPtr.get();
    return info ? info->mPtr.get() : nullptr;
}

mce::MaterialPtr const* resolveGlowSignMaterial() {
    static std::optional<mce::MaterialPtr> cached;
    if (!cached) {
        HashedString const name{"glow_sign_text"};
        mce::MaterialPtr material{mce::RenderMaterialGroup::common(), name};
        if (!tryRenderMaterial(material)) material = mce::MaterialPtr{mce::RenderMaterialGroup::switchable(), name};
        if (tryRenderMaterial(material)) cached.emplace(std::move(material));
    }
    return cached ? &*cached : nullptr;
}

struct ScopedNoDepthWrite {
    mce::RenderMaterial* material{};
    mce::DepthWriteMask  saved{};
    explicit ScopedNoDepthWrite(mce::MaterialPtr const& target) {
        material = tryRenderMaterial(target);
        if (!material) return;
        auto& depth = material->depthStencilStateDescription.get();
        saved = depth.depthWriteMask;
        depth.depthWriteMask = static_cast<mce::DepthWriteMask>(0);
    }
    ~ScopedNoDepthWrite() {
        if (material) material->depthStencilStateDescription.get().depthWriteMask = saved;
    }
    ScopedNoDepthWrite(ScopedNoDepthWrite const&) = delete;
    ScopedNoDepthWrite& operator=(ScopedNoDepthWrite const&) = delete;
};

// Mirrors ProjectionRenderer's correction fill material setup locally so
// SelectionBoxOverlay stays decoupled from projection/.
struct ScopedCorrectionFillMaterial {
    mce::MaterialPtr const*                  activeMaterial{};
    mce::RenderMaterial*                     material{};
    std::optional<mce::BlendStateDescription> blend;
    mce::DepthWriteMask                      depthWrite{};
    mce::PrimitiveMode                       primitive{};
    float                                    depthBias{};
    float                                    slopeBias{};
    bool                                     restorePrimitive{};

    ScopedCorrectionFillMaterial(BaseActorRenderContext& renderContext, LevelRenderer& levelRenderer) {
        auto& itemRenderer = renderContext.mItemInHandRenderer;
        auto const& blendMaterial = itemRenderer.mMatBlendBlock.get();
        auto* blendRender = tryRenderMaterial(blendMaterial);
        if (!blendRender) return;

        bool const deferred = static_cast<bool>(itemRenderer.mIsDeferredEnabled);
        auto const& target = deferred
            ? render::selectionOutlineMaterial(levelRenderer)
            : levelRenderer.mLevelRendererPlayer->selectionBlockEntityOverlayColorMaterial.get();
        auto* renderMat = tryRenderMaterial(target);
        if (!renderMat) return;

        activeMaterial = &target;
        material = renderMat;
        blend = renderMat->blendStateDescription.get();
        auto& depth = renderMat->depthStencilStateDescription.get();
        depthWrite = depth.depthWriteMask;
        depthBias = renderMat->mDepthBias;
        slopeBias = renderMat->mSlopeScaledDepthBias;

        renderMat->blendStateDescription.get() = blendRender->blendStateDescription.get();
        depth.depthWriteMask = static_cast<mce::DepthWriteMask>(0);
        renderMat->mDepthBias = 100.0f;
        renderMat->mSlopeScaledDepthBias = 15.0f;
        if (deferred) {
            primitive = renderMat->mPrimitiveMode;
            renderMat->mPrimitiveMode = mce::PrimitiveMode::QuadList;
            restorePrimitive = true;
        }
    }
    ~ScopedCorrectionFillMaterial() {
        if (!material || !blend) return;
        material->blendStateDescription.get() = *blend;
        material->depthStencilStateDescription.get().depthWriteMask = depthWrite;
        material->mDepthBias = depthBias;
        material->mSlopeScaledDepthBias = slopeBias;
        if (restorePrimitive) material->mPrimitiveMode = primitive;
    }
    ScopedCorrectionFillMaterial(ScopedCorrectionFillMaterial const&) = delete;
    ScopedCorrectionFillMaterial& operator=(ScopedCorrectionFillMaterial const&) = delete;
};

OffscreenCaptureDescription const& emptyOffscreenCaptureDescription() {
    using Storage = decltype(dragon::RenderMetadata::mOffscreenCaptureDescription);
    static Storage empty{};
    return empty.get();
}

void drawMeshAt(
    BaseActorRenderContext& renderContext,
    Vec3 const& camera,
    BlockPos const& origin,
    mce::Mesh& mesh,
    mce::MaterialPtr const& material,
    render::TextureVariant const& texture,
    mce::Color const& color
) {
    if (!mesh.isValid()) return;
    auto matrix = renderContext.mScreenContext.camera.worldMatrixStack.get().push(false);
    matrix.mat->translate(
        static_cast<float>(origin.x) - camera.x,
        static_cast<float>(origin.y) - camera.y,
        static_cast<float>(origin.z) - camera.z
    );
    render::ScopedShaderColor scopedColor{renderContext.mScreenContext.currentShaderColor, color};
    mesh.renderMesh(
        renderContext.mScreenContext,
        material,
        texture,
        0,
        mesh.mVertexCount.get().value_or(0u),
        emptyOffscreenCaptureDescription(),
        nullptr
    );
}

} // namespace

SelectionBoxOverlay::~SelectionBoxOverlay() = default;

void SelectionBoxOverlay::setSelection(
    std::optional<BlockPos> first, std::optional<BlockPos> second, SelectionVisualState state
) {
    mFirst = first;
    mSecond = second;
    if (mState != state) {
        mState = state;
        mShellMesh.reset();
    }
    if (first && second && *first != *second) {
        BlockPos const min{
            std::min(first->x, second->x),
            std::min(first->y, second->y),
            std::min(first->z, second->z),
        };
        BlockPos const max{
            std::max(first->x, second->x),
            std::max(first->y, second->y),
            std::max(first->z, second->z),
        };
        BlockPos const size{max.x - min.x + 1, max.y - min.y + 1, max.z - min.z + 1};
        mMin = min;
        if (!mHasArea || mSize != size) {
            mSize = size;
            mHasArea = true;
            mOutlineMesh.reset();
            mTintedOutlineMesh.reset();
            mShellMesh.reset();
        }
    } else {
        mHasArea = false;
        mOutlineMesh.reset();
        mTintedOutlineMesh.reset();
        mShellMesh.reset();
    }
}

void SelectionBoxOverlay::setChunkProgress(std::optional<ChunkProgressSnapshot> const& progress) {
    if (!progress) {
        if (mChunkOperation != 0) {
            mChunkOperation = 0;
            mChunkDone = 0;
            mChunkCaptured.clear();
            mChunkProgressDirty = false;
            mCapturedChunksMesh.reset();
            mPendingChunksMesh.reset();
        }
        return;
    }
    if (progress->operation != mChunkOperation || progress->done != mChunkDone) {
        mChunkOperation = progress->operation;
        mChunkDone = progress->done;
        mChunkBoundsMin = progress->boundsMin;
        mChunkBoundsMax = progress->boundsMax;
        mChunkFirstX = progress->firstChunkX;
        mChunkLastX = progress->lastChunkX;
        mChunkFirstZ = progress->firstChunkZ;
        mChunkLastZ = progress->lastChunkZ;
        mChunkCaptured.assign(progress->captured.begin(), progress->captured.end());
        mChunkProgressDirty = true;
        mCapturedChunksMesh.reset();
        mPendingChunksMesh.reset();
    }
}

void SelectionBoxOverlay::clear() {
    mFirst.reset();
    mSecond.reset();
    mState = SelectionVisualState::Idle;
    mHasArea = false;
    mOutlineMesh.reset();
    mTintedOutlineMesh.reset();
    mShellMesh.reset();
    mCornerMesh.reset();
    mCorner1ShellMesh.reset();
    mCorner2ShellMesh.reset();
    mOverlapShellMesh.reset();
    setChunkProgress(std::nullopt);
}

void SelectionBoxOverlay::render(BaseActorRenderContext& renderContext, bool renderAlphaLayer) {
    if (!mFirst && !mSecond) return;

    if (!renderAlphaLayer) {
        auto& tessellator = renderContext.mScreenContext.tessellator;
        constexpr float kPendingExpand = 0.008f;
        constexpr float kCornerExpand  = 0.012f;
        Vec3 const cornerMin{-kCornerExpand, -kCornerExpand, -kCornerExpand};
        Vec3 const cornerMax{1.f + kCornerExpand, 1.f + kCornerExpand, 1.f + kCornerExpand};
        if (!mCornerMesh) {
            mCornerMesh = render::buildBoxWireframeMesh(
                tessellator, cornerMin, cornerMax, "LHoloSelectionCorner");
        }
        if (!mCorner1ShellMesh) {
            mCorner1ShellMesh = render::buildBoxShellMesh(
                tessellator, cornerMin, cornerMax, kCorner1ShellColor, "LHoloSelectionCorner1Shell");
        }
        if (!mCorner2ShellMesh) {
            mCorner2ShellMesh = render::buildBoxShellMesh(
                tessellator, cornerMin, cornerMax, kCorner2ShellColor, "LHoloSelectionCorner2Shell");
        }
        if (!mOverlapShellMesh) {
            mOverlapShellMesh = render::buildBoxShellMesh(
                tessellator, cornerMin, cornerMax, kOverlapShellColor, "LHoloSelectionOverlapShell");
        }
        if (mHasArea) {
            Vec3 const areaMin{0.f, 0.f, 0.f};
            Vec3 const areaMax{
                static_cast<float>(mSize.x),
                static_cast<float>(mSize.y),
                static_cast<float>(mSize.z)
            };
            if (!mOutlineMesh) {
                mOutlineMesh = render::buildAxisColoredBoxWireframeMesh(
                    tessellator, areaMin, areaMax, kAxisEdgeColors, "LHoloSelectionBounds");
            }
            if (!mTintedOutlineMesh) {
                mTintedOutlineMesh = render::buildBoxWireframeMesh(
                    tessellator, areaMin, areaMax, "LHoloSelectionBoundsTinted");
            }
            if (!mShellMesh) {
                mShellMesh = render::buildBoxShellMesh(
                    tessellator, areaMin, areaMax, shellColor(mState), "LHoloSelectionShell");
            }
        }
        if (mChunkProgressDirty) {
            mChunkProgressDirty = false;
            auto const capturedVertices = render::capturedChunksShellVertices(
                mChunkBoundsMin.x, mChunkBoundsMin.y, mChunkBoundsMin.z,
                mChunkBoundsMax.x, mChunkBoundsMax.y, mChunkBoundsMax.z,
                mChunkFirstX, mChunkLastX, mChunkFirstZ, mChunkLastZ,
                mChunkCaptured, 0.0f, true
            );
            mCapturedChunksMesh = render::buildQuadShellMesh(
                tessellator, capturedVertices, kCapturedChunkShellColor, "LHoloSelectionCapturedChunks");
            auto const pendingVertices = render::capturedChunksShellVertices(
                mChunkBoundsMin.x, mChunkBoundsMin.y, mChunkBoundsMin.z,
                mChunkBoundsMax.x, mChunkBoundsMax.y, mChunkBoundsMax.z,
                mChunkFirstX, mChunkLastX, mChunkFirstZ, mChunkLastZ,
                mChunkCaptured, kPendingExpand, false
            );
            mPendingChunksMesh = render::buildQuadShellMesh(
                tessellator, pendingVertices, kPendingChunkShellColor, "LHoloSelectionPendingChunks");
        }
        return;
    }

    auto& client = renderContext.mClientInstance;
    auto* levelRenderer = client.getLevelRenderer();
    if (!levelRenderer) return;
    auto const& outlineMaterial = render::selectionOutlineMaterial(*levelRenderer);
    if (!render::materialExists(outlineMaterial)) return;
    auto const texture = render::resolveWhiteTextureVariant(*levelRenderer);
    Vec3 const camera = render::cameraPosition(renderContext);

    auto const* shellMaterial = resolveGlowSignMaterial();
    constexpr mce::Color neutral{1.f, 1.f, 1.f, 1.f};

    // Big selection shell & captured chunks use the correction fill material
    // (hardware depth bias, 0 expand); pending red chunks & A/B corners use glow_sign_text.
    if ((mHasArea && mShellMesh) || mCapturedChunksMesh) {
        ScopedCorrectionFillMaterial areaFill{renderContext, *levelRenderer};
        if (areaFill.activeMaterial) {
            if (mCapturedChunksMesh) {
                drawMeshAt(renderContext, camera, mChunkBoundsMin, *mCapturedChunksMesh, *areaFill.activeMaterial, texture, neutral);
            }
            if (mHasArea && mShellMesh) {
                drawMeshAt(renderContext, camera, mMin, *mShellMesh, *areaFill.activeMaterial, texture, neutral);
            }
        }
    }

    if (shellMaterial) {
        ScopedNoDepthWrite noDepthWrite{*shellMaterial};
        if (mPendingChunksMesh) {
            drawMeshAt(renderContext, camera, mChunkBoundsMin, *mPendingChunksMesh, *shellMaterial, texture, neutral);
        }
        if (mFirst && mSecond && *mFirst == *mSecond) {
            if (mOverlapShellMesh) drawMeshAt(renderContext, camera, *mFirst, *mOverlapShellMesh, *shellMaterial, texture, neutral);
        } else {
            if (mFirst && mCorner1ShellMesh) drawMeshAt(renderContext, camera, *mFirst, *mCorner1ShellMesh, *shellMaterial, texture, neutral);
            if (mSecond && mCorner2ShellMesh) drawMeshAt(renderContext, camera, *mSecond, *mCorner2ShellMesh, *shellMaterial, texture, neutral);
        }
    }

    if (mCornerMesh) {
        if (mFirst && mSecond && *mFirst == *mSecond) {
            drawMeshAt(renderContext, camera, *mFirst, *mCornerMesh, outlineMaterial, texture, kOverlapColor);
        } else {
            if (mFirst) drawMeshAt(renderContext, camera, *mFirst, *mCornerMesh, outlineMaterial, texture, kCorner1Color);
            if (mSecond) drawMeshAt(renderContext, camera, *mSecond, *mCornerMesh, outlineMaterial, texture, kCorner2Color);
        }
    }

    if (mHasArea) {
        if (mState == SelectionVisualState::Ready) {
            if (mTintedOutlineMesh) {
                drawMeshAt(renderContext, camera, mMin, *mTintedOutlineMesh, outlineMaterial, texture, kOutlineReadyColor);
            }
        } else if (mOutlineMesh) {
            drawMeshAt(renderContext, camera, mMin, *mOutlineMesh, outlineMaterial, texture, neutral);
        }
    }
}

} // namespace lholo::overlay
