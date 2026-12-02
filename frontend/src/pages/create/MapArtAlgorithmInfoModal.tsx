import React from 'react';
import { LHoloCloseButton } from '../../components/LHoloControls';
import type { MenuLabels } from '../../platform/bridge';
import { NativeInteractive, NativeScrollView } from '../../platform/native';

export type MapArtAlgorithmKind = 'dither' | 'resample';

export interface MapArtAlgorithmOption {
  readonly labelKey: string;
  readonly hintKey: string;
}

export const DITHER_OPTIONS: readonly MapArtAlgorithmOption[] = [
  { labelKey: 'mapArt.ditherNone', hintKey: 'mapArt.ditherNoneHint' },
  { labelKey: 'mapArt.ditherFloydSteinberg', hintKey: 'mapArt.ditherFloydSteinbergHint' },
  { labelKey: 'mapArt.ditherAtkinson', hintKey: 'mapArt.ditherAtkinsonHint' },
  { labelKey: 'mapArt.ditherDbs', hintKey: 'mapArt.ditherDbsHint' },
];

export const RESAMPLE_OPTIONS: readonly MapArtAlgorithmOption[] = [
  { labelKey: 'mapArt.resampleArea', hintKey: 'mapArt.resampleAreaHint' },
  { labelKey: 'mapArt.resamplePerceptual', hintKey: 'mapArt.resamplePerceptualHint' },
  { labelKey: 'mapArt.resampleNearest', hintKey: 'mapArt.resampleNearestHint' },
];

export function MapArtHelpButton({label, onClick}: {
  label: string;
  onClick(): void;
}) {
  return <NativeInteractive label={label} className="lholo-map-art-help-btn" onClick={onClick}>
    <span className="lholo-map-art-help-glyph">?</span>
  </NativeInteractive>;
}

export function MapArtAlgorithmInfoModal({labels, kind, onClose}: {
  labels: MenuLabels;
  kind: MapArtAlgorithmKind;
  onClose(): void;
}) {
  const title = labels[kind === 'dither' ? 'mapArt.dither' : 'mapArt.resample'];
  const options = kind === 'dither' ? DITHER_OPTIONS : RESAMPLE_OPTIONS;
  return <div className="lholo-modal-backdrop" onClick={onClose}>
    <div className="lholo-modal lholo-map-art-info-modal" role="dialog" aria-modal="true"
      aria-label={title} onClick={e => e.stopPropagation?.()}>
      <div className="lholo-map-art-block-modal-header">
        <div className="lholo-modal-title">{title}</div>
        <LHoloCloseButton label={labels['button.close']} onClick={onClose} />
      </div>
      <div className="lholo-map-art-block-modal-body">
        <NativeScrollView>
          <div className="lholo-map-art-info-list">
            {options.map(({labelKey, hintKey}) => (
              <div key={labelKey} className="lholo-map-art-info-item">
                <div className="lholo-map-art-info-name">{labels[labelKey]}</div>
                <div className="lholo-map-art-info-desc">{labels[hintKey]}</div>
              </div>
            ))}
          </div>
        </NativeScrollView>
      </div>
    </div>
  </div>;
}
