import React, { useState } from 'react';
import { LHoloButton } from '../../components/LHoloControls';
import type { MenuLabels } from '../../platform/bridge';
import type { MapArtAction, MapArtSource } from '../../platform/mapArtBridge';
import { MapArtCrop, type CropArea } from './MapArtCrop';

export function MapArtCropModal({labels, source, busy, submit}: {
  labels: MenuLabels;
  source: MapArtSource;
  busy: boolean;
  submit(action: MapArtAction): void;
}) {
  const [area, setArea] = useState<CropArea>(() => {
    const size = Math.min(source.width, source.height);
    return {x: Math.floor((source.width - size) / 2), y: Math.floor((source.height - size) / 2), size};
  });
  const [dragging, setDragging] = useState(false);
  const [scale, setScale] = useState(0);

  return <div className="lholo-modal-backdrop">
    <div className="lholo-modal lholo-map-art-crop-modal" role="dialog" aria-modal="true" aria-label={labels['mapArt.cropTitle']}>
      <div className="lholo-map-art-crop-header">
        <div className="lholo-modal-title">{labels['mapArt.cropTitle']}</div>
        <div className="lholo-muted lholo-map-art-file-name">{source.imageName}</div>
      </div>
      <MapArtCrop source={source} label={labels['mapArt.source']} enabled={!busy}
        area={area} scale={scale} onScale={setScale} onCrop={setArea} onDragging={setDragging} />
      <div className="lholo-map-art-crop-footer">
        <div className="lholo-muted">{labels['mapArt.cropHelp']}</div>
        <div className="lholo-map-art-crop-actions">
          <LHoloButton label={labels['button.cancel']} disabled={busy} onClick={() => submit('cancelCrop')} />
          <LHoloButton label={labels['mapArt.useCrop']} className="lholo-button-primary" disabled={busy || dragging || scale === 0}
            onClick={() => submit(`crop:${area.x}:${area.y}:${area.size}`)} />
        </div>
      </div>
    </div>
  </div>;
}
