import React, { useEffect, useState } from 'react';
import { MenuNavigation, type MenuPage } from './components/MenuNavigation';
import { TransformPage } from './pages/TransformPage';
import type { TransformControls } from './application/useTransform';
import { RenderPage } from './pages/RenderPage';
import type { RenderSettingsControls } from './application/useRenderSettings';
import { HudPage } from './pages/HudPage';
import type { HudSettingsControls } from './application/useHudSettings';
import { HotkeysPage } from './pages/HotkeysPage';
import type { HotkeySettingsControls } from './application/useHotkeySettings';
import { InterfacePage } from './pages/InterfacePage';
import type { InterfaceSettingsControls } from './application/useInterfaceSettings';
import { ExperimentalInfoModal, ExperimentalPage } from './pages/ExperimentalPage';
import type { ExperimentalSettingsControls } from './application/useExperimentalSettings';
import { MaterialListModal } from './pages/MaterialListModal';
import type { MaterialsControls } from './application/useMaterials';
import { WriteWorldPage } from './pages/WriteWorldPage';
import type {StructureWriteControls} from './application/useStructureWrite';
import { useMapArt } from './application/useMapArt';
import { MapArtAlgorithmInfoModal } from './pages/create/MapArtAlgorithmInfoModal';
import { MapArtBlockModal } from './pages/create/MapArtBlockModal';
import { MapArtCropModal } from './pages/create/MapArtCropModal';
import { MapArtPaletteConfirmModal, MapArtPaletteModal } from './pages/create/MapArtPaletteModal';
import { MapArtPreviewModal } from './pages/create/MapArtPreviewModal';
import { CreateStructurePage } from './pages/CreateStructurePage';
import type { WorldSelectionControls } from './application/useWorldSelection';
import type { CaptureControls } from './application/useCapture';
import { TasksPage } from './pages/TasksPage';
import type {TaskControls} from './application/useTasks';
import type {StructurePreviewControls} from './application/useStructurePreview';
import type { MenuEntry, MenuLabels, ProjectionState } from './platform/bridge';
import { NativeScrollView } from './platform/native';
import { LHoloCloseButton } from './components/LHoloControls';
import { SelectedFileContext } from './components/SelectedFileContext';

