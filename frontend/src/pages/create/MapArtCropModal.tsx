import React, { useState } from 'react';
import { LHoloButton } from '../../components/LHoloControls';
import type { MenuLabels } from '../../platform/bridge';
import type { MapArtAction, MapArtSource } from '../../platform/mapArtBridge';
import { fitCropArea, MapArtCrop } from './MapArtCrop';
import { formatMapSizeHint, MapArtSizeStepper } from './MapArtSizeStepper';

export function MapArtCropModal({labels, source, maxSide, busy, status, submit}: {
  labels: MenuLabels;
  source: MapArtSource;
  maxSide: number;
  busy: boolean;
  status?: string;
  submit(action: MapArtAction): void;
}) {
  const [mapsX, setMapsX] = useState(source.mapsX);
  const [mapsZ, setMapsZ] = useState(source.mapsZ);
  const [viewportCrop, setViewportCrop] = useState(() =>
    fitCropArea(source.width, source.height, source.mapsX, source.mapsZ, source.initialCrop));
  const [area, setArea] = useState(viewportCrop);
  const [dragging, setDragging] = useState(false);
  const [scale, setScale] = useState(0);

  const changeSize = (nextX: number, nextZ: number) => {
    setMapsX(nextX);
    setMapsZ(nextZ);
    const nextArea = fitCropArea(source.width, source.height, nextX, nextZ, area);
    setViewportCrop(nextArea);
    setArea(nextArea);
  };

  return <div className="lholo-modal-backdrop">
    <div className="lholo-modal lholo-map-art-crop-modal" role="dialog" aria-modal="true" aria-label={labels['mapArt.cropTitle']}>
      <div className="lholo-map-art-crop-header">
        <div className="lholo-map-art-crop-header-left">
          <div className="lholo-modal-title">{labels['mapArt.cropTitle']}</div>
        </div>
        <div className="lholo-map-art-crop-header-right">
          <MapArtSizeStepper mapsX={mapsX} mapsZ={mapsZ} maxSide={maxSide} disabled={busy || dragging} onChange={changeSize} />
          <div className="lholo-muted lholo-map-art-crop-size-hint">
            {formatMapSizeHint(labels['mapArt.mapSizeHint'], mapsX, mapsZ)}
          </div>
        </div>
      </div>
      <MapArtCrop key={`${mapsX}:${mapsZ}`} source={source} initialArea={viewportCrop}
        label={labels['mapArt.source']} enabled={!busy}
        mapsX={mapsX} mapsZ={mapsZ} onScale={setScale} onCrop={setArea} onDragging={setDragging} />
      <div className="lholo-map-art-crop-footer">
        <div className="lholo-muted">{status ? labels[status] : labels['mapArt.cropHelp']}</div>
        <div className="lholo-map-art-crop-actions">
          <LHoloButton label={labels['button.cancel']} disabled={busy} onClick={() => submit('cancelCrop')} />
          <LHoloButton label={labels['mapArt.useCrop']} className="lholo-button-primary" disabled={busy || dragging || scale === 0}
            onClick={() => submit(`crop:${area.x}:${area.y}:${area.width}:${area.height}:${mapsX}:${mapsZ}`)} />
        </div>
      </div>
    </div>
  </div>;
}
