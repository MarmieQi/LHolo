import { settingsBridge, type SettingsBridge } from './settingsBridge';
import type { ItemIconData } from './native';
export type MenuLabels = Record<string, string>;
export interface ProjectionState {
  worldAvailable: boolean;
  loading: boolean;
  hasProjection: boolean;
}
export interface ProjectionBridge {
  subscribeProjection(listener: (state: ProjectionState) => void): () => void;
}
export interface MaterialItem {
  displayName: string;
  nameKey?: string;
  typeName: string;
  // Display identity only; never used for inventory availability or placement.
  iconId?: string;
  iconData?: ItemIconData;
  count: number;
  missing: number;
  available: number | null;
}
export type MaterialScope = 'all' | 'render';
export interface MaterialsState {
  ready: boolean;
  progressReady: boolean;
  progressScanning: boolean;
  scope: MaterialScope;
  items: readonly MaterialItem[];
}
export interface MaterialsBridge {
  subscribeMaterials(listener: (state: MaterialsState) => void): () => void;
  requestMaterials(scope?: MaterialScope): void;
  closeMaterials(): void;
}
export interface CapturePoint { x: number; y: number; z: number }
export interface CustomBlock { id: string; name: string }
export interface CustomLayerFill { y: number; endY: number; block: string }
export interface CustomCaptureDraft { size: CapturePoint; layers: readonly CustomLayerFill[] }
export interface CaptureDraft {
  first: CapturePoint | null;
  second: CapturePoint | null;
  includeEntities: boolean;
}
export type CaptureAction = 'apply' | 'first' | 'second' | 'clear' | 'export' | 'exportCustom';
export interface CaptureState {
  draft: CaptureDraft;
  revision: number;
  ack: number;
  worldAvailable: boolean;
  busy: boolean;
  status: string;
  customStatus: string;
  maxCustomCells: number;
  maxRequestBytes: number;
  error: string;
}
export interface CaptureBridge {
  subscribeCapture(listener: (state: CaptureState) => void): () => void;
  subscribeCustomBlocks(listener: (blocks: readonly CustomBlock[]) => void): () => void;
  requestCustomBlocks(): void;
  capture(action: CaptureAction, draft: CaptureDraft, revision: number, id: number, maxBytes: number, custom?: CustomCaptureDraft): boolean;
}
export type TransformField = 'rotation' | 'mirror' | 'x' | 'y' | 'z';
export type TransformValues = Record<TransformField, number>;
export interface TransformState { values: TransformValues; context: number; ack: number; accepted: boolean }
export interface TransformEdit { id: number; context: number; field: TransformField; expected: number; value: number }
export interface TransformBridge {
  subscribeTransform(listener: (state: TransformState) => void): () => void;
  transform(edit: TransformEdit): void;
}
export const chunkBoundsWidths = [1, 3, 5];
export interface RenderValues {
  bounds: boolean; chunkBounds: boolean; chunkBoundsWidth: number; axis: number; mode: number; layer: number; fill: number; outline: number;
  correctionSeeThrough: boolean; missingSeeThrough: boolean;
}
export type RenderField = keyof RenderValues;
export interface RenderState { values: RenderValues; maximum: [number, number, number]; context: number; ack: number; accepted: boolean }
export interface RenderEdit { id: number; context: number; axis: number;
  changes: { field: RenderField; expected: number | boolean; value: number | boolean }[] }
export interface RenderBridge {
  subscribeRender(listener: (state: RenderState) => void): () => void;
  renderSettings(edit: RenderEdit): void;
}
export type MenuEntry = 'tasks' | 'hud' | 'createWorld' | 'createCustom' | 'createMapArt';
export interface MenuBridge extends ProjectionBridge, MaterialsBridge, CaptureBridge, TransformBridge, RenderBridge, SettingsBridge {
  editHudLayout(): void;
  subscribeEntry(listener: (page: MenuEntry) => void): () => void;
  subscribe(listener: (labels: MenuLabels) => void): () => void;
  close(): void;
}

interface Engine {
  on(name: string, callback: (payload: string) => void): void;
  off(name: string, callback: (payload: string) => void): void;
  trigger(name: string, ...args: unknown[]): void;
}
declare global {
  interface Window {
    engine: Engine;
  }
}

export function parseLabels(payload: string): MenuLabels {
  const value: unknown = JSON.parse(payload);
  if (!value || typeof value !== 'object' || Array.isArray(value)
    || !Object.values(value).every(item => typeof item === 'string')
    || !('menu.close' in value) || !('tasks.nav' in value)) {
    throw new Error('Invalid LHolo menu labels');
  }
  return value as MenuLabels;
}

