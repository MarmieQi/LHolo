import React, { useEffect, useRef, useState } from 'react';
import type { CropArea, MapArtSource } from '../../platform/mapArtBridge';

export function fitCropArea(sourceWidth: number, sourceHeight: number, mapsX: number, mapsZ: number,
  previous?: CropArea): CropArea {
  const maxUnit = Math.min(sourceWidth / mapsX, sourceHeight / mapsZ);
  if (previous && Math.abs(previous.width * mapsZ - previous.height * mapsX) <= Math.max(mapsX, mapsZ)) {
    return previous;
  }
  const unit = previous
    ? Math.min(maxUnit, Math.sqrt((previous.width * previous.height) / (mapsX * mapsZ)))
    : maxUnit;
  const width = Math.max(1, Math.min(sourceWidth, Math.floor(unit * mapsX)));
  const height = Math.max(1, Math.min(sourceHeight, Math.floor(unit * mapsZ)));
  const centerX = previous ? previous.x + previous.width / 2 : sourceWidth / 2;
  const centerY = previous ? previous.y + previous.height / 2 : sourceHeight / 2;
  return {
    x: clampFloat(Math.floor(centerX - width / 2), 0, sourceWidth - width),
    y: clampFloat(Math.floor(centerY - height / 2), 0, sourceHeight - height),
    width,
    height,
  };
}

const clampInt = (value: number, min: number, max: number) => Math.max(min, Math.min(max, Math.round(value)));
const clampFloat = (value: number, min: number, max: number) => Math.max(min, Math.min(max, value));

interface ImageView {
  zoom: number;
  imgLeft: number;
  imgTop: number;
}

interface StageGeometry {
  stageWidth: number;
  stageHeight: number;
  frameLeft: number;
  frameTop: number;
  frameWidth: number;
  frameHeight: number;
  coverScale: number;
}

interface FrameRect {
  left: number;
  top: number;
  width: number;
  height: number;
}

interface ResizeHandle {
  readonly name: string;
  readonly cx: -1 | 0 | 1;
  readonly cy: -1 | 0 | 1;
  readonly kind: 'corner' | 'edge';
}

const handles: readonly ResizeHandle[] = [
  {name: 'nw', cx: -1, cy: -1, kind: 'corner'},
  {name: 'ne', cx: 1, cy: -1, kind: 'corner'},
  {name: 'sw', cx: -1, cy: 1, kind: 'corner'},
  {name: 'se', cx: 1, cy: 1, kind: 'corner'},
  {name: 'n', cx: 0, cy: -1, kind: 'edge'},
  {name: 's', cx: 0, cy: 1, kind: 'edge'},
  {name: 'w', cx: -1, cy: 0, kind: 'edge'},
  {name: 'e', cx: 1, cy: 0, kind: 'edge'},
];

function computeStageGeometry(
  stageWidth: number,
  stageHeight: number,
  sourceWidth: number,
  sourceHeight: number,
  mapsX: number,
  mapsZ: number
): StageGeometry {
  if (stageWidth <= 0 || stageHeight <= 0) {
    return {stageWidth: 0, stageHeight: 0, frameLeft: 0, frameTop: 0, frameWidth: 0, frameHeight: 0, coverScale: 0};
  }
  const padRatio = 0.86;
  const maxW = stageWidth * padRatio;
  const maxH = stageHeight * padRatio;
  const frameUnit = Math.min(maxW / mapsX, maxH / mapsZ);
  const frameWidth = frameUnit * mapsX;
  const frameHeight = frameUnit * mapsZ;
  const frameLeft = (stageWidth - frameWidth) / 2;
  const frameTop = (stageHeight - frameHeight) / 2;
  const coverScale = Math.max(frameWidth / sourceWidth, frameHeight / sourceHeight);
  return {stageWidth, stageHeight, frameLeft, frameTop, frameWidth, frameHeight, coverScale};
}

function clampImagePosition(
  imgLeft: number,
  imgTop: number,
  imgWidth: number,
  imgHeight: number,
  geo: StageGeometry
) {
  return {
    imgLeft: clampFloat(imgLeft, geo.frameLeft + geo.frameWidth - imgWidth, geo.frameLeft),
    imgTop: clampFloat(imgTop, geo.frameTop + geo.frameHeight - imgHeight, geo.frameTop),
  };
}

function imageViewForCrop(geo: StageGeometry, crop: CropArea): ImageView {
  const scale = Math.max(geo.frameWidth / crop.width, geo.frameHeight / crop.height);
  return {
    zoom: geo.coverScale > 0 ? scale / geo.coverScale : 1,
    imgLeft: geo.frameLeft + geo.frameWidth / 2 - (crop.x + crop.width / 2) * scale,
    imgTop: geo.frameTop + geo.frameHeight / 2 - (crop.y + crop.height / 2) * scale,
  };
}

