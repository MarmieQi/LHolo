import React from 'react';
import { LHoloStepButton } from '../../components/LHoloControls';

export const kMapSide = 128;
export const kMaxMapGridSide = 8;

export function formatMapSizeHint(template: string, mapsX: number, mapsZ: number): string {
  const values = [String(mapsX), String(mapsZ), String(mapsX * kMapSide), String(mapsZ * kMapSide)];
  let index = 0;
  return template.replace(/%s/g, () => values[index++] ?? '');
}

export function MapArtSizeStepper({mapsX, mapsZ, disabled, onChange}: {
  mapsX: number;
  mapsZ: number;
  disabled: boolean;
  onChange(nextX: number, nextZ: number): void;
}) {
  return <div className="lholo-map-art-size-stepper">
    <div className="lholo-map-art-axis-stepper">
      <LHoloStepButton direction="dec" disabled={disabled || mapsX <= 1} onClick={() => onChange(mapsX - 1, mapsZ)} />
      <div className="lholo-map-art-axis-value">{mapsX}</div>
      <LHoloStepButton direction="inc" disabled={disabled || mapsX >= kMaxMapGridSide} onClick={() => onChange(mapsX + 1, mapsZ)} />
    </div>
    <div className="lholo-map-art-axis-sep">×</div>
    <div className="lholo-map-art-axis-stepper">
      <LHoloStepButton direction="dec" disabled={disabled || mapsZ <= 1} onClick={() => onChange(mapsX, mapsZ - 1)} />
      <div className="lholo-map-art-axis-value">{mapsZ}</div>
      <LHoloStepButton direction="inc" disabled={disabled || mapsZ >= kMaxMapGridSide} onClick={() => onChange(mapsX, mapsZ + 1)} />
    </div>
  </div>;
}