export function parseProjection(payload: string): ProjectionState {
  const value: unknown = JSON.parse(payload);
  if (!value || typeof value !== 'object'
    || !('worldAvailable' in value) || typeof value.worldAvailable !== 'boolean'
    || !('loading' in value) || typeof value.loading !== 'boolean'
    || !('hasProjection' in value) || typeof value.hasProjection !== 'boolean') {
    throw new Error('Invalid LHolo projection state');
  }
  return { worldAvailable: value.worldAvailable, loading: value.loading, hasProjection: value.hasProjection };
}

export function parseMaterials(payload: string): MaterialsState {
  const value: unknown = JSON.parse(payload);
  const nonNegativeInt = (n: unknown) => typeof n === 'number' && Number.isSafeInteger(n) && n >= 0;
  if (!value || typeof value !== 'object'
    || !('ready' in value) || typeof value.ready !== 'boolean'
    || !('progressReady' in value) || typeof value.progressReady !== 'boolean'
    || ('progressScanning' in value && typeof value.progressScanning !== 'boolean')
    || !('scope' in value) || (value.scope !== 'all' && value.scope !== 'render')
    || !('items' in value) || !Array.isArray(value.items)
    || !value.items.every((item: unknown) => {
      if (!item || typeof item !== 'object') return false;
      const entry = item as Record<string, unknown>;
      return typeof entry.displayName === 'string'
        && typeof entry.typeName === 'string'
        && (entry.nameKey === undefined || typeof entry.nameKey === 'string')
        && (entry.iconId === undefined || typeof entry.iconId === 'string')
        && validIconData(entry.iconData)
        && nonNegativeInt(entry.count)
        && nonNegativeInt(entry.missing)
        && (entry.available === null || nonNegativeInt(entry.available));
    })) {
    throw new Error('Invalid LHolo materials state');
  }
  return {
    ready: value.ready,
    progressReady: value.progressReady,
    progressScanning: 'progressScanning' in value ? (value.progressScanning as boolean) : false,
    scope: value.scope,
    items: value.items as MaterialItem[],
  };
}

function validIconData(value: unknown): boolean {
  if (value === undefined) return true;
  if (!value || typeof value !== 'object') return false;
  const data = value as Record<string, unknown>;
  return Number.isInteger(data.id) && (data.id as number) >= 0 && (data.id as number) <= 0xffffffff
    && typeof data.bag === 'string';
}

function send(name: string) {
  let hash = 0;
  for (let index = 0; index < name.length; index++)
    hash = (name.charCodeAt(index) + (hash << 5) - hash) >>> 0;
  window.engine.trigger('query:subscribe/' + name, hash);
}

export function parseCapture(payload: string): CaptureState {
  const state = JSON.parse(payload);
  const validPoint = (point: unknown) => point === null || (!!point && typeof point === 'object'
    && ['x', 'y', 'z'].every(axis => {
      const value = (point as Record<string, unknown>)[axis];
      return typeof value === 'number' && Number.isInteger(value) && value >= -2147483648 && value <= 2147483647;
    }));
  if (!state || typeof state !== 'object' || !state.draft
    || !validPoint(state.draft.first) || !validPoint(state.draft.second)
    || typeof state.draft.includeEntities !== 'boolean'
    || !Number.isSafeInteger(state.revision) || state.revision < 0
    || !Number.isSafeInteger(state.ack) || state.ack < 0
    || typeof state.worldAvailable !== 'boolean' || typeof state.busy !== 'boolean'
    || !Number.isSafeInteger(state.maxCustomCells) || state.maxCustomCells <= 0
    || !Number.isSafeInteger(state.maxRequestBytes) || state.maxRequestBytes <= 0
    || typeof state.status !== 'string' || typeof state.customStatus !== 'string'
    || typeof state.error !== 'string') throw new Error('Invalid LHolo capture state');
  return state as CaptureState;
}

export function parseTransform(payload: string): TransformState {
  const s = JSON.parse(payload);
  const integer = (v: unknown) => typeof v === 'number' && Number.isInteger(v) && v >= -2147483648 && v <= 2147483647;
  if (!s || !s.values || !['rotation', 'mirror', 'x', 'y', 'z'].every(k => integer(s.values[k]))
    || s.values.rotation < 0 || s.values.rotation > 3 || s.values.mirror < 0 || s.values.mirror > 2
    || !Number.isSafeInteger(s.context) || s.context < 0 || !Number.isSafeInteger(s.ack) || s.ack < 0
    || typeof s.accepted !== 'boolean') throw new Error('Invalid LHolo transform state');
  return s as TransformState;
}

