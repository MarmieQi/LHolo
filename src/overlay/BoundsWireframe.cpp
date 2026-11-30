#include "overlay/BoundsWireframe.h"

#include "render/OverlayMaterials.h"
#include "render/RenderCamera.h"
#include "render/BoxWireframeMesh.h"
#include "render/ScopedShaderColor.h"

#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/deps/minecraft_renderer/framebuilder/dragon/RenderMetadata.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/renderer/Camera.h"

namespace lholo::overlay {

namespace {

OffscreenCaptureDescription const& emptyOffscreenCaptureDescription() {
    using Storage = decltype(dragon::RenderMetadata::mOffscreenCaptureDescription);
    static Storage empty{};
    return empty.get();
}

} // namespace

BoundsWireframe::~BoundsWireframe() = default;

void BoundsWireframe::setBounds(
    BlockPos const& min, BlockPos const& max, std::uint32_t color, int gridPlaneSpacing
) {
    // Inclusive block coordinates become exact cell boundaries.
    BlockPos const size{max.x - min.x + 1, max.y - min.y + 1, max.z - min.z + 1};
    mMin = min;
    mColor = color;
    if (mHasBounds && mSize == size && mGridPlaneSpacing == gridPlaneSpacing) return;
    mSize = size;
    mGridPlaneSpacing = gridPlaneSpacing;
    mHasBounds = true;
    mMesh.reset();
}

void BoundsWireframe::clear() {
    mHasBounds = false;
    mMesh.reset();
}

void BoundsWireframe::render(BaseActorRenderContext& renderContext, bool renderAlphaLayer) {
    if (!mHasBounds) return;

    if (!renderAlphaLayer && !mMesh) {
        auto& tessellator = renderContext.mScreenContext.tessellator;
        if (mGridPlaneSpacing != 0) {
            mMesh = render::buildBoundaryGridMesh(tessellator, mSize.x, mSize.y, mSize.z, mGridPlaneSpacing);
        } else {
            mMesh = render::buildBoxWireframeMesh(tessellator, {0,0,0},
                {static_cast<float>(mSize.x), static_cast<float>(mSize.y), static_cast<float>(mSize.z)},
                "LHoloSelectionBounds");
        }
        return;
    }

    if (!renderAlphaLayer || !mMesh || !mMesh->isValid()) return;
    auto& client = renderContext.mClientInstance;
    auto* levelRenderer = client.getLevelRenderer();
    if (!levelRenderer) return;
    auto const& material = render::selectionOutlineMaterial(*levelRenderer);
    if (!render::materialExists(material)) return;
    auto const texture = render::resolveWhiteTextureVariant(*levelRenderer);

    Vec3 const camera = render::cameraPosition(renderContext);
    auto matrix = renderContext.mScreenContext.camera.worldMatrixStack.get().push(false);
    matrix.mat->translate(
        static_cast<float>(mMin.x) - camera.x,
        static_cast<float>(mMin.y) - camera.y,
        static_cast<float>(mMin.z) - camera.z
    );
    render::ScopedShaderColor boxColor{renderContext.mScreenContext.currentShaderColor, mColor};
    mMesh->renderMesh(
        renderContext.mScreenContext,
        material,
        texture,
        0,
        mMesh->mVertexCount.get().value_or(0u),
        emptyOffscreenCaptureDescription(),
        nullptr
    );
}

} // namespace lholo::overlay
