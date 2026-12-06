import React, { useState } from 'react';
import type { MapArtControls } from '../../application/useMapArt';
import { LHoloButton, LHoloSectionGroup, LHoloSettingRow, LHoloTextField } from '../../components/LHoloControls';
import { LHoloSelect } from '../../components/LHoloSelect';
import type { MenuLabels } from '../../platform/bridge';
import { DITHER_OPTIONS, MapArtHelpButton, RESAMPLE_OPTIONS } from './MapArtAlgorithmInfoModal';
import { formatMapSizeHint, MapArtSizeStepper } from './MapArtSizeStepper';

export function MapArtPanel({labels, mapArt}: {
  labels: MenuLabels;
  mapArt: MapArtControls;
}) {
  const {state, submit, enabledCount, openPaletteModal, openMapPreview, openAlgorithmInfo} = mapArt;
  const [heightDraft, setHeightDraft] = useState<string>();
  const palette = state?.palette;
  const mapsX = state?.mapsX ?? 1;
  const mapsZ = state?.mapsZ ?? 1;
  const dither = state?.dither ?? 0;
  const resample = state?.resample ?? 0;
  const ready = !!state && !state.busy && !state.source;
  const modeLabel = labels['label.captureMode'];
  return <>
    <LHoloSectionGroup>
      <LHoloSettingRow label={modeLabel}>
        <LHoloSelect label={modeLabel} value={state?.mode ?? 0} options={[labels['mapArt.mode2d'], labels['mapArt.mode3d']]}
          disabled={!ready} onChange={mode => submit(`mode:${mode}`)} />
      </LHoloSettingRow>
      {!!palette?.length && <LHoloSettingRow label={labels['mapArt.palette']} hint={labels['mapArt.paletteHint']}>
        <LHoloButton
          label={labels[state?.mode === 1 ? 'mapArt.stairPalette' : 'mapArt.showPalette']
            .replace('%s', String(state?.mode === 1 ? enabledCount * 3 : enabledCount))}
          disabled={!ready}
          onClick={openPaletteModal} />
      </LHoloSettingRow>}
      <LHoloSettingRow label={labels['mapArt.mapSize']} hint={formatMapSizeHint(labels['mapArt.mapSizeHint'], mapsX, mapsZ)}>
        <MapArtSizeStepper mapsX={mapsX} mapsZ={mapsZ} maxSide={state?.mapGridLimit ?? 1} disabled={!ready}
          onChange={(nextX, nextZ) => submit(`size:${nextX}:${nextZ}`)} />
      </LHoloSettingRow>
      {state?.mode === 1 && <LHoloSettingRow
        label={`${labels['mapArt.maxHeight']} (${state.heightRange.join('–')})`} hint={labels['mapArt.stairHint']}>
        <LHoloTextField label={labels['mapArt.maxHeight']} value={heightDraft ?? String(state.maxHeight)}
          maxLength={String(state.heightRange[1]).length} disabled={!ready} onChange={setHeightDraft}
          onBlur={() => {
            setHeightDraft(undefined);
            if (!ready || heightDraft === undefined || !/^\d+$/.test(heightDraft)) return;
            const height = Number(heightDraft);
            if (height >= state.heightRange[0] && height <= state.heightRange[1] && height !== state.maxHeight)
              submit(`height:${height}`);
          }} />
      </LHoloSettingRow>}
      <LHoloSettingRow
        label={<div className="lholo-map-art-label-row">
          <span>{labels['mapArt.dither']}</span>
          <MapArtHelpButton label={labels['mapArt.dither']} onClick={() => openAlgorithmInfo('dither')} />
        </div>}
        hint={labels[(DITHER_OPTIONS[dither] ?? DITHER_OPTIONS[0]).hintKey]}>
        <LHoloSelect label={labels['mapArt.dither']} value={dither} disabled={!ready}
          options={DITHER_OPTIONS.map(opt => labels[opt.labelKey])}
          onChange={index => submit(`dither:${index}`)} />
      </LHoloSettingRow>
    </LHoloSectionGroup>
    <LHoloSectionGroup>
      <LHoloSettingRow label={labels['mapArt.source']} hint={state?.imageName || labels['mapArt.emptyImage']}>
        <div className="lholo-file-row lholo-map-art-source-actions">
          {state?.imageName && <LHoloButton label={labels['mapArt.recrop']} disabled={!ready || enabledCount === 0}
            onClick={() => submit('recrop')} />}
          <LHoloButton label={labels['mapArt.open']} disabled={!ready || enabledCount === 0} onClick={() => submit('open')} />
        </div>
      </LHoloSettingRow>
      <LHoloSettingRow
        label={<div className="lholo-map-art-label-row">
          <span>{labels['mapArt.resample']}</span>
          <MapArtHelpButton label={labels['mapArt.resample']} onClick={() => openAlgorithmInfo('resample')} />
        </div>}
        hint={labels[(RESAMPLE_OPTIONS[resample] ?? RESAMPLE_OPTIONS[0]).hintKey]}>
        <LHoloSelect label={labels['mapArt.resample']} value={resample} disabled={!ready}
          options={RESAMPLE_OPTIONS.map(opt => labels[opt.labelKey])}
          onChange={index => submit(`resample:${index}`)} />
      </LHoloSettingRow>
    </LHoloSectionGroup>
    <div className="lholo-action-row">
      <LHoloButton label={labels['mapArt.mapPreview']}
        disabled={!ready || !state?.previewUrl}
        onClick={openMapPreview} />
      <LHoloButton label={labels['mapArt.export']} disabled={!ready || !state?.imageName} onClick={() => submit('export')} />
    </div>
    {state?.status && <div className="lholo-status">{labels[state.status]}</div>}
  </>;
}
