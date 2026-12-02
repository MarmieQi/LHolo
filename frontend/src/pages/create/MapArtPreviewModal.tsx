import React, { useEffect, useRef, useState } from 'react';
import { LHoloCloseButton } from '../../components/LHoloControls';
import type { MenuLabels } from '../../platform/bridge';
import { formatMapSizeHint } from './MapArtSizeStepper';

export function MapArtPreviewModal({labels, previewUrl, imageName, mapsX, mapsZ, onClose}: {
  labels: MenuLabels;
  previewUrl: string;
  imageName: string;
  mapsX: number;
  mapsZ: number;
  onClose(): void;
}) {
  const stage = useRef<HTMLDivElement>(null);
  const [scale, setScale] = useState(0);

  useEffect(() => {
    const node = stage.current;
    if (!node) return;
    let request: number | undefined;
    const schedule = () => {
      if (request === undefined) request = window.requestAnimationFrame(measure);
    };
    const measure = () => {
      request = undefined;
      const {width, height} = node.getBoundingClientRect();
      const next = Math.min(width / mapsX, height / mapsZ);
      setScale(next);
      if (next === 0) schedule();
    };
    measure();
    window.addEventListener('resize', schedule);
    return () => {
      window.removeEventListener('resize', schedule);
      if (request !== undefined) window.cancelAnimationFrame(request);
    };
  }, [mapsX, mapsZ]);

  return <div className="lholo-modal-backdrop">
    <div className="lholo-modal lholo-map-art-crop-modal lholo-map-art-preview-modal" role="dialog" aria-modal="true"
      aria-label={labels['mapArt.mapPreview']}>
      <div className="lholo-map-art-crop-header">
        <div className="lholo-map-art-crop-header-left">
          <div className="lholo-modal-title">{labels['mapArt.mapPreview']}</div>
          <div className="lholo-muted lholo-map-art-file-name">{imageName}</div>
        </div>
        <div className="lholo-map-art-crop-header-right">
          <div className="lholo-muted lholo-map-art-crop-size-hint">
            {formatMapSizeHint(labels['mapArt.mapSizeHint'], mapsX, mapsZ)}
          </div>
          <LHoloCloseButton label={labels['button.close']} onClick={onClose} />
        </div>
      </div>
      <div ref={stage} className="lholo-map-art-crop-stage lholo-map-art-preview-stage">
        {scale > 0 && <img src={previewUrl} alt={labels['mapArt.mapPreview']} className="lholo-map-art-preview-image"
          style={{width: `${mapsX * scale}px`, height: `${mapsZ * scale}px`}} />}
      </div>
    </div>
  </div>;
}
