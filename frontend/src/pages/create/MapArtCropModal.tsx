import React, { useState } from 'react';
import { LHoloButton } from '../../components/LHoloControls';
import type { MenuLabels } from '../../platform/bridge';
import type { MapArtAction, MapArtSource } from '../../platform/mapArtBridge';
import { centeredCropArea, MapArtCrop, type CropArea } from './MapArtCrop';
import { formatMapSizeHint, MapArtSizeStepper } from './MapArtSizeStepper';

export function MapArtCropModal({labels, source, initialMapsX, initialMapsZ, maxSide, busy, submit}: {
  labels: MenuLabels;
  source: MapArtSource;
  initialMapsX: number;
  initialMapsZ: number;
  maxSide: number;
  busy: boolean;
  submit(action: MapArtAction): void;
}) {
  const [mapsX, setMapsX] = useState(initialMapsX);
  const [mapsZ, setMapsZ] = useState(initialMapsZ);
  const [area, setArea] = useState<CropArea>(() => centeredCropArea(source.width, source.height, initialMapsX, initialMapsZ));
  const [dragging, setDragging] = useState(false);
  const [scale, setScale] = useState(0);

  const changeSize = (nextX: number, nextZ: number) => {
    setMapsX(nextX);
    setMapsZ(nextZ);
    setArea(centeredCropArea(source.width, source.height, nextX, nextZ));
  };

  return <div className="lholo-modal-backdrop">
    <div className="lholo-modal lholo-map-art-crop-modal" role="dialog" aria-modal="true" aria-label={labels['mapArt.cropTitle']}>
      <div className="lholo-map-art-crop-header">
        <div className="lholo-map-art-crop-header-left">
          <div className="lholo-modal-title">{labels['mapArt.cropTitle']}</div>
          <div className="lholo-muted lholo-map-art-file-name">{source.imageName}</div>
        </div>
        <div className="lholo-map-art-crop-header-right">
          <MapArtSizeStepper mapsX={mapsX} mapsZ={mapsZ} maxSide={maxSide} disabled={busy || dragging} onChange={changeSize} />
          <div className="lholo-muted lholo-map-art-crop-size-hint">
            {formatMapSizeHint(labels['mapArt.mapSizeHint'], mapsX, mapsZ)}
          </div>
        </div>
      </div>
      <MapArtCrop source={source} label={labels['mapArt.source']} enabled={!busy}
        mapsX={mapsX} mapsZ={mapsZ} onScale={setScale} onCrop={setArea} onDragging={setDragging} />
      <div className="lholo-map-art-crop-footer">
        <div className="lholo-muted">{labels['mapArt.cropHelp']}</div>
        <div className="lholo-map-art-crop-actions">
          <LHoloButton label={labels['button.cancel']} disabled={busy} onClick={() => submit('cancelCrop')} />
          <LHoloButton label={labels['mapArt.useCrop']} className="lholo-button-primary" disabled={busy || dragging || scale === 0}
            onClick={() => submit(`crop:${area.x}:${area.y}:${area.width}:${area.height}:${mapsX}:${mapsZ}`)} />
        </div>
      </div>
    </div>
  </div>;
}
