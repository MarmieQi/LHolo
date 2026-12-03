import React, { useEffect, useRef, useState } from 'react';
import { LHoloCheckbox, LHoloCloseButton } from '../../components/LHoloControls';
import type { MenuLabels } from '../../platform/bridge';
import { formatMapSizeHint } from './MapArtSizeStepper';

export function MapArtPreviewModal({labels, previewUrl, mapsX, mapsZ, onClose}: {
  labels: MenuLabels;
  previewUrl: string;
  mapsX: number;
  mapsZ: number;
  onClose(): void;
}) {
  const stage = useRef<HTMLDivElement>(null);
  const [scale, setScale] = useState(0);
  const [showGrid, setShowGrid] = useState(false);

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

  const hasGrid = mapsX > 1 || mapsZ > 1;
  const verticalLines = showGrid && mapsX > 1 ? Array.from({length: mapsX - 1}, (_, i) => i + 1) : [];
  const horizontalLines = showGrid && mapsZ > 1 ? Array.from({length: mapsZ - 1}, (_, i) => i + 1) : [];

  return <div className="lholo-modal-backdrop">
    <div className="lholo-modal lholo-map-art-crop-modal lholo-map-art-preview-modal" role="dialog" aria-modal="true"
      aria-label={labels['mapArt.mapPreview']}>
      <div className="lholo-map-art-crop-header">
        <div className="lholo-map-art-crop-header-left">
          <div className="lholo-modal-title">{labels['mapArt.mapPreview']}</div>
          <div className="lholo-muted lholo-map-art-preview-size">
            {formatMapSizeHint(labels['mapArt.mapSizeHint'], mapsX, mapsZ)}
          </div>
        </div>
        <div className="lholo-map-art-crop-header-right">
          {hasGrid && <LHoloCheckbox label={labels['mapArt.previewGrid']} value={showGrid} onChange={setShowGrid} />}
          <LHoloCloseButton label={labels['button.close']} onClick={onClose} />
        </div>
      </div>
      <div ref={stage} className="lholo-map-art-crop-stage lholo-map-art-preview-stage">
        {scale > 0 && <div className="lholo-map-art-preview-frame"
          style={{width: `${mapsX * scale}px`, height: `${mapsZ * scale}px`}}>
          <img src={previewUrl} alt={labels['mapArt.mapPreview']} className="lholo-map-art-preview-image" />
          {verticalLines.map(i => <div key={'v' + i} className="lholo-map-art-crop-grid-v"
            style={{left: `${(i / mapsX) * 100}%`}} />)}
          {horizontalLines.map(j => <div key={'h' + j} className="lholo-map-art-crop-grid-h"
            style={{top: `${(j / mapsZ) * 100}%`}} />)}
        </div>}
      </div>
    </div>
  </div>;
}
