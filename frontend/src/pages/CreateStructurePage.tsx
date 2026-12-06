import React, { useEffect, useState } from 'react';
import type { CaptureControls } from '../application/useCapture';
import type { StructurePreviewControls } from '../application/useStructurePreview';
import type { MapArtControls } from '../application/useMapArt';
import { useCustomStructure } from '../application/useCustomStructure';
import type { MenuLabels } from '../platform/bridge';
import { LHoloTabs } from '../components/LHoloTabs';
import { NativeScrollView } from '../platform/native';
import { CustomStructurePanel } from './create/CustomStructurePanel';
import { CustomLayerEditorPage } from './create/CustomLayerEditorPage';
import type { WorldSelectionControls } from '../application/useWorldSelection';
import { WorldSelectionPanel } from './create/WorldSelectionPanel';
import { MapArtPanel } from './create/MapArtPanel';

type CreateTab = 'world' | 'custom' | 'mapArt';
type CreateStructureProps = {
  labels: MenuLabels;
  capture: CaptureControls;
  worldSelection: WorldSelectionControls;
  preview: StructurePreviewControls;
  initialTab?: CreateTab;
  mapArt: MapArtControls;
};

export function CreateStructurePage({ labels, capture, worldSelection, preview, initialTab = 'world', mapArt }: CreateStructureProps) {
  const [tab, setTab] = useState<CreateTab>(initialTab);
  useEffect(() => setTab(initialTab), [initialTab]);
  const custom = useCustomStructure(capture, preview, tab === 'custom');
  return <NativeScrollView key={custom.draft ? 'layer-editor' : 'create-structure'}>
    <div className="lholo-content">
      {custom.draft ? <CustomLayerEditorPage labels={labels} editor={custom} draft={custom.draft} busy={capture.busy} /> : <>
        <LHoloTabs<CreateTab> selected={tab} onSelect={setTab} tabs={[
          { id: 'world', label: labels['capture.tabWorld'] },
          { id: 'mapArt', label: labels['mapArt.tab'] },
          { id: 'custom', label: labels['capture.tabCustom'] },
        ]} />
        <div className="lholo-tab-content">
          {tab === 'world' && <WorldSelectionPanel labels={labels} selection={worldSelection} preview={preview} />}
          {tab === 'custom' && <CustomStructurePanel labels={labels} capture={capture} preview={preview} editor={custom} />}
          {tab === 'mapArt' && <MapArtPanel labels={labels} mapArt={mapArt} />}
        </div>
      </>}
    </div>
  </NativeScrollView>;
}