function viewToCropArea(view: ImageView, geo: StageGeometry, sourceWidth: number, sourceHeight: number): CropArea {
  const viewScale = geo.coverScale * view.zoom;
  const width = clampInt(geo.frameWidth / viewScale, 1, sourceWidth);
  const height = clampInt(geo.frameHeight / viewScale, 1, sourceHeight);
  return {
    x: clampInt((geo.frameLeft - view.imgLeft) / viewScale, 0, sourceWidth - width),
    y: clampInt((geo.frameTop - view.imgTop) / viewScale, 0, sourceHeight - height),
    width,
    height,
  };
}

function handleFromTarget(target: EventTarget | null): ResizeHandle | undefined {
  const className = (target as {className?: unknown} | null)?.className;
  if (typeof className !== 'string') return undefined;
  return handles.find(h => className.includes(`lholo-map-art-handle-${h.name}`));
}

function resizeFrameByHandle(
  base: FrameRect,
  handle: ResizeHandle,
  dx: number,
  dy: number,
  imgLeft: number,
  imgTop: number,
  imgWidth: number,
  imgHeight: number,
  mapsX: number,
  mapsZ: number,
  viewScale: number
): FrameRect {
  const minSide = Math.min(mapsX, mapsZ);
  const minUnit = Math.max(24 / minSide, (4 * viewScale) / minSide);
  const curUnit = base.width / mapsX;

  if (handle.cx !== 0 && handle.cy !== 0) {
    const ax = handle.cx < 0 ? base.left + base.width : base.left;
    const ay = handle.cy < 0 ? base.top + base.height : base.top;
    const availW = handle.cx < 0 ? ax - imgLeft : imgLeft + imgWidth - ax;
    const availH = handle.cy < 0 ? ay - imgTop : imgTop + imgHeight - ay;
    const maxUnit = Math.min(availW / mapsX, availH / mapsZ);
    const delta = ((dx * handle.cx) / mapsX + (dy * handle.cy) / mapsZ) / 2;
    const unit = clampFloat(curUnit + delta, Math.min(minUnit, maxUnit), maxUnit);
    const width = unit * mapsX;
    const height = unit * mapsZ;
    return {
      left: handle.cx < 0 ? ax - width : ax,
      top: handle.cy < 0 ? ay - height : ay,
      width,
      height,
    };
  }

  if (handle.cx !== 0) {
    const ax = handle.cx < 0 ? base.left + base.width : base.left;
    const centerY = base.top + base.height / 2;
    const availW = handle.cx < 0 ? ax - imgLeft : imgLeft + imgWidth - ax;
    const maxUnit = Math.min(availW / mapsX, imgHeight / mapsZ);
    const unit = clampFloat(curUnit + (dx * handle.cx) / mapsX, Math.min(minUnit, maxUnit), maxUnit);
    const width = unit * mapsX;
    const height = unit * mapsZ;
    return {
      left: handle.cx < 0 ? ax - width : ax,
      top: clampFloat(centerY - height / 2, imgTop, imgTop + imgHeight - height),
      width,
      height,
    };
  }

  const ay = handle.cy < 0 ? base.top + base.height : base.top;
  const centerX = base.left + base.width / 2;
  const availH = handle.cy < 0 ? ay - imgTop : imgTop + imgHeight - ay;
  const maxUnit = Math.min(imgWidth / mapsX, availH / mapsZ);
  const unit = clampFloat(curUnit + (dy * handle.cy) / mapsZ, Math.min(minUnit, maxUnit), maxUnit);
  const width = unit * mapsX;
  const height = unit * mapsZ;
  return {
    left: clampFloat(centerX - width / 2, imgLeft, imgLeft + imgWidth - width),
    top: handle.cy < 0 ? ay - height : ay,
    width,
    height,
  };
}

