import React from 'react';
import { LHoloStepButton } from '../../components/LHoloControls';

export const kMapSide = 128;

export function formatMapSizeHint(template: string, mapsX: number, mapsZ: number): string {
  const values = [String(mapsX), String(mapsZ), String(mapsX * kMapSide), String(mapsZ * kMapSide)];
  let index = 0;
  return template.replace(/%s/g, () => values[index++] ?? '');
}

export function MapArtSizeStepper({mapsX, mapsZ, maxSide, disabled, onChange}: {
  mapsX: number;
  mapsZ: number;
  maxSide: number;
  disabled: boolean;
  onChange(nextX: number, nextZ: number): void;
}) {
  return <div className="lholo-map-art-size-stepper">
    <MapArtCountStepper value={mapsX} min={1} max={maxSide} disabled={disabled} onChange={x => onChange(x, mapsZ)} />
    <div className="lholo-map-art-axis-sep">×</div>
    <MapArtCountStepper value={mapsZ} min={1} max={maxSide} disabled={disabled} onChange={z => onChange(mapsX, z)} />
  </div>;
}

function MapArtCountStepper({value, min, max, disabled, onChange}: {
  value: number;
  min: number;
  max: number;
  disabled: boolean;
  onChange(value: number): void;
}) {
  return <div className="lholo-map-art-axis-stepper">
    <LHoloStepButton direction="dec" disabled={disabled || value <= min} onClick={() => onChange(value - 1)} />
    <div className="lholo-map-art-axis-value">{value}</div>
    <LHoloStepButton direction="inc" disabled={disabled || value >= max} onClick={() => onChange(value + 1)} />
  </div>;
}
