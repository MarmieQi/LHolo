import React from 'react';
import type { MapArtControls } from '../../application/useMapArt';
import { LHoloButton, LHoloSectionGroup, LHoloSettingRow } from '../../components/LHoloControls';
import { LHoloSelect } from '../../components/LHoloSelect';
import type { MenuLabels } from '../../platform/bridge';

export function MapArtPanel({labels, mapArt}: {labels: MenuLabels; mapArt: MapArtControls}) {
  const {state, submit, enabledCount, openPaletteModal} = mapArt;
  const palette = state?.palette;
  const ready = !!state && !state.busy && !state.source;
  const modeLabel = labels['label.captureMode'];
  return <>
    <LHoloSectionGroup>
      <LHoloSettingRow label={modeLabel}>
        <LHoloSelect label={modeLabel} value={0} options={[labels['mapArt.mode2d'], labels['mapArt.mode3d']]}
          disabledOptions={[1]} onChange={() => {}} />
      </LHoloSettingRow>
    </LHoloSectionGroup>
    <LHoloSectionGroup>
      <LHoloSettingRow label={labels['mapArt.source']} hint={state?.imageName || labels['mapArt.emptyImage']}>
        <LHoloButton label={labels['mapArt.open']} disabled={!ready || enabledCount === 0} onClick={() => submit('open')} />
      </LHoloSettingRow>
      {!!palette?.length && <LHoloSettingRow label={labels['mapArt.palette']}>
        <LHoloButton
          label={labels['mapArt.showPalette'].replace('%s', String(enabledCount))}
          disabled={!ready}
          onClick={openPaletteModal} />
      </LHoloSettingRow>}
    </LHoloSectionGroup>
    <div className="lholo-action-row">
      <LHoloButton label={labels['mapArt.export']} disabled={!ready || !state?.imageName} onClick={() => submit('export')} />
    </div>
    {state?.status && <div className="lholo-status">{labels[state.status]}</div>}
  </>;
}
