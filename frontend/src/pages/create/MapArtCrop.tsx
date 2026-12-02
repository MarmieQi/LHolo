import React, { useEffect, useRef, useState } from 'react';
import type { MapArtSource } from '../../platform/mapArtBridge';

export interface CropArea {
  x: number;
  y: number;
  size: number;
}

const corners = [
  {name: 'nw', x: -1, y: -1}, {name: 'ne', x: 1, y: -1},
  {name: 'sw', x: -1, y: 1}, {name: 'se', x: 1, y: 1},
] as const;

const clamp = (value: number, min: number, max: number) => Math.max(min, Math.min(max, Math.round(value)));

export function MapArtCrop({source, label, enabled, area, scale, onScale, onCrop, onDragging}: {
  source: MapArtSource;
  label: string;
  enabled: boolean;
  area: CropArea;
  scale: number;
  onScale(scale: number): void;
  onCrop(area: CropArea): void;
  onDragging(dragging: boolean): void;
}) {
  const stage = useRef<HTMLDivElement>(null);
  const frame = useRef<HTMLDivElement>(null);
  const [draft, setDraft] = useState<CropArea>();
  const crop = draft ?? area;
  const {width: sourceWidth, height: sourceHeight} = source;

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
      const nextScale = Math.min(width / sourceWidth, height / sourceHeight);
      onScale(nextScale);
      // Gameface exposes the previous frame's layout.
      if (nextScale === 0) schedule();
    };
    measure();
    window.addEventListener('resize', schedule);
    return () => {
      window.removeEventListener('resize', schedule);
      if (request !== undefined) window.cancelAnimationFrame(request);
    };
  }, [sourceWidth, sourceHeight, onScale]);

  useEffect(() => {
    const node = frame.current;
    if (!node || !enabled) return;
    let drag: ((event: MouseEvent) => CropArea) | undefined;
    const point = (event: MouseEvent) => {
      const bounds = node.getBoundingClientRect();
      return {x: (event.clientX - bounds.left) * sourceWidth / bounds.width,
        y: (event.clientY - bounds.top) * sourceHeight / bounds.height};
    };
    const start = (event: MouseEvent) => {
      if (event.button !== 0) return;
      const pointer = point(event);
      const handleSize = Math.min(18 / scale, area.size / 3);
      const corner = corners.find(item =>
        Math.abs(pointer.x - (area.x + (item.x > 0 ? area.size : 0))) <= handleSize
        && Math.abs(pointer.y - (area.y + (item.y > 0 ? area.size : 0))) <= handleSize);
      if (corner) {
        const anchorX = area.x + (corner.x < 0 ? area.size : 0);
        const anchorY = area.y + (corner.y < 0 ? area.size : 0);
        const maxSize = Math.min(corner.x < 0 ? anchorX : sourceWidth - anchorX,
          corner.y < 0 ? anchorY : sourceHeight - anchorY);
        const minSize = Math.min(maxSize, area.size, Math.max(1, Math.ceil(24 / scale)));
        drag = nextEvent => {
          const next = point(nextEvent);
          const size = clamp(area.size + ((next.x - pointer.x) * corner.x + (next.y - pointer.y) * corner.y) / 2, minSize, maxSize);
          return {x: corner.x < 0 ? anchorX - size : anchorX, y: corner.y < 0 ? anchorY - size : anchorY, size};
        };
      } else {
        if (pointer.x < area.x || pointer.x > area.x + area.size || pointer.y < area.y || pointer.y > area.y + area.size) return;
        drag = nextEvent => {
          const next = point(nextEvent);
          return {x: clamp(area.x + next.x - pointer.x, 0, sourceWidth - area.size),
            y: clamp(area.y + next.y - pointer.y, 0, sourceHeight - area.size), size: area.size};
        };
      }
      event.preventDefault();
      onDragging(true);
    };
    const move = (event: MouseEvent) => { if (drag) setDraft(drag(event)); };
    const end = (event: MouseEvent) => {
      if (!drag) return;
      const next = drag(event);
      drag = undefined;
      setDraft(undefined);
      onCrop(next);
      onDragging(false);
    };
    const cancel = () => {
      if (!drag) return;
      drag = undefined;
      setDraft(undefined);
      onDragging(false);
    };
    node.addEventListener('mousedown', start);
    document.addEventListener('mousemove', move);
    document.addEventListener('mouseup', end);
    window.addEventListener('blur', cancel);
    return () => {
      node.removeEventListener('mousedown', start);
      document.removeEventListener('mousemove', move);
      document.removeEventListener('mouseup', end);
      window.removeEventListener('blur', cancel);
      cancel();
    };
  }, [area, enabled, onCrop, onDragging, sourceWidth, sourceHeight, scale]);

  return <div ref={stage} className="lholo-map-art-crop-stage">
    {scale > 0 && <div ref={frame} className="lholo-map-art-source"
      style={{width: `${sourceWidth * scale}px`, height: `${sourceHeight * scale}px`}}>
      <img src={source.url} alt={label} className="lholo-map-art-source-image" />
      <div className="lholo-map-art-crop-frame" style={{
        left: `${crop.x * scale}px`, top: `${crop.y * scale}px`,
        width: `${crop.size * scale}px`, height: `${crop.size * scale}px`,
      }}>
        {corners.map(corner => <div key={corner.name}
          className={`lholo-map-art-corner lholo-map-art-corner-${corner.name}`} />)}
      </div>
    </div>}
  </div>;
}