export function MapArtCrop({source, initialArea, label, enabled, mapsX, mapsZ, onScale, onCrop, onDragging}: {
  source: MapArtSource;
  initialArea: CropArea;
  label: string;
  enabled: boolean;
  mapsX: number;
  mapsZ: number;
  onScale(scale: number): void;
  onCrop(area: CropArea): void;
  onDragging(dragging: boolean): void;
}) {
  const stage = useRef<HTMLDivElement>(null);
  const [stageSize, setStageSize] = useState({width: 0, height: 0});
  const [view, setView] = useState<ImageView | null>(null);
  const [frameDraft, setFrameDraft] = useState<FrameRect | null>(null);
  const {width: sourceWidth, height: sourceHeight} = source;

  const geo = computeStageGeometry(stageSize.width, stageSize.height, sourceWidth, sourceHeight, mapsX, mapsZ);
  const activeView = view ?? imageViewForCrop(geo, initialArea);
  const viewScale = geo.coverScale * activeView.zoom;
  const imgWidth = sourceWidth * viewScale;
  const imgHeight = sourceHeight * viewScale;
  const clampedPos = geo.coverScale > 0
    ? clampImagePosition(activeView.imgLeft, activeView.imgTop, imgWidth, imgHeight, geo)
    : {imgLeft: 0, imgTop: 0};
  const displayFrame: FrameRect = frameDraft ?? {
    left: geo.frameLeft, top: geo.frameTop, width: geo.frameWidth, height: geo.frameHeight,
  };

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
      setStageSize({width, height});
      const nextGeo = computeStageGeometry(width, height, sourceWidth, sourceHeight, mapsX, mapsZ);
      onScale(nextGeo.coverScale);
      // Gameface exposes the previous frame's layout.
      if (nextGeo.coverScale === 0) schedule();
    };
    measure();
    window.addEventListener('resize', schedule);
    return () => {
      window.removeEventListener('resize', schedule);
      if (request !== undefined) window.cancelAnimationFrame(request);
    };
  }, [sourceWidth, sourceHeight, mapsX, mapsZ, onScale]);

  const stateRef = useRef({geo, activeView, clampedPos});
  stateRef.current = {geo, activeView, clampedPos};

  useEffect(() => {
    const stageNode = stage.current;
    if (!stageNode || !enabled) return;

    type DragMode =
      | {kind: 'pan'; startX: number; startY: number; startLeft: number; startTop: number; zoom: number; latest: ImageView}
      | {kind: 'resize'; handle: ResizeHandle; startX: number; startY: number; base: FrameRect; view: ImageView; latest: FrameRect};
    let activeDrag: DragMode | null = null;

    const maxZoom = () => Math.max(1, Math.min(12, Math.min(sourceWidth / mapsX, sourceHeight / mapsZ) / 4));
    const currentView = (): ImageView => ({
      zoom: stateRef.current.activeView.zoom,
      imgLeft: stateRef.current.clampedPos.imgLeft,
      imgTop: stateRef.current.clampedPos.imgTop,
    });

    const start = (event: MouseEvent) => {
      const {geo: g} = stateRef.current;
      if (event.button !== 0 || g.coverScale <= 0) return;
      const cur = currentView();
      const handle = handleFromTarget(event.target);
      if (handle) {
        const base: FrameRect = {left: g.frameLeft, top: g.frameTop, width: g.frameWidth, height: g.frameHeight};
        activeDrag = {kind: 'resize', handle, startX: event.clientX, startY: event.clientY, base, view: cur, latest: base};
      } else {
        activeDrag = {kind: 'pan', startX: event.clientX, startY: event.clientY, startLeft: cur.imgLeft, startTop: cur.imgTop, zoom: cur.zoom, latest: cur};
      }
      event.preventDefault();
      onDragging(true);
    };

    const move = (event: MouseEvent) => {
      if (!activeDrag) return;
      const {geo: g} = stateRef.current;
      if (activeDrag.kind === 'pan') {
        const scaleNow = g.coverScale * activeDrag.zoom;
        const clamped = clampImagePosition(
          activeDrag.startLeft + event.clientX - activeDrag.startX,
          activeDrag.startTop + event.clientY - activeDrag.startY,
          sourceWidth * scaleNow,
          sourceHeight * scaleNow,
          g
        );
        activeDrag.latest = {zoom: activeDrag.zoom, ...clamped};
        setView(activeDrag.latest);
      } else {
        const scaleNow = g.coverScale * activeDrag.view.zoom;
        activeDrag.latest = resizeFrameByHandle(
          activeDrag.base, activeDrag.handle,
          event.clientX - activeDrag.startX, event.clientY - activeDrag.startY,
          activeDrag.view.imgLeft, activeDrag.view.imgTop,
          sourceWidth * scaleNow, sourceHeight * scaleNow,
          mapsX, mapsZ, scaleNow
        );
        setFrameDraft(activeDrag.latest);
      }
    };

    const end = () => {
      if (!activeDrag) return;
      const drag = activeDrag;
      activeDrag = null;
      const {geo: g} = stateRef.current;
      if (drag.kind === 'pan') {
        onCrop(viewToCropArea(drag.latest, g, sourceWidth, sourceHeight));
      } else {
        const oldScale = g.coverScale * drag.view.zoom;
        const srcX = (drag.latest.left - drag.view.imgLeft) / oldScale;
        const srcY = (drag.latest.top - drag.view.imgTop) / oldScale;
        const srcW = drag.latest.width / oldScale;
        const nextZoom = clampFloat((g.frameWidth / srcW) / g.coverScale, 1, maxZoom());
        const nextScale = g.coverScale * nextZoom;
        const clamped = clampImagePosition(
          g.frameLeft - srcX * nextScale,
          g.frameTop - srcY * nextScale,
          sourceWidth * nextScale,
          sourceHeight * nextScale,
          g
        );
        const nextView: ImageView = {zoom: nextZoom, ...clamped};
        setFrameDraft(null);
        setView(nextView);
        onCrop(viewToCropArea(nextView, g, sourceWidth, sourceHeight));
      }
      onDragging(false);
    };

    const cancel = () => {
      if (!activeDrag) return;
      activeDrag = null;
      setFrameDraft(null);
      onDragging(false);
    };

    const wheel = (event: WheelEvent) => {
      const {geo: g} = stateRef.current;
      if (activeDrag || event.deltaY === 0 || g.coverScale <= 0) return;
      event.preventDefault();
      const factor = event.deltaY < 0 ? 1.12 : 1 / 1.12;
      const rect = stageNode.getBoundingClientRect();
      const cursorX = (event.clientX ?? (rect.left ?? 0) + g.stageWidth / 2) - (rect.left ?? 0);
      const cursorY = (event.clientY ?? (rect.top ?? 0) + g.stageHeight / 2) - (rect.top ?? 0);
      const cur = currentView();
      const prevScale = g.coverScale * cur.zoom;
      const nextZoom = clampFloat(cur.zoom * factor, 1, maxZoom());
      const nextScale = g.coverScale * nextZoom;
      const srcX = (cursorX - cur.imgLeft) / prevScale;
      const srcY = (cursorY - cur.imgTop) / prevScale;
      const clamped = clampImagePosition(
        cursorX - srcX * nextScale,
        cursorY - srcY * nextScale,
        sourceWidth * nextScale,
        sourceHeight * nextScale,
        g
      );
      const nextView: ImageView = {zoom: nextZoom, ...clamped};
      setView(nextView);
      onCrop(viewToCropArea(nextView, g, sourceWidth, sourceHeight));
    };

    stageNode.addEventListener('mousedown', start);
    stageNode.addEventListener('wheel', wheel, {passive: false});
    document.addEventListener('mousemove', move);
    document.addEventListener('mouseup', end);
    window.addEventListener('blur', cancel);
    return () => {
      stageNode.removeEventListener('mousedown', start);
      stageNode.removeEventListener('wheel', wheel);
      document.removeEventListener('mousemove', move);
      document.removeEventListener('mouseup', end);
      window.removeEventListener('blur', cancel);
      cancel();
    };
  }, [enabled, mapsX, mapsZ, onCrop, onDragging, sourceWidth, sourceHeight]);

  const verticalLines = mapsX > 1 ? Array.from({length: mapsX - 1}, (_, i) => i + 1) : [];
  const horizontalLines = mapsZ > 1 ? Array.from({length: mapsZ - 1}, (_, i) => i + 1) : [];

  return <div ref={stage} className="lholo-map-art-crop-stage">
    {geo.coverScale > 0 && <>
      <div className="lholo-map-art-source"
        style={{left: `${clampedPos.imgLeft}px`, top: `${clampedPos.imgTop}px`, width: `${imgWidth}px`, height: `${imgHeight}px`}}>
        <img src={source.url} alt={label} className="lholo-map-art-source-image" />
      </div>
      <div className="lholo-map-art-crop-frame" style={{
        left: `${displayFrame.left}px`, top: `${displayFrame.top}px`,
        width: `${displayFrame.width}px`, height: `${displayFrame.height}px`,
      }}>
        {verticalLines.map(i => <div key={'v' + i} className="lholo-map-art-crop-grid-v"
          style={{left: `${(i / mapsX) * 100}%`}} />)}
        {horizontalLines.map(j => <div key={'h' + j} className="lholo-map-art-crop-grid-h"
          style={{top: `${(j / mapsZ) * 100}%`}} />)}
        {handles.map(h => <div key={h.name}
          className={`lholo-map-art-handle lholo-map-art-handle-${h.kind} lholo-map-art-handle-${h.name}`}>
          {h.kind === 'edge' && <span className="lholo-map-art-edge-bar" />}
        </div>)}
      </div>
    </>}
  </div>;
}
