import React, { useState } from 'react';
import type { MapArtControls } from '../../application/useMapArt';
import { LHoloButton, LHoloSectionGroup, LHoloSettingRow } from '../../components/LHoloControls';
import { LHoloSelect } from '../../components/LHoloSelect';
import type { MenuLabels } from '../../platform/bridge';

export function MapArtPanel({labels, mapArt}: {labels: MenuLabels; mapArt: MapArtControls}) {
  const {state, submit} = mapArt;
  const [showPalette, setShowPalette] = useState(false);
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
        <LHoloButton label={labels['mapArt.open']} disabled={!ready || !palette?.length} onClick={() => submit('open')} />
      </LHoloSettingRow>
      {!!palette?.length && <>
        <LHoloSettingRow label={labels['mapArt.palette']}>
          <LHoloButton
            label={labels[showPalette ? 'mapArt.hidePalette' : 'mapArt.showPalette'].replace('%s', String(palette.length))}
            onClick={() => setShowPalette(!showPalette)} />
        </LHoloSettingRow>
        {showPalette && <div className="lholo-map-art-palette">
          {palette.map(({rgb, block}) => {
            const hex = '#' + rgb.toString(16).padStart(6, '0').toUpperCase();
            return <div className="lholo-map-art-color" key={rgb}>
              <span className="lholo-map-art-swatch" style={{backgroundColor: hex}} />
              <div className="lholo-map-art-color-label">
                <div>{hex}</div>
                <div className="lholo-muted">{block}</div>
              </div>
            </div>;
          })}
        </div>}
      </>}
    </LHoloSectionGroup>
    <div className="lholo-action-row">
      <LHoloButton label={labels['mapArt.export']} disabled={!ready || !state?.imageName} onClick={() => submit('export')} />
    </div>
    {state?.status && <div className="lholo-status">{labels[state.status]}</div>}
  </>;
}