export function LHoloMenu({
  entryPage,
  labels,
  projection,
  capture,
  worldSelection,
  transform,
  render,
  hud,
  hotkeys,
  interfaceSettings,
  experimental,
  materialsState,
  tasks,
  preview,
  writer,
  onClose,
}: {
  entryPage: MenuEntry;
  labels: MenuLabels;
  projection: ProjectionState;
  capture: CaptureControls;
  worldSelection: WorldSelectionControls;
  transform: TransformControls;
  render: RenderSettingsControls;
  hud: HudSettingsControls;
  hotkeys: HotkeySettingsControls;
  interfaceSettings: InterfaceSettingsControls;
  experimental: ExperimentalSettingsControls;
  materialsState: MaterialsControls;
  tasks: TaskControls;
  preview: StructurePreviewControls;
  writer: StructureWriteControls;
  onClose(): void;
}) {
  const entryToPage = (entry: MenuEntry): MenuPage =>
    entry === 'createWorld' || entry === 'createCustom' ? 'createStructure' : entry;
  const [page, setPage] = useState<MenuPage>(entryToPage(entryPage));
  const mapArt = useMapArt(page === 'createStructure');
  const cropSource = page === 'createStructure' ? mapArt.state?.source : null;
  const activeTask = tasks.tasks.find(t => t.id === tasks.state?.activeTaskId);
  const activeFile = activeTask?.layers.find(f => f.id === activeTask.selectedFileId);
  const taskBusy = !!tasks.state?.loading;
  useEffect(() => setPage(entryToPage(entryPage)), [entryPage]);
  const selectPage = (next: MenuPage) => {
    if (cropSource) return;
    materialsState.closeModal();
    experimental.closeModal();
    mapArt.closePaletteModal();
    mapArt.closeMapPreview();
    if (page === 'hotkeys' && next !== 'hotkeys') hotkeys.cancelCapture();
    setPage(next);
  };
  const pageTitle = page === 'tasks' ? labels['tasks.nav'] : labels['page.' + page] ?? page;
  return <div className="lholo-backdrop">
    <div className="lholo-menu">
      <div className="lholo-sidebar">
        <div className="lholo-sidebar-header">
          <div className="lholo-brand">LHolo</div>
        </div>
        <div className="lholo-navigation"><NativeScrollView>
          <MenuNavigation page={page} labels={labels} onSelect={selectPage} />
        </NativeScrollView></div>
      </div>
      <div className="lholo-main">
        <div className="lholo-menu-header">
          <div className="lholo-page-title">{pageTitle}</div>
          <LHoloCloseButton label={labels['menu.close']} onClick={onClose} />
        </div>
        <div className="lholo-content-viewport">
          {page === 'createStructure' ? (
            <CreateStructurePage
              labels={labels}
              capture={capture}
              worldSelection={worldSelection}
              mapArt={mapArt}
              preview={preview}
              initialTab={entryPage === 'createCustom' ? 'custom' : 'world'}
            />
          ) : <NativeScrollView>
            <div className="lholo-content" key={page}>
              {(page === 'transform' || page === 'render') && activeTask ? (
                <SelectedFileContext label={labels['tasks.currentSelection']}
                  name={activeFile?.name ?? labels['tasks.noSelection']} />
              ) : null}
              {page === 'tasks' ? <TasksPage labels={labels} tasksCtrl={tasks} preview={preview} hasProjection={projection.hasProjection} onMaterials={materialsState.openModal} />
                : page === 'writeWorld' ? <WriteWorldPage
                  key={JSON.stringify([tasks.currentTaskId, tasks.state?.activeTaskId, tasks.selectedLayerId,
                    tasks.selectedLayer?.path, tasks.selectedLayer?.dimension, writer.state?.worldRevision, writer.state?.dimension])}
                  labels={labels} tasks={tasks} writer={writer} />
                : page === 'transform' ? <TransformPage labels={labels} transform={{...transform, ready: transform.ready && !taskBusy && (!activeTask || !!activeFile)}} />
                : page === 'render' ? <RenderPage labels={labels} render={{...render, ready: render.ready && !taskBusy}} />
                : page === 'hud' ? <HudPage labels={labels} hud={hud} worldAvailable={projection.worldAvailable} />
                : page === 'hotkeys' ? <HotkeysPage labels={labels} hotkeys={hotkeys} />
                : page === 'interface' ? <InterfacePage labels={labels} interfaceSettings={interfaceSettings} />
                : <ExperimentalPage labels={labels} experimental={experimental} worldAvailable={projection.worldAvailable} />}
            </div>
          </NativeScrollView>}
        </div>
      </div>
    </div>
    <MaterialListModal
      labels={labels}
      hasLoadedStructure={projection.hasProjection}
      sourceName={activeFile?.name ?? ''}
      materialsState={materialsState}
    />
    <ExperimentalInfoModal labels={labels} experimental={experimental} />
    {cropSource && <MapArtCropModal key={cropSource.url} labels={labels} source={cropSource}
      status={mapArt.state?.status}
      maxSide={mapArt.state?.mapGridLimit ?? 1} busy={!!mapArt.state?.busy} submit={mapArt.submit} />}
    {!cropSource && mapArt.mapPreviewOpen && !!mapArt.state?.previewUrl && <MapArtPreviewModal
      labels={labels} previewUrl={mapArt.state.previewUrl}
      mapsX={mapArt.state.mapsX} mapsZ={mapArt.state.mapsZ} onClose={mapArt.closeMapPreview} />}
    {!cropSource && mapArt.paletteOpen && !!mapArt.state?.palette.length && <MapArtPaletteModal
      labels={labels} palette={mapArt.state.palette} disabled={!!mapArt.state.busy} stairMode={mapArt.state.mode === 1}
      onPickBlock={mapArt.openBlockPicker} onRequestConfirm={mapArt.openConfirm} onClose={mapArt.closePaletteModal} />}
    {!cropSource && mapArt.pickingColor && <MapArtBlockModal labels={labels} color={mapArt.pickingColor}
      stairMode={mapArt.state?.mode === 1} disabled={!!mapArt.state?.busy} canDisable={mapArt.enabledCount > 1}
      onSelect={id => mapArt.selectBlock(mapArt.pickingColor!.rgb, id)}
      onToggleDisabled={() => {
        const color = mapArt.pickingColor!;
        if (color.disabled) mapArt.toggleColor(color.rgb);
        else mapArt.openConfirm({ kind: 'disableColor', rgb: color.rgb, name: color.name });
      }}
      onClose={mapArt.closeBlockPicker} />}
    {!cropSource && mapArt.algorithmInfo && <MapArtAlgorithmInfoModal labels={labels}
      kind={mapArt.algorithmInfo} onClose={mapArt.closeAlgorithmInfo} />}
    {!cropSource && mapArt.confirmAction && <MapArtPaletteConfirmModal labels={labels}
      action={mapArt.confirmAction} disabled={!!mapArt.state?.busy}
      onConfirm={mapArt.runConfirmedAction} onCancel={mapArt.closeConfirm} />}
  </div>;
}