export function parseRender(payload: string): RenderState {
  const s = JSON.parse(payload);
  const integer = (v: unknown, max: number) => typeof v === 'number' && Number.isInteger(v) && v >= 0 && v <= max;
  const v = s?.values;
  if (!v || !['bounds', 'chunkBounds', 'correctionSeeThrough', 'missingSeeThrough'].every(k => typeof v[k] === 'boolean')
    || !chunkBoundsWidths.includes(v.chunkBoundsWidth)
    || !integer(v.axis, 2) || !integer(v.mode, 3) || !integer(v.layer, 2147483647)
    || !integer(v.fill, 100) || !integer(v.outline, 100)
    || !Array.isArray(s.maximum) || s.maximum.length !== 3 || !s.maximum.every((n: unknown) => integer(n, 2147483646))
    || !Number.isSafeInteger(s.context) || s.context < 0 || !Number.isSafeInteger(s.ack) || s.ack < 0
    || typeof s.accepted !== 'boolean') throw new Error('Invalid LHolo render state');
  return s as RenderState;
}

export const menuBridge: MenuBridge = {
  ...settingsBridge,
  subscribeRender(listener) {
    const receive = (payload: string) => {
      try { listener(parseRender(payload)); }
      catch (error) { console.error(error); }
    };
    window.engine.on('lholo:render', receive);
    return () => window.engine.off('lholo:render', receive);
  },
  renderSettings(edit) {
    window.engine.trigger('facet:discard', 'lholo.render.intent');
    window.engine.trigger('facet:request', 'lholo.render.intent', 'lholo.render.intent', {request: JSON.stringify(edit)});
  },
  subscribeTransform(listener) {
    const receive = (payload: string) => {
      try { listener(parseTransform(payload)); }
      catch (error) { console.error(error); }
    };
    window.engine.on('lholo:transform', receive);
    return () => window.engine.off('lholo:transform', receive);
  },
  transform(edit) {
    window.engine.trigger('facet:discard', 'lholo.transform.intent');
    window.engine.trigger('facet:request', 'lholo.transform.intent', 'lholo.transform.intent', { request: JSON.stringify(edit) });
  },
  subscribe(listener) {
    const receive = (payload: string) => {
      try {
        listener(parseLabels(payload));
      } catch (error) { console.error(error); }
    };
    window.engine.on('lholo:menu-labels', receive);
    send('lholo.menu.ready');
    return () => window.engine.off('lholo:menu-labels', receive);
  },
  subscribeProjection(listener) {
    const receive = (payload: string) => {
      try { listener(parseProjection(payload)); }
      catch (error) { console.error(error); }
    };
    window.engine.on('lholo:projection', receive);
    return () => window.engine.off('lholo:projection', receive);
  },
  subscribeMaterials(listener) {
    const receive = (payload: string) => {
      try { listener(parseMaterials(payload)); }
      catch (error) { console.error(error); }
    };
    window.engine.on('lholo:materials', receive);
    return () => window.engine.off('lholo:materials', receive);
  },
  requestMaterials: (scope = 'all') => send(scope === 'render' ? 'lholo.materials.request-render' : 'lholo.materials.request'),
  closeMaterials: () => send('lholo.materials.close'),
  subscribeCapture(listener) {
    const receive = (payload: string) => {
      try { listener(parseCapture(payload)); }
      catch (error) { console.error(error); }
    };
    window.engine.on('lholo:capture', receive);
    return () => window.engine.off('lholo:capture', receive);
  },
  subscribeCustomBlocks(listener) {
    const receive = (payload: string) => {
      try {
        const blocks = JSON.parse(payload);
        if (!Array.isArray(blocks) || !blocks.every(block => typeof block?.id === 'string' && typeof block.name === 'string'))
          throw new Error('Invalid LHolo block catalog');
        listener(blocks);
      } catch (error) { console.error(error); }
    };
    window.engine.on('lholo:capture-blocks', receive);
    return () => window.engine.off('lholo:capture-blocks', receive);
  },
  requestCustomBlocks: () => send('lholo.capture.blocks'),
  capture(action, draft, revision, id, maxBytes, custom) {
    // Original typed facet activation carries one JSON string. The native
    // adapter validates it and queues an application-frame action.
    const request = JSON.stringify(action === 'exportCustom' ? { action, ...custom, revision, id } : { action, draft, revision, id });
    if (encodeURIComponent(request).replace(/%[0-9A-F]{2}/g, 'x').length > maxBytes) return false;
    window.engine.trigger('facet:discard', 'lholo.capture.intent');
    window.engine.trigger('facet:request', 'lholo.capture.intent', 'lholo.capture.intent', {
      request,
    });
    return true;
  },
  close: () => send('lholo.menu.close'),
  editHudLayout: () => send('lholo.hud.edit-layout'),
  subscribeEntry(listener) {
    const receive = (payload: string) => {
      const page: unknown = JSON.parse(payload);
      if (page === 'tasks' || page === 'hud' || page === 'createWorld' || page === 'createCustom' || page === 'createMapArt') listener(page);
    };
    window.engine.on('lholo:menu-entry', receive);
    return () => window.engine.off('lholo:menu-entry', receive);
  },
};
