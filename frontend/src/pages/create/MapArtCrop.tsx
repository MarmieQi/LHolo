import React, { useEffect, useRef, useState } from 'react';
import type { MapArtSource } from '../../platform/mapArtBridge';

export interface CropArea {
  x: number;
  y: number;
  width: number;
  height: number;
}

export function centeredCropArea(sourceWidth: number, sourceHeight: number, mapsX: number, mapsZ: number): CropArea {
  const unit = Math.min(sourceWidth / mapsX, sourceHeight / mapsZ);
  const width = Math.max(1, Math.min(sourceWidth, Math.floor(unit * mapsX)));
  const height = Math.max(1, Math.min(sourceHeight, Math.floor(unit * mapsZ)));
  return {
    x: Math.floor((sourceWidth - width) / 2),
    y: Math.floor((sourceHeight - height) / 2),
    width,
    height,
  };
}

const corners = [
  {name: 'nw', x: -1, y: -1}, {name: 'ne', x: 1, y: -1},
  {name: 'sw', x: -1, y: 1}, {name: 'se', x: 1, y: 1},
] as const;

const clamp = (value: number, min: number, max: number) => Math.max(min, Math.min(max, Math.round(value)));

export function MapArtCrop({source, label, enabled, area, mapsX, mapsZ, scale, onScale, onCrop, onDragging}: {
  source: MapArtSource;
  label: string;
  enabled: boolean;
  area: CropArea;
  mapsX: number;
  mapsZ: number;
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
      const handleSize = Math.min(18 / scale, Math.min(area.width, area.height) / 3);
      const corner = corners.find(item =>
        Math.abs(pointer.x - (area.x + (item.x > 0 ? area.width : 0))) <= handleSize
        && Math.abs(pointer.y - (area.y + (item.y > 0 ? area.height : 0))) <= handleSize);
      if (corner) {
        const anchorX = area.x + (corner.x < 0 ? area.width : 0);
        const anchorY = area.y + (corner.y < 0 ? area.height : 0);
        const availW = corner.x < 0 ? anchorX : sourceWidth - anchorX;
        const availH = corner.y < 0 ? anchorY : sourceHeight - anchorY;
        const maxUnit = Math.min(availW / mapsX, availH / mapsZ);
        const curUnit = Math.min(area.width / mapsX, area.height / mapsZ);
        const minSide = Math.min(mapsX, mapsZ);
        const minUnit = Math.min(maxUnit, curUnit, Math.max(1 / minSide, Math.ceil(24 / scale) / minSide));
        drag = nextEvent => {
          const next = point(nextEvent);
          const delta = ((next.x - pointer.x) * corner.x / mapsX + (next.y - pointer.y) * corner.y / mapsZ) / 2;
          const unit = Math.max(minUnit, Math.min(maxUnit, curUnit + delta));
          const width = clamp(unit * mapsX, 1, availW);
          const height = clamp(unit * mapsZ, 1, availH);
          return {
            x: corner.x < 0 ? anchorX - width : anchorX,
            y: corner.y < 0 ? anchorY - height : anchorY,
            width,
            height,
          };
        };
      } else {
        if (pointer.x < area.x || pointer.x > area.x + area.width || pointer.y < area.y || pointer.y > area.y + area.height) return;
        drag = nextEvent => {
          const next = point(nextEvent);
          return {
            x: clamp(area.x + next.x - pointer.x, 0, sourceWidth - area.width),
            y: clamp(area.y + next.y - pointer.y, 0, sourceHeight - area.height),
            width: area.width,
            height: area.height,
          };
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
  }, [area, enabled, mapsX, mapsZ, onCrop, onDragging, sourceWidth, sourceHeight, scale]);

  const verticalLines = mapsX > 1 ? Array.from({length: mapsX - 1}, (_, i) => i + 1) : [];
  const horizontalLines = mapsZ > 1 ? Array.from({length: mapsZ - 1}, (_, i) => i + 1) : [];

  return <div ref={stage} className="lholo-map-art-crop-stage">
    {scale > 0 && <div ref={frame} className="lholo-map-art-source"
      style={{width: `${sourceWidth * scale}px`, height: `${sourceHeight * scale}px`}}>
      <img src={source.url} alt={label} className="lholo-map-art-source-image" />
      <div className="lholo-map-art-crop-frame" style={{
        left: `${crop.x * scale}px`, top: `${crop.y * scale}px`,
        width: `${crop.width * scale}px`, height: `${crop.height * scale}px`,
      }}>
        {verticalLines.map(i => <div key={'v' + i} className="lholo-map-art-crop-grid-v"
          style={{left: `${(i / mapsX) * 100}%`}} />)}
        {horizontalLines.map(j => <div key={'h' + j} className="lholo-map-art-crop-grid-h"
          style={{top: `${(j / mapsZ) * 100}%`}} />)}
        {corners.map(corner => <div key={corner.name}
          className={`lholo-map-art-corner lholo-map-art-corner-${corner.name}`} />)}
      </div>
    </div>}
  </div>;
}
